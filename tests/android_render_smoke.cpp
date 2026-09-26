#include "Cacao.hpp"
#include <android/log.h>
#include <android_native_app_glue.h>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <sys/system_properties.h>
#include <thread>

void runRayQueryProbe(android_app* app);
void runAndroidCornellQuery(android_app* app);

namespace {
using namespace Cacao;
constexpr const char* tag = "CacaoAndroidSmoke";

Ref<ShaderModule> makeGlesShader(const Ref<Device>& device, ShaderStage stage,
                                 const char* source) {
    ShaderBlob blob{};
    blob.Data.assign(source, source + std::char_traits<char>::length(source));
    ShaderCreateInfo info{};
    info.Stage = stage;
    return device->CreateShaderModule(blob, info);
}

std::pair<Ref<ShaderModule>, Ref<ShaderModule>> makeTriangleShaders(
    android_app* app, BackendType backend, const Ref<Instance>& instance,
    const Ref<Device>& device) {
    if (backend == BackendType::OpenGLES) {
        constexpr const char* vertex = R"(#version 300 es
precision highp float;
void main() {
    vec2 p[3] = vec2[3](vec2(0.0, 0.7), vec2(-0.7, -0.7), vec2(0.7, -0.7));
    gl_Position = vec4(p[gl_VertexID], 0.0, 1.0);
})";
        constexpr const char* fragment = R"(#version 300 es
precision highp float;
out vec4 outColor;
void main() { outColor = vec4(1.0); })";
        return {makeGlesShader(device, ShaderStage::Vertex, vertex),
                makeGlesShader(device, ShaderStage::Fragment, fragment)};
    }

    const auto root = std::filesystem::path(app->activity->internalDataPath);
    const auto path = root / "cacao_android_triangle.slang";
    std::ofstream shader(path);
    shader << R"(
[shader("vertex")]
float4 mainVS(uint id : SV_VertexID) : SV_Position {
    float2 p = id == 0 ? float2(0.0, 0.7) :
               id == 1 ? float2(-0.7, -0.7) : float2(0.7, -0.7);
    return float4(p, 0.0, 1.0);
}
[shader("fragment")]
float4 mainPS() : SV_Target { return float4(1.0, 1.0, 1.0, 1.0); }
)";
    shader.close();
    auto compiler = instance->CreateShaderCompiler();
    compiler->SetCacheDirectory(root / "shader_cache");
    ShaderCreateInfo info{};
    info.SourcePath = path.string();
    info.Stage = ShaderStage::Vertex;
    info.EntryPoint = "mainVS";
    auto vertex = compiler->CompileOrLoad(device, info);
    info.Stage = ShaderStage::Fragment;
    info.EntryPoint = "mainPS";
    auto fragment = compiler->CompileOrLoad(device, info);
    if (!vertex || !fragment) throw std::runtime_error("triangle shader compilation failed");
    return {vertex, fragment};
}

void render(android_app* app, BackendType backend, const char* name,
            float red, float green, float blue) {
    __android_log_print(ANDROID_LOG_INFO, tag, "%s BEGIN", name);
    try {
        InstanceCreateInfo instanceInfo{};
        instanceInfo.type = backend;
        instanceInfo.applicationName = "CacaoAndroidSmoke";
        instanceInfo.enabledFeatures = {InstanceFeature::Surface};
        auto instance = Instance::Create(instanceInfo);
        const BackendType selectedBackend = instance->GetType();
        if (backend == BackendType::Auto)
            __android_log_print(ANDROID_LOG_INFO, tag, "AUTO SELECTED %s",
                selectedBackend == BackendType::Vulkan ? "VULKAN" :
                selectedBackend == BackendType::OpenGLES ? "GLES" : "OTHER");
        auto adapters = instance->EnumerateAdapters();
        if (adapters.empty()) throw std::runtime_error("No GPU adapter");
        auto adapter = adapters.front();
        const bool rayQuerySupported = selectedBackend == BackendType::Vulkan &&
            adapter->IsFeatureSupported(DeviceFeature::RayTracingQuery);
        if (selectedBackend == BackendType::Vulkan) {
            __android_log_print(ANDROID_LOG_INFO, tag,
                "%s RT_QUERY %s, RT_PIPELINE %s", name,
                rayQuerySupported ? "supported" : "unavailable",
                adapter->IsFeatureSupported(DeviceFeature::RayTracingPipeline)
                    ? "supported" : "unavailable");
        }

        NativeWindowHandle handle{};
        handle.aNativeWindow = app->window;
        auto surface = instance->CreateSurface(handle);
        const auto caps = surface->GetCapabilities(adapter);
        const auto formats = surface->GetSupportedFormats(adapter);
        if (formats.empty()) throw std::runtime_error("No surface formats");
        __android_log_print(ANDROID_LOG_INFO, tag, "%s SURFACE %ux%u", name,
                            caps.currentExtent.width, caps.currentExtent.height);

        DeviceCreateInfo deviceInfo{};
        deviceInfo.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
        deviceInfo.CompatibleSurface = surface;
        if (rayQuerySupported)
            deviceInfo.EnabledFeatures = {DeviceFeature::RayTracingQuery};
        auto device = adapter->CreateDevice(deviceInfo);
        if (rayQuerySupported)
            __android_log_print(ANDROID_LOG_INFO, tag, "%s RT_QUERY_DEVICE enabled", name);

        uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount && imageCount > caps.maxImageCount)
            imageCount = caps.maxImageCount;
        auto swapchain = device->CreateSwapchain(
            SwapchainBuilder()
                .SetExtent(caps.currentExtent)
                .SetFormat(formats.front().format)
                .SetColorSpace(formats.front().colorSpace)
                .SetPresentMode(PresentMode::Fifo)
                .SetMinImageCount(imageCount)
                .SetSurface(surface)
                .SetPreTransform(caps.currentTransform)
                .Build());
        auto [vertex, fragment] = makeTriangleShaders(app, selectedBackend, instance, device);
        auto layout = device->CreatePipelineLayout(PipelineLayoutBuilder().Build());
        auto pipeline = device->CreateGraphicsPipeline(
            GraphicsPipelineBuilder()
                .SetShaders({vertex, fragment})
                .SetTopology(PrimitiveTopology::TriangleList)
                .SetCullMode(CullMode::None)
                .SetDepthTest(false, false)
                .AddColorAttachmentDefault(false)
                .AddColorFormat(swapchain->GetFormat())
                .SetLayout(layout)
                .Build());
        if (!pipeline) throw std::runtime_error("triangle pipeline creation failed");
        __android_log_print(ANDROID_LOG_INFO, tag, "%s TRIANGLE_PIPELINE", name);
        auto queue = device->GetQueue(QueueType::Graphics, 0);
        auto presentQueue = surface->GetPresentQueue(device);
        auto sync = device->CreateSynchronization(1);
        auto cmd = device->CreateCommandBufferEncoder();
        std::vector<bool> initialized(swapchain->GetImageCount(), false);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        int frames = 0;
        while (std::chrono::steady_clock::now() < until) {
            int events = 0;
            android_poll_source* source = nullptr;
            while (ALooper_pollOnce(0, nullptr, &events,
                   reinterpret_cast<void**>(&source)) >= 0) {
                if (source) source->process(app, source);
                if (app->destroyRequested || !app->window) break;
            }
            if (app->destroyRequested || !app->window) break;
            sync->WaitForFrame(0);
            int imageIndex = -1;
            if (swapchain->AcquireNextImage(sync, 0, imageIndex) != Result::Success)
                throw std::runtime_error("AcquireNextImage failed");
            sync->ResetFrameFence(0);
            auto backBuffer = swapchain->GetBackBuffer(imageIndex);
            if (backBuffer) backBuffer->CreateDefaultViewIfNeeded();

            cmd->Reset();
            cmd->Begin({true});
            if (backBuffer) {
                cmd->TransitionImage(backBuffer,
                    initialized[imageIndex] ? ImageTransition::PresentToColorAttachment
                                            : ImageTransition::UndefinedToColorAttachment);
                initialized[imageIndex] = true;
            }
            RenderingAttachmentInfo attachment{};
            attachment.Texture = backBuffer;
            attachment.LoadOp = AttachmentLoadOp::Clear;
            attachment.StoreOp = AttachmentStoreOp::Store;
            attachment.ClearValue = ClearValue::ColorFloat(red, green, blue, 1.0f);
            RenderingInfo rendering{};
            rendering.RenderArea = {0, 0, swapchain->GetExtent().width,
                                    swapchain->GetExtent().height};
            rendering.ColorAttachments = {attachment};
            cmd->BeginRendering(rendering);
            cmd->SetViewport({0.0f, 0.0f,
                static_cast<float>(swapchain->GetExtent().width),
                static_cast<float>(swapchain->GetExtent().height), 0.0f, 1.0f});
            cmd->SetScissor({0, 0, swapchain->GetExtent().width,
                             swapchain->GetExtent().height});
            cmd->BindGraphicsPipeline(pipeline);
            cmd->Draw(3, 1, 0, 0);
            cmd->EndRendering();
            if (backBuffer)
                cmd->TransitionImage(backBuffer, ImageTransition::ColorAttachmentToPresent);
            cmd->End();
            queue->Submit(cmd, sync, 0);
            if (swapchain->Present(presentQueue, sync, 0) != Result::Success)
                throw std::runtime_error("Present failed");
            if (++frames == 1)
                __android_log_print(ANDROID_LOG_INFO, tag, "%s FIRST_FRAME", name);
            if (frames == 2 || frames % 30 == 0)
                __android_log_print(ANDROID_LOG_INFO, tag, "%s FRAME %d", name, frames);
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
        sync->WaitIdle();
        __android_log_print(ANDROID_LOG_INFO, tag, "%s PASS frames=%d", name, frames);
    } catch (const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR, tag, "%s FAIL %s", name, error.what());
    }
}
}

void android_main(android_app* app) {
    app_dummy();
    char forceVulkan11[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.cacao.vk_force_1_1", forceVulkan11) > 0 &&
        forceVulkan11[0] == '1') {
        setenv("CACAO_VK_FORCE_1_1", "1", 1);
        __android_log_print(ANDROID_LOG_INFO, tag, "FORCE_VULKAN_1_1");
    }
    while (!app->window && !app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(-1, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0 && source)
            source->process(app, source);
    }
    if (!app->window) return;
    char cornellQuery[PROP_VALUE_MAX] = {};
    const bool cornellOnly =
        __system_property_get("debug.cacao.cornell_query", cornellQuery) > 0 &&
        cornellQuery[0] == '1';
#ifdef CACAO_BACKEND_VULKAN
    if (!cornellOnly)
        render(app, BackendType::Vulkan, "VULKAN", 0.9f, 0.1f, 0.15f);
    runRayQueryProbe(app);
    if (cornellOnly)
        runAndroidCornellQuery(app);
#endif
#ifdef CACAO_BACKEND_OPENGLES
    if (!cornellOnly)
        render(app, BackendType::OpenGLES, "GLES", 0.1f, 0.8f, 0.2f);
#endif
#if defined(CACAO_BACKEND_VULKAN) && defined(CACAO_BACKEND_OPENGLES)
    char testAuto[PROP_VALUE_MAX] = {};
    if (__system_property_get("debug.cacao.test_auto", testAuto) > 0 &&
        testAuto[0] == '1')
        render(app, BackendType::Auto, "AUTO", 0.1f, 0.8f, 0.2f);
#endif
    while (!app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(100, nullptr, &events, reinterpret_cast<void**>(&source)) >= 0 && source)
            source->process(app, source);
    }
}

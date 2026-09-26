#include "Cacao.hpp"
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <sys/system_properties.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using namespace Cacao;
constexpr const char* tag = "CacaoAndroidCornell";

struct Vec3 { float x, y, z; };
struct Vertex { float position[4]; float normal[4]; };
static_assert(sizeof(Vertex) == 32);
struct Scene {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<float> colors;
};

void quad(Scene& scene, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 color) {
    const Vec3 u{b.x - a.x, b.y - a.y, b.z - a.z};
    const Vec3 v{d.x - a.x, d.y - a.y, d.z - a.z};
    Vec3 n{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z,
           u.x * v.y - u.y * v.x};
    const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (len > 0.0f) { n.x /= len; n.y /= len; n.z /= len; }
    const uint32_t base = static_cast<uint32_t>(scene.vertices.size());
    for (Vec3 point : {a, b, c, d}) {
        scene.vertices.push_back({{point.x, point.y, point.z}, {n.x, n.y, n.z}});
        scene.colors.insert(scene.colors.end(), {color.x, color.y, color.z});
    }
    scene.indices.insert(scene.indices.end(),
                         {base, base + 1, base + 2, base, base + 2, base + 3});
}

Scene makeScene() {
    Scene scene;
    const Vec3 white{0.725f, 0.71f, 0.68f};
    quad(scene, {0,0,0}, {5.528f,0,0}, {5.496f,0,5.592f}, {0,0,5.592f}, white);
    quad(scene, {0,5.488f,0}, {0,5.488f,5.592f}, {5.56f,5.488f,5.592f},
         {5.56f,5.488f,0}, white);
    quad(scene, {0,0,5.592f}, {5.56f,0,5.592f}, {5.56f,5.488f,5.592f},
         {0,5.488f,5.592f}, white);
    quad(scene, {0,0,0}, {0,0,5.592f}, {0,5.488f,5.592f}, {0,5.488f,0},
         {0.63f,0.065f,0.05f});
    quad(scene, {5.528f,0,0}, {5.56f,5.488f,0}, {5.56f,5.488f,5.592f},
         {5.496f,0,5.592f}, {0.14f,0.45f,0.091f});

    auto box = [&](std::array<Vec3, 8> p) {
        quad(scene, p[0], p[1], p[2], p[3], white);
        quad(scene, p[4], p[0], p[3], p[7], white);
        quad(scene, p[7], p[3], p[2], p[6], white);
        quad(scene, p[6], p[2], p[1], p[5], white);
        quad(scene, p[5], p[1], p[0], p[4], white);
    };
    box({{{4.23f,3.30f,2.47f}, {2.65f,3.30f,2.96f},
          {3.14f,3.30f,4.56f}, {4.72f,3.30f,4.06f},
          {4.23f,0,2.47f}, {2.65f,0,2.96f},
          {3.14f,0,4.56f}, {4.72f,0,4.06f}}});
    box({{{1.30f,1.65f,0.65f}, {0.82f,1.65f,2.25f},
          {2.40f,1.65f,2.72f}, {2.90f,1.65f,1.14f},
          {1.30f,0,0.65f}, {0.82f,0,2.25f},
          {2.40f,0,2.72f}, {2.90f,0,1.14f}}});
    quad(scene, {3.43f,5.486f,2.27f}, {3.43f,5.486f,3.32f},
         {2.13f,5.486f,3.32f}, {2.13f,5.486f,2.27f}, {1,1,1});
    if (scene.indices.size() != 32 * 3)
        throw std::runtime_error("unexpected Cornell Box geometry");
    return scene;
}

std::filesystem::path copyShader(android_app* app) {
    AAsset* asset = AAssetManager_open(app->activity->assetManager,
                                      "cornell_query.slang", AASSET_MODE_BUFFER);
    if (!asset) throw std::runtime_error("cornell_query.slang asset missing");
    const auto path = std::filesystem::path(app->activity->internalDataPath) /
                      "cornell_query.slang";
    std::ofstream output(path, std::ios::binary);
    std::array<char, 4096> bytes{};
    int count = 0;
    while ((count = AAsset_read(asset, bytes.data(), bytes.size())) > 0)
        output.write(bytes.data(), count);
    AAsset_close(asset);
    output.close();
    if (count < 0 || !output) throw std::runtime_error("cannot copy Cornell shader");
    return path;
}

template <typename T>
Ref<Buffer> upload(const Ref<Device>& device, const std::vector<T>& data,
                   BufferUsageFlags usage) {
    auto buffer = device->CreateBuffer(BufferBuilder()
        .SetSize(data.size() * sizeof(T)).SetUsage(usage)
        .SetMemoryUsage(BufferMemoryUsage::CpuToGpu).Build());
    void* mapped = buffer->Map();
    if (!mapped) throw std::runtime_error("Cornell buffer mapping failed");
    std::memcpy(mapped, data.data(), data.size() * sizeof(T));
    buffer->Flush();
    buffer->Unmap();
    return buffer;
}

void run(android_app* app) {
    InstanceCreateInfo instanceInfo{};
    instanceInfo.type = BackendType::Vulkan;
    instanceInfo.applicationName = "CacaoCornellQuery";
    instanceInfo.enabledFeatures = {InstanceFeature::Surface};
    auto instance = Instance::Create(instanceInfo);
    auto adapters = instance->EnumerateAdapters();
    if (adapters.empty()) throw std::runtime_error("no Vulkan adapter");
    auto adapter = adapters.front();
    if (!adapter->IsFeatureSupported(DeviceFeature::RayTracingQuery)) {
        __android_log_print(ANDROID_LOG_INFO, tag, "SKIP ray query unsupported");
        return;
    }
    NativeWindowHandle handle{};
    handle.aNativeWindow = app->window;
    auto surface = instance->CreateSurface(handle);
    const auto caps = surface->GetCapabilities(adapter);
    const auto formats = surface->GetSupportedFormats(adapter);
    if (formats.empty()) throw std::runtime_error("no surface formats");
    DeviceCreateInfo deviceInfo{};
    deviceInfo.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
    deviceInfo.CompatibleSurface = surface;
    deviceInfo.EnabledFeatures = {DeviceFeature::RayTracingQuery};
    auto device = adapter->CreateDevice(deviceInfo);
    auto queue = device->GetQueue(QueueType::Graphics, 0);
    auto presentQueue = surface->GetPresentQueue(device);
    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount) imageCount = std::min(imageCount, caps.maxImageCount);
    auto swapchain = device->CreateSwapchain(SwapchainBuilder()
        .SetExtent(caps.currentExtent)
        .SetFormat(formats.front().format)
        .SetColorSpace(formats.front().colorSpace)
        .SetPresentMode(PresentMode::Fifo)
        .SetMinImageCount(imageCount)
        .SetSurface(surface)
        .SetPreTransform(caps.currentTransform)
        .SetUsage(SwapchainUsageFlags::TransferDst | SwapchainUsageFlags::ColorAttachment)
        .Build());

    const Scene scene = makeScene();
    auto vertices = upload(device, scene.vertices,
        BufferUsageFlags::StorageBuffer | BufferUsageFlags::ShaderDeviceAddress |
        BufferUsageFlags::AccelerationStructure);
    auto indices = upload(device, scene.indices,
        BufferUsageFlags::StorageBuffer | BufferUsageFlags::ShaderDeviceAddress |
        BufferUsageFlags::AccelerationStructure);
    auto colors = upload(device, scene.colors, BufferUsageFlags::StorageBuffer);

    AccelerationStructureCreateInfo blasInfo{};
    AccelerationStructureGeometryDesc geometry{};
    geometry.VertexBuffer = vertices;
    geometry.VertexStride = sizeof(Vertex);
    geometry.VertexCount = static_cast<uint32_t>(scene.vertices.size());
    geometry.VertexFormat = Format::RGB32_FLOAT;
    geometry.IndexBuffer = indices;
    geometry.IndexCount = static_cast<uint32_t>(scene.indices.size());
    blasInfo.Geometries.push_back(geometry);
    auto blas = device->CreateAccelerationStructure(blasInfo);
    AccelerationStructureCreateInfo tlasInfo{};
    tlasInfo.Type = AccelerationStructureType::TopLevel;
    AccelerationStructureInstance identity{};
    identity.Transform[0][0] = 1;
    identity.Transform[1][1] = 1;
    identity.Transform[2][2] = 1;
    identity.AccelerationStructureAddress = blas->GetDeviceAddress();
    tlasInfo.Instances.push_back(identity);
    auto tlas = device->CreateAccelerationStructure(tlasInfo);

    const uint32_t width = std::min(600u, caps.currentExtent.width);
    const uint32_t height = std::max(1u, static_cast<uint32_t>(
        static_cast<uint64_t>(width) * caps.currentExtent.height /
        caps.currentExtent.width));
    auto output = device->CreateTexture(TextureBuilder()
        .SetType(TextureType::Texture2D).SetSize(width, height)
        .SetFormat(Format::RGBA8_UNORM)
        .SetUsage(TextureUsageFlags::Storage | TextureUsageFlags::TransferSrc)
        .Build());
    output->CreateDefaultViewIfNeeded();
    const std::vector<uint32_t> cameraData{width, height, 0, 0};
    auto camera = upload(device, cameraData, BufferUsageFlags::UniformBuffer);
    auto accumulation = device->CreateBuffer(BufferBuilder()
        .SetSize(static_cast<uint64_t>(width) * height * sizeof(float) * 4)
        .SetUsage(BufferUsageFlags::StorageBuffer)
        .SetMemoryUsage(BufferMemoryUsage::GpuOnly).Build());

    auto layout = device->CreateDescriptorSetLayout(DescriptorSetLayoutBuilder()
        .AddBinding(0, DescriptorType::AccelerationStructure, 1, ShaderStage::Compute)
        .AddBinding(1, DescriptorType::StorageImage, 1, ShaderStage::Compute)
        .AddBinding(2, DescriptorType::StorageBuffer, 1, ShaderStage::Compute)
        .AddBinding(3, DescriptorType::StorageBuffer, 1, ShaderStage::Compute)
        .AddBinding(4, DescriptorType::StorageBuffer, 1, ShaderStage::Compute)
        .AddBinding(5, DescriptorType::UniformBuffer, 1, ShaderStage::Compute)
        .AddBinding(6, DescriptorType::StorageBuffer, 1, ShaderStage::Compute)
        .Build());
    auto pool = device->CreateDescriptorPool(DescriptorPoolBuilder()
        .SetMaxSets(1).AddPoolSize(DescriptorType::AccelerationStructure, 1)
        .AddPoolSize(DescriptorType::StorageImage, 1)
        .AddPoolSize(DescriptorType::StorageBuffer, 4)
        .AddPoolSize(DescriptorType::UniformBuffer, 1).Build());
    auto descriptors = pool->AllocateDescriptorSet(layout);
    descriptors->WriteAccelerationStructure({0, tlas.get(), DescriptorType::AccelerationStructure});
    descriptors->WriteTexture({1, output->GetDefaultView(), ResourceState::General,
                               DescriptorType::StorageImage, nullptr, 0});
    descriptors->WriteBuffer({2, vertices, 0, sizeof(Vertex), vertices->GetSize(),
                              DescriptorType::StorageBuffer, 0});
    descriptors->WriteBuffer({3, indices, 0, sizeof(uint32_t), indices->GetSize(),
                              DescriptorType::StorageBuffer, 0});
    descriptors->WriteBuffer({4, colors, 0, sizeof(float), colors->GetSize(),
                              DescriptorType::StorageBuffer, 0});
    descriptors->WriteBuffer({5, camera, 0, sizeof(uint32_t), camera->GetSize(),
                              DescriptorType::UniformBuffer, 0});
    descriptors->WriteBuffer({6, accumulation, 0, sizeof(float) * 4,
                              accumulation->GetSize(), DescriptorType::StorageBuffer, 0});
    descriptors->Update();

    auto compiler = instance->CreateShaderCompiler();
    compiler->SetCacheDirectory(std::filesystem::path(app->activity->internalDataPath) /
                                "cornell_query_cache");
    ShaderCreateInfo shaderInfo{};
    shaderInfo.SourcePath = copyShader(app).string();
    shaderInfo.Stage = ShaderStage::Compute;
    shaderInfo.EntryPoint = "main";
    shaderInfo.Profile = "spirv_1_4";
    auto shader = compiler->CompileOrLoad(device, shaderInfo);
    if (!shader) throw std::runtime_error("Cornell query shader compilation failed");
    auto pipelineLayout = device->CreatePipelineLayout(
        PipelineLayoutBuilder().AddSetLayout(layout).Build());
    ComputePipelineCreateInfo pipelineInfo{};
    pipelineInfo.ComputeShader = shader;
    pipelineInfo.Layout = pipelineLayout;
    auto pipeline = device->CreateComputePipeline(pipelineInfo);

    auto buildCmd = device->CreateCommandBufferEncoder();
    buildCmd->Begin();
    buildCmd->BuildAccelerationStructure(blas);
    buildCmd->MemoryBarrierFast(MemoryTransition::AllWriteToAllRead);
    buildCmd->BuildAccelerationStructure(tlas);
    buildCmd->MemoryBarrierFast(MemoryTransition::AllWriteToAllRead);
    TextureBarrier outputBarrier{};
    outputBarrier.Texture = output;
    outputBarrier.OldState = ResourceState::Undefined;
    outputBarrier.NewState = ResourceState::UnorderedAccess;
    buildCmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands,
                              std::span<const TextureBarrier>(&outputBarrier, 1));
    buildCmd->End();
    queue->Submit(buildCmd);
    queue->WaitIdle();
    __android_log_print(ANDROID_LOG_INFO, tag, "PATH_TRACER_READY %ux%u", width, height);

    const std::array<Ref<DescriptorSet>, 1> sets = {descriptors};
    auto sync = device->CreateSynchronization(1);
    auto presentCmd = device->CreateCommandBufferEncoder();
    std::vector<bool> initialized(swapchain->GetImageCount(), false);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    int frames = 0;
    while (std::chrono::steady_clock::now() < until && app->window && !app->destroyRequested) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(0, nullptr, &events,
               reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (!app->window || app->destroyRequested) break;
        }
        if (!app->window || app->destroyRequested) break;
        sync->WaitForFrame(0);
        const uint32_t currentCamera[4] = {width, height,
                                           static_cast<uint32_t>(frames), 0};
        void* mapped = camera->Map();
        if (!mapped) throw std::runtime_error("Cornell camera mapping failed");
        std::memcpy(mapped, currentCamera, sizeof(currentCamera));
        camera->Flush();
        camera->Unmap();
        int imageIndex = -1;
        if (swapchain->AcquireNextImage(sync, 0, imageIndex) != Result::Success)
            throw std::runtime_error("Cornell acquire failed");
        sync->ResetFrameFence(0);
        auto backBuffer = swapchain->GetBackBuffer(imageIndex);
        presentCmd->Reset();
        presentCmd->Begin({true});
        if (frames > 0) {
            outputBarrier.OldState = ResourceState::CopySource;
            outputBarrier.NewState = ResourceState::UnorderedAccess;
            presentCmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands,
                                        std::span<const TextureBarrier>(&outputBarrier, 1));
        }
        presentCmd->BindComputePipeline(pipeline);
        presentCmd->BindComputeDescriptorSets(pipeline, 0, sets);
        presentCmd->Dispatch((width + 7) / 8, (height + 7) / 8, 1);
        outputBarrier.OldState = ResourceState::UnorderedAccess;
        outputBarrier.NewState = ResourceState::CopySource;
        presentCmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands,
                                    std::span<const TextureBarrier>(&outputBarrier, 1));
        TextureBarrier backBarrier{};
        backBarrier.Texture = backBuffer;
        backBarrier.OldState = initialized[imageIndex] ? ResourceState::Present
                                                        : ResourceState::Undefined;
        backBarrier.NewState = ResourceState::CopyDest;
        presentCmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands,
                                    std::span<const TextureBarrier>(&backBarrier, 1));
        initialized[imageIndex] = true;
        presentCmd->CopyTexture2D(output, backBuffer);
        backBarrier.OldState = ResourceState::CopyDest;
        backBarrier.NewState = ResourceState::Present;
        presentCmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands,
                                    std::span<const TextureBarrier>(&backBarrier, 1));
        presentCmd->End();
        queue->Submit(presentCmd, sync, 0);
        if (swapchain->Present(presentQueue, sync, 0) != Result::Success)
            throw std::runtime_error("Cornell present failed");
        if (++frames == 1)
            __android_log_print(ANDROID_LOG_INFO, tag, "FIRST_FRAME");
        if (frames % 16 == 0)
            __android_log_print(ANDROID_LOG_INFO, tag, "SAMPLES %d", frames);
    }
    sync->WaitIdle();
    __android_log_print(ANDROID_LOG_INFO, tag, "PASS frames=%d", frames);
}
}

void runAndroidCornellQuery(android_app* app) {
    try {
        run(app);
    } catch (const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR, tag, "FAIL %s", error.what());
    }
}

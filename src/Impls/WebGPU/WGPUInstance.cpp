#include "Impls/WebGPU/WGPUInstance.h"
#include "Impls/WebGPU/WGPUAdapter.h"
#include "Impls/WebGPU/WGPUQueue.h"
#include "ShaderCompiler.h"
#include <iostream>
#if defined(CACAO_DAWN_PROVIDER_SKIA)
#include <dawn/dawn_proc.h>
#include <dawn/native/DawnNative.h>
#include <mutex>
#endif
#include <cstdlib>
#include <array>


namespace Cacao
{
    namespace
    {
        std::string ViewToString(WGPUStringView view)
        {
            if (!view.data || view.length == 0)
                return {};
            if (view.length == WGPU_STRLEN)
                return view.data;
            return std::string(view.data, view.data + view.length);
        }

        // Dawn's request* APIs return a WGPUFuture. With timedWaitAny enabled,
        // WaitAny blocks until the AllowProcessEvents callback has run.
        template <typename Fn>
        bool WaitForFuture(::WGPUInstance instance, WGPUFuture future, Fn&& pump, const char* what)
        {
            if (!instance)
                return false;

            WGPUFutureWaitInfo waitInfo = WGPU_FUTURE_WAIT_INFO_INIT;
            waitInfo.future = future;
            const uint64_t kTimeoutNs = 10ull * 1000ull * 1000ull * 1000ull;
            WGPUWaitStatus status = wgpuInstanceWaitAny(instance, 1, &waitInfo, kTimeoutNs);
            if (status != WGPUWaitStatus_Success || !waitInfo.completed)
            {
                std::cerr << "WebGPU " << what << " timed out or failed (status "
                          << static_cast<int>(status) << ")" << std::endl;
                return false;
            }
            pump();
            return true;
        }
    }

    WGPUInstance::~WGPUInstance()
    {
        if (m_instance)
            wgpuInstanceRelease(m_instance);
    }

    BackendType WGPUInstance::GetType() const { return BackendType::WebGPU; }

    bool WGPUInstance::Initialize(const InstanceCreateInfo& createInfo)
    {
        m_createInfo = createInfo;

        WGPUInstanceDescriptor desc = WGPU_INSTANCE_DESCRIPTOR_INIT;
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        // Both Cacao and Skia call this one shared Dawn proc table. Never load
        // the standalone webgpu_dawn/dawn runtime into this provider path.
        static std::once_flag sharedDawnProcs;
        std::call_once(sharedDawnProcs, [] { dawnProcSetProcs(&dawn::native::GetProcs()); });
        WGPUInstanceFeatureName instanceFeatures[] = {WGPUInstanceFeatureName_TimedWaitAny};
        WGPUInstanceLimits instanceLimits = WGPU_INSTANCE_LIMITS_INIT;
        instanceLimits.timedWaitAnyMaxCount = 8;
        desc.requiredFeatures = instanceFeatures;
        desc.requiredFeatureCount = std::size(instanceFeatures);
        desc.requiredLimits = &instanceLimits;
#else
        desc.capabilities.timedWaitAnyEnable = true;
        desc.capabilities.timedWaitAnyMaxCount = 8;
#endif
        m_instance = wgpuCreateInstance(&desc);
        if (!m_instance)
        {
            std::cerr << "Failed to create WebGPU instance" << std::endl;
            return false;
        }
        return true;
    }

    std::vector<Ref<Adapter>> WGPUInstance::EnumerateAdapters()
    {
        if (!m_instance)
            return {};
        auto self = std::dynamic_pointer_cast<WGPUInstance>(shared_from_this());
        WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
        options.powerPreference = WGPUPowerPreference_HighPerformance;
        options.featureLevel = WGPUFeatureLevel_Core;
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        // Select an adapter that can actually present to the Cacao-owned
        // surface, when the caller creates one before enumeration.
        auto selectedSurface = m_surfaceForSelection.lock();
        if (auto native = std::dynamic_pointer_cast<WGPUSurfaceImpl>(selectedSurface))
            options.compatibleSurface = native->GetNativeSurface();
#endif
        auto request = [&]() -> Ref<Adapter> {
            struct AdapterResult {
                ::WGPUAdapter adapter = nullptr;
                ~AdapterResult() { if (adapter) wgpuAdapterRelease(adapter); }
            };
            // Lifetime survives a WaitAny timeout; callback takes ownership of
            // its token, including a later cancellation or successful result.
            auto result = std::make_shared<AdapterResult>();
            WGPURequestAdapterCallbackInfo callback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
            callback.mode = WGPUCallbackMode_AllowProcessEvents;
            callback.userdata1 = new std::shared_ptr<AdapterResult>(result);
            callback.callback = [](WGPURequestAdapterStatus status, ::WGPUAdapter adapter,
                                   WGPUStringView message, void* userdata1, void*) {
                std::unique_ptr<std::shared_ptr<AdapterResult>> token(
                    static_cast<std::shared_ptr<AdapterResult>*>(userdata1));
                if (status == WGPURequestAdapterStatus_Success && adapter)
                    (*token)->adapter = adapter;
                else
                    std::cerr << "WebGPU adapter request failed: " << ViewToString(message) << std::endl;
            };
            const auto future = wgpuInstanceRequestAdapter(m_instance, &options, callback);
            if (!WaitForFuture(m_instance, future, [] {}, "adapter request") || !result->adapter)
                return nullptr;
            auto wrapped = std::make_shared<WGPUAdapter>(self, result->adapter);
            result->adapter = nullptr;
            return wrapped;
        };
#if defined(__ANDROID__) && defined(CACAO_DAWN_PROVIDER_SKIA)
        const char* selected = std::getenv("CACAO_DAWN_BACKEND");
        const std::string requested = selected ? selected : "auto";
        if (requested != "auto" && requested != "vulkan" && requested != "gles") {
            std::cerr << "CACAO_DAWN_BACKEND must be auto, vulkan or gles" << std::endl;
            return {};
        }
        // Core Vulkan where available, compatibility Vulkan and GLES where
        // genuinely supported. Explicit backend selection never substitutes.
        struct Choice { WGPUBackendType type; WGPUFeatureLevel level; const char* name; };
        const Choice choices[] = {
            {WGPUBackendType_Vulkan, WGPUFeatureLevel_Core, "vulkan"},
            {WGPUBackendType_Vulkan, WGPUFeatureLevel_Compatibility, "vulkan"},
            {WGPUBackendType_OpenGLES, WGPUFeatureLevel_Compatibility, "gles"},
        };
        for (const auto& choice : choices) {
            if (requested != "auto" && requested != choice.name) continue;
            options.backendType = choice.type; options.featureLevel = choice.level;
            if (auto adapter = request()) return {std::move(adapter)};
        }
        return {};
#else
        if (auto adapter = request()) return {std::move(adapter)};
        return {};
#endif
    }

    bool WGPUInstance::IsFeatureEnabled(InstanceFeature feature) const
    {
        for (auto& f : m_createInfo.enabledFeatures)
            if (f == feature) return true;
        return false;
    }

    Ref<Surface> WGPUInstance::CreateSurface(const NativeWindowHandle& windowHandle)
    {
        if (!windowHandle.IsValid() || !m_instance)
            throw std::runtime_error("Invalid NativeWindowHandle for WebGPU surface");

        auto surface = std::make_shared<WGPUSurfaceImpl>(
            std::static_pointer_cast<WGPUInstance>(shared_from_this()), windowHandle);
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        m_surfaceForSelection = surface;
#endif
        return surface;
    }

    Ref<ShaderCompiler> WGPUInstance::CreateShaderCompiler()
    {
        return ShaderCompiler::Create(BackendType::WebGPU);
    }
}

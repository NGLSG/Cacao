#include "Impls/WebGPU/WGPUInstance.h"
#include "Impls/WebGPU/WGPUAdapter.h"
#include "Impls/WebGPU/WGPUQueue.h"
#include "ShaderCompiler.h"
#include <iostream>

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
        desc.capabilities.timedWaitAnyEnable = true;
        desc.capabilities.timedWaitAnyMaxCount = 8;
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

        struct AdapterResult
        {
            ::WGPUAdapter adapter = nullptr;
            bool done = false;
            bool ok = false;
        };
        AdapterResult result;

        WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
        options.powerPreference = WGPUPowerPreference_HighPerformance;
        options.featureLevel = WGPUFeatureLevel_Core;

        WGPURequestAdapterCallbackInfo callback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
        callback.mode = WGPUCallbackMode_AllowProcessEvents;
        callback.userdata1 = &result;
        callback.callback = [](WGPURequestAdapterStatus status, ::WGPUAdapter adapter,
                               WGPUStringView message, void* userdata1, void*)
        {
            auto* res = static_cast<AdapterResult*>(userdata1);
            if (status == WGPURequestAdapterStatus_Success && adapter)
            {
                res->adapter = adapter;
                res->ok = true;
            }
            else
            {
                std::cerr << "WebGPU adapter request failed: "
                          << ViewToString(message) << std::endl;
            }
            res->done = true;
        };

        WGPUFuture future = wgpuInstanceRequestAdapter(m_instance, &options, callback);
        if (!WaitForFuture(m_instance, future, [&] {}, "adapter request") || !result.ok || !result.adapter)
            return {};

        return { std::make_shared<WGPUAdapter>(self, result.adapter) };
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

        return std::make_shared<WGPUSurfaceImpl>(
            std::static_pointer_cast<WGPUInstance>(shared_from_this()), windowHandle);
    }

    Ref<ShaderCompiler> WGPUInstance::CreateShaderCompiler()
    {
        return ShaderCompiler::Create(BackendType::WebGPU);
    }
}

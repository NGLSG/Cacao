#include "Impls/WebGPU/WGPUDevice.h"
#include "Impls/WebGPU/WGPUAdapter.h"
#include "Impls/WebGPU/WGPUInstance.h"
#include "Impls/WebGPU/WGPUSwapchain.h"
#include "Impls/WebGPU/WGPUCommandBufferEncoder.h"
#include "Impls/WebGPU/WGPUTexture.h"
#include "Impls/WebGPU/WGPUBuffer.h"
#include "Impls/WebGPU/WGPUPipeline.h"
#include "Impls/WebGPU/WGPUDescriptorSet.h"
#include "Impls/WebGPU/WGPUQueue.h"
#include "Impls/WebGPU/WGPURayTracing.h"
#include "Impls/WebGPU/WGPUCommon.h"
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
    }

    void OnDeviceLost(::WGPUDevice const*, WGPUDeviceLostReason, WGPUStringView message, void*, void*)
    {
        std::cerr << "[WebGPU DeviceLost] " << ViewToString(message) << std::endl;
    }

    void OnUncapturedError(::WGPUDevice const*, WGPUErrorType type, WGPUStringView message, void*, void*)
    {
        const char* typeStr = "Unknown";
        switch (type)
        {
        case WGPUErrorType_Validation:  typeStr = "Validation"; break;
        case WGPUErrorType_OutOfMemory: typeStr = "OutOfMemory"; break;
        case WGPUErrorType_Internal:    typeStr = "Internal"; break;
        default: break;
        }
        std::cerr << "[WebGPU " << typeStr << "] " << ViewToString(message) << std::endl;
    }

    WGPUDevice::WGPUDevice(Ref<Adapter> adapter, const DeviceCreateInfo& info)
        : m_parentAdapter(std::move(adapter))
    {
        auto wgpuAdapter = std::dynamic_pointer_cast<WGPUAdapter>(m_parentAdapter);
        if (!wgpuAdapter)
            throw std::runtime_error("WGPUDevice created with non-WebGPU adapter");

        struct DeviceResult
        {
            ::WGPUDevice device = nullptr;
            bool done = false;
            bool ok = false;
        };
        DeviceResult result;

        WGPUDeviceDescriptor desc = WGPU_DEVICE_DESCRIPTOR_INIT;
        desc.label = ToWGPUString("Cacao WGPUDevice");
        std::vector<WGPUFeatureName> required;
        for(auto feature:info.EnabledFeatures){
            if(!wgpuAdapter->IsFeatureSupported(feature))throw std::invalid_argument("WebGPU device feature unavailable: "+std::to_string(static_cast<unsigned>(feature)));
            if(feature==DeviceFeature::TextureCompressionBC)required.push_back(WGPUFeatureName_TextureCompressionBC);
            if(feature==DeviceFeature::ShaderFloat16)required.push_back(WGPUFeatureName_ShaderF16);
            if(feature==DeviceFeature::SubgroupOperations)required.push_back(WGPUFeatureName_Subgroups);
        }
        desc.requiredFeatureCount=required.size();desc.requiredFeatures=required.data();
        desc.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
        desc.deviceLostCallbackInfo.callback = OnDeviceLost;
        desc.uncapturedErrorCallbackInfo.callback = OnUncapturedError;

        WGPURequestDeviceCallbackInfo callback = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
        callback.mode = WGPUCallbackMode_AllowProcessEvents;
        callback.userdata1 = &result;
        callback.callback = [](WGPURequestDeviceStatus status, ::WGPUDevice device,
                               WGPUStringView message, void* userdata1, void*)
        {
            auto* res = static_cast<DeviceResult*>(userdata1);
            if (status == WGPURequestDeviceStatus_Success && device)
            {
                res->device = device;
                res->ok = true;
            }
            else
            {
                std::cerr << "WebGPU device request failed: " << ViewToString(message) << std::endl;
            }
            res->done = true;
        };

        ::WGPUInstance instance = wgpuAdapter->GetParentInstance();
        WGPUFuture future = wgpuAdapterRequestDevice(wgpuAdapter->GetNativeAdapter(), &desc, callback);

        WGPUFutureWaitInfo waitInfo = WGPU_FUTURE_WAIT_INFO_INIT;
        waitInfo.future = future;
        const uint64_t kTimeoutNs = 10ull * 1000ull * 1000ull * 1000ull;
        WGPUWaitStatus status = instance
            ? wgpuInstanceWaitAny(instance, 1, &waitInfo, kTimeoutNs)
            : WGPUWaitStatus_Error;
        if (status != WGPUWaitStatus_Success || !result.ok || !result.device)
            throw std::runtime_error("Failed to create WebGPU device");

        m_device = result.device;
        m_queue = wgpuDeviceGetQueue(m_device);
    }

    WGPUDevice::~WGPUDevice()
    {
        if (m_queue) wgpuQueueRelease(m_queue);
        if (m_device) wgpuDeviceRelease(m_device);
    }

    const void* WGPUDevice::GetNativeProcIdentity() const noexcept
    {
        return reinterpret_cast<const void*>(&wgpuCreateInstance);
    }
    const char* WGPUDevice::GetNativeProviderName() const noexcept
    {
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        return "skia-dawn-shared";
#else
        return "standalone-dawn";
#endif
    }

    ::WGPUInstance WGPUDevice::GetNativeInstance() const
    {
        auto wgpuAdapter = std::dynamic_pointer_cast<WGPUAdapter>(m_parentAdapter);
        return wgpuAdapter ? wgpuAdapter->GetParentInstance() : nullptr;
    }

    Ref<Queue> WGPUDevice::GetQueue(QueueType, uint32_t)
    {
        if (!m_queue || !m_device)
            return nullptr;
        return std::make_shared<WGPUQueueImpl>(m_queue, m_device, GetNativeInstance());
    }

    Ref<Swapchain> WGPUDevice::CreateSwapchain(const SwapchainCreateInfo& info)
    {
        return std::make_shared<WGPUSwapchain>(shared_from_this(), info);
    }

    std::vector<uint32_t> WGPUDevice::GetAllQueueFamilyIndices() const { return {0}; }
    Ref<Adapter> WGPUDevice::GetParentAdapter() const { return m_parentAdapter; }

    Ref<CommandBufferEncoder> WGPUDevice::CreateCommandBufferEncoder(CommandBufferType type)
    {
        return std::make_shared<WGPUCommandBufferEncoder>(m_device, type);
    }

    void WGPUDevice::ResetCommandPool() {}
    void WGPUDevice::ReturnCommandBuffer(const Ref<CommandBufferEncoder>&) {}
    void WGPUDevice::FreeCommandBuffer(const Ref<CommandBufferEncoder>& encoder)
    {
        if (encoder) encoder->Free();
    }
    void WGPUDevice::ResetCommandBuffer(const Ref<CommandBufferEncoder>& encoder)
    {
        if (encoder) encoder->Reset();
    }

    Ref<Texture> WGPUDevice::CreateTexture(const TextureCreateInfo& info)
    {
        return std::make_shared<WGPUTextureImpl>(m_device, info);
    }

    Ref<Buffer> WGPUDevice::CreateBuffer(const BufferCreateInfo& info)
    {
        return std::make_shared<WGPUBufferImpl>(m_device, GetNativeInstance(), info);
    }

    Ref<Sampler> WGPUDevice::CreateSampler(const SamplerCreateInfo& info)
    {
        return std::make_shared<WGPUSampler>(m_device, info);
    }

    Ref<DescriptorSetLayout> WGPUDevice::CreateDescriptorSetLayout(const DescriptorSetLayoutCreateInfo& info)
    {
        return std::make_shared<WGPUDescriptorSetLayout>(m_device, info);
    }

    Ref<DescriptorPool> WGPUDevice::CreateDescriptorPool(const DescriptorPoolCreateInfo& info)
    {
        return std::make_shared<WGPUDescriptorPool>(m_device, info);
    }

    Ref<ShaderModule> WGPUDevice::CreateShaderModule(const ShaderBlob& blob, const ShaderCreateInfo& info)
    {
        return std::make_shared<WGPUShaderModule>(blob, info);
    }

    Ref<PipelineLayout> WGPUDevice::CreatePipelineLayout(const PipelineLayoutCreateInfo& info)
    {
        return std::make_shared<WGPUPipelineLayout>(m_device, info);
    }

    Ref<PipelineCache> WGPUDevice::CreatePipelineCache(std::span<const uint8_t>)
    {
        return std::make_shared<WGPUPipelineCache>();
    }

    Ref<GraphicsPipeline> WGPUDevice::CreateGraphicsPipeline(const GraphicsPipelineCreateInfo& info)
    {
        return std::make_shared<WGPUGraphicsPipeline>(shared_from_this(), info);
    }

    Ref<ComputePipeline> WGPUDevice::CreateComputePipeline(const ComputePipelineCreateInfo& info)
    {
        return std::make_shared<WGPUComputePipelineImpl>(shared_from_this(), info);
    }

    Ref<AccelerationStructure> WGPUDevice::CreateAccelerationStructure(const AccelerationStructureCreateInfo& info)
    {
        throw std::invalid_argument("WebGPU acceleration structures and ray tracing are not supported");
    }

    Ref<Synchronization> WGPUDevice::CreateSynchronization(uint32_t maxFramesInFlight)
    {
        return std::make_shared<WGPUSynchronization>(GetNativeInstance(), m_queue, m_device, maxFramesInFlight);
    }
}

#include "Impls/WebGPU/WGPUAdapter.h"
#include "Impls/WebGPU/WGPUDevice.h"
#include "Impls/WebGPU/WGPUInstance.h"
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

    WGPUAdapter::WGPUAdapter(Ref<WGPUInstance> instance, ::WGPUAdapter adapter)
        : m_instance(std::move(instance)), m_adapter(adapter) {}

    WGPUAdapter::~WGPUAdapter()
    {
        if (m_adapter)
            wgpuAdapterRelease(m_adapter);
    }

    AdapterProperties WGPUAdapter::GetProperties() const
    {
        WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
        wgpuAdapterGetInfo(m_adapter, &info);

        AdapterProperties result;
        result.deviceID = info.deviceID;
        result.vendorID = info.vendorID;
        result.name = ViewToString(info.device);
        if (result.name.empty())
            result.name = ViewToString(info.description);
        if (result.name.empty())
            result.name = "WebGPU Device";
        result.dedicatedVideoMemory = 0;

        switch (info.adapterType)
        {
        case WGPUAdapterType_DiscreteGPU:   result.type = AdapterType::Discrete; break;
        case WGPUAdapterType_IntegratedGPU: result.type = AdapterType::Integrated; break;
        case WGPUAdapterType_CPU:           result.type = AdapterType::Software; break;
        default:                            result.type = AdapterType::Unknown; break;
        }

        wgpuAdapterInfoFreeMembers(info);
        return result;
    }

    AdapterType WGPUAdapter::GetAdapterType() const
    {
        return GetProperties().type;
    }

    bool WGPUAdapter::IsFeatureSupported(DeviceFeature feature) const
    {
        switch (feature)
        {
        case DeviceFeature::SamplerAnisotropy:
        case DeviceFeature::IndependentBlending:return true;
        case DeviceFeature::TextureCompressionBC:return wgpuAdapterHasFeature(m_adapter,WGPUFeatureName_TextureCompressionBC);
        case DeviceFeature::ShaderFloat16:return wgpuAdapterHasFeature(m_adapter,WGPUFeatureName_ShaderF16);
        case DeviceFeature::SubgroupOperations:return wgpuAdapterHasFeature(m_adapter,WGPUFeatureName_Subgroups);
        default:
            return false;
        }
    }

    DeviceLimits WGPUAdapter::QueryLimits() const
    {
        WGPULimits limits = WGPU_LIMITS_INIT;
        wgpuAdapterGetLimits(m_adapter, &limits);

        DeviceLimits result;
        result.maxTextureSize2D = limits.maxTextureDimension2D;
        result.maxTextureSize3D = limits.maxTextureDimension3D;
        result.maxComputeWorkGroupSizeX = limits.maxComputeWorkgroupSizeX;
        result.maxComputeWorkGroupSizeY = limits.maxComputeWorkgroupSizeY;
        result.maxComputeWorkGroupSizeZ = limits.maxComputeWorkgroupSizeZ;
        result.maxComputeSharedMemorySize = limits.maxComputeWorkgroupStorageSize;
        result.maxBoundDescriptorSets = limits.maxBindGroups;
        result.maxUniformBufferSize = static_cast<uint32_t>(limits.maxUniformBufferBindingSize);
        result.maxStorageBufferSize = static_cast<uint32_t>(limits.maxStorageBufferBindingSize);
        result.maxSamplerAnisotropy = 16;
        result.maxPushConstantsSize = 0;
        result.maxViewports = 1;
        result.maxColorAttachments = limits.maxColorAttachments;
        result.maxBufferSize = limits.maxBufferSize;
        return result;
    }

    Ref<Device> WGPUAdapter::CreateDevice(const DeviceCreateInfo& info)
    {
        auto self = std::dynamic_pointer_cast<Adapter>(shared_from_this());
        return std::make_shared<WGPUDevice>(self, info);
    }

    uint32_t WGPUAdapter::FindQueueFamilyIndex(QueueType) const
    {
        return 0;
    }

    ::WGPUInstance WGPUAdapter::GetParentInstance() const
    {
        return m_instance ? m_instance->GetNativeInstance() : nullptr;
    }
}

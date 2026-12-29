#include "Impls/WebGPU/WGPUDescriptorSet.h"
#include "Impls/WebGPU/WGPUBuffer.h"
#include "Impls/WebGPU/WGPUCommon.h"
#include "Impls/WebGPU/WGPUTexture.h"
#include <algorithm>
#include <iostream>
#include <webgpu/webgpu.h>

namespace Cacao
{
    namespace
    {
        WGPUShaderStage ToVisibility(ShaderStage stage)
        {
            WGPUShaderStage result = WGPUShaderStage_None;
            const auto flags = static_cast<uint32_t>(stage);
            if (flags & static_cast<uint32_t>(ShaderStage::Vertex))
                result |= WGPUShaderStage_Vertex;
            if (flags & static_cast<uint32_t>(ShaderStage::Fragment))
                result |= WGPUShaderStage_Fragment;
            if (flags & static_cast<uint32_t>(ShaderStage::Compute))
                result |= WGPUShaderStage_Compute;
            return result == WGPUShaderStage_None ? WGPUShaderStage_Vertex | WGPUShaderStage_Fragment : result;
        }

        WGPUAddressMode ToAddressMode(SamplerAddressMode mode)
        {
            switch (mode)
            {
            case SamplerAddressMode::Repeat: return WGPUAddressMode_Repeat;
            case SamplerAddressMode::MirroredRepeat: return WGPUAddressMode_MirrorRepeat;
            case SamplerAddressMode::ClampToEdge:
            case SamplerAddressMode::ClampToBorder:
            case SamplerAddressMode::MirrorClampToEdge:
                return WGPUAddressMode_ClampToEdge;
            }
            return WGPUAddressMode_ClampToEdge;
        }

        WGPUFilterMode ToFilterMode(Filter filter)
        {
            return filter == Filter::Nearest ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
        }

        void ReplaceOrAppend(std::vector<BufferWriteInfo>& writes, const BufferWriteInfo& info)
        {
            auto existing = std::find_if(writes.begin(), writes.end(), [&](const BufferWriteInfo& item)
            {
                return item.Binding == info.Binding && item.ArrayElement == info.ArrayElement;
            });
            if (existing == writes.end())
                writes.push_back(info);
            else
                *existing = info;
        }

        void ReplaceOrAppend(std::vector<TextureWriteInfo>& writes, const TextureWriteInfo& info)
        {
            auto existing = std::find_if(writes.begin(), writes.end(), [&](const TextureWriteInfo& item)
            {
                return item.Binding == info.Binding && item.ArrayElement == info.ArrayElement;
            });
            if (existing == writes.end())
                writes.push_back(info);
            else
                *existing = info;
        }

        void ReplaceOrAppend(std::vector<SamplerWriteInfo>& writes, const SamplerWriteInfo& info)
        {
            auto existing = std::find_if(writes.begin(), writes.end(), [&](const SamplerWriteInfo& item)
            {
                return item.Binding == info.Binding && item.ArrayElement == info.ArrayElement;
            });
            if (existing == writes.end())
                writes.push_back(info);
            else
                *existing = info;
        }
    }

    WGPUDescriptorSetLayout::WGPUDescriptorSetLayout(::WGPUDevice device, const DescriptorSetLayoutCreateInfo& info)
        : m_createInfo(info)
    {
        std::vector<WGPUBindGroupLayoutEntry> entries;
        entries.reserve(info.Bindings.size());
        for (const auto& binding : info.Bindings)
        {
            WGPUBindGroupLayoutEntry entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            entry.binding = binding.Binding;
            entry.visibility = ToVisibility(binding.StageFlags);
            entry.buffer.type = WGPUBufferBindingType_BindingNotUsed;
            entry.sampler.type = WGPUSamplerBindingType_BindingNotUsed;
            entry.texture.sampleType = WGPUTextureSampleType_BindingNotUsed;
            entry.storageTexture.access = WGPUStorageTextureAccess_BindingNotUsed;

            switch (binding.Type)
            {
            case DescriptorType::UniformBuffer:
            case DescriptorType::UniformBufferDynamic:
                entry.buffer.type = WGPUBufferBindingType_Uniform;
                entry.buffer.hasDynamicOffset = binding.Type == DescriptorType::UniformBufferDynamic;
                break;
            case DescriptorType::StorageBuffer:
            case DescriptorType::StorageBufferDynamic:
                entry.buffer.type = WGPUBufferBindingType_Storage;
                entry.buffer.hasDynamicOffset = binding.Type == DescriptorType::StorageBufferDynamic;
                break;
            case DescriptorType::Sampler:
                entry.sampler.type = WGPUSamplerBindingType_Filtering;
                break;
            case DescriptorType::SampledImage:
            case DescriptorType::CombinedImageSampler:
            case DescriptorType::InputAttachment:
                entry.texture.sampleType = WGPUTextureSampleType_Float;
                entry.texture.viewDimension = WGPUTextureViewDimension_2D;
                if (binding.Type == DescriptorType::CombinedImageSampler)
                    entry.sampler.type = WGPUSamplerBindingType_Filtering;
                break;
            case DescriptorType::StorageImage:
                entry.storageTexture.access = WGPUStorageTextureAccess_WriteOnly;
                entry.storageTexture.format = WGPUTextureFormat_RGBA8Unorm;
                entry.storageTexture.viewDimension = WGPUTextureViewDimension_2D;
                break;
            case DescriptorType::AccelerationStructure:
                std::cerr << "[WebGPU] Acceleration structure bindings are unavailable in this Dawn build" << std::endl;
                continue;
            }

            entries.push_back(entry);
        }

        WGPUBindGroupLayoutDescriptor descriptor = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        m_layout = wgpuDeviceCreateBindGroupLayout(device, &descriptor);
        if (!m_layout)
            throw std::runtime_error("Failed to create WebGPU bind group layout");
    }

    WGPUDescriptorSetLayout::WGPUDescriptorSetLayout(::WGPUBindGroupLayout layout)
        : m_layout(layout) {}

    WGPUDescriptorSetLayout::~WGPUDescriptorSetLayout()
    {
        if (m_layout)
            wgpuBindGroupLayoutRelease(m_layout);
    }

    WGPUDescriptorPool::WGPUDescriptorPool(::WGPUDevice device, const DescriptorPoolCreateInfo& info)
        : m_device(device), m_createInfo(info) {}

    Ref<DescriptorSet> WGPUDescriptorPool::AllocateDescriptorSet(const Ref<DescriptorSetLayout>& layout)
    {
        return std::make_shared<WGPUDescriptorSet>(m_device, layout);
    }

    WGPUDescriptorSet::WGPUDescriptorSet(::WGPUDevice device, const Ref<DescriptorSetLayout>& layout)
        : m_device(device), m_layout(layout) {}

    WGPUDescriptorSet::~WGPUDescriptorSet()
    {
        if (m_bindGroup)
            wgpuBindGroupRelease(m_bindGroup);
    }

    void WGPUDescriptorSet::WriteBuffer(const BufferWriteInfo& info)
    {
        ReplaceOrAppend(m_buffers, info);
    }

    void WGPUDescriptorSet::WriteBuffers(const BufferWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.Buffers.size(); i++)
        {
            BufferWriteInfo single;
            single.Binding = infos.Binding;
            single.Buffer = infos.Buffers[i];
            single.Offset = i < infos.Offsets.size() ? infos.Offsets[i] : 0;
            single.Stride = i < infos.Strides.size() ? infos.Strides[i] : 0;
            single.Size = i < infos.Sizes.size() ? infos.Sizes[i] : UINT64_MAX;
            single.Type = infos.Type;
            single.ArrayElement = infos.ArrayElement + static_cast<uint32_t>(i);
            WriteBuffer(single);
        }
    }

    void WGPUDescriptorSet::WriteTexture(const TextureWriteInfo& info)
    {
        ReplaceOrAppend(m_textures, info);
    }

    void WGPUDescriptorSet::WriteTextures(const TextureWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.TextureViews.size(); i++)
        {
            TextureWriteInfo single;
            single.Binding = infos.Binding;
            single.TextureView = infos.TextureViews[i];
            single.Layout = i < infos.Layouts.size() ? infos.Layouts[i] : ResourceState::ShaderRead;
            single.Type = infos.Type;
            single.Sampler = i < infos.Samplers.size() ? infos.Samplers[i] : nullptr;
            single.ArrayElement = infos.ArrayElement + static_cast<uint32_t>(i);
            WriteTexture(single);
        }
    }

    void WGPUDescriptorSet::WriteSampler(const SamplerWriteInfo& info)
    {
        ReplaceOrAppend(m_samplers, info);
    }

    void WGPUDescriptorSet::WriteSamplers(const SamplerWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.Samplers.size(); i++)
        {
            SamplerWriteInfo single;
            single.Binding = infos.Binding;
            single.Sampler = infos.Samplers[i];
            single.ArrayElement = infos.ArrayElement + static_cast<uint32_t>(i);
            WriteSampler(single);
        }
    }

    void WGPUDescriptorSet::WriteAccelerationStructure(const AccelerationStructureWriteInfo&)
    {
        std::cerr << "[WebGPU] Acceleration structure descriptor writes are unavailable" << std::endl;
    }

    void WGPUDescriptorSet::WriteAccelerationStructures(const AccelerationStructureWriteInfos&)
    {
        std::cerr << "[WebGPU] Acceleration structure descriptor writes are unavailable" << std::endl;
    }

    void WGPUDescriptorSet::Update()
    {
        auto layout = std::dynamic_pointer_cast<WGPUDescriptorSetLayout>(m_layout);
        if (!m_device || !layout || !layout->GetNativeLayout())
            throw std::runtime_error("WebGPU descriptor set has no native bind group layout");

        std::vector<WGPUBindGroupEntry> entries;
        entries.reserve(m_buffers.size() + m_textures.size() + m_samplers.size());

        for (const auto& write : m_buffers)
        {
            auto buffer = std::dynamic_pointer_cast<WGPUBufferImpl>(write.Buffer);
            if (!buffer || !buffer->GetNativeBuffer())
                throw std::runtime_error("WebGPU descriptor buffer is not a native WebGPU buffer");

            WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
            entry.binding = write.Binding + write.ArrayElement;
            entry.buffer = buffer->GetNativeBuffer();
            entry.offset = write.Offset;
            entry.size = write.Size == UINT64_MAX ? buffer->GetSize() - write.Offset : write.Size;
            entries.push_back(entry);
        }

        for (const auto& write : m_textures)
        {
            auto view = std::dynamic_pointer_cast<WGPUTextureViewImpl>(write.TextureView);
            if (!view || !view->GetNativeView())
                throw std::runtime_error("WebGPU descriptor texture view is not a native WebGPU view");

            WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
            entry.binding = write.Binding + write.ArrayElement;
            entry.textureView = view->GetNativeView();
            if (write.Sampler)
            {
                auto sampler = std::dynamic_pointer_cast<WGPUSampler>(write.Sampler);
                if (!sampler || !sampler->GetNativeSampler())
                    throw std::runtime_error("WebGPU combined sampler is not a native WebGPU sampler");
                entry.sampler = sampler->GetNativeSampler();
            }
            entries.push_back(entry);
        }

        for (const auto& write : m_samplers)
        {
            auto sampler = std::dynamic_pointer_cast<WGPUSampler>(write.Sampler);
            if (!sampler || !sampler->GetNativeSampler())
                throw std::runtime_error("WebGPU descriptor sampler is not a native WebGPU sampler");

            WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
            entry.binding = write.Binding + write.ArrayElement;
            entry.sampler = sampler->GetNativeSampler();
            entries.push_back(entry);
        }

        WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        descriptor.layout = layout->GetNativeLayout();
        descriptor.entryCount = entries.size();
        descriptor.entries = entries.data();
        ::WGPUBindGroup created = wgpuDeviceCreateBindGroup(m_device, &descriptor);
        if (!created)
            throw std::runtime_error("Failed to create WebGPU bind group");

        if (m_bindGroup)
            wgpuBindGroupRelease(m_bindGroup);
        m_bindGroup = created;
    }

    WGPUSampler::WGPUSampler(::WGPUDevice device, const SamplerCreateInfo& info)
        : m_info(info)
    {
        auto supportedAddress=[](SamplerAddressMode mode){return mode==SamplerAddressMode::Repeat||mode==SamplerAddressMode::MirroredRepeat||mode==SamplerAddressMode::ClampToEdge;};
        if(!supportedAddress(info.AddressModeU)||!supportedAddress(info.AddressModeV)||!supportedAddress(info.AddressModeW)||info.MipLodBias!=0||info.UnnormalizedCoordinates)
            throw std::invalid_argument("WebGPU sampler requires normalized coordinates and Repeat/MirroredRepeat/ClampToEdge with no LOD bias");
        WGPUSamplerDescriptor descriptor = WGPU_SAMPLER_DESCRIPTOR_INIT;
        descriptor.addressModeU = ToAddressMode(info.AddressModeU);
        descriptor.addressModeV = ToAddressMode(info.AddressModeV);
        descriptor.addressModeW = ToAddressMode(info.AddressModeW);
        descriptor.magFilter = ToFilterMode(info.MagFilter);
        descriptor.minFilter = ToFilterMode(info.MinFilter);
        descriptor.mipmapFilter = info.MipmapMode == SamplerMipmapMode::Nearest
            ? WGPUMipmapFilterMode_Nearest : WGPUMipmapFilterMode_Linear;
        descriptor.lodMinClamp = info.MinLod;
        descriptor.lodMaxClamp = std::max(info.MinLod, std::min(info.MaxLod, 32.0f));
        descriptor.compare = info.CompareEnable ? ToWGPUCompareFunction(info.CompareOp) : WGPUCompareFunction_Undefined;
        descriptor.maxAnisotropy = info.AnisotropyEnable
            ? static_cast<uint16_t>(std::clamp(info.MaxAnisotropy, 1.0f, 16.0f)) : 1;
        m_sampler = wgpuDeviceCreateSampler(device, &descriptor);
        if (!m_sampler)
            throw std::runtime_error("Failed to create WebGPU sampler");
    }

    WGPUSampler::~WGPUSampler()
    {
        if (m_sampler)
            wgpuSamplerRelease(m_sampler);
    }

    WGPUPipelineLayout::WGPUPipelineLayout(::WGPUDevice device, const PipelineLayoutCreateInfo& info)
        : m_createInfo(info)
    {
        if(!info.PushConstantRanges.empty())throw std::invalid_argument("WebGPU does not support portable push constants; use a uniform buffer");
        std::vector<::WGPUBindGroupLayout> layouts;
        layouts.reserve(info.SetLayouts.size());
        for (const auto& setLayout : info.SetLayouts)
        {
            auto wgpuLayout = std::dynamic_pointer_cast<WGPUDescriptorSetLayout>(setLayout);
            if (!wgpuLayout || !wgpuLayout->GetNativeLayout())
                throw std::runtime_error("WebGPU pipeline layout requires native bind group layouts");
            layouts.push_back(wgpuLayout->GetNativeLayout());
        }

        WGPUPipelineLayoutDescriptor descriptor = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
        descriptor.bindGroupLayoutCount = layouts.size();
        descriptor.bindGroupLayouts = layouts.data();
        m_layout = wgpuDeviceCreatePipelineLayout(device, &descriptor);
        if (!m_layout)
            throw std::runtime_error("Failed to create WebGPU pipeline layout");
    }

    WGPUPipelineLayout::~WGPUPipelineLayout()
    {
        if (m_layout)
            wgpuPipelineLayoutRelease(m_layout);
    }

    std::vector<uint8_t> WGPUPipelineCache::GetData() const
    {
        return {};
    }

    WGPUShaderModule::WGPUShaderModule(const ShaderBlob& blob, const ShaderCreateInfo& info)
        : m_blob(blob), m_info(info) {}
}

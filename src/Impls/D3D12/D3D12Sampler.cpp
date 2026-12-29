#include "Impls/D3D12/D3D12Sampler.h"
#include "Impls/D3D12/D3D12Device.h"

namespace Cacao
{
    static D3D12_FILTER ToD3D12Filter(const SamplerCreateInfo& info)
    {
        auto reduction=info.CompareEnable?D3D12_FILTER_REDUCTION_TYPE_COMPARISON:D3D12_FILTER_REDUCTION_TYPE_STANDARD;
        if(info.AnisotropyEnable&&info.MaxAnisotropy>1.0f)return D3D12_ENCODE_ANISOTROPIC_FILTER(reduction);
        auto min=info.MinFilter==Filter::Linear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT;
        auto mag=info.MagFilter==Filter::Linear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT;
        auto mip=info.MipmapMode==SamplerMipmapMode::Linear?D3D12_FILTER_TYPE_LINEAR:D3D12_FILTER_TYPE_POINT;
        return D3D12_ENCODE_BASIC_FILTER(min,mag,mip,reduction);
    }

    static D3D12_TEXTURE_ADDRESS_MODE ToD3D12AddressMode(SamplerAddressMode mode)
    {
        switch (mode)
        {
        case SamplerAddressMode::Repeat:            return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        case SamplerAddressMode::MirroredRepeat:    return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
        case SamplerAddressMode::ClampToEdge:       return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        case SamplerAddressMode::ClampToBorder:     return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
        case SamplerAddressMode::MirrorClampToEdge: return D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE;
        default:                                    return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        }
    }

    D3D12Sampler::D3D12Sampler(const Ref<Device>& device, const SamplerCreateInfo& createInfo)
        : m_device(device), m_createInfo(createInfo)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);

        D3D12_SAMPLER_DESC desc = {};
        if(createInfo.UnnormalizedCoordinates)throw std::invalid_argument("D3D12 samplers require normalized coordinates");
        desc.Filter=ToD3D12Filter(createInfo);
        desc.ComparisonFunc=createInfo.CompareEnable?static_cast<D3D12_COMPARISON_FUNC>(static_cast<uint32_t>(createInfo.CompareOp)+1):D3D12_COMPARISON_FUNC_NEVER;
        if(createInfo.BorderColor==BorderColor::FloatOpaqueWhite||createInfo.BorderColor==BorderColor::IntOpaqueWhite)
            desc.BorderColor[0]=desc.BorderColor[1]=desc.BorderColor[2]=desc.BorderColor[3]=1;
        else if(createInfo.BorderColor==BorderColor::FloatOpaqueBlack||createInfo.BorderColor==BorderColor::IntOpaqueBlack)desc.BorderColor[3]=1;
        desc.AddressU = ToD3D12AddressMode(createInfo.AddressModeU);
        desc.AddressV = ToD3D12AddressMode(createInfo.AddressModeV);
        desc.AddressW = ToD3D12AddressMode(createInfo.AddressModeW);
        desc.MaxAnisotropy = static_cast<UINT>(createInfo.MaxAnisotropy);
        desc.MinLOD = createInfo.MinLod;
        desc.MaxLOD = createInfo.MaxLod;
        desc.MipLODBias = createInfo.MipLodBias;

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
        heapDesc.NumDescriptors = 1;
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_stagingHeap)));
        m_cpuHandle = m_stagingHeap->GetCPUDescriptorHandleForHeapStart();
        d3dDevice->GetHandle()->CreateSampler(&desc, m_cpuHandle);
    }

    Ref<D3D12Sampler> D3D12Sampler::Create(const Ref<Device>& device, const SamplerCreateInfo& createInfo)
    {
        return std::make_shared<D3D12Sampler>(device, createInfo);
    }

    const SamplerCreateInfo& D3D12Sampler::GetInfo() const { return m_createInfo; }
}

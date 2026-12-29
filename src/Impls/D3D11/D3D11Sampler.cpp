#include "Impls/D3D11/D3D11Sampler.h"
#include "Impls/D3D11/D3D11Device.h"

namespace Cacao
{
    D3D11Sampler::D3D11Sampler(Ref<D3D11Device> device, const SamplerCreateInfo& createInfo)
        : m_info(createInfo)
    {
        D3D11_SAMPLER_DESC desc{};

        if(createInfo.UnnormalizedCoordinates)throw std::invalid_argument("D3D11 samplers require normalized coordinates");
        auto reduction=createInfo.CompareEnable?D3D11_FILTER_REDUCTION_TYPE_COMPARISON:D3D11_FILTER_REDUCTION_TYPE_STANDARD;
        if(createInfo.AnisotropyEnable&&createInfo.MaxAnisotropy>1.0f)
            desc.Filter=D3D11_ENCODE_ANISOTROPIC_FILTER(reduction);
        else{
            auto min=createInfo.MinFilter==Filter::Linear?D3D11_FILTER_TYPE_LINEAR:D3D11_FILTER_TYPE_POINT;
            auto mag=createInfo.MagFilter==Filter::Linear?D3D11_FILTER_TYPE_LINEAR:D3D11_FILTER_TYPE_POINT;
            auto mip=createInfo.MipmapMode==SamplerMipmapMode::Linear?D3D11_FILTER_TYPE_LINEAR:D3D11_FILTER_TYPE_POINT;
            desc.Filter=D3D11_ENCODE_BASIC_FILTER(min,mag,mip,reduction);
        }

        desc.AddressU = D3D11_ToAddressMode(createInfo.AddressModeU);
        desc.AddressV = D3D11_ToAddressMode(createInfo.AddressModeV);
        desc.AddressW = D3D11_ToAddressMode(createInfo.AddressModeW);
        desc.MipLODBias = createInfo.MipLodBias;
        desc.MaxAnisotropy = static_cast<UINT>(createInfo.MaxAnisotropy);
        desc.ComparisonFunc = createInfo.CompareEnable
            ? D3D11_ToCompareFunc(createInfo.CompareOp)
            : D3D11_COMPARISON_NEVER;
        desc.MinLOD = createInfo.MinLod;
        desc.MaxLOD = createInfo.MaxLod;

        switch (createInfo.BorderColor)
        {
        case BorderColor::FloatTransparentBlack:
        case BorderColor::IntTransparentBlack:
            desc.BorderColor[0] = desc.BorderColor[1] = desc.BorderColor[2] = desc.BorderColor[3] = 0.0f;
            break;
        case BorderColor::FloatOpaqueBlack:
        case BorderColor::IntOpaqueBlack:
            desc.BorderColor[0] = desc.BorderColor[1] = desc.BorderColor[2] = 0.0f;
            desc.BorderColor[3] = 1.0f;
            break;
        case BorderColor::FloatOpaqueWhite:
        case BorderColor::IntOpaqueWhite:
            desc.BorderColor[0] = desc.BorderColor[1] = desc.BorderColor[2] = desc.BorderColor[3] = 1.0f;
            break;
        }

        CACAO_D3D11_CHECK(device->GetNativeDevice()->CreateSamplerState(&desc, &m_sampler));
    }
}

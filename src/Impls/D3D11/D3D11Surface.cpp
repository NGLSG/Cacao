#include "Impls/D3D11/D3D11Surface.h"
#include "Impls/D3D11/D3D11Adapter.h"
#include "../DXGIPresentation.h"
#include "Impls/D3D11/D3D11Instance.h"
#include "Adapter.h"
#include "Device.h"

namespace Cacao
{
    SurfaceCapabilities D3D11Surface::GetCapabilities(const Ref<Adapter>& adapter)
    {
        RECT rect{};
        uint32_t w = 0, h = 0;
        if (m_hwnd && GetClientRect(m_hwnd, &rect))
        {
            w = static_cast<uint32_t>(std::max<LONG>(0, rect.right - rect.left));
            h = static_cast<uint32_t>(std::max<LONG>(0, rect.bottom - rect.top));
        }

        return SurfaceCapabilities{
            .minImageCount = 2,
            .maxImageCount = 16,
            .currentExtent = {w, h},
            .minImageExtent = {1, 1},
            .maxImageExtent = {16384, 16384},
            .currentTransform = {}
        };
    }

    std::vector<SurfaceFormat> D3D11Surface::GetSupportedFormats(const Ref<Adapter>& adapter)
    {
        return {
            {Format::BGRA8_UNORM, ColorSpace::SRGB_NONLINEAR},
            {Format::RGBA8_UNORM, ColorSpace::SRGB_NONLINEAR},
        };
    }

    std::vector<PresentMode> D3D11Surface::GetSupportedPresentModes(const Ref<Adapter>& adapter)
    {
        auto native = std::dynamic_pointer_cast<D3D11Adapter>(adapter);
        ComPtr<IDXGIFactory2> factory;
        const bool available = native && native->GetNativeAdapter() &&
            SUCCEEDED(native->GetNativeAdapter()->GetParent(IID_PPV_ARGS(&factory))) &&
            DXGIPresentation::SupportsTearing(factory.Get());
        return DXGIPresentation::SupportedModes(available);
    }

    Ref<Queue> D3D11Surface::GetPresentQueue(const Ref<Device>& device)
    {
        return device->GetQueue(QueueType::Graphics, 0);
    }
}

#include "Impls/D3D11/D3D11Swapchain.h"
#include "../DXGIPresentation.h"
#include "Impls/D3D11/D3D11Device.h"
#include "Impls/D3D11/D3D11Adapter.h"
#include "Impls/D3D11/D3D11Instance.h"
#include "Impls/D3D11/D3D11Texture.h"
#include "Impls/D3D11/D3D11Surface.h"

namespace Cacao
{
    D3D11Swapchain::D3D11Swapchain(Ref<D3D11Device> device, const SwapchainCreateInfo& createInfo)
        : m_device(std::move(device)), m_extent(createInfo.Extent),
          m_format(createInfo.Format), m_presentMode(createInfo.PresentMode),
          m_imageCount(createInfo.MinImageCount)
    {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = m_extent.width;
        desc.Height = m_extent.height;
        desc.Format = D3D11_ToDXGIFormat(m_format);
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = m_imageCount;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;


        HWND hwnd = nullptr;
        if (createInfo.CompatibleSurface)
        {
            auto* d3dSurface = dynamic_cast<D3D11Surface*>(createInfo.CompatibleSurface.get());
            if (d3dSurface) hwnd = d3dSurface->GetHWND();
        }

        if (hwnd)
        {
            ComPtr<IDXGIDevice> dxgiDevice;
            HRESULT hr = m_device->GetNativeDevice()->QueryInterface(IID_PPV_ARGS(&dxgiDevice));
            if (FAILED(hr))
            {
                fprintf(stderr, "D3D11Swapchain: QueryInterface(IDXGIDevice) failed: 0x%08lX\n",
                        static_cast<unsigned long>(hr));
                return;
            }
            ComPtr<IDXGIAdapter> dxgiAdapter;
            hr = dxgiDevice->GetAdapter(&dxgiAdapter);
            if (FAILED(hr))
            {
                fprintf(stderr, "D3D11Swapchain: dxgiDevice->GetAdapter failed: 0x%08lX\n",
                        static_cast<unsigned long>(hr));
                return;
            }
            ComPtr<IDXGIFactory2> factory;
            hr = dxgiAdapter->GetParent(IID_PPV_ARGS(&factory));
            if (FAILED(hr))
            {
                fprintf(stderr, "D3D11Swapchain: dxgiAdapter->GetParent failed: 0x%08lX\n",
                        static_cast<unsigned long>(hr));
                return;
            }

            const bool tearing = DXGIPresentation::SupportsTearing(factory.Get());
            m_presentMode = DXGIPresentation::SelectMode(createInfo.PresentMode, tearing);
            m_creationFlags = DXGIPresentation::CreationFlags(tearing);
            desc.Flags = m_creationFlags;
            hr = factory->CreateSwapChainForHwnd(
                m_device->GetNativeDevice(),
                hwnd, &desc, nullptr, nullptr,
                &m_swapchain);
            if (FAILED(hr))
            {
                fprintf(stderr, "D3D11Swapchain: CreateSwapChainForHwnd failed: 0x%08lX\n",
                        static_cast<unsigned long>(hr));
                m_swapchain.Reset();
            }
            else factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
        }

        if (m_swapchain) CreateBackBuffers();
    }

    void D3D11Swapchain::CreateBackBuffers()
    {
        ComPtr<ID3D11Texture2D> backBuffer;
        CACAO_D3D11_CHECK(m_swapchain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)));
        if (backBuffer)
        {
            auto tex = CreateRef<D3D11Texture>(m_device, backBuffer, m_format);
            m_backBuffers.resize(m_imageCount, tex);
        }
    }

    Result D3D11Swapchain::Present(const Ref<Queue>& queue, const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        if (!m_swapchain) return Result::Error;
        UINT syncInterval = (m_presentMode == PresentMode::Immediate) ? 0 : 1;
        HRESULT hr = m_swapchain->Present(syncInterval,
            DXGIPresentation::PresentFlags(m_swapchain.Get(), syncInterval, m_creationFlags));
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            HRESULT reason = m_device->GetNativeDevice()->GetDeviceRemovedReason();
            fprintf(stderr, "D3D11: Present DeviceLost, reason=0x%08X\n", (unsigned)reason);
            return Result::DeviceLost;
        }
        if (hr == DXGI_STATUS_OCCLUDED)
            return Result::Suboptimal;
        return SUCCEEDED(hr) ? Result::Success : Result::Error;
    }

    Ref<Texture> D3D11Swapchain::GetBackBuffer(uint32_t index) const
    {
        if (index < m_backBuffers.size()) return m_backBuffers[index];
        return nullptr;
    }

    Result D3D11Swapchain::AcquireNextImage(const Ref<Synchronization>& sync, int idx, int& out)
    {
        if (!m_swapchain) return Result::Error;
        out = 0;
        return Result::Success;
    }
}

#include "Impls/WebGPU/WGPUSwapchain.h"
#include "Impls/WebGPU/WGPUDevice.h"
#include "Impls/WebGPU/WGPUTexture.h"
#include "Impls/WebGPU/WGPUCommon.h"
#include "Impls/WebGPU/WGPUQueue.h"
#include <stdexcept>
#include <algorithm>

namespace Cacao
{
    WGPUSwapchain::WGPUSwapchain(const Ref<Device>& device, const SwapchainCreateInfo& info)
        : m_createInfo(info)
    {
        m_device = std::dynamic_pointer_cast<WGPUDevice>(device);
        if (!m_device)
            throw std::runtime_error("WGPUSwapchain requires a WGPUDevice");

        m_imageCount = 1; // The native API exposes one acquired drawable, not a bank of addressable images.

        auto surface = std::dynamic_pointer_cast<WGPUSurfaceImpl>(info.CompatibleSurface);
        if (!surface || !surface->GetNativeSurface())
            throw std::runtime_error("WGPUSwapchain requires a WebGPU surface");
        m_surface = surface->GetNativeSurface();

        auto wgpuDevice = m_device->GetHandle();
        if (!wgpuDevice)
            throw std::runtime_error("WGPUSwapchain requires a native WebGPU device");

        WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
        config.device = wgpuDevice;
        config.format = ToWGPUFormat(info.Format);
        config.width = info.Extent.width;
        config.height = info.Extent.height;
        config.usage = WGPUTextureUsage_RenderAttachment;
        if (info.Usage & SwapchainUsageFlags::TransferDst)
            config.usage |= WGPUTextureUsage_CopyDst;
        if (info.Usage & SwapchainUsageFlags::TransferSrc)
            config.usage |= WGPUTextureUsage_CopySrc;

        const auto modes = surface->GetSupportedPresentModes(m_device->GetParentAdapter());
        if (std::find(modes.begin(), modes.end(), info.PresentMode) == modes.end())
        {
            if (std::find(modes.begin(), modes.end(), PresentMode::Fifo) == modes.end())
                throw std::runtime_error("WebGPU surface reports no FIFO presentation mode");
            m_createInfo.PresentMode = PresentMode::Fifo;
        }
        switch (m_createInfo.PresentMode)
        {
        case PresentMode::Immediate: config.presentMode = WGPUPresentMode_Immediate; break;
        case PresentMode::Mailbox:   config.presentMode = WGPUPresentMode_Mailbox; break;
        case PresentMode::Fifo:      config.presentMode = WGPUPresentMode_Fifo; break;
        case PresentMode::FifoRelaxed: config.presentMode = WGPUPresentMode_FifoRelaxed; break;
        default:                     config.presentMode = WGPUPresentMode_Fifo; break;
        }

        config.alphaMode = WGPUCompositeAlphaMode_Opaque;
        wgpuSurfaceConfigure(m_surface, &config);
    }

    WGPUSwapchain::~WGPUSwapchain()
    {
        if (m_surface)
        {
            wgpuSurfaceUnconfigure(m_surface);
            m_surface = nullptr;
        }
    }

    Extent2D WGPUSwapchain::GetExtent() const { return m_createInfo.Extent; }
    Format WGPUSwapchain::GetFormat() const { return m_createInfo.Format; }
    PresentMode WGPUSwapchain::GetPresentMode() const { return m_createInfo.PresentMode; }
    uint32_t WGPUSwapchain::GetImageCount() const { return m_imageCount; }

    Result WGPUSwapchain::AcquireNextImage(const Ref<Synchronization>& sync, int frameIndex, int& imageIndex)
    {
        if (!m_surface || m_currentBackBuffer) return Result::Error;

        WGPUSurfaceTexture surfaceTexture = {};
        wgpuSurfaceGetCurrentTexture(m_surface, &surfaceTexture);

        switch (surfaceTexture.status)
        {
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
        case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
#else
        case WGPUSurfaceGetCurrentTextureStatus_Success:
#endif
        {
            TextureCreateInfo texCI;
            texCI.Type = TextureType::Texture2D;
            texCI.Width = m_createInfo.Extent.width;
            texCI.Height = m_createInfo.Extent.height;
            texCI.Format = m_createInfo.Format;
            texCI.Usage = TextureUsageFlags::ColorAttachment;
            if(m_createInfo.Usage&SwapchainUsageFlags::TransferSrc)texCI.Usage|=TextureUsageFlags::TransferSrc;
            if(m_createInfo.Usage&SwapchainUsageFlags::TransferDst)texCI.Usage|=TextureUsageFlags::TransferDst;
            m_currentBackBuffer = std::make_shared<WGPUTextureImpl>(surfaceTexture.texture, texCI);
            imageIndex = 0;
            return Result::Success;
        }
        case WGPUSurfaceGetCurrentTextureStatus_Timeout:
            return Result::Timeout;
        case WGPUSurfaceGetCurrentTextureStatus_Outdated:
            return Result::OutOfDate;
        case WGPUSurfaceGetCurrentTextureStatus_Lost:
            return Result::DeviceLost;
        default:
            return Result::Error;
        }
    }

    Result WGPUSwapchain::Present(const Ref<Queue>& queue, const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        if(!m_surface||!m_currentBackBuffer)return Result::Error;
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        const auto status = wgpuSurfacePresent(m_surface);
        m_currentBackBuffer.reset();
        return status == WGPUStatus_Success ? Result::Success : Result::Error;
#else
        wgpuSurfacePresent(m_surface);
        m_currentBackBuffer.reset();
        return Result::Success;
#endif
    }

    Ref<Texture> WGPUSwapchain::GetBackBuffer(uint32_t index) const
    {
        return index==0?m_currentBackBuffer:nullptr;
    }
}

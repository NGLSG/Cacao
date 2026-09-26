#include "Impls/WebGPU/WGPUQueue.h"
#include "Impls/WebGPU/WGPUCommandBufferEncoder.h"
#include "Impls/WebGPU/WGPUInstance.h"
#include <iostream>
#include "Swapchain.h"
#include <vector>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif

namespace Cacao
{
    WGPUQueueImpl::WGPUQueueImpl(::WGPUQueue queue, ::WGPUDevice device)
        : m_queue(queue), m_device(device) {}

    WGPUQueueImpl::~WGPUQueueImpl()
    {
        if (m_queue)
            wgpuQueueRelease(m_queue);
    }

    void WGPUQueueImpl::Submit(const Ref<CommandBufferEncoder>& encoder)
    {
        if (!encoder)
            return;
        Ref<CommandBufferEncoder> one = encoder;
        Submit(std::span<const Ref<CommandBufferEncoder>>(&one, 1), nullptr, 0);
    }

    void WGPUQueueImpl::Submit(const Ref<CommandBufferEncoder>& encoder,
                               const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        if (!encoder)
            return;
        Ref<CommandBufferEncoder> one = encoder;
        Submit(std::span<const Ref<CommandBufferEncoder>>(&one, 1), sync, frameIndex);
    }

    void WGPUQueueImpl::Submit(std::span<const Ref<CommandBufferEncoder>> encoders,
                               const Ref<Synchronization>&, uint32_t)
    {
        std::vector<::WGPUCommandBuffer> buffers;
        buffers.reserve(encoders.size());
        for (auto& enc : encoders)
        {
            auto* wgpuEnc = static_cast<WGPUCommandBufferEncoder*>(enc.get());
            if (!wgpuEnc)
                continue;
            ::WGPUCommandBuffer cb = wgpuEnc->GetFinishedCommandBuffer();
            if (cb)
                buffers.push_back(cb);
        }
        if (!buffers.empty() && m_queue)
            wgpuQueueSubmit(m_queue, buffers.size(), buffers.data());
    }

    void WGPUQueueImpl::WaitIdle()
    {
        if (!m_queue || !m_device)
            return;

        struct WaitData { bool done = false; };
        WaitData data;
        WGPUQueueWorkDoneCallbackInfo callback = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
        callback.mode = WGPUCallbackMode_AllowProcessEvents;
        callback.userdata1 = &data;
        callback.callback = [](WGPUQueueWorkDoneStatus, void* userdata1, void*)
        {
            static_cast<WaitData*>(userdata1)->done = true;
        };
        wgpuQueueOnSubmittedWorkDone(m_queue, callback);
        for (int i = 0; i < 100000 && !data.done; ++i)
            wgpuDeviceTick(m_device);
    }

    WGPUSynchronization::WGPUSynchronization(uint32_t maxFramesInFlight)
        : m_maxFramesInFlight(maxFramesInFlight) {}

    void WGPUSynchronization::WaitForFrame(uint32_t) const
    {
    }

    void WGPUSynchronization::ResetFrameFence(uint32_t) const
    {
    }

    uint32_t WGPUSynchronization::AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const
    {
        int imageIndex = 0;
        if (swapchain)
            swapchain->AcquireNextImage(std::const_pointer_cast<Synchronization>(shared_from_this()),
                                        static_cast<int>(frameIndex), imageIndex);
        return static_cast<uint32_t>(imageIndex);
    }

    void WGPUSynchronization::WaitIdle() const
    {
    }

    WGPUSurfaceImpl::WGPUSurfaceImpl(Ref<WGPUInstance> instance, const NativeWindowHandle& handle)
        : m_instance(std::move(instance)), m_window(handle)
    {
        if (!m_instance || !m_instance->GetNativeInstance())
            throw std::runtime_error("WGPUSurface requires a WebGPU instance");

#ifdef _WIN32
        WGPUSurfaceSourceWindowsHWND hwndDesc = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
        hwndDesc.hinstance = handle.hInst;
        hwndDesc.hwnd = handle.hWnd;
        WGPUSurfaceDescriptor surfDesc = WGPU_SURFACE_DESCRIPTOR_INIT;
        surfDesc.nextInChain = &hwndDesc.chain;
        m_surface = wgpuInstanceCreateSurface(m_instance->GetNativeInstance(), &surfDesc);
        if (!m_surface)
            std::cerr << "Failed to create WebGPU surface from HWND" << std::endl;
#else
        (void)handle;
        throw std::runtime_error("WebGPU surface is only implemented for Win32");
#endif
    }

    WGPUSurfaceImpl::~WGPUSurfaceImpl()
    {
        if (m_surface)
        {
            wgpuSurfaceRelease(m_surface);
            m_surface = nullptr;
        }
    }

    SurfaceCapabilities WGPUSurfaceImpl::GetCapabilities(const Ref<Adapter>&)
    {
        SurfaceCapabilities caps{};
        caps.minImageCount = 2;
        caps.maxImageCount = 3;
        caps.currentExtent = {1, 1};
#ifdef _WIN32
        if (m_window.hWnd)
        {
            RECT clientRect = {};
            if (GetClientRect(static_cast<HWND>(m_window.hWnd), &clientRect))
            {
                const LONG width = clientRect.right - clientRect.left;
                const LONG height = clientRect.bottom - clientRect.top;
                caps.currentExtent.width = static_cast<uint32_t>(width > 1 ? width : 1);
                caps.currentExtent.height = static_cast<uint32_t>(height > 1 ? height : 1);
            }
        }
#endif
        caps.minImageExtent = {1, 1};
        caps.maxImageExtent = {16384, 16384};
        caps.currentTransform = {};
        return caps;
    }

    std::vector<SurfaceFormat> WGPUSurfaceImpl::GetSupportedFormats(const Ref<Adapter>&)
    {
        return {
            {Format::BGRA8_UNORM, ColorSpace::SRGB_NONLINEAR},
            {Format::RGBA8_UNORM, ColorSpace::SRGB_NONLINEAR},
        };
    }

    std::vector<PresentMode> WGPUSurfaceImpl::GetSupportedPresentModes(const Ref<Adapter>&)
    {
        return {PresentMode::Fifo, PresentMode::Immediate, PresentMode::Mailbox};
    }

    Ref<Queue> WGPUSurfaceImpl::GetPresentQueue(const Ref<Device>& device)
    {
        return device ? device->GetQueue(QueueType::Graphics, 0) : nullptr;
    }
}

#include "Impls/WebGPU/WGPUQueue.h"
#include "Impls/WebGPU/WGPUCommandBufferEncoder.h"
#include "Impls/WebGPU/WGPUInstance.h"
#include "Impls/WebGPU/WGPUAdapter.h"
#include "Impls/WebGPU/WGPUSwapchain.h"
#include <chrono>
#include <condition_variable>
#include <stdexcept>
#include <iostream>
#include "Swapchain.h"
#include <vector>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif

namespace Cacao
{
    // Independent callback state: the Dawn operation owns a reference even if a
    // host wait times out or the queue/frame wrapper is released before completion.
    struct WGPUQueueCompletion
    {
        ::WGPUFuture future{};
        std::mutex mutex;
        std::condition_variable ready;
        WGPUQueueWorkDoneStatus status = WGPUQueueWorkDoneStatus_Error;
        bool done = false;
    };

    namespace
    {
        Ref<WGPUQueueCompletion> CreateCompletion(::WGPUQueue queue)
        {
            auto state = std::make_shared<WGPUQueueCompletion>();
            // AllowSpontaneous means an abandoned or superseded future can
            // reclaim its state even without another explicit WaitAny call.
            auto holder = std::make_unique<Ref<WGPUQueueCompletion>>(state);
            WGPUQueueWorkDoneCallbackInfo callback = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
            callback.mode = WGPUCallbackMode_AllowSpontaneous;
            callback.userdata1 = holder.release();
            callback.callback = [](WGPUQueueWorkDoneStatus status, void* userdata1, void*)
            {
                std::unique_ptr<Ref<WGPUQueueCompletion>> keep(
                    static_cast<Ref<WGPUQueueCompletion>*>(userdata1));
                const auto& state = *keep;
                {
                    std::lock_guard lock(state->mutex);
                    state->status = status;
                    state->done = true;
                }
                state->ready.notify_all();
            };
            state->future = wgpuQueueOnSubmittedWorkDone(queue, callback);
            return state;
        }

        void WaitCompletion(::WGPUInstance instance, const Ref<WGPUQueueCompletion>& state)
        {
            if (!state) return;
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
            {
                std::lock_guard lock(state->mutex);
                if (state->done)
                {
                    if (state->status == WGPUQueueWorkDoneStatus_Success) return;
                    throw std::runtime_error("WebGPU queue work failed (status " +
                        std::to_string(static_cast<int>(state->status)) + ")");
                }
            }
            WGPUFutureWaitInfo info = WGPU_FUTURE_WAIT_INFO_INIT;
            info.future = state->future;
            constexpr uint64_t timeoutNs = 30ull * 1000ull * 1000ull * 1000ull;
            const auto status = wgpuInstanceWaitAny(instance, 1, &info, timeoutNs);
            // A spontaneous callback may be executing concurrently with WaitAny.
            // Observe its actual status, not just the future's wait status.
            std::unique_lock lock(state->mutex);
            if (!state->done &&
                (status != WGPUWaitStatus_Success || !info.completed))
                throw std::runtime_error(status == WGPUWaitStatus_TimedOut
                    ? "WebGPU queue work wait timed out"
                    : "WebGPU queue work wait failed (status " +
                        std::to_string(static_cast<int>(status)) + ")");
            if (!state->ready.wait_until(lock, deadline, [&] { return state->done; }))
                throw std::runtime_error("WebGPU queue completion callback timed out");
            if (state->status != WGPUQueueWorkDoneStatus_Success)
                throw std::runtime_error("WebGPU queue work failed (status " +
                    std::to_string(static_cast<int>(state->status)) + ")");
        }
    }

    WGPUQueueImpl::WGPUQueueImpl(::WGPUQueue queue, ::WGPUDevice device, ::WGPUInstance instance)
        : m_queue(queue), m_device(device), m_instance(instance)
    {
        if (!m_queue || !m_device || !m_instance)
            throw std::invalid_argument("WebGPU queue requires a native queue, device and instance");
        wgpuQueueAddRef(m_queue);
        wgpuDeviceAddRef(m_device);
        wgpuInstanceAddRef(m_instance);
    }

    WGPUQueueImpl::~WGPUQueueImpl()
    {
        if (m_queue) wgpuQueueRelease(m_queue);
        if (m_device) wgpuDeviceRelease(m_device);
        if (m_instance) wgpuInstanceRelease(m_instance);
    }

    void WGPUQueueImpl::Submit(const Ref<CommandBufferEncoder>& encoder)
    {
        if (!encoder) return;
        Submit(std::span<const Ref<CommandBufferEncoder>>(&encoder, 1), nullptr, 0);
    }

    void WGPUQueueImpl::Submit(const Ref<CommandBufferEncoder>& encoder,
                               const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        if (!encoder) return;
        Submit(std::span<const Ref<CommandBufferEncoder>>(&encoder, 1), sync, frameIndex);
    }

    void WGPUQueueImpl::Submit(std::span<const Ref<CommandBufferEncoder>> encoders,
                               const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        auto frame = std::dynamic_pointer_cast<WGPUSynchronization>(sync);
        if (sync && !frame)
            throw std::invalid_argument("WebGPU queue received non-WebGPU synchronization");
        if (frame) frame->ValidateSubmission(m_queue, frameIndex);

        std::vector<::WGPUCommandBuffer> buffers;
        buffers.reserve(encoders.size());
        for (const auto& encoder : encoders)
        {
            if (!encoder) continue;
            const auto wgpuEncoder = std::dynamic_pointer_cast<WGPUCommandBufferEncoder>(encoder);
            if (!wgpuEncoder || !wgpuEncoder->GetFinishedCommandBuffer())
                throw std::invalid_argument("WebGPU queue requires a finished WebGPU command buffer");
            buffers.push_back(wgpuEncoder->GetFinishedCommandBuffer());
        }
        if (!buffers.empty())
            wgpuQueueSubmit(m_queue, buffers.size(), buffers.data());
        if (frame)
            frame->RecordSubmission(m_queue, frameIndex);
    }

    void WGPUQueueImpl::WaitIdle()
    {
        WaitCompletion(m_instance, CreateCompletion(m_queue));
    }

    WGPUSynchronization::WGPUSynchronization(::WGPUInstance instance, ::WGPUQueue queue,
                                               ::WGPUDevice device, uint32_t maxFramesInFlight)
        : m_maxFramesInFlight(maxFramesInFlight), m_instance(instance), m_queue(queue), m_device(device),
          m_frames(maxFramesInFlight)
    {
        if (!m_instance || !m_queue || !m_device || maxFramesInFlight == 0)
            throw std::invalid_argument("WebGPU synchronization requires a native queue, device, instance and nonzero frame count");
        wgpuInstanceAddRef(m_instance);
        wgpuQueueAddRef(m_queue);
        wgpuDeviceAddRef(m_device);
    }

    WGPUSynchronization::~WGPUSynchronization()
    {
        if (m_queue) wgpuQueueRelease(m_queue);
        if (m_device) wgpuDeviceRelease(m_device);
        if (m_instance) wgpuInstanceRelease(m_instance);
    }

    void WGPUSynchronization::ValidateSubmission(::WGPUQueue queue, uint32_t frameIndex) const
    {
        if (queue != m_queue)
            throw std::invalid_argument("WebGPU synchronization belongs to another queue");
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("WebGPU synchronization frame index out of range");
    }

    void WGPUSynchronization::RecordSubmission(::WGPUQueue queue, uint32_t frameIndex)
    {
        ValidateSubmission(queue, frameIndex);
        std::lock_guard lock(m_mutex);
        // The new completion is queued after all earlier submissions on this
        // same native queue, so it safely supersedes an older frame completion.
        m_frames[frameIndex] = CreateCompletion(queue);
    }

    void WGPUSynchronization::WaitForFrame(uint32_t frameIndex) const
    {
        ValidateSubmission(m_queue, frameIndex);
        std::lock_guard lock(m_mutex);
        auto& state = m_frames[frameIndex];
        WaitCompletion(m_instance, state);
        state.reset();
    }

    void WGPUSynchronization::ResetFrameFence(uint32_t frameIndex) const
    {
        // Native completion futures cannot be reset; never silently discard an
        // unfinished submission when the application reuses this frame slot.
        WaitForFrame(frameIndex);
    }

    uint32_t WGPUSynchronization::AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const
    {
        ValidateSubmission(m_queue, frameIndex);
        if (!std::dynamic_pointer_cast<WGPUSwapchain>(swapchain))
            throw std::invalid_argument("WebGPU synchronization requires a WebGPU swapchain");
        int imageIndex = -1;
        const auto result = swapchain->AcquireNextImage(
            std::const_pointer_cast<Synchronization>(shared_from_this()), static_cast<int>(frameIndex), imageIndex);
        if ((result != Result::Success && result != Result::Suboptimal) || imageIndex < 0)
            throw std::runtime_error("WebGPU swapchain image acquisition failed (status " +
                std::to_string(static_cast<int>(result)) + ")");
        return static_cast<uint32_t>(imageIndex);
    }

    void WGPUSynchronization::WaitIdle() const
    {
        for (uint32_t i = 0; i < m_maxFramesInFlight; ++i)
            WaitForFrame(i);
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

    std::vector<SurfaceFormat> WGPUSurfaceImpl::GetSupportedFormats(const Ref<Adapter>& adapter)
    {
        auto native=std::dynamic_pointer_cast<WGPUAdapter>(adapter);
        WGPUSurfaceCapabilities caps=WGPU_SURFACE_CAPABILITIES_INIT;
        if(!m_surface||!native||wgpuSurfaceGetCapabilities(m_surface,native->GetNativeAdapter(),&caps)!=WGPUStatus_Success)return {};
        std::vector<SurfaceFormat> result;
        for(size_t i=0;i<caps.formatCount;++i){
            auto format=FromWGPUFormat(caps.formats[i]);
            if(format!=Format::UNDEFINED)result.push_back({format,ColorSpace::SRGB_NONLINEAR});
        }
        wgpuSurfaceCapabilitiesFreeMembers(caps);
        return result;
    }

    std::vector<PresentMode> WGPUSurfaceImpl::GetSupportedPresentModes(const Ref<Adapter>& adapter)
    {
        const auto native = std::dynamic_pointer_cast<WGPUAdapter>(adapter);
        WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
        if (!m_surface || !native ||
            wgpuSurfaceGetCapabilities(m_surface, native->GetNativeAdapter(), &caps) != WGPUStatus_Success)
            return {};
        std::vector<PresentMode> result;
        for (size_t i = 0; i < caps.presentModeCount; ++i)
        {
            switch (caps.presentModes[i])
            {
            case WGPUPresentMode_Immediate: result.push_back(PresentMode::Immediate); break;
            case WGPUPresentMode_Mailbox: result.push_back(PresentMode::Mailbox); break;
            case WGPUPresentMode_Fifo: result.push_back(PresentMode::Fifo); break;
            case WGPUPresentMode_FifoRelaxed: result.push_back(PresentMode::FifoRelaxed); break;
            default: break;
            }
        }
        wgpuSurfaceCapabilitiesFreeMembers(caps);
        return result;
    }

    Ref<Queue> WGPUSurfaceImpl::GetPresentQueue(const Ref<Device>& device)
    {
        return device ? device->GetQueue(QueueType::Graphics, 0) : nullptr;
    }
}

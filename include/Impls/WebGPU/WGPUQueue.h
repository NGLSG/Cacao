#ifndef CACAO_WGPU_QUEUE_H
#define CACAO_WGPU_QUEUE_H

#include "WGPUCommon.h"
#include "Queue.h"
#include "Synchronization.h"
#include "Surface.h"
#include "Device.h"
#include "Adapter.h"
#include "Instance.h"
#include "Impls/WebGPU/WGPUInstance.h"
#include <mutex>

namespace Cacao
{
    class WGPUInstance;
    struct WGPUQueueCompletion;

    class CACAO_API WGPUQueueImpl final : public Queue
    {
    private:
        ::WGPUQueue m_queue = nullptr;
        ::WGPUDevice m_device = nullptr;
        ::WGPUInstance m_instance = nullptr;
    public:
        WGPUQueueImpl(::WGPUQueue queue, ::WGPUDevice device, ::WGPUInstance instance);
        ~WGPUQueueImpl() override;

        QueueType GetType() const override { return QueueType::Graphics; }
        uint32_t GetIndex() const override { return 0; }
        void Submit(const Ref<CommandBufferEncoder>& cmd,
                    const Ref<Synchronization>& sync, uint32_t frameIndex) override;
        void Submit(std::span<const Ref<CommandBufferEncoder>> cmds,
                    const Ref<Synchronization>& sync, uint32_t frameIndex) override;
        void Submit(const Ref<CommandBufferEncoder>& cmd) override;
        void WaitIdle() override;

        ::WGPUQueue GetNativeQueue() const { return m_queue; }
    };

    class CACAO_API WGPUSynchronization : public Synchronization
    {
    private:
        uint32_t m_maxFramesInFlight;
        ::WGPUInstance m_instance = nullptr;
        ::WGPUQueue m_queue = nullptr;
        ::WGPUDevice m_device = nullptr;
        mutable std::mutex m_mutex;
        mutable std::vector<Ref<WGPUQueueCompletion>> m_frames;

        friend class WGPUQueueImpl;
        void ValidateSubmission(::WGPUQueue queue, uint32_t frameIndex) const;
        void RecordSubmission(::WGPUQueue queue, uint32_t frameIndex);
    public:
        WGPUSynchronization(::WGPUInstance instance, ::WGPUQueue queue, ::WGPUDevice device, uint32_t maxFramesInFlight);
        ~WGPUSynchronization() override;

        void WaitForFrame(uint32_t frameIndex) const override;
        void ResetFrameFence(uint32_t frameIndex) const override;
        uint32_t AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const override;
        uint32_t GetMaxFramesInFlight() const override { return m_maxFramesInFlight; }
        void WaitIdle() const override;
    };

    class CACAO_API WGPUSurfaceImpl : public Surface
    {
    private:
        Ref<WGPUInstance> m_instance;
        NativeWindowHandle m_window = {};
        ::WGPUSurface m_surface = nullptr;
    public:
        WGPUSurfaceImpl(Ref<WGPUInstance> instance, const NativeWindowHandle& handle);
        ~WGPUSurfaceImpl() override;

        SurfaceCapabilities GetCapabilities(const Ref<Adapter>& adapter) override;
        std::vector<SurfaceFormat> GetSupportedFormats(const Ref<Adapter>& adapter) override;
        Ref<Queue> GetPresentQueue(const Ref<Device>& device) override;
        std::vector<PresentMode> GetSupportedPresentModes(const Ref<Adapter>& adapter) override;

        ::WGPUSurface GetNativeSurface() const { return m_surface; }
    };
}

#endif

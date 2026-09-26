#ifndef CACAO_VKSYNCHRONIZATION_H
#define CACAO_VKSYNCHRONIZATION_H
#include "Synchronization.h"
#include <vulkan/vulkan.hpp>
#include "Device.h"
namespace Cacao
{
    class VKDevice;
    class CACAO_API VKSynchronization : public Synchronization
    {
        uint32_t m_maxFramesInFlight;
        std::vector<vk::Semaphore> m_imageAvailableSemaphores;
        // Presentation may outlive the frame fence. A render-finished semaphore
        // belongs to the acquired swapchain image, not the frame slot.
        mutable std::vector<vk::Semaphore> m_renderFinishedSemaphores;
        mutable std::vector<uint32_t> m_acquiredImageForFrame;
        std::vector<vk::Fence> m_inFlightFences;
        Ref<VKDevice> m_vkDevice;
        friend class VKDevice;
        friend class VKSwapchain;
        friend class VKQueue;
        vk::Semaphore& GetImageSemaphore(uint32_t frameIndex);
        vk::Semaphore& GetRenderSemaphore(uint32_t frameIndex);
        vk::Fence& GetInFlightFence(uint32_t frameIndex);
    public:
        static Ref<VKSynchronization> Create(const Ref<Device>& device, uint32_t maxFramesInFlight);
        VKSynchronization(const Ref<Device>& device, uint32_t maxFramesInFlight);
        void WaitForFrame(uint32_t frameIndex) const override;
        void ResetFrameFence(uint32_t frameIndex) const override;
        uint32_t AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const override;
        uint32_t GetMaxFramesInFlight() const override;
        ~VKSynchronization () override;
        void WaitIdle() const override;
    };
} 
#endif 

#include "Impls/Vulkan/VKSynchronization.h"
#include "Impls/Vulkan/VKDevice.h"
#include "Impls/Vulkan/VKSwapchain.h"

namespace Cacao
{
    vk::Semaphore& VKSynchronization::GetImageSemaphore(uint32_t frameIndex)
    {
        return m_imageAvailableSemaphores[frameIndex];
    }

    vk::Semaphore& VKSynchronization::GetRenderSemaphore(uint32_t frameIndex)
    {
        return m_renderFinishedSemaphores[frameIndex];
    }

    vk::Fence& VKSynchronization::GetInFlightFence(uint32_t frameIndex)
    {
        return m_inFlightFences[frameIndex];
    }

    Ref<VKSynchronization> VKSynchronization::Create(const Ref<Device>& device, uint32_t maxFramesInFlight)
    {
        return CreateRef<VKSynchronization>(device, maxFramesInFlight);
    }

    VKSynchronization::VKSynchronization(const Ref<Device>& device, uint32_t maxFramesInFlight) :
        m_maxFramesInFlight(maxFramesInFlight)
    {
        if (!device)
        {
            throw std::runtime_error("VKSynchronization created with null device");
        }
        m_vkDevice = std::dynamic_pointer_cast<VKDevice>(device);
        m_inFlightFences.resize(maxFramesInFlight);
        m_renderFinishedSemaphores.resize(maxFramesInFlight);
        m_imageAvailableSemaphores.resize(maxFramesInFlight);
        vk::SemaphoreCreateInfo semaphoreInfo = vk::SemaphoreCreateInfo();
        vk::FenceCreateInfo fenceInfo = vk::FenceCreateInfo().setFlags(vk::FenceCreateFlagBits::eSignaled);
        for (uint32_t i = 0; i < maxFramesInFlight; ++i)
        {
            m_imageAvailableSemaphores[i] = m_vkDevice->GetHandle().createSemaphore(semaphoreInfo);
            m_renderFinishedSemaphores[i] = m_vkDevice->GetHandle().createSemaphore(semaphoreInfo);
            m_inFlightFences[i] = m_vkDevice->GetHandle().createFence(fenceInfo);
        }
    }

    void VKSynchronization::WaitForFrame(uint32_t frameIndex) const
    {
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("VKSynchronization::WaitForFrame: frameIndex out of range");
        if (m_vkDevice->GetHandle().waitForFences(1, &m_inFlightFences[frameIndex], VK_TRUE, UINT64_MAX) !=
            vk::Result::eSuccess)
        {
            throw std::runtime_error("Waiting for fence failed");
        }
    }

    void VKSynchronization::ResetFrameFence(uint32_t frameIndex) const
    {
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("VKSynchronization::ResetFrameFence: frameIndex out of range");
        if (m_vkDevice->GetHandle().resetFences(1, &m_inFlightFences[frameIndex]) != vk::Result::eSuccess)
        {
            throw std::runtime_error("Resetting fence failed");
        }
    }

    uint32_t VKSynchronization::AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const
    {
        if (!swapchain)
            throw std::runtime_error("AcquireNextImageIndex called with null swapchain");
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("VKSynchronization::AcquireNextImageIndex: frameIndex out of range");

        auto vkSwapchain = std::dynamic_pointer_cast<VKSwapchain>(swapchain);
        if (!vkSwapchain)
            throw std::runtime_error("AcquireNextImageIndex called with non-Vulkan swapchain");

        auto rv = m_vkDevice->GetHandle().acquireNextImageKHR(
            vkSwapchain->GetVulkanSwapchain(),
            UINT64_MAX,
            m_imageAvailableSemaphores[frameIndex],
            nullptr);
        if (rv.result != vk::Result::eSuccess && rv.result != vk::Result::eSuboptimalKHR)
        {
            throw std::runtime_error("vkAcquireNextImageKHR failed: " + vk::to_string(rv.result));
        }
        return rv.value;
    }

    uint32_t VKSynchronization::GetMaxFramesInFlight() const
    {
        return m_maxFramesInFlight;
    }

    VKSynchronization::~VKSynchronization()
    {
        for (uint32_t i = 0; i < m_maxFramesInFlight; ++i)
        {
            m_vkDevice->GetHandle().destroySemaphore(m_imageAvailableSemaphores[i]);
            m_vkDevice->GetHandle().destroySemaphore(m_renderFinishedSemaphores[i]);
            m_vkDevice->GetHandle().destroyFence(m_inFlightFences[i]);
        }
    }

    void VKSynchronization::WaitIdle() const
    {
        m_vkDevice->GetHandle().waitIdle();
    }
}

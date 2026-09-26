#include "Impls/Vulkan/VKTimelineSemaphore.h"
#include "Impls/Vulkan/VKDevice.h"
#include "Impls/Vulkan/VKOptionalCommands.h"

namespace Cacao
{
    VKTimelineSemaphore::VKTimelineSemaphore(Ref<VKDevice> device, uint64_t initialValue)
        : m_device(std::move(device))
    {
        vk::SemaphoreTypeCreateInfo typeInfo{};
        typeInfo.semaphoreType = vk::SemaphoreType::eTimeline;
        typeInfo.initialValue = initialValue;

        vk::SemaphoreCreateInfo ci{};
        ci.pNext = &typeInfo;

        m_semaphore = m_device->GetHandle().createSemaphore(ci);
    }

    VKTimelineSemaphore::~VKTimelineSemaphore()
    {
        if (m_semaphore)
            m_device->GetHandle().destroySemaphore(m_semaphore);
    }

    void VKTimelineSemaphore::Signal(uint64_t value)
    {
        vk::SemaphoreSignalInfo signalInfo{};
        signalInfo.semaphore = m_semaphore;
        signalInfo.value = value;
        auto signal = ResolveVKOptionalCommand<PFN_vkSignalSemaphore>(
            m_device->GetHandle(), "vkSignalSemaphore", "vkSignalSemaphoreKHR");
        if (signal(static_cast<VkDevice>(m_device->GetHandle()),
                   reinterpret_cast<const VkSemaphoreSignalInfo*>(&signalInfo)) != VK_SUCCESS)
            throw std::runtime_error("vkSignalSemaphore failed");
    }

    bool VKTimelineSemaphore::Wait(uint64_t value, uint64_t timeoutNs)
    {
        vk::SemaphoreWaitInfo waitInfo{};
        waitInfo.semaphoreCount = 1;
        waitInfo.pSemaphores = &m_semaphore;
        waitInfo.pValues = &value;

        auto wait = ResolveVKOptionalCommand<PFN_vkWaitSemaphores>(
            m_device->GetHandle(), "vkWaitSemaphores", "vkWaitSemaphoresKHR");
        return wait(static_cast<VkDevice>(m_device->GetHandle()),
                    reinterpret_cast<const VkSemaphoreWaitInfo*>(&waitInfo), timeoutNs) == VK_SUCCESS;
    }

    uint64_t VKTimelineSemaphore::GetValue() const
    {
        auto getValue = ResolveVKOptionalCommand<PFN_vkGetSemaphoreCounterValue>(
            m_device->GetHandle(), "vkGetSemaphoreCounterValue", "vkGetSemaphoreCounterValueKHR");
        uint64_t value = 0;
        if (getValue(static_cast<VkDevice>(m_device->GetHandle()),
                     static_cast<VkSemaphore>(m_semaphore), &value) != VK_SUCCESS)
            throw std::runtime_error("vkGetSemaphoreCounterValue failed");
        return value;
    }
}

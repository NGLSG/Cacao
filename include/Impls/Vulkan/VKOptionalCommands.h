#ifndef CACAO_VKOPTIONALCOMMANDS_H
#define CACAO_VKOPTIONALCOMMANDS_H

#include <vulkan/vulkan.hpp>
#include <stdexcept>
#include <string>

namespace Cacao
{
    template <typename Function>
    Function ResolveVKOptionalCommand(vk::Device device, const char* coreName,
                                       const char* extensionName = nullptr)
    {
        auto address = vkGetDeviceProcAddr(static_cast<VkDevice>(device), coreName);
        if (!address && extensionName)
            address = vkGetDeviceProcAddr(static_cast<VkDevice>(device), extensionName);
        if (!address)
            throw std::runtime_error(std::string("Vulkan command unavailable: ") + coreName);
        return reinterpret_cast<Function>(address);
    }
}

#endif

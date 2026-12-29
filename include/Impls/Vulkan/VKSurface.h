#ifndef CACAO_VKSURFACE_H
#define CACAO_VKSURFACE_H
#include "Surface.h"
#include  <vulkan/vulkan.hpp>
namespace Cacao
{
    class Device;
    class VKQueue;
    class VKInstance;
}
namespace Cacao
{
    class CACAO_API VKSurface : public Surface
    {
        vk::SurfaceKHR m_surface;
        Ref<VKInstance> m_instance;
        SurfaceCapabilities m_surfaceCapabilities;
        std::vector<SurfaceFormat> m_surfaceFormats;
        std::vector<PresentMode> m_presentModes;
        friend class VKSwapchain;
        vk::SurfaceKHR& GetVulkanSurface() { return m_surface; }
    public:
        VKSurface(const Ref<VKInstance>& instance, const vk::SurfaceKHR& surface);
        ~VKSurface() override;
        VkSurfaceKHR GetNativeSurface() const { return static_cast<VkSurfaceKHR>(m_surface); }
        SurfaceCapabilities GetCapabilities(const Ref<Adapter>& adapter) override;
        std::vector<SurfaceFormat> GetSupportedFormats(const Ref<Adapter>& adapter) override;
        std::vector<PresentMode> GetSupportedPresentModes(const Ref<Adapter>& adapter) override;
        uint32_t GetPresentQueueFamilyIndex(const Ref<Adapter>& adapter) const;
        Ref<Queue> GetPresentQueue(const Ref<Device>& device) override;
    };
}
#endif 

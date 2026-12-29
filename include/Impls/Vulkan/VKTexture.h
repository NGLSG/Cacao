#ifndef CACAO_VKTEXTURE_H
#define CACAO_VKTEXTURE_H
#include "Texture.h"
#include <vulkan/vulkan.hpp>
#include "vk_mem_alloc.h"
namespace Cacao
{
    class VKTexture;
    class VKDevice;
    class Device;
    class CACAO_API VKTextureView : public CacaoTextureView
    {
    private:
        Ref<VKTexture> m_texture;
        Weak<VKTexture> m_textureWeak;
        Ref<VKDevice> m_device;
        TextureViewDesc m_desc;
        vk::ImageView m_imageView;
        bool m_ownsImageView = true;
        friend class VKCommandBufferEncoder;
        friend class VKDescriptorSet;
    public:
        VKTextureView(const Ref<Texture>& texture, const TextureViewDesc& desc, bool keepTextureAlive = true);
        static Ref<VKTextureView> Create(const Ref<Texture>& texture, const TextureViewDesc& desc,
                                         bool keepTextureAlive = true);
        VKTextureView(const Ref<Texture>& texture, const vk::ImageView& view, TextureViewDesc desc,
                      bool ownsImageView = true, bool keepTextureAlive = true);
        static Ref<VKTextureView> Create(const Ref<Texture>& texture, const vk::ImageView& view,
                                         const TextureViewDesc& desc, bool ownsImageView = true,
                                         bool keepTextureAlive = true);
        ~VKTextureView() override;
        Ref<Texture> GetTexture() const override;
        const TextureViewDesc& GetDesc() const override;
        vk::ImageView& GetHandle()
        {
            return m_imageView;
        }
    };
    class CACAO_API VKTexture final : public Texture
    {
        friend class VKSwapchain;
        friend class VKTextureView;
        friend class VKCommandBufferEncoder;
        friend class VKDescriptorSet;
        vk::Image m_image;
        vk::ImageView m_imageView;
        Ref<VKTextureView> m_view;
        VmaAllocator m_allocator;
        VmaAllocation m_allocation;
        VmaAllocationInfo m_allocationInfo;
        Ref<Device> m_device;
        TextureCreateInfo m_createInfo;
        ResourceState m_currentState=ResourceState::Undefined;
    public:
        VKTexture(const vk::Image& image, const vk::ImageView& imageView, const TextureCreateInfo& info);
        static Ref<VKTexture> CreateFromSwapchainImage(const vk::Image& image, const vk::ImageView& imageView,
                                                       const TextureCreateInfo& info);
        VKTexture(const Ref<Device>& device, const VmaAllocator& allocator, const TextureCreateInfo& info);
        static Ref<VKTexture> Create(const Ref<Device>& device, const VmaAllocator& allocator,
                                     const TextureCreateInfo& info);
        uint32_t GetWidth() const override;
        uint32_t GetHeight() const override;
        uint32_t GetDepth() const override;
        uint32_t GetMipLevels() const override;
        uint32_t GetArrayLayers() const override;
        Format GetFormat() const override;
        TextureType GetType() const override;
        SampleCount GetSampleCount() const override;
        TextureUsageFlags GetUsage() const override;
        ResourceState GetCurrentState() const override;
        void SetCurrentState(ResourceState state){m_currentState=state;}
        Ref<CacaoTextureView> CreateView(const TextureViewDesc& desc) override;
        ~VKTexture() override;
        Ref<CacaoTextureView> GetDefaultView() override;
        vk::Image& GetHandle() { return m_image; }
        void CreateDefaultViewIfNeeded() override;
    };
}
#endif

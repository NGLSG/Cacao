#ifndef CACAO_VKLEGACYRENDERPASS_H
#define CACAO_VKLEGACYRENDERPASS_H

#include <vulkan/vulkan.hpp>
#include <vector>

namespace Cacao
{
    struct VKLegacyRenderPassDesc
    {
        std::vector<vk::Format> colorFormats;
        std::vector<vk::AttachmentLoadOp> colorLoadOps;
        std::vector<vk::AttachmentStoreOp> colorStoreOps;
        vk::Format depthStencilFormat = vk::Format::eUndefined;
        vk::AttachmentLoadOp depthLoadOp = vk::AttachmentLoadOp::eDontCare;
        vk::AttachmentStoreOp depthStoreOp = vk::AttachmentStoreOp::eDontCare;
        vk::AttachmentLoadOp stencilLoadOp = vk::AttachmentLoadOp::eDontCare;
        vk::AttachmentStoreOp stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
        vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
    };

    vk::RenderPass CreateVKLegacyRenderPass(vk::Device device,
                                            const VKLegacyRenderPassDesc& desc);
}

#endif

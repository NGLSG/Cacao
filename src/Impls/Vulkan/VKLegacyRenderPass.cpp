#include "Impls/Vulkan/VKLegacyRenderPass.h"
#include <stdexcept>

namespace Cacao
{
    vk::RenderPass CreateVKLegacyRenderPass(vk::Device device,
                                            const VKLegacyRenderPassDesc& desc)
    {
        if (desc.colorLoadOps.size() != desc.colorFormats.size() ||
            desc.colorStoreOps.size() != desc.colorFormats.size())
            throw std::runtime_error("Legacy render pass color attachment counts differ");

        std::vector<vk::AttachmentDescription> attachments;
        std::vector<vk::AttachmentReference> colorReferences;
        colorReferences.reserve(desc.colorFormats.size());
        for (size_t i = 0; i < desc.colorFormats.size(); ++i)
        {
            vk::AttachmentReference reference{};
            if (desc.colorFormats[i] == vk::Format::eUndefined)
            {
                reference.attachment = VK_ATTACHMENT_UNUSED;
                reference.layout = vk::ImageLayout::eUndefined;
            }
            else
            {
                reference.attachment = static_cast<uint32_t>(attachments.size());
                reference.layout = vk::ImageLayout::eColorAttachmentOptimal;
                vk::AttachmentDescription attachment{};
                attachment.format = desc.colorFormats[i];
                attachment.samples = desc.samples;
                attachment.loadOp = desc.colorLoadOps[i];
                attachment.storeOp = desc.colorStoreOps[i];
                attachment.stencilLoadOp = vk::AttachmentLoadOp::eDontCare;
                attachment.stencilStoreOp = vk::AttachmentStoreOp::eDontCare;
                attachment.initialLayout = vk::ImageLayout::eColorAttachmentOptimal;
                attachment.finalLayout = vk::ImageLayout::eColorAttachmentOptimal;
                attachments.push_back(attachment);
            }
            colorReferences.push_back(reference);
        }

        vk::AttachmentReference depthReference{};
        if (desc.depthStencilFormat != vk::Format::eUndefined)
        {
            depthReference.attachment = static_cast<uint32_t>(attachments.size());
            depthReference.layout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
            vk::AttachmentDescription attachment{};
            attachment.format = desc.depthStencilFormat;
            attachment.samples = desc.samples;
            attachment.loadOp = desc.depthLoadOp;
            attachment.storeOp = desc.depthStoreOp;
            attachment.stencilLoadOp = desc.stencilLoadOp;
            attachment.stencilStoreOp = desc.stencilStoreOp;
            attachment.initialLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
            attachment.finalLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal;
            attachments.push_back(attachment);
        }

        vk::SubpassDescription subpass{};
        subpass.pipelineBindPoint = vk::PipelineBindPoint::eGraphics;
        subpass.colorAttachmentCount = static_cast<uint32_t>(colorReferences.size());
        subpass.pColorAttachments = colorReferences.data();
        if (desc.depthStencilFormat != vk::Format::eUndefined)
            subpass.pDepthStencilAttachment = &depthReference;

        vk::SubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput |
                                  vk::PipelineStageFlagBits::eEarlyFragmentTests;
        dependency.dstStageMask = dependency.srcStageMask;
        dependency.dstAccessMask = vk::AccessFlagBits::eColorAttachmentRead |
                                   vk::AccessFlagBits::eColorAttachmentWrite |
                                   vk::AccessFlagBits::eDepthStencilAttachmentRead |
                                   vk::AccessFlagBits::eDepthStencilAttachmentWrite;

        vk::RenderPassCreateInfo createInfo{};
        createInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
        createInfo.pAttachments = attachments.data();
        createInfo.subpassCount = 1;
        createInfo.pSubpasses = &subpass;
        createInfo.dependencyCount = 1;
        createInfo.pDependencies = &dependency;
        return device.createRenderPass(createInfo);
    }
}

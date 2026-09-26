#ifndef CACAO_VKPIPELINE_H
#define CACAO_VKPIPELINE_H
#include "Pipeline.h"
#include "VKPipelineCache.h"
#include <vulkan/vulkan.hpp>
namespace Cacao
{
    class VKDevice;
}
namespace Cacao
{
    class Device;
    class CACAO_API VKGraphicsPipeline final : public GraphicsPipeline
    {
        vk::Pipeline m_pipeline;
        vk::RenderPass m_legacyRenderPass;
        GraphicsPipelineCreateInfo m_pipelineInfo;
        Ref<VKDevice> m_device;
        std::vector<vk::PipelineShaderStageCreateInfo> m_shaderStages;
        std::vector<vk::VertexInputBindingDescription> m_vertexBindings;
        std::vector<vk::VertexInputAttributeDescription> m_vertexAttributes;
        std::vector<vk::PipelineColorBlendAttachmentState> m_colorBlendAttachments;
        std::vector<vk::SampleMask> m_sampleMask;
        std::vector<vk::Format> m_colorAttachmentFormats;
        std::vector<vk::DynamicState> m_dynamicStates;
    public:
        VKGraphicsPipeline(const Ref<Device>& device,
                           const GraphicsPipelineCreateInfo& createInfo);
        ~VKGraphicsPipeline() override;
        static Ref<VKGraphicsPipeline> Create(const Ref<Device>& device,
                                              const GraphicsPipelineCreateInfo& createInfo);
        Ref<PipelineLayout> GetLayout() const override;
        vk::Pipeline& GetHandle() { return m_pipeline; }
    };
    class CACAO_API VKComputePipeline : public ComputePipeline
    {
    public:
        VKComputePipeline(const Ref<Device>& device,
                          const ComputePipelineCreateInfo& createInfo);
        ~VKComputePipeline() override;
        static Ref<VKComputePipeline> Create(const Ref<Device>& device,
                                             const ComputePipelineCreateInfo& createInfo);
        Ref<PipelineLayout> GetLayout() const override;
        vk::Pipeline GetHandle() const { return m_pipeline; }
    private:
        vk::Pipeline m_pipeline;
        ComputePipelineCreateInfo m_pipelineInfo;
        Ref<VKDevice> m_device;
    };
}
#endif 

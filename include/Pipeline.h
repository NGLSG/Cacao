#ifndef CACAO_CACAOPIPELINE_H
#define CACAO_CACAOPIPELINE_H
#include "PipelineDefs.h"
#include "ShaderModule.h"
#include <memory>
#include <vector>
namespace Cacao
{
    class PipelineLayout;
    class PipelineCache; 
    /**
     * @brief 可序列化和合并的管线缓存。
     * @brief A serializable pipeline cache that can be merged with other caches.
     */
    class CACAO_API PipelineCache : public std::enable_shared_from_this<PipelineCache>
    {
    public:
        virtual ~PipelineCache() = default;
        /**
         * @brief 返回可序列化的管线缓存数据。
         * @brief Returns the serializable pipeline-cache data.
         */
        virtual std::vector<uint8_t> GetData() const = 0;
        /**
         * @brief 将其他管线缓存合并到此缓存。
         * @brief Merges other pipeline caches into this cache.
         */
        virtual void Merge(std::span<const Ref<PipelineCache>> srcCaches) = 0;
    };
    struct MultisampleState
    {
        uint32_t RasterizationSamples = 1; 
        bool SampleShadingEnable = false;
        float MinSampleShading = 0.0f;
        std::vector<uint32_t> SampleMask; 
        bool AlphaToCoverageEnable = false;
        bool AlphaToOneEnable = false;
    };
    struct GraphicsPipelineCreateInfo
    {
        std::vector<Ref<ShaderModule>> Shaders;
        std::vector<VertexInputBinding> VertexBindings;
        std::vector<VertexInputAttribute> VertexAttributes;
        InputAssemblyState InputAssembly;
        RasterizationState Rasterizer;
        DepthStencilState DepthStencil;
        ColorBlendState ColorBlend;
        MultisampleState Multisample; 
        std::vector<Format> ColorAttachmentFormats;
        Format DepthStencilFormat = Format::UNDEFINED;
        Ref<PipelineLayout> Layout;
        Ref<PipelineCache> Cache = nullptr;
    };
    /**
     * @brief 顶点到片段阶段的图形管线状态。
     * @brief Graphics pipeline state covering the vertex-to-fragment stages.
     */
    class CACAO_API GraphicsPipeline : public std::enable_shared_from_this<GraphicsPipeline>
    {
    public:
        virtual ~GraphicsPipeline() = default;
        /**
         * @brief 返回此管线使用的管线布局。
         * @brief Returns the pipeline layout used by this pipeline.
         */
        virtual Ref<PipelineLayout> GetLayout() const = 0;
    };
    struct ComputePipelineCreateInfo
    {
        Ref<ShaderModule> ComputeShader;
        Ref<PipelineLayout> Layout;
        Ref<PipelineCache> Cache = nullptr;
    };
    /**
     * @brief 计算着色器管线状态。
     * @brief Compute-shader pipeline state.
     */
    class CACAO_API ComputePipeline : public std::enable_shared_from_this<ComputePipeline>
    {
    public:
        virtual ~ComputePipeline() = default;
        /**
         * @brief 返回此管线使用的管线布局。
         * @brief Returns the pipeline layout used by this pipeline.
         */
        virtual Ref<PipelineLayout> GetLayout() const = 0;
    };

    struct RayTracingPipelineCreateInfo
    {
        std::vector<Ref<ShaderModule>> Shaders;
        uint32_t MaxRecursionDepth = 1;
        Ref<PipelineLayout> Layout;
        Ref<PipelineCache> Cache = nullptr;
    };

    /**
     * @brief 光追着色器库及最大递归深度。
     * @brief A ray-tracing shader library and its maximum recursion depth.
     */
    class CACAO_API RayTracingPipeline : public std::enable_shared_from_this<RayTracingPipeline>
    {
    public:
        virtual ~RayTracingPipeline() = default;
        /**
         * @brief 返回此管线使用的管线布局。
         * @brief Returns the pipeline layout used by this pipeline.
         */
        virtual Ref<PipelineLayout> GetLayout() const = 0;
    };
}
#endif 

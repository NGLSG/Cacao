#ifndef CACAO_CACAODEVICE_H
#define CACAO_CACAODEVICE_H
#include "ShaderModule.h"
namespace Cacao
{
    enum class DeviceFeature : uint32_t;
    class Synchronization;
}
namespace Cacao
{
    struct ComputePipelineCreateInfo;
    class ComputePipeline;
    struct QueryPoolCreateInfo;
    class QueryPool;
    class TimelineSemaphore;
    struct AccelerationStructureCreateInfo;
    class AccelerationStructure;
    struct RayTracingPipelineCreateInfo;
    class RayTracingPipeline;
    class ShaderBindingTable;
    struct GraphicsPipelineCreateInfo;
    struct GPUProfilerCreateInfo;
    class GPUProfiler;
    struct BindlessPoolCreateInfo;
    class BindlessDescriptorPool;
    struct SparseTextureCreateInfo;
    class SparseTexture;
    struct ShadingRateImageCreateInfo;
    class ShadingRateImage;
    class GraphicsPipeline;
    class PipelineCache;
    struct PipelineLayoutCreateInfo;
    class PipelineLayout;
    struct DescriptorPoolCreateInfo;
    class DescriptorPool;
    struct DescriptorSetLayoutCreateInfo;
    class DescriptorSetLayout;
    struct SamplerCreateInfo;
    class Sampler;
    struct BufferCreateInfo;
    class Buffer;
    struct TextureCreateInfo;
    class Texture;
    class CommandBufferEncoder;
    class Adapter;
    struct SwapchainCreateInfo;
    class Swapchain;
    class Queue;
    class Surface;
    enum class QueueType;
    struct QueueRequest
    {
        QueueType Type;
        uint32_t Count = 1;
        float Priority = 1.0f;
    };
    struct DeviceCreateInfo
    {
        std::vector<DeviceFeature> EnabledFeatures;
        std::vector<QueueRequest> QueueRequests;
        Ref<Surface> CompatibleSurface = nullptr;
        void* Next = nullptr;
    };
    enum class CommandBufferType
    {
        Primary,
        Secondary
    };
    /**
     * @brief 逻辑设备及资源工厂。
     * @brief Logical device and resource factory.
     * @details 可选功能在不支持的后端上返回空指针。
     * @details Optional features return null on backends that do not support them.
     */
    class CACAO_API Device : public std::enable_shared_from_this<Device>
    {
    public:
        virtual ~Device() = default;
        /**
         * @brief 按类型和索引返回设备队列。
         * @brief Returns a device queue by type and index.
         */
        virtual Ref<Queue> GetQueue(QueueType type, uint32_t index = 0) = 0;
        /**
         * @brief 创建交换链。
         * @brief Creates a swapchain.
         */
        virtual Ref<Swapchain> CreateSwapchain(const SwapchainCreateInfo& createInfo) = 0;
        /**
         * @brief 返回设备使用的全部队列族索引。
         * @brief Returns every queue-family index used by the device.
         */
        virtual std::vector<uint32_t> GetAllQueueFamilyIndices() const = 0;
        /**
         * @brief 返回创建此设备的物理适配器。
         * @brief Returns the physical adapter that created this device.
         */
        virtual Ref<Adapter> GetParentAdapter() const = 0;
        /**
         * @brief 创建主命令缓冲或次级命令缓冲。
         * @brief Creates a primary or secondary command buffer.
         */
        virtual Ref<CommandBufferEncoder> CreateCommandBufferEncoder(
            CommandBufferType type = CommandBufferType::Primary) = 0;
        /**
         * @brief 重置命令池中的全部命令缓冲。
         * @brief Resets every command buffer in the command pool.
         */
        virtual void ResetCommandPool() = 0;
        /**
         * @brief 将命令缓冲归还到池中以便复用。
         * @brief Returns a command buffer to the pool for reuse.
         */
        virtual void ReturnCommandBuffer(const Ref<CommandBufferEncoder>& encoder) = 0;
        /**
         * @brief 释放一个命令缓冲。
         * @brief Frees a command buffer.
         */
        virtual void FreeCommandBuffer(const Ref<CommandBufferEncoder>& encoder) = 0;
        /**
         * @brief 重置一个命令缓冲以便重新记录。
         * @brief Resets a command buffer so it can be recorded again.
         */
        virtual void ResetCommandBuffer(const Ref<CommandBufferEncoder>& encoder) = 0;
        /**
         * @brief 创建纹理。
         * @brief Creates a texture.
         */
        virtual Ref<Texture> CreateTexture(const TextureCreateInfo& createInfo) = 0;
        /**
         * @brief 创建缓冲区。
         * @brief Creates a buffer.
         */
        virtual Ref<Buffer> CreateBuffer(const BufferCreateInfo& createInfo) = 0;
        /**
         * @brief 创建采样器。
         * @brief Creates a sampler.
         */
        virtual Ref<Sampler> CreateSampler(const SamplerCreateInfo& createInfo) = 0;
        /**
         * @brief 创建描述符集布局。
         * @brief Creates a descriptor-set layout.
         */
        virtual Ref<DescriptorSetLayout> CreateDescriptorSetLayout(
            const DescriptorSetLayoutCreateInfo& info) = 0;
        /**
         * @brief 创建描述符池。
         * @brief Creates a descriptor pool.
         */
        virtual Ref<DescriptorPool> CreateDescriptorPool(
            const DescriptorPoolCreateInfo& info) = 0;
        /**
         * @brief 由已编译字节码创建着色器模块。
         * @brief Creates a shader module from compiled bytecode.
         */
        virtual Ref<ShaderModule> CreateShaderModule(const ShaderBlob& blob, const ShaderCreateInfo& info) =0;
        /**
         * @brief 创建管线布局。
         * @brief Creates a pipeline layout.
         */
        virtual Ref<PipelineLayout> CreatePipelineLayout(
            const PipelineLayoutCreateInfo& info) = 0;
        /**
         * @brief 创建管线缓存，可加载已有缓存数据。
         * @brief Creates a pipeline cache, optionally loading existing cache data.
         */
        virtual Ref<PipelineCache> CreatePipelineCache(
            std::span<const uint8_t> initialData = {}) = 0;
        /**
         * @brief 创建图形管线。
         * @brief Creates a graphics pipeline.
         */
        virtual Ref<GraphicsPipeline> CreateGraphicsPipeline(
            const GraphicsPipelineCreateInfo& info) = 0;
        /**
         * @brief 创建计算管线。
         * @brief Creates a compute pipeline.
         */
        virtual Ref<ComputePipeline> CreateComputePipeline(
            const ComputePipelineCreateInfo& info) = 0;
        /**
         * @brief 创建指定并行帧数的同步对象。
         * @brief Creates synchronization for the requested number of frames in flight.
         */
        virtual Ref<Synchronization> CreateSynchronization(uint32_t maxFramesInFlight) = 0;

        /**
         * @brief 创建查询池；后端不支持时返回空指针。
         * @brief Creates a query pool, or returns null when the backend does not support it.
         */
        virtual Ref<QueryPool> CreateQueryPool(const QueryPoolCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建时间线信号量；后端不支持时返回空指针。
         * @brief Creates a timeline semaphore, or returns null when the backend does not support it.
         */
        virtual Ref<TimelineSemaphore> CreateTimelineSemaphore(uint64_t initialValue = 0) { return nullptr; }

        /**
         * @brief 创建加速结构；后端不支持时返回空指针。
         * @brief Creates an acceleration structure, or returns null when the backend does not support it.
         */
        virtual Ref<AccelerationStructure> CreateAccelerationStructure(const AccelerationStructureCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建光追管线；后端不支持时返回空指针。
         * @brief Creates a ray-tracing pipeline, or returns null when the backend does not support it.
         */
        virtual Ref<RayTracingPipeline> CreateRayTracingPipeline(const RayTracingPipelineCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建着色器绑定表；后端不支持时返回空指针。
         * @brief Creates a shader binding table, or returns null when the backend does not support it.
         */
        virtual Ref<ShaderBindingTable> CreateShaderBindingTable(const Ref<RayTracingPipeline>& pipeline,
            uint32_t rayGenCount = 1, uint32_t missCount = 1,
            uint32_t hitGroupCount = 1, uint32_t callableCount = 0) { return nullptr; }
        /**
         * @brief 创建 GPU 分析器；后端不支持时返回空指针。
         * @brief Creates a GPU profiler, or returns null when the backend does not support it.
         */
        virtual Ref<GPUProfiler> CreateGPUProfiler(const GPUProfilerCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建无绑定描述符池；后端不支持时返回空指针。
         * @brief Creates a bindless descriptor pool, or returns null when the backend does not support it.
         */
        virtual Ref<BindlessDescriptorPool> CreateBindlessDescriptorPool(
            const BindlessPoolCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建稀疏纹理；后端不支持时返回空指针。
         * @brief Creates a sparse texture, or returns null when the backend does not support it.
         */
        virtual Ref<SparseTexture> CreateSparseTexture(const SparseTextureCreateInfo& info) { return nullptr; }
        /**
         * @brief 创建着色率图像；后端不支持时返回空指针。
         * @brief Creates a shading-rate image, or returns null when the backend does not support it.
         */
        virtual Ref<ShadingRateImage> CreateShadingRateImage(
            const ShadingRateImageCreateInfo& info) { return nullptr; }

        /**
         * @brief 校验图形管线创建参数是否有效。
         * @brief Validates the graphics-pipeline creation parameters.
         */
        bool ValidateGraphicsPipeline(const GraphicsPipelineCreateInfo& info) const;
        /**
         * @brief 校验描述符集布局创建参数是否有效。
         * @brief Validates the descriptor-set-layout creation parameters.
         */
        bool ValidateDescriptorSetLayout(const DescriptorSetLayoutCreateInfo& info) const;
    };
}
#endif

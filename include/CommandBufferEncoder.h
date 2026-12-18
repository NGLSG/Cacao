#ifndef CACAO_CACAOCOMMANDBUFFERENCODER_H
#define CACAO_CACAOCOMMANDBUFFERENCODER_H
#include "Barrier.h"
#include "VariableRateShading.h"
#include <functional>

namespace Cacao
{
    class Buffer;
    class Texture;
    class GraphicsPipeline;
    class ComputePipeline;
    class DescriptorSet;
    class QueryPool;
    class AccelerationStructure;
    class RayTracingPipeline;
    struct CMemoryBarrier;

    enum class ImageTransition : uint8_t
    {
        UndefinedToColorAttachment,
        UndefinedToDepthAttachment,
        UndefinedToTransferDst,
        UndefinedToShaderRead,
        UndefinedToGeneral,
        ColorAttachmentToPresent,
        ColorAttachmentToShaderRead,
        ColorAttachmentToTransferSrc,
        DepthAttachmentToShaderRead,
        TransferDstToShaderRead,
        TransferDstToColorAttachment,
        TransferSrcToShaderRead,
        ShaderReadToColorAttachment,
        ShaderReadToTransferSrc,
        ShaderReadToTransferDst,
        ShaderReadToGeneral,
        PresentToColorAttachment,
        GeneralToShaderRead,
        GeneralToColorAttachment,
        GeneralToTransferDst,
        Count
    };

    enum class BufferTransition : uint8_t
    {
        HostWriteToVertexRead,
        HostWriteToIndexRead,
        HostWriteToUniformRead,
        HostWriteToShaderRead,
        HostWriteToIndirectRead,
        HostWriteToTransferSrc,
        TransferDstToVertexRead,
        TransferDstToIndexRead,
        TransferDstToUniformRead,
        TransferDstToShaderRead,
        ShaderWriteToShaderRead,
        ShaderWriteToHostRead,
        ShaderWriteToTransferSrc,
        ComputeWriteToVertexRead,
        ComputeWriteToIndirectRead,
        Count
    };

    enum class MemoryTransition : uint8_t
    {
        ComputeWriteToComputeRead,
        ComputeWriteToGraphicsRead,
        GraphicsWriteToComputeRead,
        TransferWriteToShaderRead,
        ShaderWriteToTransferRead,
        AllWriteToAllRead,
        Count
    };

    struct Viewport
    {
        float X;
        float Y;
        float Width;
        float Height;
        float MinDepth = 0.0f;
        float MaxDepth = 1.0f;
    };

    struct Rect2D
    {
        int32_t OffsetX;
        int32_t OffsetY;
        uint32_t Width;
        uint32_t Height;
    };

    struct ClearValue
    {
        union
        {
            float Color[4];

            struct
            {
                float Depth;
                uint32_t Stencil;
            } DepthStencil;
        };

        /**
         * @brief 创建浮点颜色清除值。
         * @brief Creates a floating-point color clear value.
         */
        static ClearValue ColorFloat(float r, float g, float b, float a)
        {
            ClearValue v;
            v.Color[0] = r;
            v.Color[1] = g;
            v.Color[2] = b;
            v.Color[3] = a;
            return v;
        }

        /**
         * @brief 创建深度和模板清除值。
         * @brief Creates a depth and stencil clear value.
         */
        static ClearValue DepthStencilValue(float d, uint32_t s)
        {
            ClearValue v;
            v.DepthStencil.Depth = d;
            v.DepthStencil.Stencil = s;
            return v;
        }
    };

    struct ClearDepthStencilValue
    {
        float Depth;
        uint32_t Stencil;
    };

    enum class IndexType
    {
        UInt16,
        UInt32
    };

    struct ImageSubresourceLayers
    {
        ImageAspectFlags AspectMask = ImageAspectFlags::Color;
        uint32_t MipLevel = 0;
        uint32_t BaseArrayLayer = 0;
        uint32_t LayerCount = 1;
    };

    struct BufferImageCopy
    {
        uint64_t BufferOffset = 0;
        uint32_t BufferRowLength = 0;
        uint32_t BufferImageHeight = 0;
        ImageSubresourceLayers ImageSubresource;
        int32_t ImageOffsetX = 0;
        int32_t ImageOffsetY = 0;
        int32_t ImageOffsetZ = 0;
        uint32_t ImageExtentWidth = 0;
        uint32_t ImageExtentHeight = 0;
        uint32_t ImageExtentDepth = 1;
    };

    enum class AttachmentLoadOp
    {
        Load,
        Clear,
        DontCare
    };

    enum class AttachmentStoreOp
    {
        Store,
        DontCare
    };

    struct RenderingAttachmentInfo
    {
        Ref<Cacao::Texture> Texture;
        AttachmentLoadOp LoadOp = AttachmentLoadOp::Clear;
        AttachmentStoreOp StoreOp = AttachmentStoreOp::Store;
        Cacao::ClearValue ClearValue = {0.0f, 0.0f, 0.0f, 1.0f};
        ClearDepthStencilValue ClearDepthStencil = {1.0f, 0};
    };

    struct RenderingInfo
    {
        Rect2D RenderArea;
        std::vector<RenderingAttachmentInfo> ColorAttachments;
        Ref<RenderingAttachmentInfo> DepthAttachment = nullptr;
        Ref<RenderingAttachmentInfo> StencilAttachment = nullptr;
        uint32_t LayerCount = 1;
    };

    struct CommandBufferInheritanceInfo
    {
        const RenderingInfo* pRenderingInfo = nullptr;
        bool OcclusionQueryEnable = false;
        bool PipelineStatistics = false;
    };

    struct CommandBufferBeginInfo
    {
        bool OneTimeSubmit = true;
        bool SimultaneousUse = false;
        const CommandBufferInheritanceInfo* InheritanceInfo = nullptr;
    };

    enum class CommandBufferType;

    /**
     * @brief 记录渲染、计算、传输、查询和光追命令的命令缓冲区。
     * @brief Records rendering, compute, transfer, query, and ray-tracing commands.
     */
    class CACAO_API CommandBufferEncoder : public std::enable_shared_from_this<CommandBufferEncoder>
    {
    public:
        /**
         * @brief 释放此命令缓冲。
         * @brief Frees this command buffer.
         */
        virtual void Free() =0;
        /**
         * @brief 重置此命令缓冲以便重新记录。
         * @brief Resets this command buffer so it can be recorded again.
         */
        virtual void Reset() =0;
        /**
         * @brief 将此命令缓冲归还到命令池。
         * @brief Returns this command buffer to the command pool.
         */
        virtual void ReturnToPool() =0;
        /**
         * @brief 开始记录命令。
         * @brief Begins command recording.
         */
        virtual void Begin(const CommandBufferBeginInfo& info = CommandBufferBeginInfo()) = 0;
        /**
         * @brief 结束命令记录。
         * @brief Ends command recording.
         */
        virtual void End() = 0;
        /**
         * @brief 开始动态渲染通道。
         * @brief Begins a dynamic rendering pass.
         */
        virtual void BeginRendering(const RenderingInfo& info) = 0;
        /**
         * @brief 结束当前动态渲染通道。
         * @brief Ends the current dynamic rendering pass.
         */
        virtual void EndRendering() = 0;
        /**
         * @brief 绑定图形管线。
         * @brief Binds a graphics pipeline.
         */
        virtual void BindGraphicsPipeline(const Ref<GraphicsPipeline>& pipeline) = 0;
        /**
         * @brief 绑定计算管线。
         * @brief Binds a compute pipeline.
         */
        virtual void BindComputePipeline(const Ref<ComputePipeline>& pipeline) = 0;
        /**
         * @brief 设置视口。
         * @brief Sets the viewport.
         */
        virtual void SetViewport(const Viewport& viewport) = 0;
        /**
         * @brief 设置裁剪矩形。
         * @brief Sets the scissor rectangle.
         */
        virtual void SetScissor(const Rect2D& scissor) = 0;
        /**
         * @brief 绑定一个顶点缓冲。
         * @brief Binds one vertex buffer.
         */
        virtual void BindVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer,
                                      uint64_t offset = 0) = 0;
        /**
         * @brief 绑定索引缓冲并指定索引类型。
         * @brief Binds an index buffer and specifies the index type.
         */
        virtual void BindIndexBuffer(const Ref<Buffer>& buffer, uint64_t offset,
                                     IndexType indexType) = 0;
        /**
         * @brief 为图形管线绑定一组描述符集。
         * @brief Binds descriptor sets for a graphics pipeline.
         */
        virtual void BindDescriptorSets(
            const Ref<GraphicsPipeline>& pipeline,
            uint32_t firstSet,
            std::span<const Ref<DescriptorSet>> descriptorSets) = 0;
        /**
         * @brief 为图形管线写入推送常量。
         * @brief Writes push constants for a graphics pipeline.
         */
        virtual void PushConstants(
            const Ref<GraphicsPipeline>& pipeline,
            ShaderStage stageFlags,
            uint32_t offset,
            uint32_t size,
            const void* data) = 0;
        /**
         * @brief 记录一次非索引绘制。
         * @brief Records one non-indexed draw.
         */
        virtual void Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex,
                          uint32_t firstInstance) = 0;
        /**
         * @brief 记录一次索引绘制。
         * @brief Records one indexed draw.
         */
        virtual void DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset,
                                 uint32_t firstInstance) = 0;
        /**
         * @brief 按三维工作组数量调度计算着色器。
         * @brief Dispatches a compute shader with a three-dimensional workgroup count.
         */
        virtual void Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ) = 0;
        /**
         * @brief 为计算管线绑定一组描述符集。
         * @brief Binds descriptor sets for a compute pipeline.
         */
        virtual void BindComputeDescriptorSets(
            const Ref<ComputePipeline>& pipeline,
            uint32_t firstSet,
            std::span<const Ref<DescriptorSet>> descriptorSets) = 0;
        /**
         * @brief 为计算管线写入推送常量。
         * @brief Writes push constants for a compute pipeline.
         */
        virtual void ComputePushConstants(
            const Ref<ComputePipeline>& pipeline,
            ShaderStage stageFlags,
            uint32_t offset,
            uint32_t size,
            const void* data) = 0;
        /**
         * @brief 记录包含全局、缓冲和纹理屏障的管线屏障。
         * @brief Records a pipeline barrier containing global, buffer, and texture barriers.
         */
        virtual void PipelineBarrier(
            PipelineStage srcStage,
            PipelineStage dstStage,
            std::span<const CMemoryBarrier> globalBarriers,
            std::span<const BufferBarrier> bufferBarriers,
            std::span<const TextureBarrier> textureBarriers
        ) = 0;
        /**
         * @brief 记录只包含纹理屏障的管线屏障。
         * @brief Records a pipeline barrier containing only texture barriers.
         */
        virtual void PipelineBarrier(
            PipelineStage srcStage,
            PipelineStage dstStage,
            std::span<const TextureBarrier> textureBarriers
        );
        /**
         * @brief 记录只包含缓冲屏障的管线屏障。
         * @brief Records a pipeline barrier containing only buffer barriers.
         */
        virtual void PipelineBarrier(
            PipelineStage srcStage,
            PipelineStage dstStage,
            std::span<const BufferBarrier> bufferBarriers
        );
        /**
         * @brief 按预定义转换切换图像布局和访问。
         * @brief Transitions an image layout and access using a predefined transition.
         */
        virtual void TransitionImage(
            const Ref<Texture>& texture,
            ImageTransition transition,
            const ImageSubresourceRange& range = {0, 1, 0, 1, ImageAspectFlags::Color}
        ) = 0;
        /**
         * @brief 按预定义转换切换缓冲访问。
         * @brief Transitions buffer access using a predefined transition.
         */
        virtual void TransitionBuffer(
            const Ref<Buffer>& buffer,
            BufferTransition transition,
            uint64_t offset = 0,
            uint64_t size = UINT64_MAX
        ) = 0;
        /**
         * @brief 记录一次预定义的内存访问屏障。
         * @brief Records a predefined memory-access barrier.
         */
        virtual void MemoryBarrierFast(MemoryTransition transition) = 0;
        /**
         * @brief 在记录过程中执行访问原生命令缓冲的回调。
         * @brief Executes a callback that accesses the native command buffer during recording.
         */
        virtual void ExecuteNative(const std::function<void(void* nativeCommandBuffer)>& func) = 0;
        /**
         * @brief 返回后端原生命令缓冲句柄。
         * @brief Returns the backend-native command-buffer handle.
         */
        virtual void* GetNativeHandle() = 0;
        /**
         * @brief 复制整张二维纹理。
         * @brief Copies an entire 2D texture.
         */
        virtual void CopyTexture2D(
            const Ref<Texture>& src,
            const Ref<Texture>& dst) = 0;
        /**
         * @brief 按区域将缓冲数据复制到图像。
         * @brief Copies buffer data into an image using the specified regions.
         */
        virtual void CopyBufferToImage(
            const Ref<Buffer>& srcBuffer,
            const Ref<Texture>& dstImage,
            ImageLayout dstImageLayout,
            std::span<const BufferImageCopy> regions) = 0;
        virtual ~CommandBufferEncoder() = default;
        /**
         * @brief 返回命令缓冲是主缓冲还是次级缓冲。
         * @brief Returns whether this command buffer is primary or secondary.
         */
        virtual CommandBufferType GetCommandBufferType() const =0;
        /**
         * @brief 在两个缓冲之间复制一段数据。
         * @brief Copies a range of data between two buffers.
         */
        virtual void CopyBuffer(const Ref<Buffer>& srcBuffer,
                                const Ref<Buffer>& dstBuffer,
                                uint64_t srcOffset,
                                uint64_t dstOffset,
                                uint64_t size)=0;

        /**
         * @brief 将多重采样纹理解析到单采样纹理。
         * @brief Resolves a multisampled texture into a single-sampled texture.
         */
        virtual void ResolveTexture(
            const Ref<Texture>& srcTexture,
            const Ref<Texture>& dstTexture,
            const ImageSubresourceLayers& srcSubresource = {},
            const ImageSubresourceLayers& dstSubresource = {}) = 0;

        /**
         * @brief 按缓冲中的参数记录非索引间接绘制。
         * @brief Records non-indexed indirect draws using parameters stored in a buffer.
         */
        virtual void DrawIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                  uint32_t drawCount, uint32_t stride) = 0;
        /**
         * @brief 按缓冲中的参数记录索引间接绘制。
         * @brief Records indexed indirect draws using parameters stored in a buffer.
         */
        virtual void DrawIndexedIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                         uint32_t drawCount, uint32_t stride) = 0;
        /**
         * @brief 按缓冲中的参数间接调度计算着色器。
         * @brief Indirectly dispatches a compute shader using parameters stored in a buffer.
         */
        virtual void DispatchIndirect(const Ref<Buffer>& argBuffer, uint64_t offset) = 0;

        /**
         * @brief 记录绘制次数由另一个缓冲决定的非索引间接绘制。
         * @brief Records non-indexed indirect draws whose draw count comes from another buffer.
         */
        virtual void DrawIndirectCount(const Ref<Buffer>& argBuffer, uint64_t offset,
                                       const Ref<Buffer>& countBuffer, uint64_t countOffset,
                                       uint32_t maxDrawCount, uint32_t stride) {}
        /**
         * @brief 记录绘制次数由另一个缓冲决定的索引间接绘制。
         * @brief Records indexed indirect draws whose draw count comes from another buffer.
         */
        virtual void DrawIndexedIndirectCount(const Ref<Buffer>& argBuffer, uint64_t offset,
                                              const Ref<Buffer>& countBuffer, uint64_t countOffset,
                                              uint32_t maxDrawCount, uint32_t stride) {}
        /**
         * @brief 按工作组数量调度网格着色器。
         * @brief Dispatches a mesh shader with the specified workgroup count.
         */
        virtual void DispatchMesh(uint32_t groupCountX, uint32_t groupCountY = 1, uint32_t groupCountZ = 1) {}

        /**
         * @brief 开始一个带颜色的调试标签区域。
         * @brief Begins a colored debug-label region.
         */
        virtual void BeginDebugLabel(const std::string& name,
                                     float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f) {}
        /**
         * @brief 结束最近开始的调试标签区域。
         * @brief Ends the most recently started debug-label region.
         */
        virtual void EndDebugLabel() {}
        /**
         * @brief 插入一个不跨区域的调试标签。
         * @brief Inserts a debug label that does not span a region.
         */
        virtual void InsertDebugLabel(const std::string& name,
                                      float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f) {}

        /**
         * @brief 开始一次查询。
         * @brief Begins one query.
         */
        virtual void BeginQuery(const Ref<QueryPool>& pool, uint32_t queryIndex) = 0;
        /**
         * @brief 结束一次查询。
         * @brief Ends one query.
         */
        virtual void EndQuery(const Ref<QueryPool>& pool, uint32_t queryIndex) = 0;
        /**
         * @brief 向查询池写入一个时间戳。
         * @brief Writes one timestamp into a query pool.
         */
        virtual void WriteTimestamp(const Ref<QueryPool>& pool, uint32_t queryIndex) = 0;
        /**
         * @brief 重置查询池中的一段查询槽。
         * @brief Resets a range of query slots in a query pool.
         */
        virtual void ResetQueryPool(const Ref<QueryPool>& pool, uint32_t first, uint32_t count) = 0;
        /**
         * @brief 绑定稀疏纹理并提交其待处理图块映射。
         * @brief Binds a sparse texture and submits its pending tile mappings.
         */
        virtual void BindSparseTexture(const Ref<class SparseTexture>& texture) {}
        /**
         * @brief 绑定当前渲染使用的着色率图像。
         * @brief Binds the shading-rate image used by the current rendering.
         */
        virtual void SetShadingRateImage(const Ref<class ShadingRateImage>& image) {}
        /**
         * @brief 设置管线和基元着色率的组合方式。
         * @brief Sets how pipeline and primitive shading rates are combined.
         */
        virtual void SetShadingRateCombiners(ShadingRateCombiner pipeline, ShadingRateCombiner primitive) {}

        /**
         * @brief 使用着色器绑定表记录光线追踪。
         * @brief Records ray tracing using a shader binding table.
         */
        virtual void TraceRays(const Ref<class ShaderBindingTable>& sbt,
                               uint32_t width, uint32_t height, uint32_t depth = 1) {}
        /**
         * @brief 记录加速结构构建命令。
         * @brief Records an acceleration-structure build command.
         */
        virtual void BuildAccelerationStructure(const Ref<AccelerationStructure>& accelStruct) {}
        /**
         * @brief 绑定光追管线。
         * @brief Binds a ray-tracing pipeline.
         */
        virtual void BindRayTracingPipeline(const Ref<RayTracingPipeline>& pipeline) {}
        /**
         * @brief 为光追管线绑定一组描述符集。
         * @brief Binds descriptor sets for a ray-tracing pipeline.
         */
        virtual void BindRayTracingDescriptorSets(
            const Ref<RayTracingPipeline>& pipeline, uint32_t firstSet,
            std::span<const Ref<DescriptorSet>> descriptorSets) {}
    };
}
#endif

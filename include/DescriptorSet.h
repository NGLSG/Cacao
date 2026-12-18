#ifndef CACAO_CACAODESCRIPTORSET_H
#define CACAO_CACAODESCRIPTORSET_H
#include "Barrier.h"

namespace Cacao
{
    enum class DescriptorType;
    class CacaoTextureView;
    class Sampler;
    class Texture;
    class Buffer;
    class DescriptorSetLayout;
    class DescriptorPool;

    struct BufferWriteInfo
    {
        uint32_t Binding = 0;
        Ref<Cacao::Buffer> Buffer = nullptr;
        uint64_t Offset = 0;
        uint64_t Stride = 0;
        uint64_t Size = UINT64_MAX;
        DescriptorType Type;
        uint32_t ArrayElement = 0;
    };

    struct TextureWriteInfo
    {
        uint32_t Binding = 0;
        Ref<CacaoTextureView> TextureView = nullptr;
        ResourceState Layout = ResourceState::ShaderRead;
        DescriptorType Type;
        Ref<Cacao::Sampler> Sampler = nullptr;
        uint32_t ArrayElement = 0;
    };

    struct SamplerWriteInfo
    {
        uint32_t Binding = 0;
        Ref<Cacao::Sampler> Sampler = nullptr;
        uint32_t ArrayElement = 0;
    };

    struct AccelerationStructureWriteInfo
    {
        uint32_t Binding = 0;
        const void* AccelerationStructureHandle = nullptr;
        DescriptorType Type;
    };

    struct BufferWriteInfos
    {
        uint32_t Binding = 0;
        std::vector<Ref<Buffer>> Buffers;
        std::vector<uint64_t> Offsets;
        std::vector<uint64_t> Strides;
        std::vector<uint64_t> Sizes;
        DescriptorType Type;
        uint32_t ArrayElement = 0;
    };

    struct TextureWriteInfos
    {
        uint32_t Binding = 0;
        std::vector<Ref<CacaoTextureView>> TextureViews;
        std::vector<ResourceState> Layouts;
        DescriptorType Type;
        std::vector<Ref<Sampler>> Samplers;
        uint32_t ArrayElement = 0;
    };

    struct SamplerWriteInfos
    {
        uint32_t Binding = 0;
        std::vector<Ref<Sampler>> Samplers;
        uint32_t ArrayElement = 0;
    };

    struct AccelerationStructureWriteInfos
    {
        uint32_t Binding = 0;
        std::vector<const void*> AccelerationStructureHandles;
        DescriptorType Type;
        uint32_t ArrayElement = 0;
    };

    /**
     * @brief 可写入资源的描述符集。
     * @brief A descriptor set that records resource writes.
     */
    class CACAO_API DescriptorSet : public std::enable_shared_from_this<DescriptorSet>
    {
    public:
        virtual ~DescriptorSet() = default;
        /**
         * @brief 记录一个缓冲写入。
         * @brief Records one buffer write.
         */
        virtual void WriteBuffer(const BufferWriteInfo& info) = 0;
        /**
         * @brief 记录一组连续的缓冲写入。
         * @brief Records a contiguous group of buffer writes.
         */
        virtual void WriteBuffers(const BufferWriteInfos& infos) =0;
        /**
         * @brief 记录一个纹理写入。
         * @brief Records one texture write.
         */
        virtual void WriteTexture(const TextureWriteInfo& info) = 0;
        /**
         * @brief 记录一组连续的纹理写入。
         * @brief Records a contiguous group of texture writes.
         */
        virtual void WriteTextures(const TextureWriteInfos& infos) = 0;
        /**
         * @brief 记录一个采样器写入。
         * @brief Records one sampler write.
         */
        virtual void WriteSampler(const SamplerWriteInfo& info) = 0;
        /**
         * @brief 记录一组连续的采样器写入。
         * @brief Records a contiguous group of sampler writes.
         */
        virtual void WriteSamplers(const SamplerWriteInfos& infos) = 0;
        /**
         * @brief 记录一个加速结构写入。
         * @brief Records one acceleration-structure write.
         */
        virtual void WriteAccelerationStructure(const AccelerationStructureWriteInfo& info) = 0;
        /**
         * @brief 记录一组连续的加速结构写入。
         * @brief Records a contiguous group of acceleration-structure writes.
         */
        virtual void WriteAccelerationStructures(const AccelerationStructureWriteInfos& infos) =0;
        /**
         * @brief 将已记录的写入提交到后端描述符集。
         * @brief Submits the recorded writes to the backend descriptor set.
         */
        virtual void Update() = 0;
    };

    using BindingGroup = DescriptorSet;
}
#endif

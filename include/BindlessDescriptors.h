#ifndef CACAO_BINDLESS_DESCRIPTORS_H
#define CACAO_BINDLESS_DESCRIPTORS_H
#include "Core.h"
#include "Buffer.h"
#include "Texture.h"
#include "Sampler.h"
#include <memory>

namespace Cacao
{
    struct BindlessPoolCreateInfo
    {
        uint32_t MaxTextures = 1024;
        uint32_t MaxBuffers = 1024;
        uint32_t MaxSamplers = 256;
    };

    /**
     * @brief 动态纹理、缓冲和采样器索引池。
     * @brief A pool of dynamically indexed textures, buffers, and samplers.
     * @details 仅 Vulkan 与 D3D12 实现。
     * @details Implemented only by Vulkan and D3D12.
     */
    class CACAO_API BindlessDescriptorPool
    {
    public:
        virtual ~BindlessDescriptorPool() = default;
        /**
         * @brief 添加纹理视图并返回其着色器索引。
         * @brief Adds a texture view and returns its shader index.
         */
        virtual uint32_t AddTexture(const Ref<CacaoTextureView>& view) = 0;
        /**
         * @brief 添加缓冲范围并返回其着色器索引。
         * @brief Adds a buffer range and returns its shader index.
         */
        virtual uint32_t AddBuffer(const Ref<Buffer>& buffer, uint64_t offset = 0, uint64_t size = UINT64_MAX) = 0;
        /**
         * @brief 添加采样器并返回其着色器索引。
         * @brief Adds a sampler and returns its shader index.
         */
        virtual uint32_t AddSampler(const Ref<Sampler>& sampler) = 0;
        /**
         * @brief 释放一个纹理索引。
         * @brief Releases a texture index.
         */
        virtual void RemoveTexture(uint32_t index) = 0;
        /**
         * @brief 释放一个缓冲索引。
         * @brief Releases a buffer index.
         */
        virtual void RemoveBuffer(uint32_t index) = 0;
        /**
         * @brief 释放一个采样器索引。
         * @brief Releases a sampler index.
         */
        virtual void RemoveSampler(uint32_t index) = 0;
        /**
         * @brief 提交自上次更新以来的描述符修改。
         * @brief Submits descriptor changes made since the previous update.
         */
        virtual void Update() = 0;
    };
}

#endif

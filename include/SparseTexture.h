#ifndef CACAO_SPARSE_TEXTURE_H
#define CACAO_SPARSE_TEXTURE_H
#include "Core.h"
#include "Texture.h"
#include <memory>
#include <vector>

namespace Cacao
{
    struct TileRegion
    {
        uint32_t X = 0, Y = 0, Z = 0;
        uint32_t Width = 1, Height = 1, Depth = 1;
        uint32_t MipLevel = 0;
        uint32_t ArrayLayer = 0;
    };

    struct SparseTextureCreateInfo
    {
        uint32_t Width = 0;
        uint32_t Height = 0;
        uint32_t Depth = 1;
        uint32_t MipLevels = 1;
        uint32_t ArrayLayers = 1;
        Format TexFormat = Format::RGBA8_UNORM;
        TextureUsageFlags Usage = TextureUsageFlags::Sampled;
    };

    struct TileMapping
    {
        TileRegion Region;
        uint64_t MemoryOffset = 0;
        bool Mapped = true;
    };

    /**
     * @brief 按图块映射显存的稀疏纹理。
     * @brief A sparse texture whose tiles are mapped to GPU memory.
     * @details 仅 Vulkan 与 D3D12 实现。
     * @details Implemented only by Vulkan and D3D12.
     */
    class CACAO_API SparseTexture
    {
    public:
        virtual ~SparseTexture() = default;
        /**
         * @brief 返回可供普通纹理接口使用的纹理对象。
         * @brief Returns the texture object usable through the normal texture interface.
         */
        virtual Ref<Texture> GetTexture() const = 0;
        /**
         * @brief 返回单个图块的宽度。
         * @brief Returns the width of one tile.
         */
        virtual uint32_t GetTileWidth() const = 0;
        /**
         * @brief 返回单个图块的高度。
         * @brief Returns the height of one tile.
         */
        virtual uint32_t GetTileHeight() const = 0;
        /**
         * @brief 记录待提交的图块映射或解除映射。
         * @brief Records tile mappings or unmappings to be submitted.
         */
        virtual void UpdateTileMappings(const std::vector<TileMapping>& mappings) = 0;
        /**
         * @brief 返回单个图块占用的显存字节数。
         * @brief Returns the GPU-memory size occupied by one tile.
         */
        virtual uint64_t GetTileMemorySize() const = 0;
    };
}

#endif

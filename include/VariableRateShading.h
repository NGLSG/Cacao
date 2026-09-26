#ifndef CACAO_VARIABLE_RATE_SHADING_H
#define CACAO_VARIABLE_RATE_SHADING_H
#include "Core.h"
#include "Texture.h"
#include <memory>

namespace Cacao
{
    enum class ShadingRate : uint8_t
    {
        Rate1x1 = 0,
        Rate1x2 = 1,
        Rate2x1 = 4,
        Rate2x2 = 5,
        Rate2x4 = 6,
        Rate4x2 = 9,
        Rate4x4 = 10
    };

    enum class ShadingRateCombiner : uint8_t
    {
        Passthrough,
        Override,
        Min,
        Max,
        Sum
    };

    struct ShadingRateImageCreateInfo
    {
        uint32_t Width = 0;
        uint32_t Height = 0;
        uint32_t TileSize = 16;
    };

    /**
     * @brief 每图块片段着色率图像。
     * @brief A per-tile fragment shading-rate image.
     * @details 仅 Vulkan 与 D3D12 实现。
     * @details Implemented only by Vulkan and D3D12.
     */
    class CACAO_API ShadingRateImage
    {
    public:
        virtual ~ShadingRateImage() = default;
        /**
         * @brief 返回保存着色率数据的纹理。
         * @brief Returns the texture containing the shading-rate data.
         */
        virtual Ref<Texture> GetTexture() const = 0;
        /**
         * @brief 返回每个着色率纹素覆盖的像素尺寸。
         * @brief Returns the pixel size covered by each shading-rate texel.
         */
        virtual uint32_t GetTileSize() const = 0;
        /**
         * @brief 设置一个图块的着色率。
         * @brief Sets the shading rate of one tile.
         */
        virtual void SetRate(uint32_t tileX, uint32_t tileY, ShadingRate rate) = 0;
        /**
         * @brief 将 CPU 侧着色率数据标记为待上传。
         * @brief Marks the CPU-side shading-rate data as pending upload.
         */
        virtual void Upload() = 0;
    };
}

#endif

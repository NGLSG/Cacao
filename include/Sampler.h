#ifndef CACAO_CACAOSAMPLER_H
#define CACAO_CACAOSAMPLER_H
#include "PipelineDefs.h"
namespace Cacao
{
    enum class Filter
    {
        Nearest,
        Linear
    };
    enum class SamplerMipmapMode
    {
        Nearest,
        Linear
    };
    enum class SamplerAddressMode
    {
        Repeat,
        MirroredRepeat,
        ClampToEdge,
        ClampToBorder,
        MirrorClampToEdge
    };
    enum class BorderColor
    {
        FloatTransparentBlack,
        IntTransparentBlack,
        FloatOpaqueBlack,
        IntOpaqueBlack,
        FloatOpaqueWhite,
        IntOpaqueWhite
    };
    struct SamplerCreateInfo
    {
        Filter MagFilter = Filter::Linear;
        Filter MinFilter = Filter::Linear;
        SamplerMipmapMode MipmapMode = SamplerMipmapMode::Linear;
        SamplerAddressMode AddressModeU = SamplerAddressMode::Repeat;
        SamplerAddressMode AddressModeV = SamplerAddressMode::Repeat;
        SamplerAddressMode AddressModeW = SamplerAddressMode::Repeat;
        float MipLodBias = 0.0f;
        float MinLod = 0.0f;
        float MaxLod = 1000.0f;
        bool AnisotropyEnable = true;
        float MaxAnisotropy = 16.0f;
        bool CompareEnable = false;
        Cacao::CompareOp CompareOp = CompareOp::LessOrEqual;
        Cacao::BorderColor BorderColor = BorderColor::FloatOpaqueBlack;
        bool UnnormalizedCoordinates = false;
        std::string Name;
    };
    /**
     * @brief 不可变纹理采样状态。
     * @brief Immutable texture sampling state.
     */
    class CACAO_API Sampler : public std::enable_shared_from_this<Sampler>
    {
    public:
        virtual ~Sampler() = default;
        /**
         * @brief 返回创建采样器时使用的过滤和寻址参数。
         * @brief Returns the filtering and addressing parameters used to create the sampler.
         */
        virtual const SamplerCreateInfo& GetInfo() const = 0;
    };
}
#endif

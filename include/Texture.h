#ifndef CACAO_CACAOTEXTURE_H
#define CACAO_CACAOTEXTURE_H
#include "Barrier.h"
namespace Cacao
{
    enum class TextureType
    {
        Texture1D,
        Texture2D,
        Texture3D,
        TextureCube,
        Texture1DArray,
        Texture2DArray,
        TextureCubeArray
    };
    enum class TextureUsageFlags : uint32_t
    {
        None = 0,
        TransferSrc = 1 << 0,
        TransferDst = 1 << 1,
        Sampled = 1 << 2,
        Storage = 1 << 3,
        ColorAttachment = 1 << 4,
        DepthStencilAttachment = 1 << 5,
        TransientAttachment = 1 << 6,
        InputAttachment = 1 << 7
    };
    inline TextureUsageFlags operator|(TextureUsageFlags a, TextureUsageFlags b)
    {
        return static_cast<TextureUsageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline TextureUsageFlags& operator|=(TextureUsageFlags& a, TextureUsageFlags b)
    {
        a = a | b;
        return a;
    }
    inline bool operator &(TextureUsageFlags a, TextureUsageFlags b)
    {
        return (static_cast<uint32_t>(a) & static_cast<uint32_t>(b)) != 0;
    }
    enum class SampleCount : uint32_t
    {
        Count1 = 1,
        Count2 = 2,
        Count4 = 4,
        Count8 = 8,
        Count16 = 16,
        Count32 = 32,
        Count64 = 64
    };
    struct TextureCreateInfo
    {
        TextureType Type = TextureType::Texture2D;
        uint32_t Width = 1;
        uint32_t Height = 1;
        uint32_t Depth = 1;
        uint32_t ArrayLayers = 1;
        uint32_t MipLevels = 1;
        Cacao::Format Format = Format::RGBA8_UNORM;
        TextureUsageFlags Usage = TextureUsageFlags::Sampled | TextureUsageFlags::TransferDst;
        ResourceState InitialState = ResourceState::Undefined;
        Cacao::SampleCount SampleCount = SampleCount::Count1;
        std::string Name;
        void* InitialData = nullptr;
    };
    enum class AspectMask : uint32_t
    {
        Color = 1 << 0,
        Depth = 1 << 1,
        Stencil = 1 << 2,
        DepthStencil = Depth | Stencil
    };
    inline AspectMask operator|(AspectMask a, AspectMask b)
    {
        return static_cast<AspectMask>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline AspectMask& operator|=(AspectMask& a, AspectMask b)
    {
        a = a | b;
        return a;
    }
    inline bool operator!(AspectMask a)
    {
        return static_cast<uint32_t>(a) == 0;
    }
    inline bool operator &(AspectMask a, AspectMask b)
    {
        return (static_cast<uint32_t>(a) & static_cast<uint32_t>(b)) != 0;
    }
    struct TextureViewDesc
    {
        TextureType ViewType = TextureType::Texture2D; 
        Format FormatOverride = Format::UNDEFINED;
        uint32_t BaseMipLevel = 0;
        uint32_t MipLevelCount = 1;
        uint32_t BaseArrayLayer = 0;
        uint32_t ArrayLayerCount = 1;
        AspectMask Aspect = AspectMask::Color; 
        std::string Name;
    };
    class CACAO_API Texture;
    /**
     * @brief 纹理的一个子资源视图。
     * @brief A view of part of a texture.
     */
    class CACAO_API CacaoTextureView : public std::enable_shared_from_this<CacaoTextureView>
    {
    public:
        /**
         * @brief 返回此视图引用的纹理。
         * @brief Returns the texture referenced by this view.
         */
        virtual Ref<Texture> GetTexture() const = 0;
        /**
         * @brief 返回视图的格式、层级和宽高比范围。
         * @brief Returns the view's format, level, and aspect range.
         */
        virtual const TextureViewDesc& GetDesc() const = 0;
        virtual ~CacaoTextureView() = default;
    };
    /**
     * @brief 一维、二维、三维、立方体或数组纹理。
     * @brief A 1D, 2D, 3D, cube, or array texture.
     */
    class CACAO_API Texture : public std::enable_shared_from_this<Texture>
    {
    public:
        virtual ~Texture() = default;
        /**
         * @brief 返回纹理宽度。
         * @brief Returns the texture width.
         */
        virtual uint32_t GetWidth() const = 0;
        /**
         * @brief 返回纹理高度。
         * @brief Returns the texture height.
         */
        virtual uint32_t GetHeight() const = 0;
        /**
         * @brief 返回三维纹理深度。
         * @brief Returns the depth of a 3D texture.
         */
        virtual uint32_t GetDepth() const = 0;
        /**
         * @brief 返回 mip 层数。
         * @brief Returns the mip-level count.
         */
        virtual uint32_t GetMipLevels() const = 0;
        /**
         * @brief 返回数组层数。
         * @brief Returns the array-layer count.
         */
        virtual uint32_t GetArrayLayers() const = 0;
        /**
         * @brief 返回纹理像素格式。
         * @brief Returns the texture pixel format.
         */
        virtual Format GetFormat() const = 0;
        /**
         * @brief 返回纹理维度类型。
         * @brief Returns the texture dimension type.
         */
        virtual TextureType GetType() const = 0;
        /**
         * @brief 返回多重采样数量。
         * @brief Returns the multisample count.
         */
        virtual SampleCount GetSampleCount() const = 0;
        /**
         * @brief 返回纹理用途标志。
         * @brief Returns the texture usage flags.
         */
        virtual TextureUsageFlags GetUsage() const = 0;
        /**
         * @brief 返回纹理当前记录的资源状态。
         * @brief Returns the texture's currently tracked resource state.
         */
        virtual ResourceState GetCurrentState() const = 0;
        /**
         * @brief 按描述创建一个子资源视图。
         * @brief Creates a subresource view from the description.
         */
        virtual Ref<CacaoTextureView> CreateView(const TextureViewDesc& desc) = 0;
        /**
         * @brief 返回覆盖完整纹理的默认视图。
         * @brief Returns the default view covering the complete texture.
         */
        virtual Ref<CacaoTextureView> GetDefaultView() = 0;
        /**
         * @brief 必要时创建默认视图。
         * @brief Creates the default view when it does not already exist.
         */
        virtual void CreateDefaultViewIfNeeded() = 0;
        /**
         * @brief 判断纹理是否包含深度或模板数据。
         * @brief Reports whether the texture contains depth or stencil data.
         */
        bool IsDepthStencil() const
        {
            return IsDepthFormat(GetFormat()) || IsStencilFormat(GetFormat());
        }
        /**
         * @brief 判断纹理是否包含深度数据。
         * @brief Reports whether the texture contains depth data.
         */
        bool HasDepth() const { return IsDepthFormat(GetFormat()); }
        /**
         * @brief 判断纹理是否包含模板数据。
         * @brief Reports whether the texture contains stencil data.
         */
        bool HasStencil() const { return IsStencilFormat(GetFormat()); }
    protected:
        /**
         * @brief 判断格式是否包含深度数据。
         * @brief Reports whether a format contains depth data.
         */
        static bool IsDepthFormat(Format format)
        {
            return format == Format::D32F;
        }
        /**
         * @brief 判断格式是否包含模板数据。
         * @brief Reports whether a format contains stencil data.
         */
        static bool IsStencilFormat(Format format)
        {
            return format == Format::D24S8;
        }
    };
}
#endif

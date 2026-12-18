#ifndef CACAO_CACAOSWAPCHAIN_H
#define CACAO_CACAOSWAPCHAIN_H
#include "Surface.h"
#include "Texture.h"
namespace Cacao
{
    class Queue;
    class Synchronization;
    enum class CompositeAlpha
    {
        Opaque, 
        PreMultiplied, 
        PostMultiplied, 
        Inherit 
    };
    enum class SwapchainUsageFlags : uint32_t
    {
        None = 0,
        ColorAttachment = 1 << 0, 
        TransferSrc = 1 << 1, 
        TransferDst = 1 << 2, 
        Storage = 1 << 3, 
    };
    inline SwapchainUsageFlags operator|(SwapchainUsageFlags a, SwapchainUsageFlags b)
    {
        return static_cast<SwapchainUsageFlags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
    }
    inline SwapchainUsageFlags& operator|=(SwapchainUsageFlags& a, SwapchainUsageFlags b)
    {
        a = a | b;
        return a;
    }
    inline bool operator&(SwapchainUsageFlags a, SwapchainUsageFlags b)
    {
        return (static_cast<uint32_t>(a) & static_cast<uint32_t>(b)) != 0;
    }
    struct SwapchainCreateInfo
    {
        Extent2D Extent;
        Cacao::Format Format = Format::BGRA8_UNORM;
        Cacao::ColorSpace ColorSpace = ColorSpace::SRGB_NONLINEAR;
        Cacao::PresentMode PresentMode = PresentMode::Mailbox;
        uint32_t MinImageCount = 3;
        SurfaceTransform PreTransform;
        Cacao::CompositeAlpha CompositeAlpha = CompositeAlpha::Opaque;
        SwapchainUsageFlags Usage = SwapchainUsageFlags::ColorAttachment;
        bool Clipped = true;
        Ref<Surface> CompatibleSurface = nullptr;
        uint32_t ImageArrayLayers = 1;
    };
    enum class Result
    {
        Success, 
        Timeout, 
        NotReady, 
        Suboptimal, 
        OutOfDate, 
        DeviceLost, 
        Error 
    };
    /**
     * @brief 交换链。
     * @brief A swapchain.
     */
    class CACAO_API Swapchain : public std::enable_shared_from_this<Swapchain>
    {
    public:
        virtual ~Swapchain() = default;
        /**
         * @brief 将当前后台缓冲呈现到表面。
         * @brief Presents the current back buffer to the surface.
         */
        virtual Result Present(
            const Ref<Queue>& queue,
            const Ref<Synchronization>& sync,
            uint32_t frameIndex) = 0;
        /**
         * @brief 返回交换链图像数量。
         * @brief Returns the number of swapchain images.
         */
        virtual uint32_t GetImageCount() const = 0;
        /**
         * @brief 返回指定索引的后台缓冲纹理。
         * @brief Returns the back-buffer texture at an index.
         */
        virtual Ref<Texture> GetBackBuffer(uint32_t index) const = 0;
        /**
         * @brief 返回交换链图像尺寸。
         * @brief Returns the swapchain image extent.
         */
        virtual Extent2D GetExtent() const = 0;
        /**
         * @brief 返回交换链图像格式。
         * @brief Returns the swapchain image format.
         */
        virtual Format GetFormat() const = 0;
        /**
         * @brief 返回当前呈现模式。
         * @brief Returns the active presentation mode.
         */
        virtual PresentMode GetPresentMode() const = 0;
        /**
         * @brief 获取下一张可渲染图像的索引。
         * @brief Acquires the index of the next image that can be rendered.
         */
        virtual Result AcquireNextImage(const Ref<Synchronization>& sync, int idx, int& out) = 0;
    };
}
#endif 

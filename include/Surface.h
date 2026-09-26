#ifndef CACAO_CACAOSURFACE_H
#define CACAO_CACAOSURFACE_H
namespace Cacao
{
    class Device;
    class Queue;
    class Adapter;
}
namespace Cacao
{
    enum class SurfaceRotation
    {
        Identity, 
        Rotate90, 
        Rotate180, 
        Rotate270 
    };
    struct SurfaceTransform
    {
        SurfaceRotation rotation = SurfaceRotation::Identity;
        bool flipHorizontal = false;
        bool flipVertical = false;
        bool IsSwappedDimensions() const
        {
            return rotation == SurfaceRotation::Rotate90 || rotation == SurfaceRotation::Rotate270;
        }
    };
    struct SurfaceFormat
    {
        Format format;
        ColorSpace colorSpace;
    };
    struct SurfaceCapabilities
    {
        uint32_t minImageCount; 
        uint32_t maxImageCount; 
        Extent2D currentExtent; 
        Extent2D minImageExtent; 
        Extent2D maxImageExtent; 
        SurfaceTransform currentTransform;
    };
    enum class PresentMode
    {
        Immediate, 
        Mailbox, 
        Fifo, 
        FifoRelaxed 
    };
    /**
     * @brief 可呈现的原生窗口表面。
     * @brief A presentable native window surface.
     */
    class CACAO_API Surface : public std::enable_shared_from_this<Surface>
    {
    public :
        virtual ~Surface() = default;
        /**
         * @brief 查询适配器对此表面的尺寸和图像数量限制。
         * @brief Queries the adapter's size and image-count limits for this surface.
         */
        virtual SurfaceCapabilities GetCapabilities(const Ref<Adapter>& adapter) = 0;
        /**
         * @brief 返回适配器支持的表面格式。
         * @brief Returns the surface formats supported by an adapter.
         */
        virtual std::vector<SurfaceFormat> GetSupportedFormats(const Ref<Adapter>& adapter) = 0;
        /**
         * @brief 返回可用于呈现到此表面的队列。
         * @brief Returns the queue that can present to this surface.
         */
        virtual Ref<Queue> GetPresentQueue(const Ref<Device>& device) =0;
        /**
         * @brief 返回适配器支持的呈现模式。
         * @brief Returns the presentation modes supported by an adapter.
         */
        virtual std::vector<PresentMode> GetSupportedPresentModes(const Ref<Adapter>& adapter) = 0;
    };
}
#endif 

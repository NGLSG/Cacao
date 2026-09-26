#ifndef CACAO_CACAOADAPTER_H
#define CACAO_CACAOADAPTER_H

namespace Cacao
{
    struct DeviceCreateInfo;
    class Device;

    enum class AdapterType
    {
        Discrete,
        Integrated,
        Software,
        Unknown
    };

    struct AdapterProperties
    {
        uint32_t deviceID;
        uint32_t vendorID;
        std::string name;
        AdapterType type;
        uint64_t dedicatedVideoMemory;
    };

    enum class QueueType
    {
        Graphics,
        Compute,
        Transfer,
        Present
    };

    enum class DeviceFeature : uint32_t
    {
        MultiViewport,
        DrawIndirectCount,
        GeometryShader,
        TessellationShader,
        MultiDrawIndirect,
        FillModeNonSolid,
        WideLines,
        SamplerAnisotropy,
        TextureCompressionBC,
        TextureCompressionASTC,
        BindlessDescriptors,
        BufferDeviceAddress,
        MeshShader,
        TaskShader,
        RayTracingPipeline,
        RayTracingQuery,
        AccelerationStructure,
        VariableRateShading,
        ConditionalRendering,
        ShaderFloat64,
        ShaderInt16,
        ShaderInt64,
        SubgroupOperations, RayTracing,
        ShaderFloat16,
        IndependentBlending,
        PipelineStatistics
    };

    struct DeviceLimits
    {
        uint32_t maxTextureSize2D = 16384;
        uint32_t maxTextureSize3D = 2048;
        uint32_t maxTextureSizeCube = 16384;
        uint32_t maxTextureArrayLayers = 2048;
        uint32_t maxColorAttachments = 8;
        uint32_t maxViewports = 16;
        uint32_t maxComputeWorkGroupCountX = 65535;
        uint32_t maxComputeWorkGroupCountY = 65535;
        uint32_t maxComputeWorkGroupCountZ = 65535;
        uint32_t maxComputeWorkGroupSizeX = 1024;
        uint32_t maxComputeWorkGroupSizeY = 1024;
        uint32_t maxComputeWorkGroupSizeZ = 64;
        uint32_t maxComputeSharedMemorySize = 32768;
        uint32_t maxBoundDescriptorSets = 8;
        uint32_t maxPushConstantsSize = 128;
        uint32_t maxUniformBufferSize = 65536;
        uint32_t maxStorageBufferSize = 128 * 1024 * 1024;
        uint32_t maxSamplerAnisotropy = 16;
        uint32_t maxMSAASamples = 8;
        uint64_t maxBufferSize = 256ULL * 1024 * 1024;
        float timestampPeriodNs = 1.0f;
        float maxLineWidth = 8.0f;
        bool supportsAsyncCompute = false;
        bool supportsTransferQueue = false;
        bool supportsPipelineCacheSerialization = false;
        bool supportsStorageBufferWriteInGraphics = false;
    };

    /**
     * @brief 物理 GPU 适配器。
     * @brief A physical GPU adapter.
     */
    class CACAO_API Adapter : public std::enable_shared_from_this<Adapter>
    {
    public :
        virtual ~Adapter() = default;
        /**
         * @brief 返回设备名称、厂商和显存信息。
         * @brief Returns the device name, vendor, and video-memory information.
         */
        virtual AdapterProperties GetProperties() const = 0;
        /**
         * @brief 返回独立、集成、软件或未知适配器类型。
         * @brief Returns whether the adapter is discrete, integrated, software, or unknown.
         */
        virtual AdapterType GetAdapterType() const = 0;
        /**
         * @brief 查询此适配器是否支持指定设备功能。
         * @brief Queries whether this adapter supports a device feature.
         */
        virtual bool IsFeatureSupported(DeviceFeature feature) const = 0;
        /**
         * @brief 返回适配器报告的资源限制。
         * @brief Returns the resource limits reported by the adapter.
         */
        virtual DeviceLimits QueryLimits() const { return {}; }
        /**
         * @brief 使用请求的队列和功能创建逻辑设备。
         * @brief Creates a logical device with the requested queues and features.
         */
        virtual Ref<Device> CreateDevice(const DeviceCreateInfo& info) = 0;
        /**
         * @brief 查找指定队列类型的队列族索引。
         * @brief Finds the queue-family index for a queue type.
         */
        virtual uint32_t FindQueueFamilyIndex(QueueType type) const = 0;
    };

    template <>
    struct to_string<AdapterType>
    {
        static std::string convert(AdapterType type)
        {
            switch (type)
            {
            case AdapterType::Discrete:
                return "Discrete";
            case AdapterType::Integrated:
                return "Integrated";
            case AdapterType::Software:
                return "Software";
            case AdapterType::Unknown:
            default:
                return "Unknown";
            }
        }
    };
}
#endif

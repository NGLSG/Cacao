#ifndef CACAO_RAYTRACING_H
#define CACAO_RAYTRACING_H
#include "Core.h"
#include "Buffer.h"
#include "Texture.h"
#include "CommandBufferEncoder.h"
#include <memory>
#include <vector>

namespace Cacao
{
    enum class AccelerationStructureType { TopLevel, BottomLevel };

    struct AccelerationStructureGeometryDesc
    {
        Ref<Buffer> VertexBuffer;
        uint64_t VertexOffset = 0;
        uint32_t VertexStride = 0;
        uint32_t VertexCount = 0;
        Format VertexFormat = Format::UNDEFINED;
        Ref<Buffer> IndexBuffer;
        uint64_t IndexOffset = 0;
        uint32_t IndexCount = 0;
        IndexType IndexFormat = IndexType::UInt32;
        Ref<Buffer> TransformBuffer;
        uint64_t TransformOffset = 0;
        bool Opaque = true;
    };

    struct AccelerationStructureInstance
    {
        float Transform[3][4] = {};
        uint32_t InstanceID = 0;
        uint32_t Mask = 0xFF;
        uint32_t ShaderBindingTableOffset = 0;
        uint32_t Flags = 0;
        uint64_t AccelerationStructureAddress = 0;
    };

    struct AccelerationStructureCreateInfo
    {
        AccelerationStructureType Type = AccelerationStructureType::BottomLevel;
        std::vector<AccelerationStructureGeometryDesc> Geometries;
        std::vector<AccelerationStructureInstance> Instances;
        bool AllowUpdate = false;
        bool PreferFastTrace = true;
    };

    /**
     * @brief 顶层或底层加速结构及其设备地址和临时存储需求。
     * @brief A top- or bottom-level acceleration structure and its device address and scratch requirement.
     */
    class CACAO_API AccelerationStructure
    {
    public:
        virtual ~AccelerationStructure() = default;
        /**
         * @brief 返回加速结构是顶层还是底层。
         * @brief Returns whether the acceleration structure is top-level or bottom-level.
         */
        virtual AccelerationStructureType GetType() const = 0;
        /**
         * @brief 返回加速结构的设备地址。
         * @brief Returns the device address of the acceleration structure.
         */
        virtual uint64_t GetDeviceAddress() const = 0;
        /**
         * @brief 返回构建所需的临时存储大小。
         * @brief Returns the scratch-storage size required for building.
         */
        virtual uint64_t GetScratchSize() const = 0;
    };

    struct ShaderBindingTableCreateInfo
    {
        Ref<class GraphicsPipeline> RayTracingPipeline;
        uint32_t RayGenCount = 1;
        uint32_t MissCount = 1;
        uint32_t HitGroupCount = 1;
        uint32_t CallableCount = 0;
    };

    /**
     * @brief 光追着色器绑定表中的光线生成、未命中、命中组和可调用区域。
     * @brief The ray-generation, miss, hit-group, and callable regions of a ray-tracing shader binding table.
     */
    class CACAO_API ShaderBindingTable
    {
    public:
        virtual ~ShaderBindingTable() = default;
        /**
         * @brief 返回存放绑定表记录的缓冲区。
         * @brief Returns the buffer that stores the binding-table records.
         */
        virtual Ref<Buffer> GetBuffer() const = 0;
        /**
         * @brief 返回光线生成区域的偏移。
         * @brief Returns the offset of the ray-generation region.
         */
        virtual uint64_t GetRayGenOffset() const = 0;
        /**
         * @brief 返回未命中区域的偏移。
         * @brief Returns the offset of the miss region.
         */
        virtual uint64_t GetMissOffset() const = 0;
        /**
         * @brief 返回命中组区域的偏移。
         * @brief Returns the offset of the hit-group region.
         */
        virtual uint64_t GetHitGroupOffset() const = 0;
        /**
         * @brief 返回可调用区域的偏移。
         * @brief Returns the offset of the callable region.
         */
        virtual uint64_t GetCallableOffset() const = 0;
        /**
         * @brief 返回单条着色器记录的对齐大小。
         * @brief Returns the aligned size of one shader record.
         */
        virtual uint32_t GetEntrySize() const = 0;
    };
}

#endif

#ifndef CACAO_WGPU_RAYTRACING_H
#define CACAO_WGPU_RAYTRACING_H

#include "RayTracing.h"

namespace Cacao
{
    class CACAO_API WGPUAccelerationStructure final : public AccelerationStructure
    {
    private:
        AccelerationStructureCreateInfo m_info;

    public:
        explicit WGPUAccelerationStructure(const AccelerationStructureCreateInfo& info)
            : m_info(info) {}

        AccelerationStructureType GetType() const override { return m_info.Type; }
        uint64_t GetDeviceAddress() const override { return 0; }
        uint64_t GetScratchSize() const override { return 0; }
    };
}

#endif

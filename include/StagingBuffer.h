#ifndef CACAO_STAGINGBUFFER_H
#define CACAO_STAGINGBUFFER_H

#include "Core.h"
#include <cstdint>
#include <vector>

namespace Cacao
{
    class Buffer;
    class Device;

    struct StagingAllocation
    {
        Ref<Buffer> buffer;
        uint64_t offset = 0;
        void* mappedPtr = nullptr;
        uint64_t size = 0;
    };

    /**
     * @brief 可复用的 CPU 到 GPU 临时上传缓冲池。
     * @brief A reusable pool of CPU-to-GPU staging upload buffers.
     */
    class CACAO_API StagingBufferPool
    {
    public:
        virtual ~StagingBufferPool() = default;

        /**
         * @brief 从当前帧的临时缓冲中分配一块对齐区域。
         * @brief Allocates an aligned region from the current frame's staging buffer.
         */
        virtual StagingAllocation Allocate(uint64_t size, uint64_t alignment = 256) = 0;

        /**
         * @brief 重置当前临时缓冲的分配偏移。
         * @brief Resets the allocation offset of the current staging buffer.
         */
        virtual void Reset() = 0;

        /**
         * @brief 前进到下一帧并轮换临时缓冲。
         * @brief Advances to the next frame and rotates the staging buffers.
         */
        virtual void AdvanceFrame() = 0;

        /**
         * @brief 返回已分配的字节数。
         * @brief Returns the number of bytes allocated.
         */
        virtual uint64_t GetTotalAllocated() const = 0;
        /**
         * @brief 返回池的总容量。
         * @brief Returns the pool's total capacity.
         */
        virtual uint64_t GetCapacity() const = 0;

        /**
         * @brief 创建绑定到设备的临时缓冲池。
         * @brief Creates a staging-buffer pool bound to a device.
         */
        static Ref<StagingBufferPool> Create(const Ref<Device>& device,
                                             uint64_t blockSize = 64 * 1024 * 1024,
                                             uint32_t maxFramesInFlight = 2);
    };
}

#endif

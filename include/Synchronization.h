#ifndef CACAO_CACAOSYNCHRONIZATION_H
#define CACAO_CACAOSYNCHRONIZATION_H
#include "Core.h"
namespace Cacao
{
    class Swapchain;
    /**
     * @brief 每帧栅栏和交换链获取同步。
     * @brief Per-frame fence and swapchain-acquisition synchronization.
     */
    class CACAO_API Synchronization : public std::enable_shared_from_this<Synchronization>
    {
    public:
        /**
         * @brief 等待指定帧的栅栏。
         * @brief Waits for the fence associated with a frame.
         */
        virtual void WaitForFrame(uint32_t frameIndex) const =0;
        /**
         * @brief 重置指定帧的栅栏。
         * @brief Resets the fence associated with a frame.
         */
        virtual void ResetFrameFence(uint32_t frameIndex) const =0;
        /**
         * @brief 获取下一张交换链图像并返回其索引。
         * @brief Acquires the next swapchain image and returns its index.
         */
        virtual uint32_t AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const =0;
        /**
         * @brief 返回同时处理的最大帧数。
         * @brief Returns the maximum number of frames processed concurrently.
         */
        virtual uint32_t GetMaxFramesInFlight() const =0;
        virtual ~Synchronization() = default;
        /**
         * @brief 等待所有帧的 GPU 工作完成。
         * @brief Waits for GPU work from all frames to complete.
         */
        virtual void WaitIdle() const =0;
    };

    /**
     * @brief 带显式计数值的时间线信号量。
     * @brief A timeline semaphore with explicit counter values.
     */
    class CACAO_API TimelineSemaphore : public std::enable_shared_from_this<TimelineSemaphore>
    {
    public:
        virtual ~TimelineSemaphore() = default;
        /**
         * @brief 将信号量通知到指定计数值。
         * @brief Signals the semaphore to a counter value.
         */
        virtual void Signal(uint64_t value) = 0;
        /**
         * @brief 等待信号量达到指定计数值。
         * @brief Waits until the semaphore reaches a counter value.
         */
        virtual bool Wait(uint64_t value, uint64_t timeoutNs = UINT64_MAX) = 0;
        /**
         * @brief 返回信号量当前计数值。
         * @brief Returns the semaphore's current counter value.
         */
        virtual uint64_t GetValue() const = 0;
    };
}
#endif


#ifndef CACAO_CACAOQUEUE_H
#define CACAO_CACAOQUEUE_H
namespace Cacao
{
    class Synchronization;
    class CommandBufferEncoder;
    enum class QueueType;
    /**
     * @brief 提交命令缓冲区的设备队列。
     * @brief A device queue that submits command buffers.
     */
    class CACAO_API Queue : public std::enable_shared_from_this<Queue>
    {
    public:
        virtual ~Queue() = default;
        /**
         * @brief 返回队列类型。
         * @brief Returns the queue type.
         */
        virtual QueueType GetType() const = 0;
        /**
         * @brief 返回同类型队列中的索引。
         * @brief Returns this queue's index among queues of the same type.
         */
        virtual uint32_t GetIndex() const = 0;
        /**
         * @brief 提交一个命令缓冲并关联该帧同步对象。
         * @brief Submits one command buffer with the synchronization for a frame.
         */
        virtual void Submit(
            const Ref<CommandBufferEncoder>& cmd,
            const Ref<Synchronization>& sync,
            uint32_t frameIndex) = 0;
        /**
         * @brief 提交一组命令缓冲并关联该帧同步对象。
         * @brief Submits command buffers with the synchronization for a frame.
         */
        virtual void Submit(
            std::span<const Ref<CommandBufferEncoder>> cmds,
            const Ref<Synchronization>& sync,
            uint32_t frameIndex) = 0;
        /**
         * @brief 提交一个不关联帧同步对象的命令缓冲。
         * @brief Submits one command buffer without frame synchronization.
         */
        virtual void Submit(const Ref<CommandBufferEncoder>& cmd) = 0;
        /**
         * @brief 等待此队列上已提交的工作完成。
         * @brief Waits until work submitted to this queue has completed.
         */
        virtual void WaitIdle() = 0;
    };
} 
#endif 

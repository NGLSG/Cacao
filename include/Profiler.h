#ifndef CACAO_PROFILER_H
#define CACAO_PROFILER_H
#include "Core.h"
#include "Adapter.h"
#include "QueryPool.h"
#include "CommandBufferEncoder.h"
#include <string>
#include <vector>
#include <memory>

namespace Cacao
{
    struct GPUTimingResult
    {
        std::string Name;
        double ElapsedMs = 0.0;
    };

    /**
     * @brief 基于时间戳查询的 GPU 作用域计时器。
     * @brief A GPU scope timer backed by timestamp queries.
     */
    class CACAO_API GPUProfiler
    {
    public:
        virtual ~GPUProfiler() = default;

        /**
         * @brief 开始一帧并重置作用域状态。
         * @brief Starts a frame and resets the scope state.
         */
        virtual void BeginFrame() = 0;
        /**
         * @brief 结束一帧并要求所有作用域已闭合。
         * @brief Ends a frame and requires every scope to be closed.
         */
        virtual void EndFrame() = 0;

        /**
         * @brief 在命令缓冲中记录作用域起始时间戳。
         * @brief Records a scope's starting timestamp in a command buffer.
         */
        virtual void BeginScope(const Ref<CommandBufferEncoder>& encoder, const std::string& name) = 0;
        /**
         * @brief 记录最近打开作用域的结束时间戳。
         * @brief Records the ending timestamp of the most recently opened scope.
         */
        virtual void EndScope(const Ref<CommandBufferEncoder>& encoder) = 0;

        /**
         * @brief 返回已闭合作用域的毫秒耗时。
         * @brief Returns elapsed milliseconds for the closed scopes.
         */
        virtual std::vector<GPUTimingResult> GetResults() const = 0;
        /**
         * @brief 返回全部作用域耗时之和。
         * @brief Returns the sum of all scope durations.
         */
        virtual double GetTotalGPUTimeMs() const = 0;
        /**
         * @brief 重置分析器状态。
         * @brief Resets the profiler state.
         */
        virtual void Reset() = 0;
    };

    struct GPUProfilerCreateInfo
    {
        uint32_t MaxScopes = 256;
        Ref<Cacao::Device> Device;
    };
    /**
     * @brief 创建基于时间戳查询的 GPU 分析器。
     * @brief Creates a GPU profiler backed by timestamp queries.
     */
    CACAO_API Ref<GPUProfiler> CreateTimestampGPUProfiler(const GPUProfilerCreateInfo& info);
}

#endif

#ifndef CACAO_QUERYPOOL_H
#define CACAO_QUERYPOOL_H
#include "Core.h"
#include <vector>

namespace Cacao
{
    enum class QueryType
    {
        Occlusion,
        Timestamp,
        PipelineStatistics
    };

    struct QueryPoolCreateInfo
    {
        QueryType Type = QueryType::Timestamp;
        uint32_t Count = 64;
    };

    /**
     * @brief 遮挡、时间戳或管线统计查询池。
     * @brief A pool of occlusion, timestamp, or pipeline-statistics queries.
     */
    class CACAO_API QueryPool : public std::enable_shared_from_this<QueryPool>
    {
    public:
        virtual ~QueryPool() = default;
        /**
         * @brief 重置一段查询槽。
         * @brief Resets a range of query slots.
         */
        virtual void Reset(uint32_t firstQuery, uint32_t count) = 0;
        /**
         * @brief 读取查询结果；可选择等待 GPU 完成。
         * @brief Reads query results, optionally waiting for the GPU.
         */
        virtual bool GetResults(uint32_t firstQuery, uint32_t queryCount,
                                std::vector<uint64_t>& outResults,
                                bool wait = true) = 0;
        /**
         * @brief 返回查询类型。
         * @brief Returns the query type.
         */
        virtual QueryType GetType() const = 0;
        /**
         * @brief 返回查询槽数量。
         * @brief Returns the number of query slots.
         */
        virtual uint32_t GetCount() const = 0;
    };
}
#endif

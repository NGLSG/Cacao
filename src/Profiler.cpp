#include "Profiler.h"
#include "Device.h"
#include "Adapter.h"
#include <stdexcept>

namespace Cacao
{
    class TimestampGPUProfiler final : public GPUProfiler
    {
    public:
        TimestampGPUProfiler(const Ref<Device>& device, uint32_t maxScopes)
            : m_device(device)
        {
            if (!device)
                throw std::runtime_error("GPUProfiler requires a device");
            if (maxScopes == 0)
                throw std::runtime_error("GPUProfiler requires at least one scope");
            QueryPoolCreateInfo info;
            info.Type = QueryType::Timestamp;
            info.Count = maxScopes * 2;
            m_queries = device->CreateQueryPool(info);
            if (!m_queries)
                throw std::runtime_error("GPUProfiler requires a timestamp query pool");
            m_scopes.reserve(maxScopes);
        }

        void BeginFrame() override
        {
            m_openScopes = 0;
            m_nextQuery = 0;
            m_frameClosed = false;
            m_scopes.clear();
            m_queries->Reset(0, m_queries->GetCount());
        }

        void EndFrame() override
        {
            if (m_openScopes != 0)
                throw std::runtime_error("GPUProfiler::EndFrame with an unclosed scope");
            m_frameClosed = true;
        }

        void BeginScope(const Ref<CommandBufferEncoder>& encoder, const std::string& name) override
        {
            if (!encoder)
                throw std::runtime_error("GPUProfiler::BeginScope requires a command encoder");
            if (m_frameClosed)
                throw std::runtime_error("GPUProfiler::BeginScope called after EndFrame");
            if (m_nextQuery + 2 > m_queries->GetCount())
                throw std::runtime_error("GPUProfiler exceeded its maximum scope count");
            Scope scope;
            scope.Name = name;
            scope.StartQuery = m_nextQuery++;
            scope.EndQuery = m_nextQuery++;
            encoder->WriteTimestamp(m_queries, scope.StartQuery);
            m_scopes.push_back(std::move(scope));
            ++m_openScopes;
        }

        void EndScope(const Ref<CommandBufferEncoder>& encoder) override
        {
            if (!encoder || m_openScopes == 0)
                throw std::runtime_error("GPUProfiler::EndScope without a matching BeginScope");
            uint32_t remaining = m_openScopes;
            for (auto it = m_scopes.rbegin(); it != m_scopes.rend(); ++it)
            {
                if (it->Closed)
                    continue;
                if (--remaining == 0)
                {
                    encoder->WriteTimestamp(m_queries, it->EndQuery);
                    it->Closed = true;
                    --m_openScopes;
                    return;
                }
            }
            throw std::runtime_error("GPUProfiler::EndScope could not find an open scope");
        }

        std::vector<GPUTimingResult> GetResults() const override
        {
            std::vector<GPUTimingResult> results;
            if (!m_frameClosed || m_scopes.empty())
                return results;
            std::vector<uint64_t> timestamps;
            if (!m_queries->GetResults(0, m_nextQuery, timestamps, true))
                return results;
            const double ticksPerMs = TimestampTicksPerMillisecond();
            results.reserve(m_scopes.size());
            for (const auto& scope : m_scopes)
            {
                GPUTimingResult result;
                result.Name = scope.Name;
                const uint64_t elapsed = timestamps[scope.EndQuery] - timestamps[scope.StartQuery];
                result.ElapsedMs = static_cast<double>(elapsed) / ticksPerMs;
                results.push_back(std::move(result));
            }
            return results;
        }

        double GetTotalGPUTimeMs() const override
        {
            double total = 0.0;
            for (const auto& result : GetResults())
                total += result.ElapsedMs;
            return total;
        }

        void Reset() override
        {
            BeginFrame();
        }

    private:
        struct Scope
        {
            std::string Name;
            uint32_t StartQuery = 0;
            uint32_t EndQuery = 0;
            bool Closed = false;
        };

        double TimestampTicksPerMillisecond() const
        {
            const float period = m_device->GetParentAdapter()->QueryLimits().timestampPeriodNs;
            return period > 0.0f ? 1000000.0 / static_cast<double>(period) : 1.0;
        }


        Ref<Device> m_device;
        Ref<QueryPool> m_queries;
        std::vector<Scope> m_scopes;
        uint32_t m_nextQuery = 0;
        uint32_t m_openScopes = 0;
        bool m_frameClosed = false;
    };

    CACAO_API Ref<GPUProfiler> CreateTimestampGPUProfiler(const GPUProfilerCreateInfo& info)
    {
        return std::make_shared<TimestampGPUProfiler>(info.Device, info.MaxScopes);
    }
}

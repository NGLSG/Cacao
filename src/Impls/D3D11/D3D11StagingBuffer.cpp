#include "Impls/D3D11/D3D11StagingBuffer.h"
#include "Impls/D3D11/D3D11Device.h"

namespace Cacao
{
    D3D11StagingBufferPool::D3D11StagingBufferPool(const Ref<D3D11Device>& device, uint64_t initialSize)
        : m_device(device), m_totalSize(initialSize)
    {
    }

    StagingAllocation D3D11StagingBufferPool::Allocate(uint64_t size, uint64_t alignment)
    {
        auto* ctx = m_device->GetImmediateContext();
        for (auto& entry : m_pool)
        {
            if (!entry.inUse && entry.size >= size)
            {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                HRESULT hr = ctx->Map(entry.buffer.Get(), 0, D3D11_MAP_WRITE, 0, &mapped);
                if (FAILED(hr) || !mapped.pData)
                {
                    fprintf(stderr, "D3D11StagingBufferPool: Map failed: 0x%08lX\n",
                            static_cast<unsigned long>(hr));
                    return {};
                }
                entry.inUse = true;
                entry.mapped = true;
                m_usedSize += size;
                return {nullptr, 0, mapped.pData, size};
            }
        }

        D3D11_BUFFER_DESC desc = {};
        desc.ByteWidth = static_cast<UINT>(size);
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE | D3D11_CPU_ACCESS_READ;

        PoolEntry entry;
        entry.size = size;
        entry.inUse = true;
        HRESULT hr = m_device->GetNativeDevice()->CreateBuffer(&desc, nullptr, &entry.buffer);
        if (FAILED(hr) || !entry.buffer)
        {
            fprintf(stderr, "D3D11StagingBufferPool: CreateBuffer failed: 0x%08lX\n",
                    static_cast<unsigned long>(hr));
            return {};
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr = ctx->Map(entry.buffer.Get(), 0, D3D11_MAP_WRITE, 0, &mapped);
        if (FAILED(hr) || !mapped.pData)
        {
            fprintf(stderr, "D3D11StagingBufferPool: Map failed: 0x%08lX\n",
                    static_cast<unsigned long>(hr));
            return {};
        }
        entry.mapped = true;

        m_totalSize += size;
        m_usedSize += size;
        m_pool.push_back(std::move(entry));
        return {nullptr, 0, mapped.pData, size};
    }

    void D3D11StagingBufferPool::Reset()
    {
        auto* ctx = m_device->GetImmediateContext();
        for (auto& entry : m_pool)
        {
            if (entry.mapped && entry.buffer)
            {
                ctx->Unmap(entry.buffer.Get(), 0);
                entry.mapped = false;
            }
            entry.inUse = false;
        }
        m_usedSize = 0;
    }
}

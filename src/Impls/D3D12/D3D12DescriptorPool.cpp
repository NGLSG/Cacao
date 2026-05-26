#include "Impls/D3D12/D3D12DescriptorPool.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12DescriptorSet.h"
#include "Impls/D3D12/D3D12DescriptorSetLayout.h"

namespace Cacao
{
    D3D12DescriptorPool::D3D12DescriptorPool(const Ref<Device>& device, const DescriptorPoolCreateInfo& info)
        : m_device(device)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);

        m_cbvSrvUavDescriptorSize = d3dDevice->GetHandle()->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        m_samplerDescriptorSize = d3dDevice->GetHandle()->GetDescriptorHandleIncrementSize(
            D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

        uint32_t totalCbvSrvUav = info.MaxSets * 16;
        uint32_t totalSamplers = info.MaxSets * 4;

        D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
        heapDesc.NumDescriptors = totalCbvSrvUav;
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_cbvSrvUavHeap)));
        m_cbvSrvUavCapacity = totalCbvSrvUav;

        heapDesc.NumDescriptors = totalSamplers;
        heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
        heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&m_samplerHeap)));
        m_samplerCapacity = totalSamplers;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE D3D12DescriptorPool::AllocateCBVSRVUAV()
    {
        std::lock_guard lock(m_mutex);
        if (m_cbvSrvUavOffset >= m_cbvSrvUavCapacity)
            throw std::runtime_error("D3D12DescriptorPool: CBV/SRV/UAV heap exhausted");
        auto handle = m_cbvSrvUavHeap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += m_cbvSrvUavOffset * m_cbvSrvUavDescriptorSize;
        m_cbvSrvUavOffset++;
        return handle;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE D3D12DescriptorPool::AllocateSampler()
    {
        std::lock_guard lock(m_mutex);
        if (m_samplerOffset >= m_samplerCapacity)
            throw std::runtime_error("D3D12DescriptorPool: Sampler heap exhausted");
        auto handle = m_samplerHeap->GetCPUDescriptorHandleForHeapStart();
        handle.ptr += m_samplerOffset * m_samplerDescriptorSize;
        m_samplerOffset++;
        return handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE D3D12DescriptorPool::GetGPUHandleForCBVSRVUAV(uint32_t offset) const
    {
        auto handle = m_cbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
        handle.ptr += offset * m_cbvSrvUavDescriptorSize;
        return handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE D3D12DescriptorPool::GetGPUHandleForSampler(uint32_t offset) const
    {
        auto handle = m_samplerHeap->GetGPUDescriptorHandleForHeapStart();
        handle.ptr += offset * m_samplerDescriptorSize;
        return handle;
    }

    Ref<DescriptorSet> D3D12DescriptorPool::AllocateDescriptorSet(const Ref<DescriptorSetLayout>& layout)
    {
        auto d3dLayout = std::dynamic_pointer_cast<D3D12DescriptorSetLayout>(layout);
        const auto& bindings = d3dLayout->GetBindings();

        uint32_t cbvSrvUavCount = 0;
        uint32_t samplerCount = 0;
        std::vector<D3D12DescriptorSet::SlotInfo> bindingMap;

        for (const auto& b : bindings)
        {
            if (b.Type == DescriptorType::Sampler)
            {
                bindingMap.push_back({b.Binding, true, samplerCount});
                samplerCount += b.Count;
            }
            else
            {
                bindingMap.push_back({b.Binding, false, cbvSrvUavCount});
                cbvSrvUavCount += b.Count;
            }
        }
        std::lock_guard lock(m_mutex);
        if (cbvSrvUavCount > 0 && m_cbvSrvUavOffset + cbvSrvUavCount > m_cbvSrvUavCapacity)
            throw std::runtime_error("D3D12DescriptorPool: CBV/SRV/UAV heap exhausted (set alloc)");
        if (samplerCount > 0 && m_samplerOffset + samplerCount > m_samplerCapacity)
            throw std::runtime_error("D3D12DescriptorPool: Sampler heap exhausted (set alloc)");

        uint32_t cbvHeapOffset = m_cbvSrvUavOffset;
        D3D12_GPU_DESCRIPTOR_HANDLE cbvGpu = {};
        D3D12_CPU_DESCRIPTOR_HANDLE cbvCpu = {};
        if (cbvSrvUavCount > 0)
        {
            cbvGpu = GetGPUHandleForCBVSRVUAV(cbvHeapOffset);
            cbvCpu = m_cbvSrvUavHeap->GetCPUDescriptorHandleForHeapStart();
            cbvCpu.ptr += cbvHeapOffset * m_cbvSrvUavDescriptorSize;
            m_cbvSrvUavOffset += cbvSrvUavCount;
        }

        D3D12_GPU_DESCRIPTOR_HANDLE sampGpu = {};
        D3D12_CPU_DESCRIPTOR_HANDLE sampCpu = {};
        uint32_t sampHeapOffset = m_samplerOffset;
        if (samplerCount > 0)
        {
            sampGpu = GetGPUHandleForSampler(sampHeapOffset);
            sampCpu = m_samplerHeap->GetCPUDescriptorHandleForHeapStart();
            sampCpu.ptr += sampHeapOffset * m_samplerDescriptorSize;
            m_samplerOffset += samplerCount;
        }

        return std::make_shared<D3D12DescriptorSet>(
            m_device,
            cbvGpu, cbvCpu, cbvSrvUavCount, m_cbvSrvUavDescriptorSize,
            sampGpu, sampCpu, samplerCount, m_samplerDescriptorSize,
            std::move(bindingMap),
            cbvSrvUavCount > 0 ? m_cbvSrvUavHeap.Get() : nullptr,
            samplerCount > 0 ? m_samplerHeap.Get() : nullptr);
    }

    void D3D12DescriptorPool::Reset()
    {
        std::lock_guard lock(m_mutex);
        m_cbvSrvUavOffset = 0;
        m_samplerOffset = 0;
    }
}

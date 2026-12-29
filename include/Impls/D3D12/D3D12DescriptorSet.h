#ifndef CACAO_D3D12DESCRIPTORSET_H
#define CACAO_D3D12DESCRIPTORSET_H
#include "D3D12Common.h"
#include "DescriptorSet.h"
#include <vector>
#include <unordered_map>

namespace Cacao
{
    class D3D12DescriptorPool;

    class CACAO_API D3D12DescriptorSet : public DescriptorSet
    {
    public:
        struct SlotInfo
        {
            uint32_t binding;
            bool isSampler;
            uint32_t slot;
        };

    private:
        Ref<Device> m_device;

        D3D12_GPU_DESCRIPTOR_HANDLE m_cbvSrvUavGpu = {};
        D3D12_CPU_DESCRIPTOR_HANDLE m_cbvSrvUavCpu = {};
        uint32_t m_cbvSrvUavCount = 0;
        uint32_t m_cbvSrvUavDescSize = 0;

        D3D12_GPU_DESCRIPTOR_HANDLE m_samplerGpu = {};
        D3D12_CPU_DESCRIPTOR_HANDLE m_samplerCpu = {};
        uint32_t m_samplerCount = 0;
        uint32_t m_samplerDescSize = 0;

        std::vector<SlotInfo> m_bindingMap;

        ComPtr<ID3D12DescriptorHeap> m_cbvSrvUavHeap;
        ComPtr<ID3D12DescriptorHeap> m_samplerHeap;

        // Descriptors contain native addresses; keep each owning resource
        // alive and never identify it by a reusable CPU descriptor handle.
        std::unordered_map<uint32_t,Ref<void>> m_resourceOwners;

        const SlotInfo* FindSlot(uint32_t binding) const;

    public:
        D3D12DescriptorSet(const Ref<Device>& device,
                           D3D12_GPU_DESCRIPTOR_HANDLE cbvGpu, D3D12_CPU_DESCRIPTOR_HANDLE cbvCpu,
                           uint32_t cbvCount, uint32_t cbvDescSize,
                           D3D12_GPU_DESCRIPTOR_HANDLE sampGpu, D3D12_CPU_DESCRIPTOR_HANDLE sampCpu,
                           uint32_t sampCount, uint32_t sampDescSize,
                           std::vector<SlotInfo> bindingMap,
                           ID3D12DescriptorHeap* cbvHeap, ID3D12DescriptorHeap* sampHeap);

        D3D12_GPU_DESCRIPTOR_HANDLE GetCBVSRVUAVGPUHandle() const { return m_cbvSrvUavGpu; }
        D3D12_GPU_DESCRIPTOR_HANDLE GetSamplerGPUHandle() const { return m_samplerGpu; }
        bool HasCBVSRVUAV() const { return m_cbvSrvUavCount > 0; }
        bool HasSamplers() const { return m_samplerCount > 0; }
        ID3D12DescriptorHeap* GetCBVSRVUAVHeap() const { return m_cbvSrvUavHeap.Get(); }
        ID3D12DescriptorHeap* GetSamplerHeap() const { return m_samplerHeap.Get(); }

        void Update() override {}
        void WriteBuffer(const BufferWriteInfo& info) override;
        void WriteTexture(const TextureWriteInfo& info) override;
        void WriteSampler(const SamplerWriteInfo& info) override;
        void WriteAccelerationStructure(const AccelerationStructureWriteInfo& info) override;
        void WriteBuffers(const BufferWriteInfos& infos) override {}
        void WriteTextures(const TextureWriteInfos& infos) override {}
        void WriteSamplers(const SamplerWriteInfos& infos) override {}
        void WriteAccelerationStructures(const AccelerationStructureWriteInfos& infos) override {}
    };
}

#endif

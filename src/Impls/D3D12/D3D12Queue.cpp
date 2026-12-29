#include "Impls/D3D12/D3D12Queue.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12CommandBufferEncoder.h"
#include "Impls/D3D12/D3D12Synchronization.h"
#include <algorithm>

namespace Cacao
{
    D3D12Queue::D3D12Queue(const Ref<Device>& device, QueueType type, uint32_t index)
        : m_type(type), m_index(index)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);

        D3D12_COMMAND_QUEUE_DESC desc = {};
        desc.Type = ToD3D12CommandListType(type);
        desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
        desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandQueue(&desc, IID_PPV_ARGS(&m_queue)));
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)));
        m_fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        if (!m_fenceEvent)
            throw std::runtime_error("D3D12Queue: CreateEvent failed");
    }

    D3D12Queue::~D3D12Queue()
    {
        if (m_fenceEvent)
        {
            try { WaitIdle(); } catch (...) {}
            CloseHandle(m_fenceEvent);
        }
    }

    void D3D12Queue::ReapCompleted()
    {
        uint64_t completed=m_fence->GetCompletedValue();
        std::erase_if(m_pending,[&](const PendingSubmission& p){return p.fence<=completed;});
    }
    void D3D12Queue::RetainSubmission(std::span<const Ref<CommandBufferEncoder>> cmds)
    {
        ReapCompleted();
        PendingSubmission submitted{};
        for(auto& cmd:cmds)
        {
            auto encoder=std::static_pointer_cast<D3D12CommandBufferEncoder>(cmd);
            submitted.scratch.insert(submitted.scratch.end(),encoder->m_transferScratch.begin(),encoder->m_transferScratch.end());
            submitted.allocators.push_back(encoder->m_allocator);
        }
        submitted.fence=SignalUnlocked();
        m_pending.push_back(std::move(submitted));
    }

    void D3D12Queue::Submit(const Ref<CommandBufferEncoder>& cmd,
                             const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        std::lock_guard lock(m_submissionMutex);
        auto d3dEncoder = std::dynamic_pointer_cast<D3D12CommandBufferEncoder>(cmd);
        ID3D12CommandList* cmdLists[] = {d3dEncoder->GetHandle()};
        m_queue->ExecuteCommandLists(1, cmdLists);
        RetainSubmission(std::span(&cmd,1));

        if (sync)
        {
            auto d3dSync = std::dynamic_pointer_cast<D3D12Synchronization>(sync);
            d3dSync->IncrementFenceValue(frameIndex);
            CACAO_D3D12_CHECK(m_queue->Signal(d3dSync->GetFence(frameIndex), d3dSync->GetFenceValue(frameIndex)));
        }
    }

    void D3D12Queue::Submit(std::span<const Ref<CommandBufferEncoder>> cmds,
                             const Ref<Synchronization>& sync, uint32_t frameIndex)
    {
        std::lock_guard lock(m_submissionMutex);
        std::vector<ID3D12CommandList*> cmdLists;
        cmdLists.reserve(cmds.size());
        for (auto& cmd : cmds)
        {
            auto d3dEncoder = std::dynamic_pointer_cast<D3D12CommandBufferEncoder>(cmd);
            cmdLists.push_back(d3dEncoder->GetHandle());
        }
        if (!cmdLists.empty()) {
            m_queue->ExecuteCommandLists(static_cast<UINT>(cmdLists.size()), cmdLists.data());
            RetainSubmission(cmds);
        }

        if (sync)
        {
            auto d3dSync = std::dynamic_pointer_cast<D3D12Synchronization>(sync);
            d3dSync->IncrementFenceValue(frameIndex);
            CACAO_D3D12_CHECK(m_queue->Signal(d3dSync->GetFence(frameIndex), d3dSync->GetFenceValue(frameIndex)));
        }
    }

    void D3D12Queue::Submit(const Ref<CommandBufferEncoder>& cmd)
    {
        Submit(cmd,nullptr,0);
    }

    void D3D12Queue::WaitIdle()
    {
        uint64_t val = Signal();
        WaitForFence(val);
        std::lock_guard lock(m_submissionMutex);
        ReapCompleted();
    }

    uint64_t D3D12Queue::Signal()
    {
        std::lock_guard lock(m_submissionMutex);
        return SignalUnlocked();
    }
    uint64_t D3D12Queue::SignalUnlocked()
    {
        m_fenceValue++;
        CACAO_D3D12_CHECK(m_queue->Signal(m_fence.Get(), m_fenceValue));
        return m_fenceValue;
    }

    void D3D12Queue::WaitForFence(uint64_t value)
    {
        std::lock_guard lock(m_waitMutex);
        if (m_fence->GetCompletedValue() < value)
        {
            CACAO_D3D12_CHECK(m_fence->SetEventOnCompletion(value, m_fenceEvent));
            const DWORD result=WaitForSingleObject(m_fenceEvent,30000);
            if(result!=WAIT_OBJECT_0)throw std::runtime_error("D3D12 queue fence wait failed or timed out");
        }
    }
}

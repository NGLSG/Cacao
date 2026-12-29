#include "Impls/D3D12/D3D12CommandBufferEncoder.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12Buffer.h"
#include "Impls/D3D12/D3D12Texture.h"
#include "Impls/D3D12/D3D12Pipeline.h"
#include "Impls/D3D12/D3D12QueryPool.h"
#include "Impls/D3D12/D3D12DescriptorSet.h"
#include "Impls/D3D12/D3D12AccelerationStructure.h"
#include "Impls/D3D12/D3D12ShaderBindingTable.h"
#include "Impls/D3D12/D3D12PipelineLayout.h"
#include "Impls/D3D12/D3D12RayTracingPipeline.h"
#include <vector>
#include "../../PortableTextureTransfer.h"
#ifdef USE_PIX
#include <pix3.h>
#endif

namespace Cacao
{
    static inline UINT CalcSubresource(UINT mipSlice, UINT arraySlice, UINT planeSlice,
                                       UINT mipLevels, UINT arraySize)
    {
        return mipSlice + arraySlice * mipLevels + planeSlice * mipLevels * arraySize;
    }

    D3D12CommandBufferEncoder::D3D12CommandBufferEncoder(const Ref<Device>& device,
        CommandBufferType type, ComPtr<ID3D12CommandAllocator> allocator)
        : m_device(device), m_type(type), m_allocator(std::move(allocator))
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandList(
            0, D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_allocator.Get(), nullptr, IID_PPV_ARGS(&m_commandList)));
        CACAO_D3D12_CHECK(m_commandList->Close());
    }

    void D3D12CommandBufferEncoder::Reset()
    {
        if (m_isRecording)
        {
            CACAO_D3D12_CHECK(m_commandList->Close());
            m_isRecording = false;
        }
    }

    void D3D12CommandBufferEncoder::Begin(const CommandBufferBeginInfo& info)
    {
        if (!m_isRecording)
        {
            CACAO_D3D12_CHECK(m_allocator->Reset());
            CACAO_D3D12_CHECK(m_commandList->Reset(m_allocator.Get(), nullptr));
            m_transferScratch.clear();
            m_boundDescriptorHeaps={};
            m_currentPipeline.reset();
            m_vertexBuffers.clear();
            m_isRecording = true;
        }
    }

    void D3D12CommandBufferEncoder::End()
    {
        HRESULT closeResult = m_commandList->Close();
        if (FAILED(closeResult))
        {
            fprintf(stderr, "D3D12 command list close failed: 0x%08lX\n",
                    static_cast<unsigned long>(closeResult));
            auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
            ComPtr<ID3D12InfoQueue> infoQueue;
            if (d3dDevice && SUCCEEDED(d3dDevice->GetHandle()->QueryInterface(IID_PPV_ARGS(&infoQueue))))
            {
                const UINT64 count = infoQueue->GetNumStoredMessages();
                for (UINT64 i = 0; i < count && i < 12; ++i)
                {
                    SIZE_T length = 0;
                    infoQueue->GetMessage(i, nullptr, &length);
                    std::vector<uint8_t> storage(length);
                    auto* message = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
                    if (SUCCEEDED(infoQueue->GetMessage(i, message, &length)))
                        fprintf(stderr, "D3D12 MSG[%llu]: %s\n", i, message->pDescription);
                }
            }
            throw std::runtime_error("D3D12 command list close failed");
        }
        m_isRecording = false;
    }

    void D3D12CommandBufferEncoder::BeginRendering(const RenderingInfo& info)
    {
        std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> rtvHandles;
        for (auto& att : info.ColorAttachments)
        {
            auto* d3dTex = static_cast<D3D12Texture*>(att.Texture.get());
            d3dTex->CreateDefaultViewIfNeeded();
            auto view = std::dynamic_pointer_cast<D3D12TextureView>(d3dTex->GetDefaultView());
            if (view && view->HasRTV())
            {
                rtvHandles.push_back(view->GetRTVHandle());
                if (att.LoadOp == AttachmentLoadOp::Clear)
                    m_commandList->ClearRenderTargetView(view->GetRTVHandle(), att.ClearValue.Color, 0, nullptr);
            }
        }
        D3D12_CPU_DESCRIPTOR_HANDLE* pDSV = nullptr;
        D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle{};
        const RenderingAttachmentInfo* depthStencilAttachment = info.DepthAttachment
            ? info.DepthAttachment.get()
            : (info.StencilAttachment ? info.StencilAttachment.get() : nullptr);
        if (depthStencilAttachment)
        {
            auto* depthTex = static_cast<D3D12Texture*>(depthStencilAttachment->Texture.get());
            depthTex->CreateDefaultViewIfNeeded();
            auto view = std::dynamic_pointer_cast<D3D12TextureView>(depthTex->GetDefaultView());
            if (view && view->HasDSV())
            {
                dsvHandle = view->GetDSVHandle();
                pDSV = &dsvHandle;
                if (depthStencilAttachment->LoadOp == AttachmentLoadOp::Clear)
                {
                    D3D12_CLEAR_FLAGS clearFlags = static_cast<D3D12_CLEAR_FLAGS>(0);
                    if (info.DepthAttachment)
                        clearFlags = static_cast<D3D12_CLEAR_FLAGS>(clearFlags | D3D12_CLEAR_FLAG_DEPTH);
                    if (info.StencilAttachment)
                        clearFlags = static_cast<D3D12_CLEAR_FLAGS>(clearFlags | D3D12_CLEAR_FLAG_STENCIL);
                    m_commandList->ClearDepthStencilView(dsvHandle, clearFlags,
                        depthStencilAttachment->ClearDepthStencil.Depth,
                        depthStencilAttachment->ClearDepthStencil.Stencil, 0, nullptr);
                }
            }
        }
        m_commandList->OMSetRenderTargets(
            static_cast<UINT>(rtvHandles.size()),
            rtvHandles.empty() ? nullptr : rtvHandles.data(),
            FALSE, pDSV);
    }

    void D3D12CommandBufferEncoder::EndRendering() { /* D3D12: no-op */ }

    void D3D12CommandBufferEncoder::BindGraphicsPipeline(const Ref<GraphicsPipeline>& pipeline)
    {
        auto* d3dPipeline = static_cast<D3D12GraphicsPipeline*>(pipeline.get());
        if (!d3dPipeline->GetHandle())
        {
            fprintf(stderr, "D3D12: BindGraphicsPipeline: PSO is null!\n");
            return;
        }
        m_currentPipeline = std::static_pointer_cast<D3D12GraphicsPipeline>(pipeline);
        m_commandList->SetPipelineState(d3dPipeline->GetHandle());
        if (d3dPipeline->GetRootSignature())
            m_commandList->SetGraphicsRootSignature(d3dPipeline->GetRootSignature());
        m_commandList->IASetPrimitiveTopology(d3dPipeline->GetTopology());
        m_commandList->OMSetStencilRef(d3dPipeline->GetStencilReference());
        m_commandList->OMSetBlendFactor(d3dPipeline->GetBlendConstants());
        for (auto& bound : m_vertexBuffers) ApplyVertexBuffer(bound.first, bound.second.first, bound.second.second);
    }

    void D3D12CommandBufferEncoder::BindComputePipeline(const Ref<ComputePipeline>& pipeline)
    {
        auto* d3dPipeline = static_cast<D3D12ComputePipeline*>(pipeline.get());
        m_commandList->SetPipelineState(d3dPipeline->GetHandle());
        m_commandList->SetComputeRootSignature(d3dPipeline->GetRootSignature());
    }

    void D3D12CommandBufferEncoder::SetViewport(const Viewport& viewport)
    {
        D3D12_VIEWPORT vp;
        vp.TopLeftX = viewport.X;
        vp.TopLeftY = viewport.Y;
        vp.Width = viewport.Width;
        vp.Height = viewport.Height;
        vp.MinDepth = viewport.MinDepth;
        vp.MaxDepth = viewport.MaxDepth;
        m_commandList->RSSetViewports(1, &vp);
    }

    void D3D12CommandBufferEncoder::SetScissor(const Rect2D& scissor)
    {
        D3D12_RECT r{scissor.OffsetX, scissor.OffsetY,
                     static_cast<LONG>(scissor.OffsetX + scissor.Width),
                     static_cast<LONG>(scissor.OffsetY + scissor.Height)};
        m_commandList->RSSetScissorRects(1, &r);
    }

    void D3D12CommandBufferEncoder::BindVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        if (binding >= D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT || !buffer ||
            !(buffer->GetUsage() & BufferUsageFlags::VertexBuffer) || offset >= buffer->GetSize() ||
            offset > UINT_MAX || buffer->GetSize() - offset > UINT_MAX)
            throw std::invalid_argument("D3D12 invalid vertex buffer slot, usage or offset");
        bool replaced = false;
        for (auto& bound : m_vertexBuffers) if (bound.first == binding) { bound.second = {buffer, offset}; replaced = true; break; }
        if (!replaced) m_vertexBuffers.push_back({binding, {buffer, offset}});
        if (m_currentPipeline) ApplyVertexBuffer(binding, buffer, offset);
    }

    void D3D12CommandBufferEncoder::ApplyVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        auto* d3dBuf = static_cast<D3D12Buffer*>(buffer.get());
        const UINT stride = m_currentPipeline->GetVertexStride(binding);
        if (!stride) return; // It is legal to retain a buffer for another pipeline.
        D3D12_VERTEX_BUFFER_VIEW vbv{};
        vbv.BufferLocation = d3dBuf->GetHandle()->GetGPUVirtualAddress() + offset;
        vbv.SizeInBytes = static_cast<UINT>(buffer->GetSize() - offset);
        vbv.StrideInBytes = stride;
        m_commandList->IASetVertexBuffers(binding, 1, &vbv);
    }

    void D3D12CommandBufferEncoder::BindIndexBuffer(const Ref<Buffer>& buffer, uint64_t offset, IndexType indexType)
    {
        auto* d3dBuf = static_cast<D3D12Buffer*>(buffer.get());
        D3D12_INDEX_BUFFER_VIEW ibv{};
        ibv.BufferLocation = d3dBuf->GetHandle()->GetGPUVirtualAddress() + offset;
        ibv.SizeInBytes = static_cast<UINT>(buffer->GetSize() - offset);
        ibv.Format = (indexType == IndexType::UInt16) ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT;
        m_commandList->IASetIndexBuffer(&ibv);
    }

    void D3D12CommandBufferEncoder::BindDescriptorHeaps(uint32_t firstSet,std::span<const Ref<DescriptorSet>> sets)
    {
        if(sets.empty())return;
        std::array<ID3D12DescriptorHeap*,2> heaps{};
        for(auto& set:sets){
            auto ds=std::dynamic_pointer_cast<D3D12DescriptorSet>(set);
            if(!ds)throw std::invalid_argument("D3D12 descriptor belongs to another backend");
            std::array<ID3D12DescriptorHeap*,2> current{ds->GetCBVSRVUAVHeap(),ds->GetSamplerHeap()};
            if(heaps[0]&&heaps!=current)throw std::invalid_argument("D3D12 simultaneously bound descriptor sets must share one pool");
            heaps=current;
        }
        if(m_boundDescriptorHeaps==heaps)return;
        if(firstSet&&(m_boundDescriptorHeaps[0]||m_boundDescriptorHeaps[1]))
            throw std::invalid_argument("D3D12 partial descriptor bind must share the currently active pool");
        m_commandList->SetDescriptorHeaps(static_cast<UINT>(heaps.size()),heaps.data());
        m_boundDescriptorHeaps=heaps;
    }
    void D3D12CommandBufferEncoder::BindDescriptorSets(const Ref<GraphicsPipeline>& pipeline,uint32_t firstSet,std::span<const Ref<DescriptorSet>> sets)
    {
        auto p=std::dynamic_pointer_cast<D3D12GraphicsPipeline>(pipeline);
        auto layout=p?std::dynamic_pointer_cast<D3D12PipelineLayout>(p->GetLayout()):nullptr;
        if(!layout||firstSet+sets.size()>layout->GetCreateInfo().SetLayouts.size())throw std::invalid_argument("D3D12 descriptor sets exceed pipeline layout");
        BindDescriptorHeaps(firstSet,sets);
        for(uint32_t i=0;i<sets.size();++i){
            auto ds=std::static_pointer_cast<D3D12DescriptorSet>(sets[i]);
            auto table=layout->GetRootTables(firstSet+i);
            if(table.resources>=0&&ds->HasCBVSRVUAV())m_commandList->SetGraphicsRootDescriptorTable(table.resources,ds->GetCBVSRVUAVGPUHandle());
            if(table.samplers>=0&&ds->HasSamplers())m_commandList->SetGraphicsRootDescriptorTable(table.samplers,ds->GetSamplerGPUHandle());
        }
    }
    void D3D12CommandBufferEncoder::PushConstants(const Ref<GraphicsPipeline>& pipeline,
        ShaderStage stageFlags, uint32_t offset, uint32_t size, const void* data)
    {
        m_commandList->SetGraphicsRoot32BitConstants(0, size / 4, data, offset / 4);
    }

    void D3D12CommandBufferEncoder::Draw(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t firstVertex, uint32_t firstInstance)
    {
        m_commandList->DrawInstanced(vertexCount, instanceCount, firstVertex, firstInstance);
    }

    void D3D12CommandBufferEncoder::DrawIndexed(uint32_t indexCount, uint32_t instanceCount,
        uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
    {
        m_commandList->DrawIndexedInstanced(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }

    void D3D12CommandBufferEncoder::Dispatch(uint32_t x, uint32_t y, uint32_t z)
    {
        m_commandList->Dispatch(x, y, z);
    }

    void D3D12CommandBufferEncoder::BindComputeDescriptorSets(const Ref<ComputePipeline>& pipeline,uint32_t firstSet,std::span<const Ref<DescriptorSet>> sets)
    {
        auto p=std::dynamic_pointer_cast<D3D12ComputePipeline>(pipeline);
        auto layout=p?std::dynamic_pointer_cast<D3D12PipelineLayout>(p->GetLayout()):nullptr;
        if(!layout||firstSet+sets.size()>layout->GetCreateInfo().SetLayouts.size())throw std::invalid_argument("D3D12 compute descriptor sets exceed pipeline layout");
        BindDescriptorHeaps(firstSet,sets);
        for(uint32_t i=0;i<sets.size();++i){
            auto ds=std::static_pointer_cast<D3D12DescriptorSet>(sets[i]);
            auto table=layout->GetRootTables(firstSet+i);
            if(table.resources>=0&&ds->HasCBVSRVUAV())m_commandList->SetComputeRootDescriptorTable(table.resources,ds->GetCBVSRVUAVGPUHandle());
            if(table.samplers>=0&&ds->HasSamplers())m_commandList->SetComputeRootDescriptorTable(table.samplers,ds->GetSamplerGPUHandle());
        }
    }
    void D3D12CommandBufferEncoder::ComputePushConstants(const Ref<ComputePipeline>& pipeline,
        ShaderStage stageFlags, uint32_t offset, uint32_t size, const void* data)
    {
        m_commandList->SetComputeRoot32BitConstants(0, size / 4, data, offset / 4);
    }

    void D3D12CommandBufferEncoder::ResolveTexture(const Ref<Texture>& srcTexture,
        const Ref<Texture>& dstTexture, const ImageSubresourceLayers& srcSub,
        const ImageSubresourceLayers& dstSub)
    {
        auto* src = static_cast<D3D12Texture*>(srcTexture.get());
        auto* dst = static_cast<D3D12Texture*>(dstTexture.get());
        UINT srcSubresource = srcSub.MipLevel + srcSub.BaseArrayLayer * srcTexture->GetMipLevels();
        UINT dstSubresource = dstSub.MipLevel + dstSub.BaseArrayLayer * dstTexture->GetMipLevels();
        m_commandList->ResolveSubresource(dst->GetHandle(), dstSubresource,
                                           src->GetHandle(), srcSubresource,
                                           ToDXGIFormat(srcTexture->GetFormat()));
    }

    void D3D12CommandBufferEncoder::PipelineBarrier(SyncScope srcStage, SyncScope dstStage,
        std::span<const CMemoryBarrier> globalBarriers,
        std::span<const BufferBarrier> bufferBarriers,
        std::span<const TextureBarrier> textureBarriers)
    {
        std::vector<D3D12_RESOURCE_BARRIER> barriers;
        barriers.reserve(textureBarriers.size() + bufferBarriers.size());

        for (auto& tb : textureBarriers)
        {
            auto* d3dTex = static_cast<D3D12Texture*>(tb.Texture.get());
            D3D12_RESOURCE_BARRIER b{};
            const D3D12_RESOURCE_STATES stateBefore = ToD3D12ResourceState(tb.OldState);
            const D3D12_RESOURCE_STATES stateAfter = ToD3D12ResourceState(tb.NewState);
            if (stateBefore == stateAfter)
            {
                if (stateAfter == D3D12_RESOURCE_STATE_UNORDERED_ACCESS)
                {
                    b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
                    b.UAV.pResource = d3dTex->GetHandle();
                    barriers.push_back(b);
                }
                continue;
            }
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = d3dTex->GetHandle();
            b.Transition.StateBefore = stateBefore;
            b.Transition.StateAfter = stateAfter;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barriers.push_back(b);
            d3dTex->SetCurrentState(tb.NewState);
        }

        if (!barriers.empty())
            m_commandList->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
    }

    void D3D12CommandBufferEncoder::TransitionImage(const Ref<Texture>& texture,
        ImageTransition transition, const ImageSubresourceRange& range)
    {
        auto* d3dTex = static_cast<D3D12Texture*>(texture.get());
        ResourceState oldState = d3dTex->GetCurrentState();
        ResourceState newState = oldState;

        switch (transition)
        {
        case ImageTransition::UndefinedToColorAttachment:
        case ImageTransition::ShaderReadToColorAttachment:
        case ImageTransition::PresentToColorAttachment:
        case ImageTransition::TransferDstToColorAttachment:
        case ImageTransition::GeneralToColorAttachment:
            newState = ResourceState::RenderTarget; break;
        case ImageTransition::UndefinedToDepthAttachment:
            newState = ResourceState::DepthWrite; break;
        case ImageTransition::UndefinedToTransferDst:
        case ImageTransition::ShaderReadToTransferDst:
        case ImageTransition::GeneralToTransferDst:
            newState = ResourceState::CopyDest; break;
        case ImageTransition::UndefinedToShaderRead:
        case ImageTransition::ColorAttachmentToShaderRead:
        case ImageTransition::DepthAttachmentToShaderRead:
        case ImageTransition::TransferDstToShaderRead:
        case ImageTransition::TransferSrcToShaderRead:
        case ImageTransition::GeneralToShaderRead:
            newState = ResourceState::ShaderRead; break;
        case ImageTransition::ColorAttachmentToPresent:
            newState = ResourceState::Present; break;
        case ImageTransition::ColorAttachmentToTransferSrc:
        case ImageTransition::ShaderReadToTransferSrc:
            newState = ResourceState::CopySource; break;
        case ImageTransition::UndefinedToGeneral:
        case ImageTransition::ShaderReadToGeneral:
            newState = ResourceState::General; break;
        default: break;
        }

        TransitionTexture(*d3dTex, newState);
    }

    void D3D12CommandBufferEncoder::TransitionTexture(D3D12Texture& texture, ResourceState state)
    {
        const auto before = ToD3D12ResourceState(texture.GetCurrentState());
        const auto after = ToD3D12ResourceState(state);
        if (before != after)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = texture.GetHandle();
            barrier.Transition.StateBefore = before;
            barrier.Transition.StateAfter = after;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            m_commandList->ResourceBarrier(1, &barrier);
        }
        texture.SetCurrentState(state);
    }

    void D3D12CommandBufferEncoder::TransitionBuffer(const Ref<Buffer>& buffer,
        BufferTransition transition, uint64_t offset, uint64_t size)
    {
        // D3D12 buffer transitions are handled via resource barriers
        // Most buffer states in D3D12 don't require explicit transitions when using upload/readback heaps
    }

    void D3D12CommandBufferEncoder::ExecuteNative(const std::function<void(void*)>& func)
    {
        func(m_commandList.Get());
    }

    void* D3D12CommandBufferEncoder::GetNativeHandle() { return m_commandList.Get(); }

    void D3D12CommandBufferEncoder::CopyTexture2D(
        const Ref<Texture>& src, const Ref<Texture>& dst)
    {
        auto* d3dSrc = static_cast<D3D12Texture*>(src.get());
        auto* d3dDst = static_cast<D3D12Texture*>(dst.get());
        m_commandList->CopyResource(d3dDst->GetHandle(), d3dSrc->GetHandle());
    }

    void D3D12CommandBufferEncoder::CopyBufferToImage(const Ref<Buffer>& srcBuffer,
        const Ref<Texture>& dstImage, ImageLayout dstImageLayout, std::span<const BufferImageCopy> regions)
    {
        auto d3dSrc = std::dynamic_pointer_cast<D3D12Buffer>(srcBuffer);
        auto d3dDst = std::dynamic_pointer_cast<D3D12Texture>(dstImage);
        if (!d3dSrc || !d3dDst) throw std::invalid_argument("D3D12 texture upload requires valid resources");
        using namespace PortableTextureTransfer;
        for (auto& r : regions)
        {
            const auto layout=Validate(*srcBuffer,*dstImage,r);
            const uint64_t alignedRow=Align(layout.rowBytes,D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
            if (alignedRow>UINT_MAX) throw std::invalid_argument("D3D12 texture row too large");
            for(uint32_t layer=0;layer<layout.layers;++layer)
            {
                const uint64_t first=Add(r.BufferOffset,Mul(Mul(layer,layout.depth),layout.sliceStride));
                const bool direct=first%D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT==0 &&
                    layout.rowStride%D3D12_TEXTURE_DATA_PITCH_ALIGNMENT==0 && layout.rowStride<=UINT_MAX &&
                    (layout.depth==1 || layout.sliceStride==Mul(layout.rowStride,r.ImageExtentHeight));
                ID3D12Resource* copySrc=d3dSrc->GetHandle();
                UINT64 offset=first;
                UINT pitch=static_cast<UINT>(direct?layout.rowStride:alignedRow);
                if(!direct)
                {
                    auto dev=std::dynamic_pointer_cast<D3D12Device>(m_device);
                    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;
                    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
                    uint64_t destSlice=Mul(alignedRow,r.ImageExtentHeight);
                    desc.Width=Mul(destSlice,layout.depth);desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
                    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
                    ComPtr<ID3D12Resource> scratch;
                    CACAO_D3D12_CHECK(dev->GetHandle()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
                        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&scratch)));
                    for(uint32_t z=0;z<layout.depth;++z)
                        for(uint32_t y=0;y<r.ImageExtentHeight;++y)
                            m_commandList->CopyBufferRegion(scratch.Get(),z*destSlice+y*alignedRow,copySrc,
                                first+z*layout.sliceStride+y*layout.rowStride,layout.rowBytes);
                    D3D12_RESOURCE_BARRIER barrier{};barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                    barrier.Transition={scratch.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                        D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE};
                    m_commandList->ResourceBarrier(1,&barrier);
                    copySrc=scratch.Get();offset=0;m_transferScratch.push_back(std::move(scratch));
                }
                D3D12_TEXTURE_COPY_LOCATION src{};src.pResource=copySrc;src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                src.PlacedFootprint.Offset=offset;
                src.PlacedFootprint.Footprint={ToDXGIFormat(dstImage->GetFormat()),r.ImageExtentWidth,r.ImageExtentHeight,layout.depth,pitch};
                D3D12_TEXTURE_COPY_LOCATION dst{};dst.pResource=d3dDst->GetHandle();dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                dst.SubresourceIndex=CalcSubresource(r.ImageSubresource.MipLevel,r.ImageSubresource.BaseArrayLayer+layer,0,
                    dstImage->GetMipLevels(),dstImage->GetArrayLayers());
                D3D12_BOX box{0,0,0,r.ImageExtentWidth,r.ImageExtentHeight,layout.depth};
                m_commandList->CopyTextureRegion(&dst,r.ImageOffsetX,r.ImageOffsetY,r.ImageOffsetZ,&src,&box);
            }
        }
    }

    void D3D12CommandBufferEncoder::CopyBuffer(const Ref<Buffer>& srcBuffer,
        const Ref<Buffer>& dstBuffer, uint64_t srcOffset, uint64_t dstOffset, uint64_t size)
    {
        auto* src = static_cast<D3D12Buffer*>(srcBuffer.get());
        auto* dst = static_cast<D3D12Buffer*>(dstBuffer.get());
        m_commandList->CopyBufferRegion(dst->GetHandle(), dstOffset, src->GetHandle(), srcOffset, size);
    }

    void D3D12CommandBufferEncoder::DrawIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
        uint32_t drawCount, uint32_t stride)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto* d3dBuf = static_cast<D3D12Buffer*>(argBuffer.get());

        D3D12_INDIRECT_ARGUMENT_DESC argDesc{};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        D3D12_COMMAND_SIGNATURE_DESC sigDesc{};
        sigDesc.ByteStride = stride > 0 ? stride : sizeof(D3D12_DRAW_ARGUMENTS);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;

        ComPtr<ID3D12CommandSignature> cmdSig;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&cmdSig)));
        m_commandList->ExecuteIndirect(cmdSig.Get(), drawCount, d3dBuf->GetHandle(), offset, nullptr, 0);
    }

    void D3D12CommandBufferEncoder::DrawIndexedIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
        uint32_t drawCount, uint32_t stride)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto* d3dBuf = static_cast<D3D12Buffer*>(argBuffer.get());

        D3D12_INDIRECT_ARGUMENT_DESC argDesc{};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC sigDesc{};
        sigDesc.ByteStride = stride > 0 ? stride : sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;

        ComPtr<ID3D12CommandSignature> cmdSig;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&cmdSig)));
        m_commandList->ExecuteIndirect(cmdSig.Get(), drawCount, d3dBuf->GetHandle(), offset, nullptr, 0);
    }

    void D3D12CommandBufferEncoder::DispatchIndirect(const Ref<Buffer>& argBuffer, uint64_t offset)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto* d3dBuf = static_cast<D3D12Buffer*>(argBuffer.get());

        D3D12_INDIRECT_ARGUMENT_DESC argDesc{};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
        D3D12_COMMAND_SIGNATURE_DESC sigDesc{};
        sigDesc.ByteStride = sizeof(D3D12_DISPATCH_ARGUMENTS);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;

        ComPtr<ID3D12CommandSignature> cmdSig;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&cmdSig)));
        m_commandList->ExecuteIndirect(cmdSig.Get(), 1, d3dBuf->GetHandle(), offset, nullptr, 0);
    }

    void D3D12CommandBufferEncoder::DrawIndirectCount(const Ref<Buffer>& argBuffer, uint64_t offset,
        const Ref<Buffer>& countBuffer, uint64_t countOffset,
        uint32_t maxDrawCount, uint32_t stride)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto* d3dArg = static_cast<D3D12Buffer*>(argBuffer.get());
        auto* d3dCount = static_cast<D3D12Buffer*>(countBuffer.get());

        D3D12_INDIRECT_ARGUMENT_DESC argDesc{};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        D3D12_COMMAND_SIGNATURE_DESC sigDesc{};
        sigDesc.ByteStride = stride > 0 ? stride : sizeof(D3D12_DRAW_ARGUMENTS);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;

        ComPtr<ID3D12CommandSignature> cmdSig;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&cmdSig)));
        m_commandList->ExecuteIndirect(cmdSig.Get(), maxDrawCount,
            d3dArg->GetHandle(), offset,
            d3dCount->GetHandle(), countOffset);
    }

    void D3D12CommandBufferEncoder::DrawIndexedIndirectCount(const Ref<Buffer>& argBuffer, uint64_t offset,
        const Ref<Buffer>& countBuffer, uint64_t countOffset,
        uint32_t maxDrawCount, uint32_t stride)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto* d3dArg = static_cast<D3D12Buffer*>(argBuffer.get());
        auto* d3dCount = static_cast<D3D12Buffer*>(countBuffer.get());

        D3D12_INDIRECT_ARGUMENT_DESC argDesc{};
        argDesc.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC sigDesc{};
        sigDesc.ByteStride = stride > 0 ? stride : sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);
        sigDesc.NumArgumentDescs = 1;
        sigDesc.pArgumentDescs = &argDesc;

        ComPtr<ID3D12CommandSignature> cmdSig;
        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateCommandSignature(&sigDesc, nullptr, IID_PPV_ARGS(&cmdSig)));
        m_commandList->ExecuteIndirect(cmdSig.Get(), maxDrawCount,
            d3dArg->GetHandle(), offset,
            d3dCount->GetHandle(), countOffset);
    }

    void D3D12CommandBufferEncoder::DispatchMesh(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        ComPtr<ID3D12GraphicsCommandList6> cmdList6;
        if (SUCCEEDED(m_commandList->QueryInterface(IID_PPV_ARGS(&cmdList6))))
            cmdList6->DispatchMesh(groupCountX, groupCountY, groupCountZ);
    }

    void D3D12CommandBufferEncoder::BeginDebugLabel(const std::string& name, float r, float g, float b, float a)
    {
#ifdef USE_PIX
        PIXBeginEvent(m_commandList.Get(), PIX_COLOR(
            static_cast<BYTE>(r * 255), static_cast<BYTE>(g * 255), static_cast<BYTE>(b * 255)), name.c_str());
#endif
    }

    void D3D12CommandBufferEncoder::EndDebugLabel()
    {
#ifdef USE_PIX
        PIXEndEvent(m_commandList.Get());
#endif
    }

    void D3D12CommandBufferEncoder::InsertDebugLabel(const std::string& name, float r, float g, float b, float a)
    {
#ifdef USE_PIX
        PIXSetMarker(m_commandList.Get(), PIX_COLOR(
            static_cast<BYTE>(r * 255), static_cast<BYTE>(g * 255), static_cast<BYTE>(b * 255)), name.c_str());
#endif
    }

    void D3D12CommandBufferEncoder::BeginQuery(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        auto* d3dPool = static_cast<D3D12QueryPool*>(pool.get());
        D3D12_QUERY_TYPE qtype = D3D12_QUERY_TYPE_OCCLUSION;
        if (pool->GetType() == QueryType::Timestamp) qtype = D3D12_QUERY_TYPE_TIMESTAMP;
        else if (pool->GetType() == QueryType::PipelineStatistics) qtype = D3D12_QUERY_TYPE_PIPELINE_STATISTICS;
        m_commandList->BeginQuery(d3dPool->GetHeap(), qtype, queryIndex);
    }

    void D3D12CommandBufferEncoder::EndQuery(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        auto* d3dPool = static_cast<D3D12QueryPool*>(pool.get());
        D3D12_QUERY_TYPE qtype = D3D12_QUERY_TYPE_OCCLUSION;
        if (pool->GetType() == QueryType::Timestamp) qtype = D3D12_QUERY_TYPE_TIMESTAMP;
        else if (pool->GetType() == QueryType::PipelineStatistics) qtype = D3D12_QUERY_TYPE_PIPELINE_STATISTICS;
        m_commandList->EndQuery(d3dPool->GetHeap(), qtype, queryIndex);
    }

    void D3D12CommandBufferEncoder::WriteTimestamp(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        auto* d3dPool = static_cast<D3D12QueryPool*>(pool.get());
        m_commandList->EndQuery(d3dPool->GetHeap(), D3D12_QUERY_TYPE_TIMESTAMP, queryIndex);
    }

    void D3D12CommandBufferEncoder::ResetQueryPool(const Ref<QueryPool>& pool, uint32_t first, uint32_t count)
    {
        // D3D12: query pools don't need explicit reset
    }

    void D3D12CommandBufferEncoder::TraceRays(const Ref<ShaderBindingTable>& sbt,
                                               uint32_t w, uint32_t h, uint32_t d)
    {
        auto* d3dSBT = static_cast<D3D12ShaderBindingTable*>(sbt.get());
        auto desc = d3dSBT->GetDispatchRaysDesc(w, h, d);

        ComPtr<ID3D12GraphicsCommandList4> cmdList4;
        m_commandList->QueryInterface(IID_PPV_ARGS(&cmdList4));
        if (cmdList4)
            cmdList4->DispatchRays(&desc);
    }

    void D3D12CommandBufferEncoder::BindRayTracingPipeline(const Ref<RayTracingPipeline>& pipeline)
    {
        auto* d3dPipeline = static_cast<D3D12RayTracingPipeline*>(pipeline.get());
        ComPtr<ID3D12GraphicsCommandList4> cmdList4;
        m_commandList->QueryInterface(IID_PPV_ARGS(&cmdList4));
        if (cmdList4)
            cmdList4->SetPipelineState1(d3dPipeline->GetStateObject());

        auto* layout = static_cast<D3D12PipelineLayout*>(pipeline->GetLayout().get());
        m_commandList->SetComputeRootSignature(layout->GetHandle());
    }

    void D3D12CommandBufferEncoder::BindRayTracingDescriptorSets(
        const Ref<RayTracingPipeline>& pipeline, uint32_t firstSet,
        std::span<const Ref<DescriptorSet>> descriptorSets)
    {
        std::vector<ID3D12DescriptorHeap*> heaps;
        for (auto& ds : descriptorSets)
        {
            auto* d3dSet = static_cast<D3D12DescriptorSet*>(ds.get());
            if (d3dSet->GetCBVSRVUAVHeap())
            {
                bool found = false;
                for (auto h : heaps) if (h == d3dSet->GetCBVSRVUAVHeap()) { found = true; break; }
                if (!found) heaps.push_back(d3dSet->GetCBVSRVUAVHeap());
            }
            if (d3dSet->GetSamplerHeap())
            {
                bool found = false;
                for (auto h : heaps) if (h == d3dSet->GetSamplerHeap()) { found = true; break; }
                if (!found) heaps.push_back(d3dSet->GetSamplerHeap());
            }
        }
        if (!heaps.empty())
            m_commandList->SetDescriptorHeaps(static_cast<UINT>(heaps.size()), heaps.data());

        uint32_t rootIdx = firstSet;
        for (auto& ds : descriptorSets)
        {
            auto* d3dSet = static_cast<D3D12DescriptorSet*>(ds.get());
            if (d3dSet->HasCBVSRVUAV())
            {
                m_commandList->SetComputeRootDescriptorTable(rootIdx, d3dSet->GetCBVSRVUAVGPUHandle());
                rootIdx++;
            }
            if (d3dSet->HasSamplers())
            {
                m_commandList->SetComputeRootDescriptorTable(rootIdx, d3dSet->GetSamplerGPUHandle());
                rootIdx++;
            }
        }
    }

    void D3D12CommandBufferEncoder::MemoryBarrierFast(MemoryTransition transition)
    {
        D3D12_RESOURCE_BARRIER barrier = {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        barrier.UAV.pResource = nullptr;
        m_commandList->ResourceBarrier(1, &barrier);
    }

    void D3D12CommandBufferEncoder::BuildAccelerationStructure(const Ref<AccelerationStructure>& as)
    {
        auto* d3dAS = static_cast<D3D12AccelerationStructure*>(as.get());
        auto desc = d3dAS->GetBuildDesc();

        ComPtr<ID3D12GraphicsCommandList4> cmdList4;
        m_commandList->QueryInterface(IID_PPV_ARGS(&cmdList4));
        if (cmdList4)
            cmdList4->BuildRaytracingAccelerationStructure(&desc, 0, nullptr);
    }
}

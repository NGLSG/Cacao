#include "Impls/D3D11/D3D11CommandBufferEncoder.h"
#include "Impls/D3D11/D3D11Device.h"
#include "Buffer.h"
#include "Impls/D3D11/D3D11Buffer.h"
#include "Impls/D3D11/D3D11Texture.h"
#include "Impls/D3D11/D3D11Pipeline.h"
#include "Impls/D3D11/D3D11BindingGroup.h"
#include "../../PortableTextureTransfer.h"
#include "../../PortableResourceState.h"

namespace Cacao
{
    D3D11CommandBufferEncoder::D3D11CommandBufferEncoder(Ref<D3D11Device> device, CommandBufferType type)
        : m_device(std::move(device)), m_type(type)
    {
        if (type == CommandBufferType::Secondary)
        {
            CACAO_D3D11_CHECK(m_device->GetNativeDevice()->CreateDeferredContext(0,
                reinterpret_cast<ID3D11DeviceContext**>(m_context.GetAddressOf())));
            m_isDeferred = true;
        }
        else
        {
            m_context = m_device->GetImmediateContext();
            m_isDeferred = false;
        }
    }

    void D3D11CommandBufferEncoder::Reset() { /* DX11: no-op for immediate context */ }
    void D3D11CommandBufferEncoder::Begin(const CommandBufferBeginInfo& info) { m_currentPipeline.reset(); m_vertexBuffers.clear(); }
    void D3D11CommandBufferEncoder::End() { /* no-op for immediate context */ }

    void D3D11CommandBufferEncoder::BeginRendering(const RenderingInfo& info)
    {
#ifndef NDEBUG
        for (auto& att : info.ColorAttachments)
        {
            if (att.Texture && m_transitionedTextures.find(att.Texture.get()) == m_transitionedTextures.end())
            {
                fprintf(stderr, "[Cacao WARNING] DX11: Texture used in BeginRendering without TransitionImage(). "
                        "This will cause errors on Vulkan/DX12.\n");
            }
        }
#endif
        std::vector<ID3D11RenderTargetView*> rtvs;
        for (auto& att : info.ColorAttachments)
        {
            auto* d3dTex = static_cast<D3D11Texture*>(att.Texture.get());
            rtvs.push_back(d3dTex->GetRTV());
            if (att.LoadOp == AttachmentLoadOp::Clear)
                m_context->ClearRenderTargetView(d3dTex->GetRTV(), att.ClearValue.Color);
        }

        ID3D11DepthStencilView* dsv = nullptr;
        const RenderingAttachmentInfo* depthStencilAttachment = info.DepthAttachment
            ? info.DepthAttachment.get()
            : (info.StencilAttachment ? info.StencilAttachment.get() : nullptr);
        if (depthStencilAttachment)
        {
            auto* depthTex = static_cast<D3D11Texture*>(depthStencilAttachment->Texture.get());
            dsv = depthTex->GetDSV();
            if (depthStencilAttachment->LoadOp == AttachmentLoadOp::Clear)
            {
                UINT clearFlags = 0;
                if (info.DepthAttachment)
                    clearFlags |= D3D11_CLEAR_DEPTH;
                if (info.StencilAttachment)
                    clearFlags |= D3D11_CLEAR_STENCIL;
                m_context->ClearDepthStencilView(dsv, clearFlags,
                    depthStencilAttachment->ClearDepthStencil.Depth,
                    depthStencilAttachment->ClearDepthStencil.Stencil);
            }
        }

        m_context->OMSetRenderTargets(static_cast<UINT>(rtvs.size()), rtvs.data(), dsv);
    }

    void D3D11CommandBufferEncoder::EndRendering()
    {
        m_context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    void D3D11CommandBufferEncoder::BindGraphicsPipeline(const Ref<GraphicsPipeline>& pipeline)
    {
        auto* p = static_cast<D3D11GraphicsPipeline*>(pipeline.get());
        m_context->VSSetShader(p->GetVertexShader(), nullptr, 0);
        m_context->PSSetShader(p->GetPixelShader(), nullptr, 0);
        m_context->GSSetShader(p->GetGeometryShader(), nullptr, 0);
        m_context->IASetInputLayout(p->GetInputLayout());
        m_context->IASetPrimitiveTopology(p->GetTopology());
        m_context->RSSetState(p->GetRasterizerState());
        m_context->OMSetBlendState(p->GetBlendState(), p->GetBlendConstants(), p->GetSampleMask());
        m_context->OMSetDepthStencilState(p->GetDepthStencilState(), p->GetStencilReference());
        m_currentPipeline = std::static_pointer_cast<D3D11GraphicsPipeline>(pipeline);
        for (auto& bound : m_vertexBuffers) ApplyVertexBuffer(bound.first, bound.second.first, bound.second.second);
    }

    void D3D11CommandBufferEncoder::BindComputePipeline(const Ref<ComputePipeline>& pipeline)
    {
        auto* p = static_cast<D3D11ComputePipeline*>(pipeline.get());
        m_context->CSSetShader(p->GetComputeShader(), nullptr, 0);
    }

    void D3D11CommandBufferEncoder::SetViewport(const Viewport& viewport)
    {
        D3D11_VIEWPORT vp{viewport.X, viewport.Y, viewport.Width, viewport.Height,
                          viewport.MinDepth, viewport.MaxDepth};
        m_context->RSSetViewports(1, &vp);
    }

    void D3D11CommandBufferEncoder::SetScissor(const Rect2D& scissor)
    {
        D3D11_RECT r{scissor.OffsetX, scissor.OffsetY,
                     static_cast<LONG>(scissor.OffsetX + scissor.Width),
                     static_cast<LONG>(scissor.OffsetY + scissor.Height)};
        m_context->RSSetScissorRects(1, &r);
    }

    void D3D11CommandBufferEncoder::BindVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        if (binding >= D3D11_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT || !buffer ||
            !(buffer->GetUsage() & BufferUsageFlags::VertexBuffer) || offset >= buffer->GetSize() ||
            offset > UINT_MAX || buffer->GetSize() - offset > UINT_MAX)
            throw std::invalid_argument("D3D11 invalid vertex buffer slot, usage or offset");
        bool replaced = false;
        for (auto& bound : m_vertexBuffers) if (bound.first == binding) { bound.second = {buffer, offset}; replaced = true; break; }
        if (!replaced) m_vertexBuffers.push_back({binding, {buffer, offset}});
        if (m_currentPipeline) ApplyVertexBuffer(binding, buffer, offset);
    }

    void D3D11CommandBufferEncoder::ApplyVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        auto* d3dBuf = static_cast<D3D11Buffer*>(buffer.get());
        const UINT stride = m_currentPipeline->GetVertexStride(binding);
        if (!stride) return; // It is legal to retain a buffer for another pipeline.
        ID3D11Buffer* bufs[] = {d3dBuf->GetNativeBuffer()};
        UINT strides[] = {stride};
        UINT offsets[] = {static_cast<UINT>(offset)};
        m_context->IASetVertexBuffers(binding, 1, bufs, strides, offsets);
    }

    void D3D11CommandBufferEncoder::BindIndexBuffer(const Ref<Buffer>& buffer, uint64_t offset, IndexType indexType)
    {
#ifndef NDEBUG
        if (buffer && !(buffer->GetUsage() & BufferUsageFlags::IndexBuffer))
            fprintf(stderr, "[Cacao WARNING] DX11: BindIndexBuffer without IndexBuffer usage flag. "
                    "Vulkan will reject this.\n");
#endif
        auto* d3dBuf = static_cast<D3D11Buffer*>(buffer.get());
        DXGI_FORMAT fmt = (indexType == IndexType::UInt16) ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT;
        m_context->IASetIndexBuffer(d3dBuf->GetNativeBuffer(), fmt, static_cast<UINT>(offset));
    }

    void D3D11CommandBufferEncoder::BindDescriptorSets(const Ref<GraphicsPipeline>& pipeline,
        uint32_t firstSet, std::span<const Ref<DescriptorSet>> descriptorSets)
    {
        for (auto& ds : descriptorSets)
        {
            auto* d3dDS = static_cast<D3D11DescriptorSet*>(ds.get());
            d3dDS->Bind(m_context.Get(), ShaderStage::AllGraphics);
        }
    }

    void D3D11CommandBufferEncoder::PushConstants(const Ref<GraphicsPipeline>& pipeline,
        ShaderStage stageFlags, uint32_t offset, uint32_t size, const void* data)
    {
        uint32_t alignedSize = (size + 15) & ~15;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = alignedSize;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

        ComPtr<ID3D11Buffer> cb;
        HRESULT hr = m_device->GetNativeDevice()->CreateBuffer(&desc, nullptr, &cb);
        if (FAILED(hr) || !cb)
        {
            fprintf(stderr, "D3D11: PushConstants CreateBuffer failed: 0x%08lX\n",
                    static_cast<unsigned long>(hr));
            return;
        }
        m_context->UpdateSubresource(cb.Get(), 0, nullptr, data, 0, 0);

        constexpr UINT slot = 15;
        ID3D11Buffer* bufs[] = {cb.Get()};
        if (stageFlags & ShaderStage::Vertex) m_context->VSSetConstantBuffers(slot, 1, bufs);
        if (stageFlags & ShaderStage::Fragment) m_context->PSSetConstantBuffers(slot, 1, bufs);
        if (stageFlags & ShaderStage::Geometry) m_context->GSSetConstantBuffers(slot, 1, bufs);
    }

    void D3D11CommandBufferEncoder::Draw(uint32_t vertexCount, uint32_t instanceCount,
        uint32_t firstVertex, uint32_t firstInstance)
    {
        m_context->DrawInstanced(vertexCount, instanceCount, firstVertex, firstInstance);
    }

    void D3D11CommandBufferEncoder::DrawIndexed(uint32_t indexCount, uint32_t instanceCount,
        uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
    {
        m_context->DrawIndexedInstanced(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    }

    void D3D11CommandBufferEncoder::Dispatch(uint32_t x, uint32_t y, uint32_t z)
    {
        m_context->Dispatch(x, y, z);
    }

    void D3D11CommandBufferEncoder::BindComputeDescriptorSets(const Ref<ComputePipeline>& pipeline,
        uint32_t firstSet, std::span<const Ref<DescriptorSet>> descriptorSets)
    {
        for (auto& ds : descriptorSets)
        {
            auto* d3dDS = static_cast<D3D11DescriptorSet*>(ds.get());
            d3dDS->Bind(m_context.Get(), ShaderStage::Compute);
        }
    }

    void D3D11CommandBufferEncoder::ComputePushConstants(const Ref<ComputePipeline>& pipeline,
        ShaderStage stageFlags, uint32_t offset, uint32_t size, const void* data)
    {
        uint32_t alignedSize = (size + 15) & ~15;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = alignedSize;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

        ComPtr<ID3D11Buffer> cb;
        HRESULT hr = m_device->GetNativeDevice()->CreateBuffer(&desc, nullptr, &cb);
        if (FAILED(hr) || !cb)
        {
            fprintf(stderr, "D3D11: ComputePushConstants CreateBuffer failed: 0x%08lX\n",
                    static_cast<unsigned long>(hr));
            return;
        }
        m_context->UpdateSubresource(cb.Get(), 0, nullptr, data, 0, 0);
        ID3D11Buffer* bufs[] = {cb.Get()};
        m_context->CSSetConstantBuffers(15, 1, bufs);
    }

    void D3D11CommandBufferEncoder::PipelineBarrier(SyncScope srcStage, SyncScope dstStage,
        std::span<const CMemoryBarrier> globalBarriers,
        std::span<const BufferBarrier> bufferBarriers,
        std::span<const TextureBarrier> textureBarriers)
    {
        // DX11: no explicit barriers, driver manages resource hazards
    }

    void D3D11CommandBufferEncoder::TransitionImage(const Ref<Texture>& texture,
        ImageTransition transition, const ImageSubresourceRange& range)
    {
        if(auto native=std::dynamic_pointer_cast<D3D11Texture>(texture))native->SetCurrentState(StateAfter(transition));
#ifndef NDEBUG
        if (texture)
            m_transitionedTextures.insert(texture.get());
#endif
    }

    void D3D11CommandBufferEncoder::TransitionBuffer(const Ref<Buffer>& buffer,
        BufferTransition transition, uint64_t offset, uint64_t size)
    {
        // DX11: no-op
    }

    void D3D11CommandBufferEncoder::ExecuteNative(const std::function<void(void*)>& func)
    {
        func(m_context.Get());
    }

    void* D3D11CommandBufferEncoder::GetNativeHandle() { return m_context.Get(); }

    void D3D11CommandBufferEncoder::CopyBufferToImage(const Ref<Buffer>& srcBuffer,
        const Ref<Texture>& dstImage, ResourceState dstImageLayout,
        std::span<const BufferImageCopy> regions)
    {
#ifndef NDEBUG
        if (dstImage && m_transitionedTextures.find(dstImage.get()) == m_transitionedTextures.end())
            fprintf(stderr, "[Cacao WARNING] DX11: CopyBufferToImage without TransitionImage(). "
                    "Vulkan/DX12 will fail.\n");
#endif
        auto* srcBuf = static_cast<D3D11Buffer*>(srcBuffer.get());
        auto* dstTex = static_cast<D3D11Texture*>(dstImage.get());
        if (!srcBuf || !dstTex || !dstTex->GetNativeTexture()) return;

        for(const auto& r:regions) PortableTextureTransfer::Validate(*srcBuffer,*dstImage,r);
        // D3D11 has no direct buffer-to-image transfer. Read the true buffer contents
        // through a CPU-readable staging resource (never WRITE_DISCARD a live source).
        ID3D11Buffer* source=srcBuf->GetNativeBuffer();
        D3D11_BUFFER_DESC desc{};source->GetDesc(&desc);
        auto* immediate=m_device->GetImmediateContext();
        ComPtr<ID3D11Buffer> staging;
        if(desc.Usage!=D3D11_USAGE_STAGING || !(desc.CPUAccessFlags&D3D11_CPU_ACCESS_READ)){
            if(m_isDeferred)throw std::invalid_argument("D3D11 GPU-buffer texture copy requires a primary encoder");
            desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;desc.MiscFlags=0;desc.StructureByteStride=0;
            CACAO_D3D11_CHECK(m_device->GetNativeDevice()->CreateBuffer(&desc,nullptr,&staging));
            immediate->CopyResource(staging.Get(),source);source=staging.Get();
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        CACAO_D3D11_CHECK(immediate->Map(source,0,D3D11_MAP_READ,0,&mapped));
        try{
            for(const auto& r:regions)
            {
                const auto l=PortableTextureTransfer::Validate(*srcBuffer,*dstImage,r);
                if(l.rowStride>UINT_MAX||l.sliceStride>UINT_MAX)throw std::invalid_argument("D3D11 texture transfer pitch too large");
                for(uint32_t layer=0;layer<l.layers;++layer)
                {
                    uint32_t sub=D3D11CalcSubresource(r.ImageSubresource.MipLevel,r.ImageSubresource.BaseArrayLayer+layer,dstImage->GetMipLevels());
                    const uint8_t* srcData=static_cast<const uint8_t*>(mapped.pData)+r.BufferOffset+layer*l.depth*l.sliceStride;
                    D3D11_BOX box{static_cast<UINT>(r.ImageOffsetX),static_cast<UINT>(r.ImageOffsetY),static_cast<UINT>(r.ImageOffsetZ),
                        static_cast<UINT>(r.ImageOffsetX)+r.ImageExtentWidth,static_cast<UINT>(r.ImageOffsetY)+r.ImageExtentHeight,
                        static_cast<UINT>(r.ImageOffsetZ)+r.ImageExtentDepth};
                    m_context->UpdateSubresource(dstTex->GetNativeTexture(),sub,&box,srcData,
                        static_cast<UINT>(l.rowStride),static_cast<UINT>(l.sliceStride));
                }
            }
        }catch(...){immediate->Unmap(source,0);throw;}
        immediate->Unmap(source,0);
    }

    void D3D11CommandBufferEncoder::CopyTexture2D(const Ref<Texture>& src, const Ref<Texture>& dst)
    {
        auto* srcTex = static_cast<D3D11Texture*>(src.get());
        auto* dstTex = static_cast<D3D11Texture*>(dst.get());
        if (src->GetWidth() == dst->GetWidth() && src->GetHeight() == dst->GetHeight())
            m_context->CopyResource(dstTex->GetNativeTexture(), srcTex->GetNativeTexture());
        else
        {
            D3D11_BOX box = {0, 0, 0,
                std::min(src->GetWidth(), dst->GetWidth()),
                std::min(src->GetHeight(), dst->GetHeight()), 1};
            m_context->CopySubresourceRegion(dstTex->GetNativeTexture(), 0, 0, 0, 0,
                srcTex->GetNativeTexture(), 0, &box);
        }
    }

    void D3D11CommandBufferEncoder::CopyBuffer(const Ref<Buffer>& srcBuffer,
        const Ref<Buffer>& dstBuffer, uint64_t srcOffset, uint64_t dstOffset, uint64_t size)
    {
        auto* src = static_cast<D3D11Buffer*>(srcBuffer.get());
        auto* dst = static_cast<D3D11Buffer*>(dstBuffer.get());
        D3D11_BOX box{static_cast<UINT>(srcOffset), 0, 0,
                      static_cast<UINT>(srcOffset + size), 1, 1};
        m_context->CopySubresourceRegion(dst->GetNativeBuffer(), 0,
            static_cast<UINT>(dstOffset), 0, 0, src->GetNativeBuffer(), 0, &box);
    }

    void D3D11CommandBufferEncoder::ResolveTexture(const Ref<Texture>& srcTexture,
        const Ref<Texture>& dstTexture, const ImageSubresourceLayers& srcSub,
        const ImageSubresourceLayers& dstSub)
    {
        auto* src = static_cast<D3D11Texture*>(srcTexture.get());
        auto* dst = static_cast<D3D11Texture*>(dstTexture.get());
        DXGI_FORMAT format = D3D11_ToDXGIFormat(src->GetFormat());
        m_context->ResolveSubresource(dst->GetNativeTexture(), dstSub.MipLevel,
                                       src->GetNativeTexture(), srcSub.MipLevel, format);
    }

    void D3D11CommandBufferEncoder::DrawIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                                  uint32_t drawCount, uint32_t stride)
    {
        auto* buf = static_cast<D3D11Buffer*>(argBuffer.get());
        for (uint32_t i = 0; i < drawCount; ++i)
        {
            m_context->DrawInstancedIndirect(buf->GetNativeBuffer(),
                static_cast<UINT>(offset + i * stride));
        }
    }

    void D3D11CommandBufferEncoder::DrawIndexedIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                                         uint32_t drawCount, uint32_t stride)
    {
        auto* buf = static_cast<D3D11Buffer*>(argBuffer.get());
        for (uint32_t i = 0; i < drawCount; ++i)
        {
            m_context->DrawIndexedInstancedIndirect(buf->GetNativeBuffer(),
                static_cast<UINT>(offset + i * stride));
        }
    }

    void D3D11CommandBufferEncoder::DispatchIndirect(const Ref<Buffer>& argBuffer, uint64_t offset)
    {
        auto* buf = static_cast<D3D11Buffer*>(argBuffer.get());
        m_context->DispatchIndirect(buf->GetNativeBuffer(), static_cast<UINT>(offset));
    }
}

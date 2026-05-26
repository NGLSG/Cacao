#include "Impls/D3D12/D3D12Pipeline.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12PipelineLayout.h"
#include "Impls/D3D12/D3D12Common.h"
#include <atomic>

namespace { std::atomic<uint64_t> g_psoCounter{0}; }

namespace Cacao
{
    static D3D12_COMPARISON_FUNC ToD3D12CompareFunc(CompareOp op)
    {
        switch (op)
        {
        case CompareOp::Never:          return D3D12_COMPARISON_FUNC_NEVER;
        case CompareOp::Less:           return D3D12_COMPARISON_FUNC_LESS;
        case CompareOp::Equal:          return D3D12_COMPARISON_FUNC_EQUAL;
        case CompareOp::LessOrEqual:    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
        case CompareOp::Greater:        return D3D12_COMPARISON_FUNC_GREATER;
        case CompareOp::NotEqual:       return D3D12_COMPARISON_FUNC_NOT_EQUAL;
        case CompareOp::GreaterOrEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
        case CompareOp::Always:         return D3D12_COMPARISON_FUNC_ALWAYS;
        default:                        return D3D12_COMPARISON_FUNC_LESS;
        }
    }

    static D3D12_STENCIL_OP ToD3D12StencilOp(StencilOp op)
    {
        switch (op)
        {
        case StencilOp::Keep:              return D3D12_STENCIL_OP_KEEP;
        case StencilOp::Zero:              return D3D12_STENCIL_OP_ZERO;
        case StencilOp::Replace:           return D3D12_STENCIL_OP_REPLACE;
        case StencilOp::IncrementAndClamp: return D3D12_STENCIL_OP_INCR_SAT;
        case StencilOp::DecrementAndClamp: return D3D12_STENCIL_OP_DECR_SAT;
        case StencilOp::Invert:            return D3D12_STENCIL_OP_INVERT;
        case StencilOp::IncrementWrap:     return D3D12_STENCIL_OP_INCR;
        case StencilOp::DecrementWrap:     return D3D12_STENCIL_OP_DECR;
        default:                           return D3D12_STENCIL_OP_KEEP;
        }
    }

    static D3D12_DEPTH_STENCILOP_DESC ToD3D12StencilFace(const StencilOpState& state)
    {
        D3D12_DEPTH_STENCILOP_DESC out{};
        out.StencilFailOp = ToD3D12StencilOp(state.FailOp);
        out.StencilDepthFailOp = ToD3D12StencilOp(state.DepthFailOp);
        out.StencilPassOp = ToD3D12StencilOp(state.PassOp);
        out.StencilFunc = ToD3D12CompareFunc(state.CompareOp);
        return out;
    }

    D3D12GraphicsPipeline::D3D12GraphicsPipeline(const Ref<Device>& device,
                                                  const GraphicsPipelineCreateInfo& info)
        : m_device(device), m_layout(info.Layout), m_vertexBindings(info.VertexBindings)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);

        if (info.Layout)
        {
            auto d3dLayout = std::dynamic_pointer_cast<D3D12PipelineLayout>(info.Layout);
            if (d3dLayout && d3dLayout->GetHandle())
                m_rootSignature = d3dLayout->GetHandle();
        }

        if (!m_rootSignature)
        {
            D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
            rsDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
            ComPtr<ID3DBlob> signatureBlob, errorBlob;
            HRESULT hrSerialize = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
            if (FAILED(hrSerialize))
            {
                if (errorBlob)
                {
                    fprintf(stderr, "D3D12: SerializeRootSignature failed: %.*s\n",
                            static_cast<int>(errorBlob->GetBufferSize()),
                            static_cast<const char*>(errorBlob->GetBufferPointer()));
                }
                throw std::runtime_error("D3D12GraphicsPipeline: D3D12SerializeRootSignature failed");
            }
            CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateRootSignature(0, signatureBlob->GetBufferPointer(),
                signatureBlob->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature)));
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_rootSignature.Get();

        // Shader bytecode from ShaderModule(s)
        for (auto& shader : info.Shaders)
        {
            auto& blob = shader->GetBlob();
            if (shader->GetStage() & ShaderStage::Vertex)
                psoDesc.VS = {blob.Data.data(), blob.Data.size()};
            else if (shader->GetStage() & ShaderStage::Fragment)
                psoDesc.PS = {blob.Data.data(), blob.Data.size()};
        }

        // Input layout from VertexAttributes
        std::vector<D3D12_INPUT_ELEMENT_DESC> inputElements;
        for (auto& attr : info.VertexAttributes)
        {
            D3D12_INPUT_ELEMENT_DESC elem = {};
            elem.SemanticName = attr.SemanticName.c_str();
            elem.SemanticIndex = (attr.SemanticIndex != UINT32_MAX) ? attr.SemanticIndex : attr.Location;
            elem.Format = ToDXGIFormat(attr.Format);
            elem.InputSlot = attr.Binding;
            elem.AlignedByteOffset = attr.Offset;
            elem.InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
            inputElements.push_back(elem);
        }
        psoDesc.InputLayout = {inputElements.data(), static_cast<UINT>(inputElements.size())};

        // Rasterizer
        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        switch (info.Rasterizer.CullMode)
        {
        case CullMode::None:  psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; break;
        case CullMode::Front: psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_FRONT; break;
        case CullMode::Back:  psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK; break;
        default:              psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK; break;
        }
        psoDesc.RasterizerState.FrontCounterClockwise =
            (info.Rasterizer.FrontFace == FrontFace::CounterClockwise) ? TRUE : FALSE;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;

        // Depth-Stencil
        psoDesc.DepthStencilState.DepthEnable = info.DepthStencil.DepthTestEnable ? TRUE : FALSE;
        psoDesc.DepthStencilState.DepthWriteMask = info.DepthStencil.DepthWriteEnable
            ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        psoDesc.DepthStencilState.DepthFunc = ToD3D12CompareFunc(info.DepthStencil.DepthCompareOp);
        psoDesc.DepthStencilState.StencilEnable = info.DepthStencil.StencilTestEnable ? TRUE : FALSE;
        psoDesc.DepthStencilState.StencilReadMask = static_cast<UINT8>(info.DepthStencil.StencilReadMask);
        psoDesc.DepthStencilState.StencilWriteMask = static_cast<UINT8>(info.DepthStencil.StencilWriteMask);
        psoDesc.DepthStencilState.FrontFace = ToD3D12StencilFace(info.DepthStencil.Front);
        psoDesc.DepthStencilState.BackFace = ToD3D12StencilFace(info.DepthStencil.Back);
        m_stencilReference = info.DepthStencil.Front.Reference;

        // Blend
        psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (!info.ColorBlend.Attachments.empty() && info.ColorBlend.Attachments[0].BlendEnable)
        {
            auto& blend = info.ColorBlend.Attachments[0];
            psoDesc.BlendState.RenderTarget[0].BlendEnable = TRUE;
            psoDesc.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
            psoDesc.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
            psoDesc.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            psoDesc.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            psoDesc.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
            psoDesc.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
        }

        // Multisample
        psoDesc.SampleMask = UINT_MAX;
        psoDesc.SampleDesc.Count = info.Multisample.RasterizationSamples;

        // Topology
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

        // Render target formats
        psoDesc.NumRenderTargets = static_cast<UINT>(info.ColorAttachmentFormats.size());
        for (uint32_t i = 0; i < info.ColorAttachmentFormats.size() && i < 8; i++)
            psoDesc.RTVFormats[i] = ToDXGIFormat(info.ColorAttachmentFormats[i]);

        if (info.DepthStencilFormat != Format::UNDEFINED)
            psoDesc.DSVFormat = ToDXGIFormat(info.DepthStencilFormat);

        if (psoDesc.SampleDesc.Count == 0) psoDesc.SampleDesc.Count = 1;

        wchar_t psoName[64];
        swprintf_s(psoName, L"gfx_%llu", g_psoCounter.fetch_add(1));

        auto* lib = d3dDevice->GetPipelineLibrary();
        HRESULT hr = E_FAIL;
        if (lib)
            hr = lib->LoadGraphicsPipeline(psoName, &psoDesc, IID_PPV_ARGS(&m_pipelineState));
        if (FAILED(hr))
        {
            hr = d3dDevice->GetHandle()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_pipelineState));
            if (FAILED(hr))
                fprintf(stderr, "D3D12: CreateGraphicsPipelineState FAILED: 0x%08X\n", (unsigned)hr);
            else
                d3dDevice->StorePSO(psoName, m_pipelineState.Get());
        }
        m_topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    }

    D3D12ComputePipeline::D3D12ComputePipeline(const Ref<Device>& device,
                                                const ComputePipelineCreateInfo& info)
        : m_device(device), m_layout(info.Layout)
    {
        auto d3dDevice = std::dynamic_pointer_cast<D3D12Device>(device);

        if (auto d3dLayout = std::dynamic_pointer_cast<D3D12PipelineLayout>(info.Layout))
            m_rootSignature = ComPtr<ID3D12RootSignature>(d3dLayout->GetHandle());

        if (!m_rootSignature)
        {
            D3D12_ROOT_SIGNATURE_DESC rsDesc = {};
            ComPtr<ID3DBlob> signatureBlob, errorBlob;
            HRESULT hrSerialize = D3D12SerializeRootSignature(&rsDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
            if (FAILED(hrSerialize))
            {
                if (errorBlob)
                {
                    fprintf(stderr, "D3D12: SerializeRootSignature failed: %.*s\n",
                            static_cast<int>(errorBlob->GetBufferSize()),
                            static_cast<const char*>(errorBlob->GetBufferPointer()));
                }
                throw std::runtime_error("D3D12ComputePipeline: D3D12SerializeRootSignature failed");
            }
            CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateRootSignature(0, signatureBlob->GetBufferPointer(),
                signatureBlob->GetBufferSize(), IID_PPV_ARGS(&m_rootSignature)));
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_rootSignature.Get();

        if (info.ComputeShader)
        {
            auto& blob = info.ComputeShader->GetBlob();
            psoDesc.CS = {blob.Data.data(), blob.Data.size()};
        }

        CACAO_D3D12_CHECK(d3dDevice->GetHandle()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&m_pipelineState)));
    }
}

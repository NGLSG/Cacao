#include "Impls/D3D12/D3D12Pipeline.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12PipelineLayout.h"
#include "Impls/D3D12/D3D12Common.h"
#include <atomic>
#include <algorithm>
#include "../../VertexInputValidation.h"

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

    static D3D12_BLEND ToD3D12Blend(BlendFactor factor)
    {
        switch (factor)
        {
        case BlendFactor::Zero:                  return D3D12_BLEND_ZERO;
        case BlendFactor::One:                   return D3D12_BLEND_ONE;
        case BlendFactor::SrcColor:              return D3D12_BLEND_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor:      return D3D12_BLEND_INV_SRC_COLOR;
        case BlendFactor::DstColor:              return D3D12_BLEND_DEST_COLOR;
        case BlendFactor::OneMinusDstColor:      return D3D12_BLEND_INV_DEST_COLOR;
        case BlendFactor::SrcAlpha:              return D3D12_BLEND_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha:      return D3D12_BLEND_INV_SRC_ALPHA;
        case BlendFactor::DstAlpha:              return D3D12_BLEND_DEST_ALPHA;
        case BlendFactor::OneMinusDstAlpha:      return D3D12_BLEND_INV_DEST_ALPHA;
        case BlendFactor::ConstantColor:         return D3D12_BLEND_BLEND_FACTOR;
        case BlendFactor::OneMinusConstantColor: return D3D12_BLEND_INV_BLEND_FACTOR;
        case BlendFactor::SrcAlphaSaturate:      return D3D12_BLEND_SRC_ALPHA_SAT;
        default:                                 return D3D12_BLEND_ONE;
        }
    }

    static D3D12_BLEND_OP ToD3D12BlendOp(BlendOp op)
    {
        switch (op)
        {
        case BlendOp::Add:             return D3D12_BLEND_OP_ADD;
        case BlendOp::Subtract:        return D3D12_BLEND_OP_SUBTRACT;
        case BlendOp::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
        case BlendOp::Min:             return D3D12_BLEND_OP_MIN;
        case BlendOp::Max:             return D3D12_BLEND_OP_MAX;
        default:                       return D3D12_BLEND_OP_ADD;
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

    static D3D12_LOGIC_OP ToD3D12LogicOp(LogicOp op)
    {
        switch (op)
        {
        case LogicOp::Clear: return D3D12_LOGIC_OP_CLEAR;
        case LogicOp::And: return D3D12_LOGIC_OP_AND;
        case LogicOp::AndReverse: return D3D12_LOGIC_OP_AND_REVERSE;
        case LogicOp::Copy: return D3D12_LOGIC_OP_COPY;
        case LogicOp::AndInverted: return D3D12_LOGIC_OP_AND_INVERTED;
        case LogicOp::NoOp: return D3D12_LOGIC_OP_NOOP;
        case LogicOp::Xor: return D3D12_LOGIC_OP_XOR;
        case LogicOp::Or: return D3D12_LOGIC_OP_OR;
        case LogicOp::Nor: return D3D12_LOGIC_OP_NOR;
        case LogicOp::Equiv: return D3D12_LOGIC_OP_EQUIV;
        case LogicOp::Invert: return D3D12_LOGIC_OP_INVERT;
        case LogicOp::OrReverse: return D3D12_LOGIC_OP_OR_REVERSE;
        case LogicOp::CopyInverted: return D3D12_LOGIC_OP_COPY_INVERTED;
        case LogicOp::OrInverted: return D3D12_LOGIC_OP_OR_INVERTED;
        case LogicOp::Nand: return D3D12_LOGIC_OP_NAND;
        case LogicOp::Set: return D3D12_LOGIC_OP_SET;
        default: throw std::invalid_argument("D3D12 invalid logic operation");
        }
    }

    D3D12GraphicsPipeline::D3D12GraphicsPipeline(const Ref<Device>& device,
                                                  const GraphicsPipelineCreateInfo& info)
        : m_device(device), m_layout(info.Layout), m_vertexBindings(info.VertexBindings)
    {
        VertexInput::Validate(info, D3D12_IA_VERTEX_INPUT_RESOURCE_SLOT_COUNT, D3D12_IA_VERTEX_INPUT_STRUCTURE_ELEMENT_COUNT, D3D12_REQ_MULTI_ELEMENT_STRUCTURE_SIZE_IN_BYTES);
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
            D3D12_SHADER_BYTECODE bytecode{blob.Data.data(), blob.Data.size()};
            switch(shader->GetStage())
            {
            case ShaderStage::Vertex: psoDesc.VS = bytecode; break;
            case ShaderStage::Fragment: psoDesc.PS = bytecode; break;
            case ShaderStage::Geometry: psoDesc.GS = bytecode; break;
            case ShaderStage::TessellationControl: psoDesc.HS = bytecode; break;
            case ShaderStage::TessellationEvaluation: psoDesc.DS = bytecode; break;
            default: throw std::invalid_argument("D3D12 graphics pipeline unsupported shader stage; use dedicated mesh/ray pipeline");
            }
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
            const auto* binding = VertexInput::Find(info.VertexBindings, attr.Binding);
            const bool instance = binding->InputRate == VertexInputRate::Instance;
            elem.InputSlotClass = instance ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA
                                           : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
            elem.InstanceDataStepRate = instance ? 1u : 0u;
            D3D12_FEATURE_DATA_FORMAT_SUPPORT support{elem.Format};
            if (elem.Format == DXGI_FORMAT_UNKNOWN ||
                FAILED(d3dDevice->GetHandle()->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) ||
                !(support.Support1 & D3D12_FORMAT_SUPPORT1_IA_VERTEX_BUFFER))
                throw std::invalid_argument("D3D12 unsupported vertex input format");
            inputElements.push_back(elem);
        }
        psoDesc.InputLayout = {inputElements.data(), static_cast<UINT>(inputElements.size())};

        // Rasterizer
        if (info.Rasterizer.PolygonMode == PolygonMode::Point || info.Rasterizer.CullMode == CullMode::FrontAndBack ||
            info.Rasterizer.RasterizerDiscardEnable || info.Rasterizer.LineWidth != 1.0f)
            throw std::invalid_argument("D3D12 unsupported rasterizer point/fill, cull-both, discard or wide-line state");
        psoDesc.RasterizerState.FillMode = info.Rasterizer.PolygonMode == PolygonMode::Line ?
            D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
        switch (info.Rasterizer.CullMode)
        {
        case CullMode::None:  psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; break;
        case CullMode::Front: psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_FRONT; break;
        case CullMode::Back:  psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK; break;
        default:              psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK; break;
        }
        psoDesc.RasterizerState.FrontCounterClockwise =
            (info.Rasterizer.FrontFace == FrontFace::CounterClockwise) ? TRUE : FALSE;
        psoDesc.RasterizerState.DepthClipEnable = !info.Rasterizer.DepthClampEnable;
        if (info.Rasterizer.DepthBiasEnable)
        {
            psoDesc.RasterizerState.DepthBias = static_cast<INT>(info.Rasterizer.DepthBiasConstantFactor);
            psoDesc.RasterizerState.DepthBiasClamp = info.Rasterizer.DepthBiasClamp;
            psoDesc.RasterizerState.SlopeScaledDepthBias = info.Rasterizer.DepthBiasSlopeFactor;
        }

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

        // Blend. Each render target keeps its own factors, operations and write mask.
        if (info.ColorBlend.Attachments.size() > info.ColorAttachmentFormats.size() ||
            info.ColorAttachmentFormats.size() > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT)
            throw std::invalid_argument("D3D12 invalid color attachment/blend count");
        psoDesc.BlendState.AlphaToCoverageEnable = info.Multisample.AlphaToCoverageEnable;
        psoDesc.BlendState.IndependentBlendEnable = info.ColorAttachmentFormats.size() > 1 && !info.ColorBlend.LogicOpEnable;
        if (info.ColorBlend.LogicOpEnable && info.ColorAttachmentFormats.size() > 1)
            throw std::invalid_argument("D3D12 logic operation with multiple targets unsupported");
        for (size_t i = 0; i < info.ColorAttachmentFormats.size(); ++i)
        {
            const ColorBlendAttachmentState defaults{};
            const auto& blend = i < info.ColorBlend.Attachments.size() ? info.ColorBlend.Attachments[i] : defaults;
            auto& out = psoDesc.BlendState.RenderTarget[i];
            out.BlendEnable = blend.BlendEnable;
            out.LogicOpEnable = info.ColorBlend.LogicOpEnable;
            if (out.BlendEnable && out.LogicOpEnable)
                throw std::invalid_argument("D3D12 blending and logic operation cannot be enabled together");
            if (out.LogicOpEnable)
                out.LogicOp = ToD3D12LogicOp(info.ColorBlend.LogicOp);
            out.SrcBlend = ToD3D12Blend(blend.SrcColorBlendFactor);
            out.DestBlend = ToD3D12Blend(blend.DstColorBlendFactor);
            out.BlendOp = ToD3D12BlendOp(blend.ColorBlendOp);
            out.SrcBlendAlpha = ToD3D12Blend(blend.SrcAlphaBlendFactor);
            out.DestBlendAlpha = ToD3D12Blend(blend.DstAlphaBlendFactor);
            out.BlendOpAlpha = ToD3D12BlendOp(blend.AlphaBlendOp);
            out.RenderTargetWriteMask = static_cast<UINT8>(blend.ColorWriteMask);
        }
        std::copy_n(info.ColorBlend.BlendConstants, 4, m_blendConstants);

        // Multisample
        if (info.Multisample.SampleShadingEnable || info.Multisample.AlphaToOneEnable || info.Multisample.SampleMask.size() > 1)
            throw std::invalid_argument("D3D12 unsupported pipeline sample shading, alpha-to-one or multiword sample mask");
        psoDesc.SampleMask = info.Multisample.SampleMask.empty() ? UINT_MAX : info.Multisample.SampleMask[0];
        psoDesc.SampleDesc.Count = info.Multisample.RasterizationSamples;

        // Topology
        if (info.InputAssembly.PrimitiveRestartEnable)
            throw std::invalid_argument("D3D12 primitive restart requires a strip-cut index format, not represented by Cacao's pipeline");
        switch (info.InputAssembly.Topology)
        {
        case PrimitiveTopology::PointList:
            m_topology = D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; break;
        case PrimitiveTopology::LineList:
        case PrimitiveTopology::LineStrip:
            m_topology = info.InputAssembly.Topology == PrimitiveTopology::LineList ?
                D3D_PRIMITIVE_TOPOLOGY_LINELIST : D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
        case PrimitiveTopology::TriangleList:
        case PrimitiveTopology::TriangleStrip:
            m_topology = info.InputAssembly.Topology == PrimitiveTopology::TriangleList ?
                D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST : D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; break;
        case PrimitiveTopology::PatchList:
            if (!psoDesc.HS.pShaderBytecode || !psoDesc.DS.pShaderBytecode || info.InputAssembly.PatchControlPoints < 1 || info.InputAssembly.PatchControlPoints > 32)
                throw std::invalid_argument("D3D12 patch requires hull/domain shaders and 1-32 control points");
            m_topology = static_cast<D3D_PRIMITIVE_TOPOLOGY>(D3D_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST + info.InputAssembly.PatchControlPoints - 1);
            psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH; break;
        default: throw std::invalid_argument("D3D12 triangle fan topology unsupported");
        }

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
        if (!m_pipelineState) throw std::runtime_error("D3D12 graphics pipeline creation failed");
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

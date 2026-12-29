#include "Impls/OpenGL/GLPipeline.h"
#include "Impls/OpenGL/GLShaderModule.h"
#include "Impls/OpenGL/GLCommon.h"
#include "../../VertexInputValidation.h"
#include <algorithm>

namespace Cacao
{
    static GLenum CompareOpToGL(CompareOp op)
    {
        switch (op)
        {
        case CompareOp::Never:          return GL_NEVER;
        case CompareOp::Less:           return GL_LESS;
        case CompareOp::Equal:          return GL_EQUAL;
        case CompareOp::LessOrEqual:    return GL_LEQUAL;
        case CompareOp::Greater:        return GL_GREATER;
        case CompareOp::NotEqual:       return GL_NOTEQUAL;
        case CompareOp::GreaterOrEqual: return GL_GEQUAL;
        case CompareOp::Always:         return GL_ALWAYS;
        default:                        return GL_LESS;
        }
    }

    static GLenum StencilOpToGL(StencilOp op)
    {
        switch (op)
        {
        case StencilOp::Keep:              return GL_KEEP;
        case StencilOp::Zero:              return GL_ZERO;
        case StencilOp::Replace:           return GL_REPLACE;
        case StencilOp::IncrementAndClamp: return GL_INCR;
        case StencilOp::DecrementAndClamp: return GL_DECR;
        case StencilOp::Invert:            return GL_INVERT;
        case StencilOp::IncrementWrap:     return GL_INCR_WRAP;
        case StencilOp::DecrementWrap:     return GL_DECR_WRAP;
        default:                           return GL_KEEP;
        }
    }

    static GLenum BlendFactorToGL(BlendFactor factor)
    {
        switch (factor)
        {
        case BlendFactor::Zero:             return GL_ZERO;
        case BlendFactor::One:              return GL_ONE;
        case BlendFactor::SrcColor:         return GL_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
        case BlendFactor::DstColor:         return GL_DST_COLOR;
        case BlendFactor::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
        case BlendFactor::SrcAlpha:         return GL_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::DstAlpha:         return GL_DST_ALPHA;
        case BlendFactor::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
        case BlendFactor::ConstantColor:    return GL_CONSTANT_COLOR;
        case BlendFactor::OneMinusConstantColor:return GL_ONE_MINUS_CONSTANT_COLOR;
        case BlendFactor::SrcAlphaSaturate: return GL_SRC_ALPHA_SATURATE;
        default:                            return GL_ONE;
        }
    }

    static GLenum BlendOpToGL(BlendOp op)
    {
        switch (op)
        {
        case BlendOp::Add:             return GL_FUNC_ADD;
        case BlendOp::Subtract:        return GL_FUNC_SUBTRACT;
        case BlendOp::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
        case BlendOp::Min:             return GL_MIN;
        case BlendOp::Max:             return GL_MAX;
        default:                       return GL_FUNC_ADD;
        }
    }
    GLGraphicsPipeline::GLGraphicsPipeline(const GraphicsPipelineCreateInfo& info)
        : m_vertexBindings(info.VertexBindings), m_vertexAttributes(info.VertexAttributes), m_layout(info.Layout)
    {
#ifndef CACAO_GLES
        if (!glVertexAttribBinding || !glBindVertexBuffer || !glVertexBindingDivisor)
            throw std::runtime_error("OpenGL 4.3 vertex attribute binding is not available");
#endif
        GLint maxSlots = 0, maxAttributes = 0, maxStride = 0, maxOffset = 0;
        glGetIntegerv(GL_MAX_VERTEX_ATTRIB_BINDINGS, &maxSlots);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIBS, &maxAttributes);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIB_STRIDE, &maxStride);
        glGetIntegerv(GL_MAX_VERTEX_ATTRIB_RELATIVE_OFFSET, &maxOffset);
        VertexInput::Validate(info, maxSlots, maxAttributes, maxStride);
        for (const auto& attr : info.VertexAttributes)
        {
            VertexFormatToGL(attr.Format);
            if (attr.Offset > static_cast<uint32_t>(maxOffset))
                throw std::invalid_argument("OpenGL vertex attribute offset beyond device limit");
        }
        m_state.topology = PrimitiveTopologyToGL(info.InputAssembly.Topology);
        if (info.InputAssembly.PrimitiveRestartEnable)
            throw std::invalid_argument("OpenGL primitive restart is not represented by this pipeline");
        m_program = glCreateProgram();
        for (const auto& shader : info.Shaders)
        {
            if (auto glShader = std::dynamic_pointer_cast<GLShaderModule>(shader))
            {
                if(!glShader->IsValid())throw std::runtime_error("OpenGL pipeline shader compilation failed");
                for(auto& pair:glShader->GetSamplerPairs())
                    if(std::none_of(m_pairs.begin(),m_pairs.end(),[&](const auto& p){return p.uniform==pair.uniform;}))m_pairs.push_back(pair);
                GLuint oldProg = glShader->GetProgram();
                GLint shaderCount = 0;
                glGetProgramiv(oldProg, GL_ATTACHED_SHADERS, &shaderCount);
                if (shaderCount > 0)
                {
                    std::vector<GLuint> shaders(shaderCount);
                    glGetAttachedShaders(oldProg, shaderCount, nullptr, shaders.data());
                    for (GLuint s : shaders)
                        glAttachShader(m_program, s);
                }
            }
        }
        glLinkProgram(m_program);
        GLint linked = GL_FALSE;
        glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            GLint len = 0;
            glGetProgramiv(m_program, GL_INFO_LOG_LENGTH, &len);
            std::string log(len, '\0');
            glGetProgramInfoLog(m_program, len, nullptr, log.data());
            glDeleteProgram(m_program);
            throw std::runtime_error("OpenGL pipeline link failed: " + log);
        }

        m_blend=info.ColorBlend.Attachments;
        if(m_blend.size()<info.ColorAttachmentFormats.size())m_blend.resize(info.ColorAttachmentFormats.size());
        std::copy_n(info.ColorBlend.BlendConstants,4,m_constants);
        if(info.ColorBlend.LogicOpEnable)throw std::invalid_argument("OpenGL portable logic blend is not supported");
        m_state.depthTestEnabled = info.DepthStencil.DepthTestEnable;
        m_state.depthWriteEnabled = info.DepthStencil.DepthWriteEnable;
        m_state.depthFunc = CompareOpToGL(info.DepthStencil.DepthCompareOp);

        if (info.DepthStencil.StencilTestEnable)
        {
            m_state.stencilTestEnabled = true;
            m_state.stencilFrontFunc = CompareOpToGL(info.DepthStencil.Front.CompareOp);
            m_state.stencilFrontRef = static_cast<GLint>(info.DepthStencil.Front.Reference);
            m_state.stencilFrontFailOp = StencilOpToGL(info.DepthStencil.Front.FailOp);
            m_state.stencilFrontDepthFailOp = StencilOpToGL(info.DepthStencil.Front.DepthFailOp);
            m_state.stencilFrontPassOp = StencilOpToGL(info.DepthStencil.Front.PassOp);
            m_state.stencilBackFunc = CompareOpToGL(info.DepthStencil.Back.CompareOp);
            m_state.stencilBackRef = static_cast<GLint>(info.DepthStencil.Back.Reference);
            m_state.stencilBackFailOp = StencilOpToGL(info.DepthStencil.Back.FailOp);
            m_state.stencilBackDepthFailOp = StencilOpToGL(info.DepthStencil.Back.DepthFailOp);
            m_state.stencilBackPassOp = StencilOpToGL(info.DepthStencil.Back.PassOp);
            m_state.stencilFrontCompareMask = info.DepthStencil.Front.CompareMask;
            m_state.stencilFrontWriteMask = info.DepthStencil.Front.WriteMask;
            m_state.stencilBackCompareMask = info.DepthStencil.Back.CompareMask;
            m_state.stencilBackWriteMask = info.DepthStencil.Back.WriteMask;
        }



        m_state.cullEnabled=info.Rasterizer.CullMode!=CullMode::None;
        if (info.Rasterizer.CullMode != CullMode::None)
        {
            m_state.cullEnabled = true;
            switch (info.Rasterizer.CullMode)
            {
            case CullMode::Front: m_state.cullMode = GL_FRONT; break;
            case CullMode::Back:  m_state.cullMode = GL_BACK; break;
            case CullMode::FrontAndBack: m_state.cullMode = GL_FRONT_AND_BACK; break;
            default: m_state.cullMode = GL_BACK; break;
            }
        }
        m_state.frontFace = (info.Rasterizer.FrontFace == FrontFace::CounterClockwise)
            ? GL_CCW : GL_CW;
    }

    GLGraphicsPipeline::~GLGraphicsPipeline(){if(m_program)glDeleteProgram(m_program);}

    Ref<GLGraphicsPipeline> GLGraphicsPipeline::Create(const GraphicsPipelineCreateInfo& info)
    {
        return std::make_shared<GLGraphicsPipeline>(info);
    }

    void GLGraphicsPipeline::Bind() const
    {
       
        glUseProgram(m_program);
        glBlendColor(m_constants[0],m_constants[1],m_constants[2],m_constants[3]);
        for(uint32_t i=0;i<m_blend.size();++i){
            const auto& a=m_blend[i];auto mask=static_cast<uint32_t>(a.ColorWriteMask);
#ifndef CACAO_GLES
            if(a.BlendEnable)glEnablei(GL_BLEND,i);else glDisablei(GL_BLEND,i);
            glBlendFuncSeparatei(i,BlendFactorToGL(a.SrcColorBlendFactor),BlendFactorToGL(a.DstColorBlendFactor),BlendFactorToGL(a.SrcAlphaBlendFactor),BlendFactorToGL(a.DstAlphaBlendFactor));
            glBlendEquationSeparatei(i,BlendOpToGL(a.ColorBlendOp),BlendOpToGL(a.AlphaBlendOp));
            glColorMaski(i,mask&1,mask&2,mask&4,mask&8);
#else
            if(i)throw std::invalid_argument("OpenGL ES portable independent blend requires platform support");
            if(a.BlendEnable)glEnable(GL_BLEND);else glDisable(GL_BLEND);
            glBlendFuncSeparate(BlendFactorToGL(a.SrcColorBlendFactor),BlendFactorToGL(a.DstColorBlendFactor),BlendFactorToGL(a.SrcAlphaBlendFactor),BlendFactorToGL(a.DstAlphaBlendFactor));
            glBlendEquationSeparate(BlendOpToGL(a.ColorBlendOp),BlendOpToGL(a.AlphaBlendOp));
            glColorMask(mask&1,mask&2,mask&4,mask&8);
#endif
        }
        glDepthMask(m_state.depthWriteEnabled?GL_TRUE:GL_FALSE);
        if (m_state.depthTestEnabled)
        {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(m_state.depthFunc);
            glDepthMask(m_state.depthWriteEnabled ? GL_TRUE : GL_FALSE);
        }
        else
        {
            glDisable(GL_DEPTH_TEST);
        }

        if (m_state.stencilTestEnabled)
        {
            glEnable(GL_STENCIL_TEST);
            glStencilFuncSeparate(GL_FRONT, m_state.stencilFrontFunc, m_state.stencilFrontRef, m_state.stencilFrontCompareMask);
            glStencilOpSeparate(GL_FRONT, m_state.stencilFrontFailOp, m_state.stencilFrontDepthFailOp, m_state.stencilFrontPassOp);
            glStencilMaskSeparate(GL_FRONT, m_state.stencilFrontWriteMask);
            glStencilFuncSeparate(GL_BACK, m_state.stencilBackFunc, m_state.stencilBackRef, m_state.stencilBackCompareMask);
            glStencilOpSeparate(GL_BACK, m_state.stencilBackFailOp, m_state.stencilBackDepthFailOp, m_state.stencilBackPassOp);
            glStencilMaskSeparate(GL_BACK, m_state.stencilBackWriteMask);
        }
        else
        {
            glDisable(GL_STENCIL_TEST);
        }

        if (m_state.cullEnabled)
        {
            glEnable(GL_CULL_FACE);
            glCullFace(m_state.cullMode);
            glFrontFace(m_state.frontFace);
        }
        else
        {
            glDisable(GL_CULL_FACE);
        }
    }

    // --- Compute ---

    GLComputePipeline::GLComputePipeline(const ComputePipelineCreateInfo& info):m_layout(info.Layout)
    {
        m_shader=std::dynamic_pointer_cast<GLShaderModule>(info.ComputeShader);
        if(!m_shader||!m_shader->IsValid())throw std::runtime_error("OpenGL compute shader compilation failed");
        m_program=m_shader->GetProgram();
        m_pairs=m_shader->GetSamplerPairs();
    }

    Ref<GLComputePipeline> GLComputePipeline::Create(const ComputePipelineCreateInfo& info)
    {
        return std::make_shared<GLComputePipeline>(info);
    }
}

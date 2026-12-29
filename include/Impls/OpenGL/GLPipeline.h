#ifndef CACAO_GLPIPELINE_H
#define CACAO_GLPIPELINE_H
#include "Pipeline.h"
#include "GLCommon.h"
#include "GLShaderModule.h"

namespace Cacao
{
    struct GLPipelineState
    {
        bool blendEnabled = false;
        GLenum blendSrcRGB = GL_ONE;
        GLenum blendDstRGB = GL_ZERO;
        GLenum blendSrcAlpha = GL_ONE;
        GLenum blendDstAlpha = GL_ZERO;
        GLenum blendOpRGB = GL_FUNC_ADD;
        GLenum blendOpAlpha = GL_FUNC_ADD;

        bool depthTestEnabled = false;
        bool depthWriteEnabled = true;
        GLenum depthFunc = GL_LESS;

        bool stencilTestEnabled = false;
        GLenum stencilFrontFunc = GL_ALWAYS;
        GLint stencilFrontRef = 0;
        GLenum stencilFrontFailOp = GL_KEEP;
        GLenum stencilFrontDepthFailOp = GL_KEEP;
        GLenum stencilFrontPassOp = GL_KEEP;
        GLenum stencilBackFunc = GL_ALWAYS;
        GLint stencilBackRef = 0;
        GLenum stencilBackFailOp = GL_KEEP;
        GLenum stencilBackDepthFailOp = GL_KEEP;
        GLenum stencilBackPassOp = GL_KEEP;
        GLuint stencilFrontCompareMask = 0xFF;
        GLuint stencilFrontWriteMask = 0xFF;
        GLuint stencilBackCompareMask = 0xFF;
        GLuint stencilBackWriteMask = 0xFF;

        GLenum cullMode = GL_BACK;
        bool cullEnabled = true;
        GLenum frontFace = GL_CCW;

#ifdef CACAO_GLES
        GLenum polygonMode = 0;
#else
        GLenum polygonMode = GL_FILL;
#endif
        GLenum topology = GL_TRIANGLES;
    };

    class CACAO_API GLGraphicsPipeline final : public GraphicsPipeline
    {
    public:
        GLGraphicsPipeline(const GraphicsPipelineCreateInfo& info);
        ~GLGraphicsPipeline() override;
        static Ref<GLGraphicsPipeline> Create(const GraphicsPipelineCreateInfo& info);

        void Bind() const;
        const GLPipelineState& GetState() const { return m_state; }
        GLuint GetProgram() const { return m_program; }
        const std::vector<GLSamplerPair>& GetSamplerPairs() const {return m_pairs;}
        const std::vector<VertexInputBinding>& GetVertexBindings() const { return m_vertexBindings; }
        const std::vector<VertexInputAttribute>& GetVertexAttributes() const { return m_vertexAttributes; }
        Ref<PipelineLayout> GetLayout() const override { return m_layout; }

    private:
        std::vector<VertexInputBinding> m_vertexBindings;
        std::vector<VertexInputAttribute> m_vertexAttributes;
        GLPipelineState m_state;
        std::vector<ColorBlendAttachmentState> m_blend;
        float m_constants[4]{};
        GLuint m_program = 0;
        std::vector<GLSamplerPair> m_pairs;
        Ref<PipelineLayout> m_layout;
    };

    class CACAO_API GLComputePipeline final : public ComputePipeline
    {
    public:
        GLComputePipeline(const ComputePipelineCreateInfo& info);
        static Ref<GLComputePipeline> Create(const ComputePipelineCreateInfo& info);

        GLuint GetProgram() const { return m_program; }
        const std::vector<GLSamplerPair>& GetSamplerPairs() const {return m_pairs;}
        Ref<PipelineLayout> GetLayout() const override { return m_layout; }

    private:
        GLuint m_program = 0;
        std::vector<GLSamplerPair> m_pairs;
        Ref<PipelineLayout> m_layout;
        Ref<GLShaderModule> m_shader;
    };
}

#endif

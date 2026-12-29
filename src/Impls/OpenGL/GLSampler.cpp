#include "Impls/OpenGL/GLSampler.h"

namespace Cacao
{
    static GLenum FilterToGL(Filter mode)
    {
        return (mode == Filter::Nearest) ? GL_NEAREST : GL_LINEAR;
    }

    static GLenum WrapToGL(SamplerAddressMode mode)
    {
        switch (mode)
        {
        case SamplerAddressMode::Repeat:            return GL_REPEAT;
        case SamplerAddressMode::MirroredRepeat:    return GL_MIRRORED_REPEAT;
        case SamplerAddressMode::ClampToEdge:       return GL_CLAMP_TO_EDGE;
        case SamplerAddressMode::ClampToBorder:     return GL_CLAMP_TO_BORDER;
        case SamplerAddressMode::MirrorClampToEdge:
#ifdef CACAO_GLES
            throw std::runtime_error("MirrorClampToEdge is unavailable on GLES without an extension");
#else
            return GL_MIRROR_CLAMP_TO_EDGE;
#endif
        default:                                    return GL_REPEAT;
        }
    }

    GLSampler::GLSampler(const SamplerCreateInfo& info)
        : m_createInfo(info)
    {
        if(info.UnnormalizedCoordinates)throw std::invalid_argument("OpenGL portable sampler requires normalized coordinates");
#ifdef CACAO_GLES
        if(info.MipLodBias!=0)throw std::invalid_argument("OpenGL ES sampler LOD bias is unsupported");
#endif
        glGenSamplers(1, &m_sampler);
        auto minFilter=info.MinFilter==Filter::Nearest?
            (info.MipmapMode==SamplerMipmapMode::Nearest?GL_NEAREST_MIPMAP_NEAREST:GL_NEAREST_MIPMAP_LINEAR):
            (info.MipmapMode==SamplerMipmapMode::Nearest?GL_LINEAR_MIPMAP_NEAREST:GL_LINEAR_MIPMAP_LINEAR);
        glSamplerParameteri(m_sampler, GL_TEXTURE_MIN_FILTER, minFilter);
        glSamplerParameterf(m_sampler,GL_TEXTURE_MIN_LOD,info.MinLod);
        glSamplerParameterf(m_sampler,GL_TEXTURE_MAX_LOD,info.MaxLod);
#ifndef CACAO_GLES
        glSamplerParameterf(m_sampler,GL_TEXTURE_LOD_BIAS,info.MipLodBias);
#endif
        glSamplerParameteri(m_sampler, GL_TEXTURE_MAG_FILTER, FilterToGL(info.MagFilter));
        glSamplerParameteri(m_sampler, GL_TEXTURE_WRAP_S, WrapToGL(info.AddressModeU));
        glSamplerParameteri(m_sampler, GL_TEXTURE_WRAP_T, WrapToGL(info.AddressModeV));
        glSamplerParameteri(m_sampler, GL_TEXTURE_WRAP_R, WrapToGL(info.AddressModeW));

#ifndef CACAO_GLES
        if(info.AddressModeU==SamplerAddressMode::ClampToBorder||info.AddressModeV==SamplerAddressMode::ClampToBorder||info.AddressModeW==SamplerAddressMode::ClampToBorder){
            float color[4]={0,0,0,0};
            if(info.BorderColor==BorderColor::FloatOpaqueWhite||info.BorderColor==BorderColor::IntOpaqueWhite)color[0]=color[1]=color[2]=color[3]=1;
            else if(info.BorderColor==BorderColor::FloatOpaqueBlack||info.BorderColor==BorderColor::IntOpaqueBlack)color[3]=1;
            glSamplerParameterfv(m_sampler,GL_TEXTURE_BORDER_COLOR,color);
        }
#endif
        if (info.AnisotropyEnable && info.MaxAnisotropy > 1.0f)
            glSamplerParameterf(m_sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, info.MaxAnisotropy);

        if (info.CompareEnable)
        {
            glSamplerParameteri(m_sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
            const GLenum comparisons[]={GL_NEVER,GL_LESS,GL_EQUAL,GL_LEQUAL,GL_GREATER,GL_NOTEQUAL,GL_GEQUAL,GL_ALWAYS};
            glSamplerParameteri(m_sampler,GL_TEXTURE_COMPARE_FUNC,comparisons[static_cast<unsigned>(info.CompareOp)]);
        }
    }

    Ref<GLSampler> GLSampler::Create(const SamplerCreateInfo& info)
    {
        return std::make_shared<GLSampler>(info);
    }

    GLSampler::~GLSampler()
    {
        if (m_sampler)
            glDeleteSamplers(1, &m_sampler);
    }
}

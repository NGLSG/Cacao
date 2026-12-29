#ifndef CACAO_GLCOMMON_H
#define CACAO_GLCOMMON_H

#ifdef CACAO_GLES
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>
#else
#include <glad/glad.h>
#endif

#include <Core.h>
#include <Barrier.h>
#include <Pipeline.h>
#include <stdexcept>

namespace Cacao
{
    struct GLFormatInfo
    {
        GLenum internalFormat;
        GLenum format;
        GLenum type;
    };

    inline GLFormatInfo FormatToGL(Format fmt)
    {
        switch (fmt)
        {
        case Format::R8_UNORM:            return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
        case Format::R8_SNORM:            return {GL_R8_SNORM, GL_RED, GL_BYTE};
        case Format::R16_FLOAT:           return {GL_R16F, GL_RED, GL_HALF_FLOAT};
        case Format::R32_FLOAT:           return {GL_R32F, GL_RED, GL_FLOAT};
        case Format::RG8_UNORM:           return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE};
        case Format::RG16_FLOAT:          return {GL_RG16F, GL_RG, GL_HALF_FLOAT};
        case Format::RG32_FLOAT:          return {GL_RG32F, GL_RG, GL_FLOAT};
        case Format::RGBA8_UNORM:         return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
        case Format::RGBA8_SNORM:         return {GL_RGBA8_SNORM, GL_RGBA, GL_BYTE};
        case Format::RGBA16_FLOAT:        return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
        case Format::RGBA32_FLOAT:        return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
        case Format::BGRA8_UNORM:
#ifdef CACAO_GLES
            return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
#else
            return {GL_RGBA8, GL_BGRA, GL_UNSIGNED_BYTE};
#endif
        case Format::D16_UNORM:           return {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT};
        case Format::D32_FLOAT:           return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT};
        case Format::D24_UNORM_S8_UINT:   return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8};
        default:                          return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
        }
    }

    inline GLenum BufferUsageToGL(uint32_t usage)
    {
        return GL_DYNAMIC_DRAW;
    }

    inline GLenum PrimitiveTopologyToGL(PrimitiveTopology topology)
    {
        switch (topology)
        {
        case PrimitiveTopology::PointList: return GL_POINTS;
        case PrimitiveTopology::LineList: return GL_LINES;
        case PrimitiveTopology::LineStrip: return GL_LINE_STRIP;
        case PrimitiveTopology::TriangleList: return GL_TRIANGLES;
        case PrimitiveTopology::TriangleStrip: return GL_TRIANGLE_STRIP;
        case PrimitiveTopology::TriangleFan: return GL_TRIANGLE_FAN;
        default: throw std::invalid_argument("OpenGL patch topology is not implemented");
        }
    }
    struct GLVertexFormat { GLint components; GLenum type; GLboolean normalized; bool integer; };
    inline GLVertexFormat VertexFormatToGL(Format format)
    {
        switch (format)
        {
        case Format::R8_UNORM: return {1, GL_UNSIGNED_BYTE, GL_TRUE, false};
        case Format::R8_SNORM: return {1, GL_BYTE, GL_TRUE, false};
        case Format::R8_UINT: return {1, GL_UNSIGNED_BYTE, GL_FALSE, true};
        case Format::R8_SINT: return {1, GL_BYTE, GL_FALSE, true};
        case Format::R16_UNORM: return {1, GL_UNSIGNED_SHORT, GL_TRUE, false};
        case Format::R16_SNORM: return {1, GL_SHORT, GL_TRUE, false};
        case Format::R16_UINT: return {1, GL_UNSIGNED_SHORT, GL_FALSE, true};
        case Format::R16_SINT: return {1, GL_SHORT, GL_FALSE, true};
        case Format::R16_FLOAT: return {1, GL_HALF_FLOAT, GL_FALSE, false};
        case Format::R32_UINT: return {1, GL_UNSIGNED_INT, GL_FALSE, true};
        case Format::R32_SINT: return {1, GL_INT, GL_FALSE, true};
        case Format::R32_FLOAT: return {1, GL_FLOAT, GL_FALSE, false};
        case Format::RG8_UNORM: return {2, GL_UNSIGNED_BYTE, GL_TRUE, false};
        case Format::RG8_SNORM: return {2, GL_BYTE, GL_TRUE, false};
        case Format::RG8_UINT: return {2, GL_UNSIGNED_BYTE, GL_FALSE, true};
        case Format::RG8_SINT: return {2, GL_BYTE, GL_FALSE, true};
        case Format::RG16_UNORM: return {2, GL_UNSIGNED_SHORT, GL_TRUE, false};
        case Format::RG16_SNORM: return {2, GL_SHORT, GL_TRUE, false};
        case Format::RG16_UINT: return {2, GL_UNSIGNED_SHORT, GL_FALSE, true};
        case Format::RG16_SINT: return {2, GL_SHORT, GL_FALSE, true};
        case Format::RG16_FLOAT: return {2, GL_HALF_FLOAT, GL_FALSE, false};
        case Format::RG32_UINT: return {2, GL_UNSIGNED_INT, GL_FALSE, true};
        case Format::RG32_SINT: return {2, GL_INT, GL_FALSE, true};
        case Format::RG32_FLOAT: return {2, GL_FLOAT, GL_FALSE, false};
        case Format::RGB32_UINT: return {3, GL_UNSIGNED_INT, GL_FALSE, true};
        case Format::RGB32_SINT: return {3, GL_INT, GL_FALSE, true};
        case Format::RGB32_FLOAT: return {3, GL_FLOAT, GL_FALSE, false};
        case Format::RGBA8_UNORM: return {4, GL_UNSIGNED_BYTE, GL_TRUE, false};
        case Format::RGBA8_SNORM: return {4, GL_BYTE, GL_TRUE, false};
        case Format::RGBA8_UINT: return {4, GL_UNSIGNED_BYTE, GL_FALSE, true};
        case Format::RGBA8_SINT: return {4, GL_BYTE, GL_FALSE, true};
        case Format::RGBA16_UNORM: return {4, GL_UNSIGNED_SHORT, GL_TRUE, false};
        case Format::RGBA16_SNORM: return {4, GL_SHORT, GL_TRUE, false};
        case Format::RGBA16_UINT: return {4, GL_UNSIGNED_SHORT, GL_FALSE, true};
        case Format::RGBA16_SINT: return {4, GL_SHORT, GL_FALSE, true};
        case Format::RGBA16_FLOAT: return {4, GL_HALF_FLOAT, GL_FALSE, false};
        case Format::RGBA32_UINT: return {4, GL_UNSIGNED_INT, GL_FALSE, true};
        case Format::RGBA32_SINT: return {4, GL_INT, GL_FALSE, true};
        case Format::RGBA32_FLOAT: return {4, GL_FLOAT, GL_FALSE, false};
        case Format::RGB10A2_UNORM: return {4, GL_UNSIGNED_INT_2_10_10_10_REV, GL_TRUE, false};
        default: throw std::invalid_argument("OpenGL unsupported vertex input format");
        }
    }

    inline void TransitionResourceState(GLenum, GLenum) {}
}

#endif

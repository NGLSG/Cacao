#pragma once
#include "CommandBufferEncoder.h"
#include "Texture.h"
#include "Buffer.h"
#include <stdexcept>
#include <limits>
#include <algorithm>
namespace Cacao::PortableTextureTransfer
{
    inline uint32_t Bytes(Format f)
    {
        switch(f)
        {
        case Format::R8_UNORM: case Format::R8_SNORM: case Format::R8_UINT: case Format::R8_SINT: return 1;
        case Format::RG8_UNORM: case Format::RG8_SNORM: case Format::RG8_UINT: case Format::RG8_SINT:
        case Format::R16_UNORM: case Format::R16_SNORM: case Format::R16_UINT: case Format::R16_SINT: case Format::R16_FLOAT: return 2;
        case Format::RGBA8_UNORM: case Format::RGBA8_SNORM: case Format::RGBA8_UINT: case Format::RGBA8_SINT:
        case Format::RGBA8_SRGB: case Format::BGRA8_UNORM: case Format::BGRA8_SRGB:
        case Format::RG16_UNORM: case Format::RG16_SNORM: case Format::RG16_UINT: case Format::RG16_SINT: case Format::RG16_FLOAT:
        case Format::R32_UINT: case Format::R32_SINT: case Format::R32_FLOAT:
        case Format::RGB10A2_UNORM: case Format::RGB10A2_UINT: case Format::RG11B10_FLOAT: case Format::RGB9E5_FLOAT: return 4;
        case Format::RGBA16_UNORM: case Format::RGBA16_SNORM: case Format::RGBA16_UINT: case Format::RGBA16_SINT: case Format::RGBA16_FLOAT:
        case Format::RG32_UINT: case Format::RG32_SINT: case Format::RG32_FLOAT: return 8;
        case Format::RGB32_UINT: case Format::RGB32_SINT: case Format::RGB32_FLOAT: return 12;
        case Format::RGBA32_UINT: case Format::RGBA32_SINT: case Format::RGBA32_FLOAT: return 16;
        default: throw std::invalid_argument("Portable transfer supports uncompressed color formats; compressed/depth require native-specific handling");
        }
    }
    inline uint64_t Add(uint64_t a,uint64_t b)
    { if(b>UINT64_MAX-a) throw std::overflow_error("Texture transfer size overflow"); return a+b; }
    inline uint64_t Mul(uint64_t a,uint64_t b)
    { if(a && b>UINT64_MAX/a) throw std::overflow_error("Texture transfer size overflow"); return a*b; }
    inline uint64_t Align(uint64_t a,uint64_t align)
    { return Add(a,align-1)&~(align-1); }
    struct Layout { uint64_t rowBytes,rowStride,sliceStride,required; uint32_t layers,depth; };
    inline Layout Validate(const Buffer& buffer,const Texture& texture,const BufferImageCopy& r)
    {
        const auto type=texture.GetType();
        if(type!=TextureType::Texture2D && type!=TextureType::Texture2DArray && type!=TextureType::Texture3D &&
           type!=TextureType::TextureCube && type!=TextureType::TextureCubeArray)
            throw std::invalid_argument("Unsupported portable texture transfer dimensionality");
        if (!(buffer.GetUsage() & BufferUsageFlags::TransferSrc) || !(texture.GetUsage() & TextureUsageFlags::TransferDst))
            throw std::invalid_argument("Texture upload requires TransferSrc buffer and TransferDst texture");
        if (!r.ImageExtentWidth || !r.ImageExtentHeight || !r.ImageExtentDepth || !r.ImageSubresource.LayerCount ||
            r.ImageSubresource.AspectMask!=ImageAspectFlags::Color || r.ImageSubresource.MipLevel>=texture.GetMipLevels() ||
            r.ImageSubresource.BaseArrayLayer>=texture.GetArrayLayers() ||
            r.ImageSubresource.LayerCount>texture.GetArrayLayers()-r.ImageSubresource.BaseArrayLayer ||
            r.ImageOffsetX<0 || r.ImageOffsetY<0 || r.ImageOffsetZ<0)
            throw std::invalid_argument("Invalid texture upload region");
        const auto mip=r.ImageSubresource.MipLevel;
        const auto mipExtent=[&](uint32_t n){return mip>=32?1u:std::max(1u,n>>mip);};
        if(uint64_t(r.ImageOffsetX)+r.ImageExtentWidth>mipExtent(texture.GetWidth()) ||
           uint64_t(r.ImageOffsetY)+r.ImageExtentHeight>mipExtent(texture.GetHeight()) ||
           uint64_t(r.ImageOffsetZ)+r.ImageExtentDepth>mipExtent(texture.GetDepth()) ||
           (type==TextureType::Texture3D && r.ImageSubresource.LayerCount!=1) ||
           (type!=TextureType::Texture3D && (r.ImageExtentDepth!=1 || r.ImageOffsetZ!=0)))
            throw std::invalid_argument("Texture upload exceeds subresource");
        uint64_t pixels=r.BufferRowLength?r.BufferRowLength:r.ImageExtentWidth;
        uint64_t rows=r.BufferImageHeight?r.BufferImageHeight:r.ImageExtentHeight;
        if(pixels<r.ImageExtentWidth || rows<r.ImageExtentHeight) throw std::invalid_argument("Invalid texture upload row/slice pitch");
        const uint64_t bpp=Bytes(texture.GetFormat());
        Layout l{Mul(r.ImageExtentWidth,bpp),Mul(pixels,bpp),0,0,r.ImageSubresource.LayerCount,r.ImageExtentDepth};
        l.sliceStride=Mul(l.rowStride,rows);
        const auto slices=Mul(l.layers,l.depth);
        l.required=Add(Add(Mul(slices-1,l.sliceStride),Mul(r.ImageExtentHeight-1,l.rowStride)),l.rowBytes);
        if(r.BufferOffset>buffer.GetSize() || l.required>buffer.GetSize()-r.BufferOffset)
            throw std::invalid_argument("Texture upload reads beyond source buffer");
        return l;
    }
}

#ifndef CACAO_WGPU_COMMON_H
#define CACAO_WGPU_COMMON_H

#include <webgpu/webgpu.h>
#include "Core.h"
#include "Barrier.h"
#include "PipelineDefs.h"
#include "Sampler.h"
#include "Buffer.h"
#include "Texture.h"

namespace Cacao
{
    inline WGPUStringView ToWGPUString(const char* text)
    {
        WGPUStringView view = WGPU_STRING_VIEW_INIT;
        if (text && text[0])
        {
            view.data = text;
            view.length = WGPU_STRLEN;
        }
        return view;
    }
    inline WGPUStringView ToWGPUString(const std::string& text)
    {
        return ToWGPUString(text.empty() ? nullptr : text.c_str());
    }

    WGPUTextureFormat ToWGPUFormat(Format format);
    Format FromWGPUFormat(WGPUTextureFormat format);
    WGPUBufferUsage ToWGPUBufferUsage(BufferUsageFlags usage, BufferMemoryUsage memoryUsage = BufferMemoryUsage::GpuOnly);
    WGPUTextureUsage ToWGPUTextureUsage(TextureUsageFlags usage);
    WGPUTextureDimension ToWGPUTextureDimension(TextureType type);
    WGPUTextureViewDimension ToWGPUTextureViewDimension(TextureType type);
    WGPUPrimitiveTopology ToWGPUTopology(PrimitiveTopology topology);
    WGPUVertexFormat ToWGPUVertexFormat(Format format);
    WGPUCullMode ToWGPUCullMode(CullMode mode);
    WGPUFrontFace ToWGPUFrontFace(FrontFace face);
    WGPUFilterMode ToWGPUFilterMode(Filter filter);
    WGPUAddressMode ToWGPUAddressMode(SamplerAddressMode mode);
    WGPUCompareFunction ToWGPUCompareFunction(CompareOp op);
    WGPUBlendFactor ToWGPUBlendFactor(BlendFactor factor);
    WGPUBlendOperation ToWGPUBlendOp(BlendOp op);
    WGPUStencilOperation ToWGPUStencilOp(StencilOp op);
    WGPUColorWriteMask ToWGPUColorWriteMask(ColorComponentFlags flags);
}

#endif

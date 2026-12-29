#pragma once
#include "Pipeline.h"
#include <algorithm>
#include <stdexcept>

namespace Cacao::VertexInput
{
    inline const VertexInputBinding* Find(std::span<const VertexInputBinding> bindings, uint32_t slot)
    {
        for (auto& binding : bindings) if (binding.Binding == slot) return &binding;
        return nullptr;
    }
    inline uint32_t ByteSize(Format f)
    {
        switch (f)
        {
        case Format::R8_UNORM:
        case Format::R8_SNORM:
        case Format::R8_UINT:
        case Format::R8_SINT:
            return 1;
        case Format::RG8_UNORM:
        case Format::RG8_SNORM:
        case Format::RG8_UINT:
        case Format::RG8_SINT:
        case Format::R16_UNORM:
        case Format::R16_SNORM:
        case Format::R16_UINT:
        case Format::R16_SINT:
        case Format::R16_FLOAT:
            return 2;
        case Format::RGBA8_UNORM:
        case Format::RGBA8_SNORM:
        case Format::RGBA8_UINT:
        case Format::RGBA8_SINT:
        case Format::BGRA8_UNORM:
        case Format::RG16_UNORM:
        case Format::RG16_SNORM:
        case Format::RG16_UINT:
        case Format::RG16_SINT:
        case Format::RG16_FLOAT:
        case Format::R32_UINT:
        case Format::R32_SINT:
        case Format::R32_FLOAT:
        case Format::RGB10A2_UNORM:
        case Format::RGB10A2_UINT:
        case Format::RG11B10_FLOAT:
            return 4;
        case Format::RGBA16_UNORM:
        case Format::RGBA16_SNORM:
        case Format::RGBA16_UINT:
        case Format::RGBA16_SINT:
        case Format::RGBA16_FLOAT:
        case Format::RG32_UINT:
        case Format::RG32_SINT:
        case Format::RG32_FLOAT:
            return 8;
        case Format::RGB32_UINT:
        case Format::RGB32_SINT:
        case Format::RGB32_FLOAT:
            return 12;
        case Format::RGBA32_UINT:
        case Format::RGBA32_SINT:
        case Format::RGBA32_FLOAT:
            return 16;
        default: return 0;
        }
    }
    inline void Validate(const GraphicsPipelineCreateInfo& info, uint32_t slots, uint32_t locations,
                         uint32_t maxStride = UINT32_MAX)
    {
        for (size_t i = 0; i < info.VertexBindings.size(); ++i)
        {
            const auto& b = info.VertexBindings[i];
            if (b.Binding >= slots || !b.Stride || b.Stride > maxStride)
                throw std::invalid_argument("Vertex binding slot or stride is outside backend limits");
            if (b.InputRate != VertexInputRate::Vertex && b.InputRate != VertexInputRate::Instance)
                throw std::invalid_argument("Unsupported vertex input rate; expected Vertex or Instance (divisor 1)");
            if (Find(std::span(info.VertexBindings).first(i), b.Binding))
                throw std::invalid_argument("Duplicate vertex input binding");
        }
        for (size_t i = 0; i < info.VertexAttributes.size(); ++i)
        {
            auto& a = info.VertexAttributes[i];
            const auto* b = Find(info.VertexBindings, a.Binding);
            const uint32_t bytes = ByteSize(a.Format);
            if (!b || !bytes || a.Offset > b->Stride || bytes > b->Stride - a.Offset || a.Location >= locations)
                throw std::invalid_argument("Vertex attribute has missing binding, unsupported format, location or stride/offset");
            for (size_t j = 0; j < i; ++j)
                if (info.VertexAttributes[j].Location == a.Location)
                    throw std::invalid_argument("Duplicate vertex attribute location");
        }
    }
}

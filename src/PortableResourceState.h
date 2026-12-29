#pragma once
#include "CommandBufferEncoder.h"
#include <stdexcept>
namespace Cacao
{
    inline ResourceState StateAfter(ImageTransition t)
    {
        switch(t)
        {
        case ImageTransition::UndefinedToColorAttachment: case ImageTransition::TransferDstToColorAttachment:
        case ImageTransition::ShaderReadToColorAttachment: case ImageTransition::PresentToColorAttachment:
        case ImageTransition::GeneralToColorAttachment: return ResourceState::RenderTarget;
        case ImageTransition::UndefinedToDepthAttachment: return ResourceState::DepthWrite;
        case ImageTransition::UndefinedToTransferDst: case ImageTransition::ShaderReadToTransferDst:
        case ImageTransition::GeneralToTransferDst: return ResourceState::CopyDest;
        case ImageTransition::ColorAttachmentToTransferSrc: case ImageTransition::ShaderReadToTransferSrc: return ResourceState::CopySource;
        case ImageTransition::ColorAttachmentToPresent: return ResourceState::Present;
        case ImageTransition::UndefinedToShaderRead: case ImageTransition::ColorAttachmentToShaderRead:
        case ImageTransition::DepthAttachmentToShaderRead: case ImageTransition::TransferDstToShaderRead:
        case ImageTransition::TransferSrcToShaderRead: case ImageTransition::GeneralToShaderRead: return ResourceState::ShaderRead;
        case ImageTransition::UndefinedToGeneral: case ImageTransition::ShaderReadToGeneral: return ResourceState::General;
        default: throw std::invalid_argument("Invalid image transition");
        }
    }
}

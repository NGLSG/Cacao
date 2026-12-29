#include "Impls/OpenGL/GLCommandBufferEncoder.h"
#include "Buffer.h"
#include "Impls/OpenGL/GLBuffer.h"
#include "Impls/OpenGL/GLTexture.h"
#include "Impls/OpenGL/GLPipeline.h"
#include "Impls/OpenGL/GLDescriptor.h"
#include "Impls/OpenGL/GLBindingGroup.h"
#include "Impls/OpenGL/GLQueryPool.h"
#include "QueryPool.h"
#include <limits>
#include "../../PortableTextureTransfer.h"
#include "../../PortableResourceState.h"

namespace Cacao
{
    GLCommandBufferEncoder::GLCommandBufferEncoder(CommandBufferType type)
        : m_type(type)
    {
        m_commands.reserve(INITIAL_COMMAND_CAPACITY);
    }

    GLCommandBufferEncoder::~GLCommandBufferEncoder()
    {
        if(m_fbo)glDeleteFramebuffers(1,&m_fbo);
        if(m_vao)glDeleteVertexArrays(1,&m_vao);
    }
    Ref<GLCommandBufferEncoder> GLCommandBufferEncoder::Create(CommandBufferType type)
    {
        return std::make_shared<GLCommandBufferEncoder>(type);
    }

    void GLCommandBufferEncoder::Begin(const CommandBufferBeginInfo& info)
    {
        if (info.SimultaneousUse)
            throw std::runtime_error("[Cacao] GL backend: SimultaneousUse is not supported (Tier 2)");
        m_commands.clear();
        m_recording = true;
    }

    void GLCommandBufferEncoder::End() { m_recording = false; }

    void GLCommandBufferEncoder::Reset()
    {
        m_commands.clear();
        m_recording = false;
#ifndef NDEBUG
        m_transitionedTextures.clear();
#endif
    }

    void GLCommandBufferEncoder::BeginRendering(const RenderingInfo& info)
    {
#ifndef NDEBUG
        if (m_barrierValidation)
        {
            for (auto& attachment : info.ColorAttachments)
            {
                if (attachment.Texture && m_transitionedTextures.find(attachment.Texture.get()) == m_transitionedTextures.end())
                {
                    fprintf(stderr, "[Cacao WARNING] GL: Texture used in BeginRendering without TransitionImage() call. "
                            "This will cause errors on Vulkan/DX12 backends.\n");
                }
            }
        }
#endif
        m_commands.push_back([this, info]()
        {
            if(info.ColorAttachments.empty() && !info.DepthAttachment && !info.StencilAttachment)
                throw std::invalid_argument("OpenGL render pass requires attachment");
            if(m_fbo==0)glGenFramebuffers(1,&m_fbo);
            glBindFramebuffer(GL_FRAMEBUFFER,m_fbo);
            for(uint32_t i=0;i<m_previousColorAttachmentCount;++i)
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,0,0);
            std::vector<GLenum> drawBuffers;
            for(uint32_t i=0;i<info.ColorAttachments.size();++i)
            {
                auto tex=std::dynamic_pointer_cast<GLTexture>(info.ColorAttachments[i].Texture);
                if(!tex || tex->GetTarget()!=GL_TEXTURE_2D) throw std::invalid_argument("OpenGL portable pass requires 2D color attachments");
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,tex->GetHandle(),0);
                drawBuffers.push_back(GL_COLOR_ATTACHMENT0+i);
            }
            m_previousColorAttachmentCount=static_cast<uint32_t>(info.ColorAttachments.size());
            if(drawBuffers.empty())drawBuffers.push_back(GL_NONE);
            glDrawBuffers(static_cast<GLsizei>(drawBuffers.size()),drawBuffers.data());
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,0,0);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_TEXTURE_2D,0,0);
            auto depth=info.DepthAttachment?std::dynamic_pointer_cast<GLTexture>(info.DepthAttachment->Texture):nullptr;
            auto stencil=info.StencilAttachment?std::dynamic_pointer_cast<GLTexture>(info.StencilAttachment->Texture):nullptr;
            if(depth){
                bool packed=depth->GetFormat()==Format::D24_UNORM_S8_UINT||depth->GetFormat()==Format::D32_FLOAT_S8_UINT;
                glFramebufferTexture2D(GL_FRAMEBUFFER,packed?GL_DEPTH_STENCIL_ATTACHMENT:GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,depth->GetHandle(),0);
            }
            if(stencil && stencil!=depth)glFramebufferTexture2D(GL_FRAMEBUFFER,GL_STENCIL_ATTACHMENT,GL_TEXTURE_2D,stencil->GetHandle(),0);
            if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)throw std::runtime_error("OpenGL render framebuffer incomplete");
            glEnable(GL_SCISSOR_TEST);
            // Native GL image storage uses row zero as Cacao top-left; clip-control normalizes NDC.
            m_framebufferHeight=info.ColorAttachments.empty()?depth->GetHeight():info.ColorAttachments[0].Texture->GetHeight();
            glScissor(info.RenderArea.OffsetX,info.RenderArea.OffsetY,
                info.RenderArea.Width,info.RenderArea.Height);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);glStencilMask(0xff);
            for(uint32_t i=0;i<info.ColorAttachments.size();++i)
                if(info.ColorAttachments[i].LoadOp==AttachmentLoadOp::Clear)
                    glClearBufferfv(GL_COLOR,i,info.ColorAttachments[i].ClearValue.Color);
            if(info.DepthAttachment && info.DepthAttachment->LoadOp==AttachmentLoadOp::Clear)
            {
                float d=info.DepthAttachment->ClearDepthStencil.Depth;
                glClearBufferfv(GL_DEPTH,0,&d);
            }
            if(info.StencilAttachment && info.StencilAttachment->LoadOp==AttachmentLoadOp::Clear)
            {
                GLint value=info.StencilAttachment->ClearDepthStencil.Stencil;
                glClearBufferiv(GL_STENCIL,0,&value);
            }
            if(m_vao==0)glGenVertexArrays(1,&m_vao);
            glBindVertexArray(m_vao);
        });
    }

    void GLCommandBufferEncoder::EndRendering()
    {
        m_commands.push_back([]() { glBindFramebuffer(GL_FRAMEBUFFER, 0); });
    }

    void GLCommandBufferEncoder::BindGraphicsPipeline(const Ref<GraphicsPipeline>& pipeline)
    {
        auto glPipeline = std::dynamic_pointer_cast<GLGraphicsPipeline>(pipeline);
        if (!glPipeline) throw std::invalid_argument("OpenGL pipeline belongs to another backend");
        m_commands.push_back([this, glPipeline]()
        {
            if (m_vao == 0) glGenVertexArrays(1, &m_vao);
            glBindVertexArray(m_vao);
            glPipeline->Bind();
            m_currentPipeline = glPipeline;
            m_currentTopology = glPipeline->GetState().topology;
            for (auto location : m_enabledAttributes) glDisableVertexAttribArray(location);
            m_enabledAttributes.clear();
            for (auto& binding : glPipeline->GetVertexBindings())
                glVertexBindingDivisor(binding.Binding, binding.InputRate == VertexInputRate::Instance ? 1 : 0);
            for (auto& attr : glPipeline->GetVertexAttributes())
            {
                auto format = VertexFormatToGL(attr.Format);
                if (format.integer) glVertexAttribIFormat(attr.Location, format.components, format.type, attr.Offset);
                else glVertexAttribFormat(attr.Location, format.components, format.type, format.normalized, attr.Offset);
                glVertexAttribBinding(attr.Location, attr.Binding);
                glEnableVertexAttribArray(attr.Location);
                m_enabledAttributes.push_back(attr.Location);
            }
            for (auto& bound : m_vertexBuffers) ApplyVertexBuffer(bound.first, bound.second.first, bound.second.second);
        });
    }

    void GLCommandBufferEncoder::BindComputePipeline(const Ref<ComputePipeline>& pipeline)
    {
        auto glPipeline = std::dynamic_pointer_cast<GLComputePipeline>(pipeline);
        m_commands.push_back([this,glPipeline]() { if (!glPipeline)throw std::invalid_argument("OpenGL compute pipeline belongs to another backend"); m_currentCompute=glPipeline;glUseProgram(glPipeline->GetProgram()); });
    }

    void GLCommandBufferEncoder::SetViewport(const Viewport& viewport)
    {
        m_commands.push_back([this,viewport]()
        {
            glViewport(static_cast<GLint>(viewport.X), static_cast<GLint>(viewport.Y),
                       static_cast<GLsizei>(viewport.Width), static_cast<GLsizei>(viewport.Height));
            glDepthRangef(viewport.MinDepth, viewport.MaxDepth);
        });
    }

    void GLCommandBufferEncoder::SetScissor(const Rect2D& scissor)
    {
        m_commands.push_back([this,scissor]()
        {
            glEnable(GL_SCISSOR_TEST);
            glScissor(scissor.OffsetX, scissor.OffsetY,
                      static_cast<GLsizei>(scissor.Width), static_cast<GLsizei>(scissor.Height));
        });
    }

    void GLCommandBufferEncoder::BindVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        if (!std::dynamic_pointer_cast<GLBuffer>(buffer) || !(buffer->GetUsage() & BufferUsageFlags::VertexBuffer) ||
            offset >= buffer->GetSize() || offset > static_cast<uint64_t>(std::numeric_limits<GLintptr>::max()))
            throw std::invalid_argument("OpenGL invalid vertex buffer usage or offset");
        m_commands.push_back([this, binding, buffer, offset]()
        {
            bool replaced = false;
            for (auto& bound : m_vertexBuffers)
                if (bound.first == binding) { bound.second = {buffer, offset}; replaced = true; break; }
            if (!replaced) m_vertexBuffers.push_back({binding, {buffer, offset}});
            if (m_currentPipeline) ApplyVertexBuffer(binding, buffer, offset);
        });
    }

    void GLCommandBufferEncoder::ApplyVertexBuffer(uint32_t binding, const Ref<Buffer>& buffer, uint64_t offset)
    {
        const auto glBuf = std::static_pointer_cast<GLBuffer>(buffer);
        for (auto& declared : m_currentPipeline->GetVertexBindings())
            if (declared.Binding == binding)
            {
                glBindVertexArray(m_vao);
                glBindVertexBuffer(binding, glBuf->GetHandle(), static_cast<GLintptr>(offset), declared.Stride);
                return;
            }
    }

    void GLCommandBufferEncoder::BindIndexBuffer(const Ref<Buffer>& buffer, uint64_t offset, IndexType indexType)
    {
#ifndef NDEBUG
        if (buffer && !(buffer->GetUsage() & BufferUsageFlags::IndexBuffer))
            fprintf(stderr, "[Cacao WARNING] GL: BindIndexBuffer with buffer missing IndexBuffer usage flag. "
                    "Vulkan will reject this.\n");
#endif
        auto glBuf = std::dynamic_pointer_cast<GLBuffer>(buffer);
        GLenum glType = (indexType == IndexType::UInt32) ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
        if (!glBuf || !(buffer->GetUsage() & BufferUsageFlags::IndexBuffer) || offset >= buffer->GetSize() || offset % (glType == GL_UNSIGNED_INT ? 4 : 2))
            throw std::invalid_argument("OpenGL invalid index buffer usage or offset");
        m_commands.push_back([this, glBuf, glType, offset]()
        {
            if (!glBuf) return;
            if (m_vao == 0) { glGenVertexArrays(1, &m_vao); glBindVertexArray(m_vao); }
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, glBuf->GetHandle());
            m_currentIndexType = glType;
            m_indexBufferOffset = offset;
        });
    }

    void GLCommandBufferEncoder::ApplyPairs(GLuint program,const std::vector<GLSamplerPair>& pairs,const std::vector<Ref<GLBindingGroup>>& groups)
    {
        for(uint32_t i=0;i<groups.size();++i)if(groups[i])groups[i]->BindNonSampled(i);
        GLint limit=0;glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&limit);
        uint32_t unit=0;
        auto find=[&](uint32_t set,uint32_t binding,GLBindingEntry::Type type)->const GLBindingEntry*{
            if(set>=groups.size()||!groups[set])return nullptr;
            return groups[set]->Find(binding,type);
        };
        for(auto& pair:pairs){
            GLint location=glGetUniformLocation(program,pair.uniform.c_str());
            if(location<0)continue;
            auto texture=find(pair.textureSet,pair.textureBinding,GLBindingEntry::Type::Texture);
            auto sampler=pair.samplerSet==UINT32_MAX?nullptr:find(pair.samplerSet,pair.samplerBinding,GLBindingEntry::Type::Sampler);
            if(!texture||(!sampler&&pair.samplerSet!=UINT32_MAX))throw std::invalid_argument("OpenGL missing sampled texture or sampler descriptor: "+pair.uniform);
            if(unit>=static_cast<uint32_t>(limit))throw std::invalid_argument("OpenGL texture/sampler pair count exceeds device limit");
            glActiveTexture(GL_TEXTURE0+unit);glBindTexture(texture->target,texture->resource);glBindSampler(unit,sampler?sampler->resource:0);
            glUniform1i(location,unit++);
        }
    }
    void GLCommandBufferEncoder::BindDescriptorSets(const Ref<GraphicsPipeline>& pipeline,uint32_t firstSet,std::span<const Ref<DescriptorSet>> descriptorSets)
    {
        auto glPipeline=std::dynamic_pointer_cast<GLGraphicsPipeline>(pipeline);
        if(!glPipeline)throw std::invalid_argument("OpenGL invalid pipeline for descriptor sets");
        m_commands.push_back([this,firstSet,sets=std::vector<Ref<DescriptorSet>>(descriptorSets.begin(),descriptorSets.end())](){
            if(m_graphicsSets.size()<firstSet+sets.size())m_graphicsSets.resize(firstSet+sets.size());
            for(uint32_t i=0;i<sets.size();++i){
                auto group=std::dynamic_pointer_cast<GLBindingGroup>(sets[i]);
                if(!group)throw std::invalid_argument("OpenGL descriptor set belongs to another backend");
                m_graphicsSets[firstSet+i]=group;
            }
        });
    }
    void GLCommandBufferEncoder::PushConstants(const Ref<GraphicsPipeline>& pipeline, ShaderStage stageFlags,
                                               uint32_t offset, uint32_t size, const void* data)
    {
        auto glPipeline = std::dynamic_pointer_cast<GLGraphicsPipeline>(pipeline);
        std::vector<uint8_t> dataCopy(static_cast<const uint8_t*>(data),
                                       static_cast<const uint8_t*>(data) + size);
        m_commands.push_back([glPipeline, offset, dataCopy]()
        {
            GLuint program = glPipeline ? glPipeline->GetProgram() : 0;
            GLint loc = glGetUniformLocation(program, "pushConstants");
            if (loc >= 0 && dataCopy.size() >= 16)
                glUniform4fv(loc, static_cast<GLsizei>(dataCopy.size() / 16),
                             reinterpret_cast<const GLfloat*>(dataCopy.data()));
        });
    }

    void GLCommandBufferEncoder::Draw(uint32_t vertexCount, uint32_t instanceCount,
                                       uint32_t firstVertex, uint32_t firstInstance)
    {
#ifdef CACAO_GLES
        if (firstInstance) throw std::invalid_argument("OpenGL ES core has no base-instance draw");
#endif
        m_commands.push_back([this, vertexCount, instanceCount, firstVertex, firstInstance]()
        {
            if (!instanceCount || !vertexCount) return;
            if(!m_currentPipeline)throw std::logic_error("OpenGL draw without pipeline");
            ApplyPairs(m_currentPipeline->GetProgram(),m_currentPipeline->GetSamplerPairs(),m_graphicsSets);
#ifndef CACAO_GLES
            if (firstInstance)
            {
                if (!glDrawArraysInstancedBaseInstance) throw std::runtime_error("OpenGL base instance unsupported");
                glDrawArraysInstancedBaseInstance(m_currentTopology, firstVertex, vertexCount, instanceCount, firstInstance);
                return;
            }
#endif
            glDrawArraysInstanced(m_currentTopology, firstVertex, vertexCount, instanceCount);
        });
    }

    void GLCommandBufferEncoder::DrawIndexed(uint32_t indexCount, uint32_t instanceCount,
                                              uint32_t firstIndex, int32_t vertexOffset,
                                              uint32_t firstInstance)
    {
#ifdef CACAO_GLES
        if (firstInstance) throw std::invalid_argument("OpenGL ES core has no base-instance draw");
#endif
        m_commands.push_back([this, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance]()
        {
            if (!instanceCount || !indexCount) return;
            if(!m_currentPipeline)throw std::logic_error("OpenGL draw without pipeline");
            ApplyPairs(m_currentPipeline->GetProgram(),m_currentPipeline->GetSamplerPairs(),m_graphicsSets);
            uint64_t indexSize = (m_currentIndexType == GL_UNSIGNED_INT) ? 4 : 2;
            auto offset = reinterpret_cast<const void*>(static_cast<uintptr_t>(m_indexBufferOffset + firstIndex * indexSize));
#ifndef CACAO_GLES
            if (firstInstance)
            {
                if (!glDrawElementsInstancedBaseVertexBaseInstance) throw std::runtime_error("OpenGL base instance unsupported");
                glDrawElementsInstancedBaseVertexBaseInstance(m_currentTopology, indexCount, m_currentIndexType,
                    offset, instanceCount, vertexOffset, firstInstance);
                return;
            }
#endif
            glDrawElementsInstancedBaseVertex(m_currentTopology, indexCount, m_currentIndexType, offset, instanceCount, vertexOffset);
        });
    }

    void GLCommandBufferEncoder::Dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        m_commands.push_back([this,groupCountX, groupCountY, groupCountZ]()
        {
            if(!m_currentCompute)throw std::logic_error("OpenGL dispatch without pipeline");
            ApplyPairs(m_currentCompute->GetProgram(),m_currentCompute->GetSamplerPairs(),m_computeSets);
            glDispatchCompute(groupCountX, groupCountY, groupCountZ);
            glMemoryBarrier(GL_ALL_BARRIER_BITS);
        });
    }

    void GLCommandBufferEncoder::BindComputeDescriptorSets(const Ref<ComputePipeline>& pipeline,uint32_t firstSet,std::span<const Ref<DescriptorSet>> descriptorSets)
    {
        if(!std::dynamic_pointer_cast<GLComputePipeline>(pipeline))throw std::invalid_argument("OpenGL invalid compute pipeline for descriptor sets");
        m_commands.push_back([this,firstSet,sets=std::vector<Ref<DescriptorSet>>(descriptorSets.begin(),descriptorSets.end())](){
            if(m_computeSets.size()<firstSet+sets.size())m_computeSets.resize(firstSet+sets.size());
            for(uint32_t i=0;i<sets.size();++i){
                auto group=std::dynamic_pointer_cast<GLBindingGroup>(sets[i]);
                if(!group)throw std::invalid_argument("OpenGL descriptor set belongs to another backend");
                m_computeSets[firstSet+i]=group;
            }
        });
    }
    void GLCommandBufferEncoder::ComputePushConstants(const Ref<ComputePipeline>& pipeline, ShaderStage stageFlags,
                                                      uint32_t offset, uint32_t size, const void* data)
    {
        auto glPipeline = std::dynamic_pointer_cast<GLComputePipeline>(pipeline);
        std::vector<uint8_t> dataCopy(static_cast<const uint8_t*>(data),
                                       static_cast<const uint8_t*>(data) + size);
        m_commands.push_back([glPipeline, offset, dataCopy]()
        {
            GLuint program = glPipeline ? glPipeline->GetProgram() : 0;
            GLint loc = glGetUniformLocation(program, "pushConstants");
            if (loc >= 0 && dataCopy.size() >= 16)
                glUniform4fv(loc, static_cast<GLsizei>(dataCopy.size() / 16),
                             reinterpret_cast<const GLfloat*>(dataCopy.data()));
        });
    }

    void GLCommandBufferEncoder::DrawIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                               uint32_t drawCount, uint32_t stride)
    {
        auto glBuf = std::dynamic_pointer_cast<GLBuffer>(argBuffer);
        m_commands.push_back([this, glBuf, offset, drawCount, stride]()
        {
            if (!glBuf) return;
            if(!m_currentPipeline)throw std::logic_error("OpenGL indirect draw without pipeline");
            ApplyPairs(m_currentPipeline->GetProgram(),m_currentPipeline->GetSamplerPairs(),m_graphicsSets);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf->GetHandle());
            for (uint32_t i = 0; i < drawCount; i++)
                glDrawArraysIndirect(m_currentTopology,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(offset + i * stride)));
        });
    }

    void GLCommandBufferEncoder::DrawIndexedIndirect(const Ref<Buffer>& argBuffer, uint64_t offset,
                                                      uint32_t drawCount, uint32_t stride)
    {
        auto glBuf = std::dynamic_pointer_cast<GLBuffer>(argBuffer);
        m_commands.push_back([this, glBuf, offset, drawCount, stride]()
        {
            if (!glBuf) return;
            if(!m_currentPipeline)throw std::logic_error("OpenGL indirect draw without pipeline");
            ApplyPairs(m_currentPipeline->GetProgram(),m_currentPipeline->GetSamplerPairs(),m_graphicsSets);
            glBindBuffer(GL_DRAW_INDIRECT_BUFFER, glBuf->GetHandle());
            for (uint32_t i = 0; i < drawCount; i++)
                glDrawElementsIndirect(m_currentTopology, m_currentIndexType,
                    reinterpret_cast<const void*>(static_cast<uintptr_t>(offset + i * stride)));
        });
    }

    void GLCommandBufferEncoder::DispatchIndirect(const Ref<Buffer>& argBuffer, uint64_t offset)
    {
        auto glBuf = std::dynamic_pointer_cast<GLBuffer>(argBuffer);
        m_commands.push_back([this,glBuf, offset]()
        {
            if (!glBuf) return;
            if(!m_currentCompute)throw std::logic_error("OpenGL indirect dispatch without pipeline");
            ApplyPairs(m_currentCompute->GetProgram(),m_currentCompute->GetSamplerPairs(),m_computeSets);
            glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, glBuf->GetHandle());
            glDispatchComputeIndirect(static_cast<GLintptr>(offset));
            glMemoryBarrier(GL_ALL_BARRIER_BITS);
        });
    }

    void GLCommandBufferEncoder::CopyTexture2D(const Ref<Texture>& src, const Ref<Texture>& dst)
    {
        m_commands.push_back([src, dst]()
        {
            auto glSrc = std::dynamic_pointer_cast<GLTexture>(src);
            auto glDst = std::dynamic_pointer_cast<GLTexture>(dst);
            if (!glSrc || !glDst) return;
            uint32_t w = std::min(src->GetWidth(), dst->GetWidth());
            uint32_t h = std::min(src->GetHeight(), dst->GetHeight());
            glCopyImageSubData(
                glSrc->GetHandle(), glSrc->GetTarget(), 0, 0, 0, 0,
                glDst->GetHandle(), glDst->GetTarget(), 0, 0, 0, 0,
                w, h, 1);
        });
    }

    void GLCommandBufferEncoder::CopyBuffer(const Ref<Buffer>& srcBuffer, const Ref<Buffer>& dstBuffer,
                                             uint64_t srcOffset, uint64_t dstOffset, uint64_t size)
    {
        auto glSrc = std::dynamic_pointer_cast<GLBuffer>(srcBuffer);
        auto glDst = std::dynamic_pointer_cast<GLBuffer>(dstBuffer);
        m_commands.push_back([glSrc, glDst, srcOffset, dstOffset, size]()
        {
            if (!glSrc || !glDst) return;
            glBindBuffer(GL_COPY_READ_BUFFER, glSrc->GetHandle());
            glBindBuffer(GL_COPY_WRITE_BUFFER, glDst->GetHandle());
            glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER,
                                static_cast<GLintptr>(srcOffset), static_cast<GLintptr>(dstOffset),
                                static_cast<GLsizeiptr>(size));
        });
    }

    void GLCommandBufferEncoder::CopyBufferToImage(const Ref<Buffer>& srcBuffer, const Ref<Texture>& dstImage,
        ResourceState dstImageLayout, std::span<const BufferImageCopy> regions)
    {
        auto glBuf=std::dynamic_pointer_cast<GLBuffer>(srcBuffer);
        auto glTex=std::dynamic_pointer_cast<GLTexture>(dstImage);
        if(!glBuf||!glTex) throw std::invalid_argument("GL texture upload requires valid resources");
        for(const auto& r:regions) PortableTextureTransfer::Validate(*srcBuffer,*dstImage,r);
        m_commands.push_back([glBuf,glTex,regions=std::vector<BufferImageCopy>(regions.begin(),regions.end())]()
        {
            GLint oldPbo=0,oldAlign=0,oldRow=0,oldHeight=0;
            glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&oldPbo);
            glGetIntegerv(GL_UNPACK_ALIGNMENT,&oldAlign);
            glGetIntegerv(GL_UNPACK_ROW_LENGTH,&oldRow);
            glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT,&oldHeight);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,glBuf->GetHandle());
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            const auto fmt=FormatToGL(glTex->GetFormat());
            glBindTexture(glTex->GetTarget(),glTex->GetHandle());
            for(const auto& r:regions)
            {
                glPixelStorei(GL_UNPACK_ROW_LENGTH,r.BufferRowLength);
                glPixelStorei(GL_UNPACK_IMAGE_HEIGHT,r.BufferImageHeight);
                const void* offset=reinterpret_cast<const void*>(static_cast<uintptr_t>(r.BufferOffset));
                if(glTex->GetTarget()==GL_TEXTURE_2D)
                    glTexSubImage2D(GL_TEXTURE_2D,r.ImageSubresource.MipLevel,r.ImageOffsetX,r.ImageOffsetY,
                        r.ImageExtentWidth,r.ImageExtentHeight,fmt.format,fmt.type,offset);
                else
                    glTexSubImage3D(glTex->GetTarget(),r.ImageSubresource.MipLevel,r.ImageOffsetX,r.ImageOffsetY,
                        r.ImageOffsetZ+r.ImageSubresource.BaseArrayLayer,r.ImageExtentWidth,r.ImageExtentHeight,
                        r.ImageExtentDepth*r.ImageSubresource.LayerCount,fmt.format,fmt.type,offset);
            }
            glPixelStorei(GL_UNPACK_ALIGNMENT,oldAlign);glPixelStorei(GL_UNPACK_ROW_LENGTH,oldRow);
            glPixelStorei(GL_UNPACK_IMAGE_HEIGHT,oldHeight);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,oldPbo);
            glBindTexture(glTex->GetTarget(),0);
        });
    }

    void GLCommandBufferEncoder::PipelineBarrier(PipelineStage, PipelineStage,
                                                  std::span<const CMemoryBarrier>,
                                                  std::span<const BufferBarrier>,
                                                  std::span<const TextureBarrier>)
    {
        m_commands.push_back([]() { glMemoryBarrier(GL_ALL_BARRIER_BITS); });
    }

    void GLCommandBufferEncoder::TransitionImage(const Ref<Texture>& texture, ImageTransition transition,
                                                  const ImageSubresourceRange&)
    {
        if(auto native=std::dynamic_pointer_cast<GLTexture>(texture))native->SetCurrentState(StateAfter(transition));
#ifndef NDEBUG
        if (texture && m_barrierValidation)
            m_transitionedTextures.insert(texture.get());
#endif
    }

    void GLCommandBufferEncoder::TransitionBuffer(const Ref<Buffer>&, BufferTransition, uint64_t, uint64_t) {}
    void GLCommandBufferEncoder::MemoryBarrierFast(MemoryTransition)
    {
        m_commands.push_back([]() { glMemoryBarrier(GL_ALL_BARRIER_BITS); });
    }

    void GLCommandBufferEncoder::ExecuteNative(const std::function<void(void*)>& func)
    {
        m_commands.push_back([func]() { func(nullptr); });
    }

    void* GLCommandBufferEncoder::GetNativeHandle() { return nullptr; }

    void GLCommandBufferEncoder::ResolveTexture(const Ref<Texture>& srcTexture, const Ref<Texture>& dstTexture,
                                                 const ImageSubresourceLayers&, const ImageSubresourceLayers&)
    {
        auto glSrc = std::dynamic_pointer_cast<GLTexture>(srcTexture);
        auto glDst = std::dynamic_pointer_cast<GLTexture>(dstTexture);
        m_commands.push_back([glSrc, glDst]()
        {
            if (!glSrc || !glDst) return;
            GLuint srcFbo, dstFbo;
            glGenFramebuffers(1, &srcFbo);
            glGenFramebuffers(1, &dstFbo);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, glSrc->GetHandle(), 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, glDst->GetHandle(), 0);
            glBlitFramebuffer(0, 0, glSrc->GetWidth(), glSrc->GetHeight(),
                              0, 0, glDst->GetWidth(), glDst->GetHeight(),
                              GL_COLOR_BUFFER_BIT, GL_NEAREST);
            glDeleteFramebuffers(1, &srcFbo);
            glDeleteFramebuffers(1, &dstFbo);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        });
    }

    void GLCommandBufferEncoder::BeginDebugLabel(const std::string& name, float, float, float, float)
    {
        m_commands.push_back([name]() { glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name.c_str()); });
    }

    void GLCommandBufferEncoder::EndDebugLabel()
    {
        m_commands.push_back([]() { glPopDebugGroup(); });
    }

    void GLCommandBufferEncoder::InsertDebugLabel(const std::string& name, float, float, float, float)
    {
        m_commands.push_back([name]()
        {
            glDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_MARKER, 0,
                                  GL_DEBUG_SEVERITY_NOTIFICATION, -1, name.c_str());
        });
    }

    void GLCommandBufferEncoder::BeginQuery(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        m_commands.push_back([pool, queryIndex]()
        {
            // GL queries use glBeginQuery which is state-based per target
            // For simplicity, we use the pool's internal GL query objects
        });
    }

    void GLCommandBufferEncoder::EndQuery(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        m_commands.push_back([pool, queryIndex]()
        {
        });
    }

    void GLCommandBufferEncoder::WriteTimestamp(const Ref<QueryPool>& pool, uint32_t queryIndex)
    {
        m_commands.push_back([pool, queryIndex]()
        {
            // glQueryCounter requires a GL query object from the pool
        });
    }

    void GLCommandBufferEncoder::ResetQueryPool(const Ref<QueryPool>& pool, uint32_t first, uint32_t count)
    {
        // No-op for GL
    }

    void GLCommandBufferEncoder::Execute()
    {
        GLint prevVAO = 0, prevFBO = 0, prevProgram = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVAO);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFBO);
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);

        m_currentPipeline.reset();m_currentCompute.reset();m_graphicsSets.clear();m_computeSets.clear();
        m_vertexBuffers.clear();
        m_indexBufferOffset = 0;
        for (auto& cmd : m_commands)
            cmd();
        m_currentPipeline.reset();m_currentCompute.reset();m_graphicsSets.clear();m_computeSets.clear();
        m_vertexBuffers.clear();
        m_commands.clear();

        glBindVertexArray(prevVAO);
        glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
        glUseProgram(prevProgram);
    }
}

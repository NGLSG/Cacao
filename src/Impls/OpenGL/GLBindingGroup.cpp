#include "Impls/OpenGL/GLBindingGroup.h"
#include "Impls/OpenGL/GLBuffer.h"
#include "Impls/OpenGL/GLTexture.h"
#include "Impls/OpenGL/GLSampler.h"
#include "DescriptorSetLayout.h"

namespace Cacao
{
    void GLBindingGroup::AddUniformBuffer(uint32_t binding, GLuint buffer)
    {
        Store({binding, GLBindingEntry::Type::UniformBuffer, buffer, -1, 0});
    }

    void GLBindingGroup::AddStorageBuffer(uint32_t binding, GLuint buffer)
    {
        Store({binding, GLBindingEntry::Type::StorageBuffer, buffer, -1, 0});
    }

    void GLBindingGroup::AddTexture(uint32_t binding, GLuint texture, uint32_t textureUnit)
    {
        Store({binding, GLBindingEntry::Type::Texture, texture, -1, textureUnit});
    }

    void GLBindingGroup::AddSampler(uint32_t binding, GLuint sampler, uint32_t textureUnit)
    {
        Store({binding, GLBindingEntry::Type::Sampler, sampler, -1, textureUnit});
    }

    void GLBindingGroup::AddImage(uint32_t binding, GLuint texture, uint32_t level, bool layered,
                                  uint32_t layer, GLenum access, GLenum format)
    {
        GLBindingEntry entry;
        entry.binding = binding;
        entry.type = GLBindingEntry::Type::Image;
        entry.resource = texture;
        entry.imageLevel = level;
        entry.imageLayered = layered;
        entry.imageLayer = layer;
        entry.imageAccess = access;
        entry.imageFormat = format;
        Store(entry);
    }

    void GLBindingGroup::Store(GLBindingEntry entry)
    {
        for(auto& current:m_entries)if(current.binding==entry.binding&&current.type==entry.type){current=std::move(entry);return;}
        m_entries.push_back(std::move(entry));
    }
    const GLBindingEntry* GLBindingGroup::Find(uint32_t binding,GLBindingEntry::Type type) const
    {
        for(auto& entry:m_entries)if(entry.binding==binding&&entry.type==type)return &entry;
        return nullptr;
    }
    void GLBindingGroup::BindNonSampled(uint32_t set) const
    {
        for(const auto& e:m_entries){
            if(e.type==GLBindingEntry::Type::Texture||e.type==GLBindingEntry::Type::Sampler)continue;
            if(set&&e.binding>=16)throw std::invalid_argument("OpenGL multi-set binding must be below 16");
            uint32_t binding=set*16+e.binding;
            if(e.type==GLBindingEntry::Type::Image){glBindImageTexture(binding,e.resource,e.imageLevel,e.imageLayered,e.imageLayer,e.imageAccess,e.imageFormat);continue;}
            GLenum target=e.type==GLBindingEntry::Type::UniformBuffer?GL_UNIFORM_BUFFER:GL_SHADER_STORAGE_BUFFER;
            GLint limit=0;glGetIntegerv(target==GL_UNIFORM_BUFFER?GL_MAX_UNIFORM_BUFFER_BINDINGS:GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS,&limit);
            if(binding>=static_cast<uint32_t>(limit))throw std::invalid_argument("OpenGL buffer binding exceeds device limit");
            if(e.size)glBindBufferRange(target,binding,e.resource,e.offset,e.size);
            else glBindBufferBase(target,binding,e.resource);
        }
    }
    void GLBindingGroup::Bind(GLuint) const {BindNonSampled(0);}

    void GLBindingGroup::WriteBuffer(const BufferWriteInfo& info)
    {
        auto glBuf = std::dynamic_pointer_cast<GLBuffer>(info.Buffer);
        if (!glBuf) throw std::invalid_argument("OpenGL buffer descriptor requires a valid OpenGL buffer");

        if(info.ArrayElement)throw std::invalid_argument("OpenGL descriptor arrays are not supported");
        GLBindingEntry e{};e.binding=info.Binding;e.resource=glBuf->GetHandle();e.owner=glBuf;
        if(info.Type==DescriptorType::UniformBuffer||info.Type==DescriptorType::UniformBufferDynamic)e.type=GLBindingEntry::Type::UniformBuffer;
        else if(info.Type==DescriptorType::StorageBuffer||info.Type==DescriptorType::StorageBufferDynamic)e.type=GLBindingEntry::Type::StorageBuffer;
        else throw std::invalid_argument("OpenGL buffer descriptor type is not supported");
        if(info.Offset>glBuf->GetSize())throw std::invalid_argument("OpenGL descriptor offset out of range");
        uint64_t max=glBuf->GetSize()-info.Offset;
        uint64_t size=info.Size==UINT64_MAX?max:info.Size;
        if(!size||size>max)throw std::invalid_argument("OpenGL descriptor size out of range");
        if(info.Offset||size!=glBuf->GetSize()){e.offset=info.Offset;e.size=size;}
        Store(std::move(e));
    }

    void GLBindingGroup::WriteBuffers(const BufferWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.Buffers.size(); i++)
        {
            BufferWriteInfo single;
            single.Binding = infos.Binding;
            single.Buffer = infos.Buffers[i];
            if(i<infos.Offsets.size())single.Offset=infos.Offsets[i];
            if(i<infos.Strides.size())single.Stride=infos.Strides[i];
            if(i<infos.Sizes.size())single.Size=infos.Sizes[i];
            single.Type = infos.Type;
            single.ArrayElement = infos.ArrayElement+static_cast<uint32_t>(i);
            WriteBuffer(single);
        }
    }

    void GLBindingGroup::WriteTexture(const TextureWriteInfo& info)
    {
        if(info.ArrayElement)throw std::invalid_argument("OpenGL descriptor arrays are not supported");
        if(auto tex=std::dynamic_pointer_cast<GLTexture>(info.TextureView?info.TextureView->GetTexture():nullptr)){
            GLBindingEntry e{};e.binding=info.Binding;e.resource=tex->GetHandle();e.target=tex->GetTarget();e.owner=tex;
            e.type=info.Type==DescriptorType::StorageImage?GLBindingEntry::Type::Image:GLBindingEntry::Type::Texture;
            if(e.type==GLBindingEntry::Type::Image)e.imageFormat=FormatToGL(tex->GetFormat()).internalFormat;
            Store(std::move(e));
        }
        if(auto sampler=std::dynamic_pointer_cast<GLSampler>(info.Sampler)){
            GLBindingEntry e{};e.binding=info.Binding;e.resource=sampler->GetHandle();e.type=GLBindingEntry::Type::Sampler;e.owner=sampler;Store(std::move(e));
        }
    }

    void GLBindingGroup::WriteTextures(const TextureWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.TextureViews.size(); i++)
        {
            TextureWriteInfo single;
            single.Binding = infos.Binding;
            single.TextureView = infos.TextureViews[i];
            single.Type = infos.Type;
            single.ArrayElement = infos.ArrayElement+static_cast<uint32_t>(i);
            if (i < infos.Samplers.size())
                single.Sampler = infos.Samplers[i];
            WriteTexture(single);
        }
    }

    void GLBindingGroup::WriteSampler(const SamplerWriteInfo& info)
    {
        if(info.ArrayElement)throw std::invalid_argument("OpenGL descriptor arrays are not supported");
        if(auto sampler=std::dynamic_pointer_cast<GLSampler>(info.Sampler)){
            GLBindingEntry e{};e.binding=info.Binding;e.resource=sampler->GetHandle();e.type=GLBindingEntry::Type::Sampler;e.owner=sampler;Store(std::move(e));
        }
    }

    void GLBindingGroup::WriteSamplers(const SamplerWriteInfos& infos)
    {
        for (size_t i = 0; i < infos.Samplers.size(); i++)
        {
            SamplerWriteInfo single;
            single.Binding = infos.Binding;
            single.Sampler = infos.Samplers[i];
            single.ArrayElement=infos.ArrayElement+static_cast<uint32_t>(i);
            WriteSampler(single);
        }
    }

    void GLBindingGroup::WriteAccelerationStructure(const AccelerationStructureWriteInfo&) {throw std::invalid_argument("OpenGL acceleration structures are unavailable");}
    void GLBindingGroup::WriteAccelerationStructures(const AccelerationStructureWriteInfos&) {throw std::invalid_argument("OpenGL acceleration structures are unavailable");}
    void GLBindingGroup::Update() {}
}

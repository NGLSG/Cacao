#ifndef CACAO_WGPU_DESCRIPTORSET_H
#define CACAO_WGPU_DESCRIPTORSET_H

#include "DescriptorSet.h"
#include "DescriptorPool.h"
#include "DescriptorSetLayout.h"
#include "Sampler.h"
#include "PipelineLayout.h"
#include "Pipeline.h"
#include "ShaderModule.h"
#include <webgpu/webgpu.h>
#include <vector>

namespace Cacao
{
    class CACAO_API WGPUDescriptorSetLayout : public DescriptorSetLayout
    {
    private:
        DescriptorSetLayoutCreateInfo m_createInfo;
        ::WGPUBindGroupLayout m_layout = nullptr;
    public:
        WGPUDescriptorSetLayout(::WGPUDevice device, const DescriptorSetLayoutCreateInfo& info);
        explicit WGPUDescriptorSetLayout(::WGPUBindGroupLayout layout);
        ::WGPUBindGroupLayout GetNativeLayout() const { return m_layout; }
        const DescriptorSetLayoutCreateInfo& GetCreateInfo() const { return m_createInfo; }
        ~WGPUDescriptorSetLayout() override;
    };

    class CACAO_API WGPUDescriptorPool : public DescriptorPool
    {
    private:
        ::WGPUDevice m_device = nullptr;
        DescriptorPoolCreateInfo m_createInfo;
    public:
        WGPUDescriptorPool(::WGPUDevice device, const DescriptorPoolCreateInfo& info);
        ~WGPUDescriptorPool() override = default;
        void Reset() override {}
        Ref<DescriptorSet> AllocateDescriptorSet(const Ref<DescriptorSetLayout>& layout) override;
    };

    class CACAO_API WGPUDescriptorSet : public DescriptorSet
    {
    private:
        ::WGPUDevice m_device = nullptr;
        Ref<DescriptorSetLayout> m_layout;
        ::WGPUBindGroup m_bindGroup = nullptr;
        std::vector<BufferWriteInfo> m_buffers;
        std::vector<TextureWriteInfo> m_textures;
        std::vector<SamplerWriteInfo> m_samplers;
    public:
        WGPUDescriptorSet(::WGPUDevice device, const Ref<DescriptorSetLayout>& layout);
        ~WGPUDescriptorSet() override;
        ::WGPUBindGroup GetNativeBindGroup() const { return m_bindGroup; }

        void WriteBuffer(const BufferWriteInfo& info) override;
        void WriteBuffers(const BufferWriteInfos& infos) override;
        void WriteTexture(const TextureWriteInfo& info) override;
        void WriteTextures(const TextureWriteInfos& infos) override;
        void WriteSampler(const SamplerWriteInfo& info) override;
        void WriteSamplers(const SamplerWriteInfos& infos) override;
        void WriteAccelerationStructure(const AccelerationStructureWriteInfo& info) override;
        void WriteAccelerationStructures(const AccelerationStructureWriteInfos& infos) override;
        void Update() override;
    };

    class CACAO_API WGPUSampler : public Sampler
    {
    private:
        SamplerCreateInfo m_info;
        ::WGPUSampler m_sampler = nullptr;
    public:
        WGPUSampler(::WGPUDevice device, const SamplerCreateInfo& info);
        ~WGPUSampler() override;
        ::WGPUSampler GetNativeSampler() const { return m_sampler; }
        const SamplerCreateInfo& GetInfo() const override { return m_info; }
    };

    class CACAO_API WGPUPipelineLayout : public PipelineLayout
    {
    private:
        PipelineLayoutCreateInfo m_createInfo;
        ::WGPUPipelineLayout m_layout = nullptr;
    public:
        WGPUPipelineLayout(::WGPUDevice device, const PipelineLayoutCreateInfo& info);
        ~WGPUPipelineLayout() override;
        ::WGPUPipelineLayout GetNativeLayout() const { return m_layout; }
    };

    class CACAO_API WGPUPipelineCache : public PipelineCache
    {
    public:
        WGPUPipelineCache() = default;
        ~WGPUPipelineCache() override = default;
        std::vector<uint8_t> GetData() const override;
        void Merge(std::span<const Ref<PipelineCache>>) override {}
    };

    struct WGPUVertexSemantic
    {
        std::string Semantic;
        uint32_t SemanticIndex=0;
        uint32_t CanonicalLocation=0;
        uint32_t Location=UINT32_MAX;
    };
    class CACAO_API WGPUShaderModule : public ShaderModule
    {
    private:
        ShaderBlob m_blob;
        ShaderCreateInfo m_info;
        std::vector<WGPUVertexSemantic> m_vertexSemantics;
    public:
        WGPUShaderModule(const ShaderBlob& blob, const ShaderCreateInfo& info);
        ~WGPUShaderModule() override = default;
        const std::string& GetEntryPoint() const override { return m_info.EntryPoint; }
        ShaderStage GetStage() const override { return m_info.Stage; }
        const ShaderBlob& GetBlob() const override { return m_blob; }
        void SetVertexSemantics(std::vector<WGPUVertexSemantic> inputs){m_vertexSemantics=std::move(inputs);}
        const std::vector<WGPUVertexSemantic>& GetVertexSemantics() const{return m_vertexSemantics;}
    };
}

#endif

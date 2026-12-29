#include "Impls/WebGPU/WGPUPipeline.h"
#include "Impls/WebGPU/WGPUDevice.h"
#include "Impls/WebGPU/WGPUCommon.h"
#include "Impls/WebGPU/WGPUDescriptorSet.h"
#include <stdexcept>
#include <string>
#include <cctype>
#include <set>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include "../../VertexInputValidation.h"

namespace Cacao
{
    namespace {
        class PipelineValidationScope
        {
            static std::mutex mutex;
            std::unique_lock<std::mutex> lock{mutex};
            ::WGPUDevice device;
            ::WGPUInstance instance;
            bool active=true;
            struct Result{std::mutex mutex;std::condition_variable ready;bool done=false;WGPUPopErrorScopeStatus status{};WGPUErrorType type{};std::string message;};
        public:
            PipelineValidationScope(::WGPUDevice d,::WGPUInstance i):device(d),instance(i){wgpuDevicePushErrorScope(device,WGPUErrorFilter_Validation);}
            ~PipelineValidationScope(){if(active)try{Finish();}catch(...){}}
            void Finish(){
                if(!active)return;active=false;
                auto result=std::make_shared<Result>();
                auto holder=std::make_unique<std::shared_ptr<Result>>(result);
                WGPUPopErrorScopeCallbackInfo callback=WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
                callback.mode=WGPUCallbackMode_AllowSpontaneous;
                callback.userdata1=holder.release();
                callback.callback=[](WGPUPopErrorScopeStatus status,WGPUErrorType type,WGPUStringView message,void* state,void*){
                    std::unique_ptr<std::shared_ptr<Result>> keep(static_cast<std::shared_ptr<Result>*>(state));
                    auto r=*keep;
                    {std::lock_guard guard(r->mutex);r->status=status;r->type=type;
                    if(message.data)r->message=message.length==WGPU_STRLEN?std::string(message.data):std::string(message.data,message.length);
                    r->done=true;}
                    r->ready.notify_all();
                };
                WGPUFutureWaitInfo wait=WGPU_FUTURE_WAIT_INFO_INIT;wait.future=wgpuDevicePopErrorScope(device,callback);
                {
                    std::lock_guard guard(result->mutex);
                    if(result->done){
                        if(result->status!=WGPUPopErrorScopeStatus_Success||result->type!=WGPUErrorType_NoError)
                            throw std::runtime_error("WebGPU pipeline validation: "+result->message);
                        return;
                    }
                }
                if(!instance||wgpuInstanceWaitAny(instance,1,&wait,10000000000ull)!=WGPUWaitStatus_Success)
                    throw std::runtime_error("WebGPU pipeline validation wait failed");
                std::unique_lock guard(result->mutex);
                result->ready.wait_for(guard,std::chrono::seconds(2),[&]{return result->done;});
                if(!result->done||result->status!=WGPUPopErrorScopeStatus_Success||result->type!=WGPUErrorType_NoError)
                    throw std::runtime_error("WebGPU pipeline validation: "+result->message);
            }
        };
        std::mutex PipelineValidationScope::mutex;
    }

    WGPUGraphicsPipeline::WGPUGraphicsPipeline(const Ref<Device>& device,
                                                const GraphicsPipelineCreateInfo& info)
        : m_layout(info.Layout), m_createInfo(info)
    {
        m_stencilReference = info.DepthStencil.Front.Reference;
        m_device = std::dynamic_pointer_cast<WGPUDevice>(device);
        if (!m_device || !m_device->GetHandle())
            throw std::runtime_error("WGPUGraphicsPipeline requires a valid WGPUDevice");

        auto wgpuDevice = m_device->GetHandle();
        if (info.InputAssembly.Topology == PrimitiveTopology::TriangleFan ||
            info.InputAssembly.Topology == PrimitiveTopology::PatchList ||
            info.InputAssembly.PrimitiveRestartEnable ||
            info.Rasterizer.PolygonMode != PolygonMode::Fill ||
            info.Rasterizer.CullMode == CullMode::FrontAndBack ||
            info.Rasterizer.RasterizerDiscardEnable || info.Rasterizer.LineWidth != 1.0f ||
            info.Rasterizer.DepthClampEnable || info.ColorBlend.LogicOpEnable ||
            info.Multisample.SampleShadingEnable || info.Multisample.AlphaToOneEnable ||
            info.Multisample.SampleMask.size() > 1)
            throw std::invalid_argument("WebGPU unsupported assembly, rasterization, logic or multisample state");
        for (auto& shader : info.Shaders)
            if (!shader || (shader->GetStage() != ShaderStage::Vertex && shader->GetStage() != ShaderStage::Fragment))
                throw std::invalid_argument("WebGPU supports vertex and fragment graphics stages only");

        // Native WebGPU buffer array indices are binding slots, not declaration order.
        WGPULimits limits = WGPU_LIMITS_INIT;
        if (wgpuDeviceGetLimits(wgpuDevice, &limits) != WGPUStatus_Success)
            throw std::runtime_error("Could not query WebGPU vertex input limits");
        VertexInput::Validate(info, limits.maxVertexBuffers, limits.maxVertexAttributes, limits.maxVertexBufferArrayStride);
        size_t slots = 0;
        for (const auto& binding : info.VertexBindings)
            slots = std::max(slots, size_t(binding.Binding) + 1);
        std::vector<WGPUVertexBufferLayout> vbLayouts(slots);
        std::vector<std::vector<WGPUVertexAttribute>> attrStorage(slots);
        for (auto& layout : vbLayouts) layout = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        std::vector<WGPUVertexSemantic> vertexSemantics;
        for(auto& shader:info.Shaders)if(shader->GetStage()==ShaderStage::Vertex)
            if(auto native=std::dynamic_pointer_cast<WGPUShaderModule>(shader))vertexSemantics=native->GetVertexSemantics();
        std::set<uint32_t> usedLocations;
        for (const auto& attr : info.VertexAttributes)
        {
            WGPUVertexAttribute wa = WGPU_VERTEX_ATTRIBUTE_INIT;
            wa.format = ToWGPUVertexFormat(attr.Format);
            if (static_cast<unsigned>(wa.format) == 0)
                throw std::invalid_argument("WebGPU unsupported vertex format");
            if (attr.Offset % std::min(4u, VertexInput::ByteSize(attr.Format)))
                throw std::invalid_argument("WebGPU vertex attribute offset does not meet format alignment");
            wa.offset = attr.Offset;
            wa.shaderLocation = attr.Location;
            if(!vertexSemantics.empty()){
                std::string semantic=attr.SemanticName;
                for(char& c:semantic)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                bool explicitSemantic=attr.SemanticIndex!=UINT32_MAX;
                auto found=std::find_if(vertexSemantics.begin(),vertexSemantics.end(),[&](const auto& item){
                    return explicitSemantic?(item.Semantic==semantic&&item.SemanticIndex==attr.SemanticIndex):
                        item.CanonicalLocation==attr.Location;
                });
                if(found==vertexSemantics.end())throw std::invalid_argument("WebGPU shader does not have requested vertex semantic/location");
                if(found->Location==UINT32_MAX)continue; // reflected, but not consumed by the generated shader
                wa.shaderLocation=found->Location;
            }
            if(!usedLocations.insert(wa.shaderLocation).second)
                throw std::invalid_argument("WebGPU vertex semantics resolve to duplicate native shader locations");
            attrStorage[attr.Binding].push_back(wa);
        }
        for (const auto& binding : info.VertexBindings)
        {
            const auto b = binding.Binding;
            auto& layout = vbLayouts[b];
            if (binding.Stride % 4) throw std::invalid_argument("WebGPU vertex buffer stride must be a multiple of 4");
            layout.arrayStride = binding.Stride;
            layout.stepMode = binding.InputRate == VertexInputRate::Instance
                ? WGPUVertexStepMode_Instance : WGPUVertexStepMode_Vertex;
            layout.attributeCount = attrStorage[b].size();
            layout.attributes = attrStorage[b].data();
        }

        PipelineValidationScope validation(wgpuDevice,m_device->GetNativeInstance());
        // --- Find vertex and fragment shaders ---
        ::WGPUShaderModule vsModule = nullptr;
        ::WGPUShaderModule fsModule = nullptr;
        for (auto& shader : info.Shaders)
        {
            if (!shader) continue;
            // WebGPU uses SPIRV or WGSL modules created via wgpuDeviceCreateShaderModule.
            // The native handle is stored on the WGPUShaderModule subclass.
            // For now, extract bytecode and create inline modules.
        }

        // --- Vertex state ---
        WGPUVertexState vertexState = WGPU_VERTEX_STATE_INIT;
        std::string vertexEntryPoint = "main";
        std::string fragmentEntryPoint = "main";
        vertexState.bufferCount = static_cast<uint32_t>(vbLayouts.size());
        vertexState.buffers = vbLayouts.data();

        // Create shader modules from SPIRV bytecode
        std::vector<::WGPUShaderModule> createdModules;
        for (auto& shader : info.Shaders)
        {
            if (!shader) continue;
            auto& blob = shader->GetBlob();
            const bool isSpirv = blob.Data.size() >= 4 &&
                *reinterpret_cast<const uint32_t*>(blob.Data.data()) == 0x07230203u;
            WGPUShaderModuleDescriptor smDesc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
            WGPUShaderSourceSPIRV spirvDesc = WGPU_SHADER_SOURCE_SPIRV_INIT;
            WGPUShaderSourceWGSL wgslDesc = WGPU_SHADER_SOURCE_WGSL_INIT;
            std::string wgsl(reinterpret_cast<const char*>(blob.Data.data()), blob.Data.size());
            if (isSpirv)
            {
                spirvDesc.codeSize = static_cast<uint32_t>(blob.Data.size() / 4);
                spirvDesc.code = reinterpret_cast<const uint32_t*>(blob.Data.data());
                smDesc.nextInChain = &spirvDesc.chain;
            }
            else
            {
                wgslDesc.code = ToWGPUString(wgsl);
                smDesc.nextInChain = &wgslDesc.chain;
            }
            auto mod = wgpuDeviceCreateShaderModule(wgpuDevice, &smDesc);
            createdModules.push_back(mod);

            if (shader->GetStage() == ShaderStage::Vertex)
            {
                vsModule = mod;
                vertexEntryPoint = shader->GetEntryPoint();
            }
            else if (shader->GetStage() == ShaderStage::Fragment)
            {
                fsModule = mod;
                fragmentEntryPoint = shader->GetEntryPoint();
            }
        }

        if (vsModule) { vertexState.module = vsModule; vertexState.entryPoint = ToWGPUString(vertexEntryPoint); }

        // --- Primitive state ---
        WGPUPrimitiveState primitiveState = {};
        primitiveState.topology = ToWGPUTopology(info.InputAssembly.Topology);
        primitiveState.frontFace = ToWGPUFrontFace(info.Rasterizer.FrontFace);
        primitiveState.cullMode = ToWGPUCullMode(info.Rasterizer.CullMode);
        primitiveState.stripIndexFormat = WGPUIndexFormat_Undefined;

        // --- Depth/stencil state ---
        WGPUDepthStencilState depthStencilState = {};
        bool hasDepthStencil = (info.DepthStencilFormat != Format::UNDEFINED);
        if (hasDepthStencil)
        {
            depthStencilState.format = ToWGPUFormat(info.DepthStencilFormat);
            depthStencilState.depthWriteEnabled = info.DepthStencil.DepthWriteEnable ? WGPUOptionalBool_True : WGPUOptionalBool_False;
            depthStencilState.depthCompare = info.DepthStencil.DepthTestEnable
                ? ToWGPUCompareFunction(info.DepthStencil.DepthCompareOp)
                : WGPUCompareFunction_Always;
            depthStencilState.depthBias = static_cast<int32_t>(info.Rasterizer.DepthBiasConstantFactor);
            depthStencilState.depthBiasSlopeScale = info.Rasterizer.DepthBiasSlopeFactor;
            depthStencilState.depthBiasClamp = info.Rasterizer.DepthBiasClamp;

            depthStencilState.stencilFront.compare = info.DepthStencil.StencilTestEnable
                ? ToWGPUCompareFunction(info.DepthStencil.Front.CompareOp) : WGPUCompareFunction_Always;
            depthStencilState.stencilFront.failOp = ToWGPUStencilOp(info.DepthStencil.Front.FailOp);
            depthStencilState.stencilFront.depthFailOp = ToWGPUStencilOp(info.DepthStencil.Front.DepthFailOp);
            depthStencilState.stencilFront.passOp = ToWGPUStencilOp(info.DepthStencil.Front.PassOp);
            depthStencilState.stencilBack.compare = info.DepthStencil.StencilTestEnable
                ? ToWGPUCompareFunction(info.DepthStencil.Back.CompareOp) : WGPUCompareFunction_Always;
            depthStencilState.stencilBack.failOp = ToWGPUStencilOp(info.DepthStencil.Back.FailOp);
            depthStencilState.stencilBack.depthFailOp = ToWGPUStencilOp(info.DepthStencil.Back.DepthFailOp);
            depthStencilState.stencilBack.passOp = ToWGPUStencilOp(info.DepthStencil.Back.PassOp);
            depthStencilState.stencilReadMask = info.DepthStencil.StencilReadMask;
            depthStencilState.stencilWriteMask = info.DepthStencil.StencilWriteMask;
        }

        // --- Multisample state ---
        WGPUMultisampleState multisampleState = {};
        multisampleState.count = std::max(1u, info.Multisample.RasterizationSamples);
        multisampleState.mask = info.Multisample.SampleMask.empty() ? 0xFFFFFFFF : info.Multisample.SampleMask[0];
        multisampleState.alphaToCoverageEnabled = info.Multisample.AlphaToCoverageEnable;

        // --- Fragment state + color targets ---
        std::vector<WGPUColorTargetState> colorTargets(info.ColorAttachmentFormats.size());
        std::vector<WGPUBlendState> blendStates(info.ColorAttachmentFormats.size());

        for (size_t i = 0; i < info.ColorAttachmentFormats.size(); i++)
        {
            colorTargets[i].format = ToWGPUFormat(info.ColorAttachmentFormats[i]);

            if (i < info.ColorBlend.Attachments.size())
            {
                auto& att = info.ColorBlend.Attachments[i];
                colorTargets[i].writeMask = ToWGPUColorWriteMask(att.ColorWriteMask);
                if (att.BlendEnable)
                {
                    blendStates[i].color.srcFactor = ToWGPUBlendFactor(att.SrcColorBlendFactor);
                    blendStates[i].color.dstFactor = ToWGPUBlendFactor(att.DstColorBlendFactor);
                    blendStates[i].color.operation = ToWGPUBlendOp(att.ColorBlendOp);
                    blendStates[i].alpha.srcFactor = ToWGPUBlendFactor(att.SrcAlphaBlendFactor);
                    blendStates[i].alpha.dstFactor = ToWGPUBlendFactor(att.DstAlphaBlendFactor);
                    blendStates[i].alpha.operation = ToWGPUBlendOp(att.AlphaBlendOp);
                    colorTargets[i].blend = &blendStates[i];
                }
                else
                {
                    colorTargets[i].blend = nullptr;
                }
            }
            else
            {
                colorTargets[i].writeMask = WGPUColorWriteMask_All;
                colorTargets[i].blend = nullptr;
            }
        }

        WGPUFragmentState fragmentState = {};
        bool hasFragment = (fsModule != nullptr && !info.ColorAttachmentFormats.empty());
        if (hasFragment)
        {
            fragmentState.module = fsModule;
            fragmentState.entryPoint = ToWGPUString(fragmentEntryPoint);
            fragmentState.targetCount = static_cast<uint32_t>(colorTargets.size());
            fragmentState.targets = colorTargets.data();
        }

        // --- Pipeline descriptor ---
        WGPURenderPipelineDescriptor desc = {};
        desc.vertex = vertexState;
        desc.primitive = primitiveState;
        desc.depthStencil = hasDepthStencil ? &depthStencilState : nullptr;
        desc.multisample = multisampleState;
        desc.fragment = hasFragment ? &fragmentState : nullptr;
        auto wgpuLayout = std::dynamic_pointer_cast<WGPUPipelineLayout>(info.Layout);
        desc.layout = wgpuLayout ? wgpuLayout->GetNativeLayout() : nullptr;

        m_pipeline = wgpuDeviceCreateRenderPipeline(wgpuDevice, &desc);
        for(auto mod:createdModules)if(mod)wgpuShaderModuleRelease(mod);
        try{validation.Finish();}
        catch(...){if(m_pipeline)wgpuRenderPipelineRelease(m_pipeline);m_pipeline=nullptr;throw;}
        if(!m_pipeline)throw std::runtime_error("Failed to create WebGPU render pipeline");
    }

    WGPUGraphicsPipeline::~WGPUGraphicsPipeline()
    {
        if (m_pipeline)
        {
            wgpuRenderPipelineRelease(m_pipeline);
            m_pipeline = nullptr;
        }
    }

    WGPUComputePipelineImpl::WGPUComputePipelineImpl(const Ref<Device>& device,
                                                      const ComputePipelineCreateInfo& info)
        : m_layout(info.Layout), m_createInfo(info)
    {
        m_device = std::dynamic_pointer_cast<WGPUDevice>(device);
        if (!m_device || !m_device->GetHandle())
            throw std::runtime_error("WGPUComputePipelineImpl requires a valid WGPUDevice");

        if (!info.ComputeShader)
            throw std::runtime_error("WGPUComputePipelineImpl requires a compute shader");

        auto wgpuDevice = m_device->GetHandle();

        PipelineValidationScope validation(wgpuDevice,m_device->GetNativeInstance());
        auto& blob = info.ComputeShader->GetBlob();
        const bool isSpirv = blob.Data.size() >= 4 &&
            *reinterpret_cast<const uint32_t*>(blob.Data.data()) == 0x07230203u;
        WGPUShaderModuleDescriptor smDesc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
        WGPUShaderSourceSPIRV spirvDesc = WGPU_SHADER_SOURCE_SPIRV_INIT;
        WGPUShaderSourceWGSL wgslDesc = WGPU_SHADER_SOURCE_WGSL_INIT;
        std::string wgsl(reinterpret_cast<const char*>(blob.Data.data()), blob.Data.size());
        if (isSpirv)
        {
            spirvDesc.codeSize = static_cast<uint32_t>(blob.Data.size() / 4);
            spirvDesc.code = reinterpret_cast<const uint32_t*>(blob.Data.data());
            smDesc.nextInChain = &spirvDesc.chain;
        }
        else
        {
            wgslDesc.code = ToWGPUString(wgsl);
            smDesc.nextInChain = &wgslDesc.chain;
        }
        auto csModule = wgpuDeviceCreateShaderModule(wgpuDevice, &smDesc);

        WGPUComputePipelineDescriptor desc = {};
        const std::string computeEntryPoint = info.ComputeShader->GetEntryPoint();
        desc.compute.module = csModule;
        desc.compute.entryPoint = ToWGPUString(computeEntryPoint);
        auto wgpuLayout = std::dynamic_pointer_cast<WGPUPipelineLayout>(info.Layout);
        desc.layout = wgpuLayout ? wgpuLayout->GetNativeLayout() : nullptr;

        m_pipeline = wgpuDeviceCreateComputePipeline(wgpuDevice,&desc);
        if(csModule)wgpuShaderModuleRelease(csModule);
        try{validation.Finish();}
        catch(...){if(m_pipeline)wgpuComputePipelineRelease(m_pipeline);m_pipeline=nullptr;throw;}
        if(!m_pipeline)throw std::runtime_error("Failed to create WebGPU compute pipeline");
    }

    WGPUComputePipelineImpl::~WGPUComputePipelineImpl()
    {
        if (m_pipeline)
        {
            wgpuComputePipelineRelease(m_pipeline);
            m_pipeline = nullptr;
        }
    }
}

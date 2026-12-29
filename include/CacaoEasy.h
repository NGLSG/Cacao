#ifndef CACAO_EASY_H
#define CACAO_EASY_H

#include <cstring>
#include <algorithm>
#include <stdexcept>
#include "Cacao.hpp"

namespace Cacao
{
    struct EasyConfig
    {
        std::string appName = "Cacao App";
        uint32_t width = 1280;
        uint32_t height = 720;
        BackendType backend = BackendType::Auto;
        bool vsync = true;
        bool validation = true;
        NativeWindowHandle windowHandle;
    };

    /**
     * @brief 聚合实例、设备和交换链的简易渲染上下文。
     * @brief A convenience rendering context that owns the instance, device, and swapchain setup.
     */
    class EasyContext
    {
    public:
        Ref<Instance> instance;
        Ref<Adapter> adapter;
        Ref<Device> device;
        Ref<Surface> surface;
        Ref<Swapchain> swapchain;
        Ref<Queue> graphicsQueue;
        Ref<Queue> presentQueue;
        Ref<Synchronization> sync;
        Ref<ShaderCompiler> compiler;
        DeviceLimits limits;

        uint32_t frameIndex = 0;
        uint32_t imageIndex = 0;
        uint32_t framesInFlight = 2;

        /**
         * @brief 等待帧渲染及随后排入队列的呈现操作。
         * @brief Waits for both frame rendering and subsequently queued presentation.
         */
        void WaitIdle()
        {
            if(graphicsQueue)graphicsQueue->WaitIdle();
            if(presentQueue&&presentQueue!=graphicsQueue)presentQueue->WaitIdle();
        }
        ~EasyContext()
        {
            // Render-fence completion alone does not prove presentation is
            // finished. Keep the swapchain and its images live until queues drain.
            try{WaitIdle();}catch(...){}
        }

        /**
         * @brief 按配置创建实例、设备、表面、交换链和着色器编译器。
         * @brief Creates the instance, device, surface, swapchain, and shader compiler from the configuration.
         */
        static Ref<EasyContext> Create(const EasyConfig& config)
        {
            auto ctx = std::make_shared<EasyContext>();

            InstanceCreateInfo ici;
            ici.type = config.backend;
            ici.applicationName = config.appName;
            ctx->instance = Instance::Create(ici);

            auto adapters = ctx->instance->EnumerateAdapters();
            if (adapters.empty())
                throw std::runtime_error("No GPU adapters found");
            ctx->adapter = adapters[0];
            ctx->surface = ctx->instance->CreateSurface(config.windowHandle);
            ctx->limits = ctx->adapter->QueryLimits();

            DeviceCreateInfo dci;
            dci.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
            dci.CompatibleSurface = ctx->surface;
            ctx->device = ctx->adapter->CreateDevice(dci);

            const auto modes = ctx->surface->GetSupportedPresentModes(ctx->adapter);
            auto hasMode = [&](PresentMode mode) {
                return std::find(modes.begin(), modes.end(), mode) != modes.end();
            };
            const auto mode = config.vsync ? PresentMode::Fifo :
                (hasMode(PresentMode::Immediate) ? PresentMode::Immediate :
                    (hasMode(PresentMode::Mailbox) ? PresentMode::Mailbox : PresentMode::Fifo));
            const auto formats=ctx->surface->GetSupportedFormats(ctx->adapter);
            auto chosen=std::find_if(formats.begin(),formats.end(),[](const auto& f){
                return f.format==Format::BGRA8_UNORM && f.colorSpace==ColorSpace::SRGB_NONLINEAR;});
            if(chosen==formats.end())chosen=std::find_if(formats.begin(),formats.end(),[](const auto& f){
                return f.format==Format::RGBA8_UNORM && f.colorSpace==ColorSpace::SRGB_NONLINEAR;});
            if(chosen==formats.end())throw std::runtime_error("No common non-sRGB BGRA8/RGBA8 presentable format");
            auto scInfo = SwapchainBuilder()
                .SetExtent(config.width, config.height)
                .SetFormat(chosen->format)
                .SetColorSpace(chosen->colorSpace)
                .SetPresentMode(mode)
                .SetSurface(ctx->surface)
                .Build();
            ctx->swapchain = ctx->device->CreateSwapchain(scInfo);

            const auto count = ctx->swapchain->GetImageCount();
            ctx->framesInFlight = count > 1 ? count - 1 : 1;
            ctx->sync = ctx->device->CreateSynchronization(ctx->framesInFlight);
            ctx->graphicsQueue = ctx->device->GetQueue(QueueType::Graphics, 0);
            ctx->presentQueue = ctx->surface->GetPresentQueue(ctx->device);

            ctx->compiler = ctx->instance->CreateShaderCompiler();

            return ctx;
        }

        /**
         * @brief 等待当前帧、获取交换链图像并开始记录命令。
         * @brief Waits for the current frame, acquires a swapchain image, and begins command recording.
         */
        Ref<CommandBufferEncoder> BeginFrame()
        {
            sync->WaitForFrame(frameIndex);
            int idx = -1;
            const auto status = swapchain->AcquireNextImage(sync, frameIndex, idx);
            if ((status != Result::Success && status != Result::Suboptimal) || idx < 0)
                throw std::runtime_error("Cannot acquire swapchain image");
            imageIndex = static_cast<uint32_t>(idx);
            sync->ResetFrameFence(frameIndex);

            auto cmd = device->CreateCommandBufferEncoder();
            cmd->Begin();
            return cmd;
        }

        /**
         * @brief 结束命令记录、提交并呈现，然后前进到下一帧。
         * @brief Ends recording, submits and presents, then advances to the next frame.
         */
        void EndFrame(const Ref<CommandBufferEncoder>& cmd)
        {
            cmd->End();
            graphicsQueue->Submit(cmd, sync, frameIndex);
            const auto status = swapchain->Present(presentQueue ? presentQueue : graphicsQueue, sync, frameIndex);
            if (status != Result::Success && status != Result::Suboptimal)
                throw std::runtime_error("Cannot present swapchain image");
            frameIndex = (frameIndex + 1) % framesInFlight;
        }

        /**
         * @brief 编译或加载指定入口点和阶段的着色器。
         * @brief Compiles or loads a shader for the requested entry point and stage.
         */
        Ref<ShaderModule> LoadShader(const std::string& path, const std::string& entry, ShaderStage stage)
        {
            ShaderCreateInfo sci;
            sci.SourcePath = path;
            sci.EntryPoint = entry;
            sci.Stage = stage;
            return compiler->CompileOrLoad(device, sci);
        }

        /**
         * @brief 创建顶点缓冲，并在提供数据时写入初始内容。
         * @brief Creates a vertex buffer and writes initial data when provided.
         */
        Ref<Buffer> CreateVertexBuffer(uint64_t size, const void* data = nullptr)
        {
            auto buf = device->CreateBuffer(
                BufferBuilder()
                .SetSize(size)
                .SetUsage(BufferUsageFlags::VertexBuffer | BufferUsageFlags::TransferDst)
                .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
                .Build());
            if (data)
            {
                void* mapped = buf->Map();
                if(!mapped)throw std::runtime_error("Could not map upload buffer");
                std::memcpy(mapped,data,size);
                buf->Flush(0,size);
                buf->Unmap();
            }
            return buf;
        }

        /**
         * @brief 创建索引缓冲，并在提供数据时写入初始内容。
         * @brief Creates an index buffer and writes initial data when provided.
         */
        Ref<Buffer> CreateIndexBuffer(uint64_t size, const void* data = nullptr)
        {
            auto buf = device->CreateBuffer(
                BufferBuilder()
                .SetSize(size)
                .SetUsage(BufferUsageFlags::IndexBuffer | BufferUsageFlags::TransferDst)
                .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
                .Build());
            if (data)
            {
                void* mapped = buf->Map();
                if(!mapped)throw std::runtime_error("Could not map upload buffer");
                std::memcpy(mapped,data,size);
                buf->Flush(0,size);
                buf->Unmap();
            }
            return buf;
        }

        /**
         * @brief 创建存储缓冲，并在提供数据时写入初始内容。
         * @brief Creates a storage buffer and writes initial data when provided.
         */
        Ref<Buffer> CreateStorageBuffer(uint64_t size, const void* data = nullptr)
        {
            auto buf = device->CreateBuffer(
                BufferBuilder()
                .SetSize(size)
                .SetUsage(BufferUsageFlags::StorageBuffer | BufferUsageFlags::TransferDst)
                .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
                .Build());
            if (data)
            {
                void* mapped = buf->Map();
                if(!mapped)throw std::runtime_error("Could not map upload buffer");
                std::memcpy(mapped,data,size);
                buf->Flush(0,size);
                buf->Unmap();
            }
            return buf;
        }

        /**
         * @brief 创建可由 CPU 更新的统一缓冲。
         * @brief Creates a uniform buffer that the CPU can update.
         */
        Ref<Buffer> CreateUniformBuffer(uint64_t size)
        {
            return device->CreateBuffer(
                BufferBuilder()
                .SetSize(size)
                .SetUsage(BufferUsageFlags::UniformBuffer)
                .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
                .Build());
        }

        struct QuickPipeline
        {
            Ref<GraphicsPipeline> pipeline;
            Ref<PipelineLayout> layout;
            Ref<DescriptorSetLayout> descriptorLayout;
            Ref<DescriptorPool> descriptorPool;
        };

        /**
         * @brief 由着色器入口点和可选绑定创建简易图形管线。
         * @brief Creates a convenience graphics pipeline from shader entry points and optional bindings.
         */
        QuickPipeline CreateQuickPipeline(
            const std::string& shaderPath,
            const std::string& vsEntry = "mainVS",
            const std::string& fsEntry = "mainPS",
            const std::vector<DescriptorSetLayoutBinding>& bindings = {})
        {
            QuickPipeline qp;
            auto vs = LoadShader(shaderPath, vsEntry, ShaderStage::Vertex);
            auto fs = LoadShader(shaderPath, fsEntry, ShaderStage::Fragment);

            DescriptorSetLayoutCreateInfo layoutInfo;
            layoutInfo.Bindings = bindings;
            qp.descriptorLayout = device->CreateDescriptorSetLayout(layoutInfo);

            PipelineLayoutCreateInfo plInfo;
            plInfo.SetLayouts = {qp.descriptorLayout};
            qp.layout = device->CreatePipelineLayout(plInfo);

            DescriptorPoolCreateInfo poolInfo;
            poolInfo.MaxSets = framesInFlight * 2;
            for(const auto& binding:bindings)poolInfo.PoolSizes.push_back({binding.Type,binding.Count*poolInfo.MaxSets});
            qp.descriptorPool = device->CreateDescriptorPool(poolInfo);

            auto pipeInfo = GraphicsPipelineBuilder()
                .SetShaders({vs, fs})
                .AddColorFormat(swapchain->GetFormat())
                .SetDepthTest(false,false)
                .SetLayout(qp.layout)
                .Build();
            qp.pipeline = device->CreateGraphicsPipeline(pipeInfo);

            return qp;
        }

        /**
         * @brief 清空当前后台缓冲并开始渲染通道。
         * @brief Clears the current back buffer and begins a render pass.
         */
        void ClearAndBeginRendering(const Ref<CommandBufferEncoder>& cmd,
                                     float r = 0.1f, float g = 0.1f, float b = 0.1f, float a = 1.0f)
        {
            auto backBuffer = swapchain->GetBackBuffer(imageIndex);
            if(!backBuffer)throw std::runtime_error("Backend returned no acquired backbuffer");
            cmd->TransitionImage(backBuffer,backBuffer->GetCurrentState()==ResourceState::Present?ImageTransition::PresentToColorAttachment:ImageTransition::UndefinedToColorAttachment);

            RenderingInfo ri;
            ri.RenderArea = {0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height};
            RenderingAttachmentInfo colorAtt;
            colorAtt.Texture = backBuffer;
            colorAtt.LoadOp = AttachmentLoadOp::Clear;
            colorAtt.ClearValue = ClearValue::ColorFloat(r, g, b, a);
            ri.ColorAttachments = {colorAtt};
            cmd->BeginRendering(ri);

            Viewport vp = {0, 0,
                static_cast<float>(swapchain->GetExtent().width),
                static_cast<float>(swapchain->GetExtent().height)};
            cmd->SetViewport(vp);
            cmd->SetScissor({0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height});
        }

        /**
         * @brief 结束渲染通道并将后台缓冲转换为可呈现状态。
         * @brief Ends the render pass and transitions the back buffer to a presentable state.
         */
        void EndRendering(const Ref<CommandBufferEncoder>& cmd)
        {
            cmd->EndRendering();
            auto backBuffer = swapchain->GetBackBuffer(imageIndex);
            cmd->TransitionImage(backBuffer, ImageTransition::ColorAttachmentToPresent);
        }
    };
}

#endif

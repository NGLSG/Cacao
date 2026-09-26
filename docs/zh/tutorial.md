# Cacao 教程

本教程按照当前源码演示一条可以编译的渲染路径：创建实例、连接窗口、创建交换链、编译 Slang 着色器、创建图形管线并绘制三角形。完整可运行版本是 `demos/hello_triangle.cpp`，这里去掉 Win32 样板，只保留 Cacao 调用。

## 1. 准备构建

使用 CMake 4 和 C++20。Windows 默认会打开 Vulkan、D3D12、D3D11 和 WebGPU：

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target HelloTriangle
```

运行前确认 `hello_triangle.slang` 与可执行文件在同一目录。CMake 已为 `HelloTriangle` 添加构建后复制命令。

## 2. 创建窗口句柄

Cacao 不创建窗口。Windows 上要同时提供 `HWND` 和 `HINSTANCE`：

```cpp
NativeWindowHandle window;
window.hWnd = hwnd;
window.hInst = hInstance;
if (!window.IsValid())
    return 1;
```

Android 使用 `aNativeWindow`。Apple 平台的结构体接受 `metalLayer`。Linux 代码按编译定义接受 Wayland、XCB 或 Xlib 句柄。

## 3. 创建 Instance、Surface 和 Device

```cpp
#include "Cacao.hpp"
using namespace Cacao;

InstanceCreateInfo instanceInfo;
instanceInfo.type = BackendType::DirectX12;
instanceInfo.applicationName = "HelloTriangle";
instanceInfo.enabledFeatures = {
    InstanceFeature::ValidationLayer,
    InstanceFeature::Surface
};
auto instance = Instance::Create(instanceInfo);
auto adapter = instance->EnumerateAdapters().front();
auto surface = instance->CreateSurface(window);

DeviceCreateInfo deviceInfo;
deviceInfo.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
deviceInfo.CompatibleSurface = surface;
auto device = adapter->CreateDevice(deviceInfo);
auto graphicsQueue = device->GetQueue(QueueType::Graphics, 0);
auto presentQueue = surface->GetPresentQueue(device);
```

`BackendType::Auto` 不读取 `CACAO_BACKEND`。这个环境变量目前只在根目录 `main.cpp` 中解析。`HelloTriangle` 源码固定使用 D3D12，所以要运行它必须启用 `CACAO_BACKEND_D3D12`。

队列请求的三个字段依次是队列类型、数量和优先级。`CompatibleSurface` 让后端选择能够向该窗口呈现的队列族。

## 4. 创建交换链

```cpp
auto caps = surface->GetCapabilities(adapter);
uint32_t imageCount = caps.minImageCount + 1;
if (caps.maxImageCount != 0 && imageCount > caps.maxImageCount)
    imageCount = caps.maxImageCount;

auto swapchain = device->CreateSwapchain(
    SwapchainBuilder()
        .SetExtent(caps.currentExtent)
        .SetFormat(Format::BGRA8_UNORM)
        .SetColorSpace(ColorSpace::SRGB_NONLINEAR)
        .SetPresentMode(PresentMode::Fifo)
        .SetMinImageCount(imageCount)
        .SetSurface(surface)
        .SetPreTransform(caps.currentTransform)
        .SetClipped(true)
        .Build());
```

`Format::BGRA8_UNORM` 是 `SwapchainCreateInfo` 的默认格式。`PresentMode` 默认值是 `Mailbox`，示例显式改成 `Fifo` 来等待垂直同步。

## 5. 上传顶点

```cpp
struct Vertex
{
    float position[2];
    float color[3];
};

Vertex vertices[] = {
    {{ 0.0f,  0.5f}, {1.0f, 0.0f, 0.0f}},
    {{-0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},
    {{ 0.5f, -0.5f}, {0.0f, 0.0f, 1.0f}}
};

auto vertexBuffer = device->CreateBuffer(
    BufferBuilder()
        .SetSize(sizeof(vertices))
        .SetUsage(BufferUsageFlags::VertexBuffer)
        .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
        .SetName("TriangleVertices")
        .Build());
std::memcpy(vertexBuffer->Map(), vertices, sizeof(vertices));
vertexBuffer->Unmap();
```

`CpuToGpu` 允许每帧或初始化时从 CPU 写入。静态几何体也可以先写到 `TransferSrc` 暂存缓冲，再 `CopyBuffer` 到 `GpuOnly` 顶点缓冲。

## 6. 编写 Slang

`demos/hello_triangle.slang` 的结构如下：

```hlsl
struct VSInput
{
    float2 position : POSITION;
    float3 color    : COLOR;
};

struct VSOutput
{
    float4 position : SV_Position;
    float3 color    : COLOR;
};

[shader("vertex")]
VSOutput mainVS(VSInput input)
{
    VSOutput output;
    output.position = float4(input.position, 0.0, 1.0);
    output.color = input.color;
    return output;
}

[shader("fragment")]
float4 mainPS(VSOutput input) : SV_Target
{
    return float4(input.color, 1.0);
}
```

C++ 顶点属性默认语义名是 `TEXCOORD`。这里的 `POSITION` 和 `COLOR` 必须在 `AddVertexAttribute` 中显式写出。

## 7. 编译两个入口

```cpp
auto compiler = instance->CreateShaderCompiler();
compiler->SetCacheDirectory("shader_cache_triangle");

ShaderCreateInfo shaderInfo;
shaderInfo.SourcePath = "hello_triangle.slang";
shaderInfo.EntryPoint = "mainVS";
shaderInfo.Stage = ShaderStage::Vertex;
auto vertexShader = compiler->CompileOrLoad(device, shaderInfo);

shaderInfo.EntryPoint = "mainPS";
shaderInfo.Stage = ShaderStage::Fragment;
auto fragmentShader = compiler->CompileOrLoad(device, shaderInfo);
```

`CompileOrLoad` 用源路径、入口、阶段、Profile、后端、文件修改时间和 `Defines` 计算缓存名。缓存未命中时加载 Slang 模块并生成后端代码。

`ShaderCreateInfo::Defines` 当前只参与缓存键，不会作为预处理器宏传给 Slang。需要条件编译时，应在 Slang 源文件内处理，或使用不同的源文件。

## 8. 创建没有资源绑定的管线

```cpp
auto pipelineLayout = device->CreatePipelineLayout(
    PipelineLayoutBuilder().Build());

auto pipeline = device->CreateGraphicsPipeline(
    GraphicsPipelineBuilder()
        .SetShaders({vertexShader, fragmentShader})
        .AddVertexBinding(0, sizeof(Vertex), VertexInputRate::Vertex)
        .AddVertexAttribute(0, 0, Format::RG32_FLOAT,
                            offsetof(Vertex, position), "POSITION", 0)
        .AddVertexAttribute(1, 0, Format::RGB32_FLOAT,
                            offsetof(Vertex, color), "COLOR", 0)
        .SetTopology(PrimitiveTopology::TriangleList)
        .SetCullMode(CullMode::None)
        .SetDepthTest(false, false)
        .AddColorFormat(swapchain->GetFormat())
        .AddColorAttachmentDefault(false)
        .SetLayout(pipelineLayout)
        .Build());
```

管线创建会检查着色器、管线布局、颜色附件数量和 MSAA 是否超过 `QueryLimits()`。空布局也是一个有效布局，不能把 `Layout` 留空。

## 9. 准备飞行帧同步

```cpp
const uint32_t framesInFlight = std::max(1u, swapchain->GetImageCount() - 1);
auto sync = device->CreateSynchronization(framesInFlight);
uint32_t frame = 0;
```

`Synchronization` 按飞行帧数量管理等待和复位。它不是一个可以跨线程任意复用的通用时间线对象。独立的时间线同步使用 `device->CreateTimelineSemaphore()`，该调用只在实现了它的后端上返回有效对象。

## 10. 渲染循环

```cpp
sync->WaitForFrame(frame);
int imageIndex = 0;
if (swapchain->AcquireNextImage(sync, static_cast<int>(frame), imageIndex) != Result::Success)
    continue;
sync->ResetFrameFence(frame);

auto cmd = device->CreateCommandBufferEncoder(CommandBufferType::Primary);
cmd->Begin(CommandBufferBeginInfo{.OneTimeSubmit = true});

auto backBuffer = swapchain->GetBackBuffer(static_cast<uint32_t>(imageIndex));
cmd->TransitionImage(backBuffer, ImageTransition::PresentToColorAttachment);

RenderingAttachmentInfo color;
color.Texture = backBuffer;
color.LoadOp = AttachmentLoadOp::Clear;
color.StoreOp = AttachmentStoreOp::Store;
color.ClearValue = ClearValue::ColorFloat(0.08f, 0.08f, 0.10f, 1.0f);

RenderingInfo rendering;
rendering.RenderArea = {
    0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height
};
rendering.ColorAttachments = {color};

cmd->BeginRendering(rendering);
cmd->SetViewport({
    0.0f, 0.0f,
    static_cast<float>(swapchain->GetExtent().width),
    static_cast<float>(swapchain->GetExtent().height),
    0.0f, 1.0f
});
cmd->SetScissor({
    0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height
});
cmd->BindGraphicsPipeline(pipeline);
cmd->BindVertexBuffer(0, vertexBuffer, 0);
cmd->Draw(3, 1, 0, 0);
cmd->EndRendering();

cmd->TransitionImage(backBuffer, ImageTransition::ColorAttachmentToPresent);
cmd->End();

graphicsQueue->Submit(cmd, sync, frame);
swapchain->Present(presentQueue, sync, frame);
frame = (frame + 1) % framesInFlight;
```

D3D11 和 OpenGL 会忽略大部分显式图像状态转换，但调用仍然要保留。Vulkan 和 D3D12 需要这些转换来生成正确的 barrier。

## 11. 加入 Uniform Buffer

```cpp
struct SceneData
{
    float modelViewProjection[16];
};

auto uniformBuffer = device->CreateBuffer(
    BufferBuilder()
        .SetSize(sizeof(SceneData))
        .SetUsage(BufferUsageFlags::UniformBuffer)
        .SetMemoryUsage(BufferMemoryUsage::CpuToGpu)
        .Build());

auto setLayout = device->CreateDescriptorSetLayout(
    DescriptorSetLayoutBuilder()
        .AddBinding(0, DescriptorType::UniformBuffer, 1, ShaderStage::Vertex)
        .Build());
auto pipelineLayout = device->CreatePipelineLayout(
    PipelineLayoutBuilder().AddSetLayout(setLayout).Build());
auto pool = device->CreateDescriptorPool(
    DescriptorPoolBuilder()
        .SetMaxSets(framesInFlight)
        .AddPoolSize(DescriptorType::UniformBuffer, framesInFlight)
        .Build());

std::vector<Ref<DescriptorSet>> sets;
for (uint32_t i = 0; i < framesInFlight; ++i)
    sets.push_back(pool->AllocateDescriptorSet(setLayout));
```

着色器侧使用同一个 binding：

```hlsl
cbuffer SceneData : register(b0, space0)
{
    float4x4 modelViewProjection;
};
```

写入并绑定当前飞行帧的描述符：

```cpp
sets[frame]->WriteBuffer({
    0, uniformBuffer, 0, 0, sizeof(SceneData),
    DescriptorType::UniformBuffer, 0
});
sets[frame]->Update();

Ref<DescriptorSet> bound[] = {sets[frame]};
cmd->BindDescriptorSets(pipeline, 0, bound);
```

`spaceN` 对应 `BindDescriptorSets` 的 `firstSet`。`register` 编号对应 `AddBinding` 的 binding。

## 12. 纹理与计算

纹理上传的实际顺序在 `main.cpp` 的 `LoadTextureFromFile` 中：

1. 创建 `TransferSrc` 暂存缓冲并按后端行对齐写入像素。
2. 创建带 `Sampled | TransferDst` 的纹理。
3. `TransitionImage(..., UndefinedToTransferDst)`。
4. 用 `CopyBufferToImage` 复制，并在 `BufferImageCopy::BufferRowLength` 中填写对齐后的像素宽度。
5. `TransitionImage(..., TransferDstToShaderRead)`。
6. 提交命令并 `queue->WaitIdle()`。

计算管线使用一个 Shader Module：

```cpp
shaderInfo.EntryPoint = "mainCS";
shaderInfo.Stage = ShaderStage::Compute;
auto computeShader = compiler->CompileOrLoad(device, shaderInfo);
auto computePipeline = device->CreateComputePipeline(
    ComputePipelineBuilder()
        .SetShader(computeShader)
        .SetLayout(computeLayout)
        .Build());

cmd->BindComputePipeline(computePipeline);
cmd->BindComputeDescriptorSets(computePipeline, 0, computeSets);
cmd->Dispatch(groupCountX, groupCountY, 1);
```

`demos/compute_demo.cpp` 把存储图像结果复制到交换链。它按 `CACAO_USE_VULKAN` 包含 Vulkan 或 D3D12 纹理头；当前目标没有定义该宏，因此包含 D3D12 头。只修改 `BackendType` 不能让这个示例切换后端。

## 13. 检查功能后再使用高级接口

```cpp
if (adapter->IsFeatureSupported(DeviceFeature::RayTracingPipeline) &&
    adapter->IsFeatureSupported(DeviceFeature::AccelerationStructure))
{
    auto accelerationStructure = device->CreateAccelerationStructure(createInfo);
    auto rayPipeline = device->CreateRayTracingPipeline(pipelineInfo);
    auto shaderBindingTable = device->CreateShaderBindingTable(rayPipeline);
}
```

这些工厂方法在不支持的后端可能返回空指针。调用 `BuildAccelerationStructure`、`BindRayTracingPipeline` 或 `TraceRays` 前必须检查返回值。WebGPU 当前能返回一个占位加速结构，但其设备地址和 scratch 大小都是 0，不能用于实际光追。

## 14. 运行测试

```powershell
ctest --test-dir cmake-build-debug -R ConformanceTest --output-on-failure
```

当前 `tests/conformance_test.cpp` 只把 Vulkan 放进测试列表。它会创建实例、适配器、缓冲、纹理、着色器和管线。Android 的 Vulkan 与 GLES 冒烟测试是另一个目标，说明见 `tests/android/README.md`。

## 常见错误

- 使用了没有编入的 `BackendType`：`Instance::Create` 会抛出 `Unsupported backend type`。
- 管线没有布局或着色器为空：`ValidateGraphicsPipeline` 会抛出异常。
- 顶点语义与 Slang 不一致：D3D 输入布局无法匹配 `POSITION`、`COLOR` 等语义。
- 忘记关闭深度测试：默认 `DepthStencilState` 会启用深度测试和深度写入。
- 忘记图像转换：Vulkan 与 D3D12 可能无法渲染或呈现。
- 把 `Defines` 当成有效的 Slang 宏：当前实现不会把它传给编译器。

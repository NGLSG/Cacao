# Cacao Tutorial

This tutorial follows the current desktop rendering path: create a backend instance, connect an existing window, compile a Slang file, and draw a triangle. `demos/hello_triangle.cpp` is the full Win32 program. The backend enum in that file is `DirectX12`, so the build must include D3D12.

## Build the example

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target HelloTriangle
```

CMake copies `demos/hello_triangle.slang` beside the executable. The program also searches upward from the executable for that file.

## Create the Cacao objects

```cpp
#include "Cacao.hpp"
using namespace Cacao;

NativeWindowHandle window;
window.hWnd = hwnd;
window.hInst = hInstance;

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
```

Create the surface before the device. `CompatibleSurface` lets the backend choose a queue family that can present to the window.

`CACAO_BACKEND` is parsed only by `main.cpp`. It does not affect `BackendType::Auto` or the programs under `demos/`.

## Create the swapchain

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

The builder defaults are `BGRA8_UNORM`, `SRGB_NONLINEAR`, and `Mailbox`. The example overrides presentation to `Fifo`.

## Compile both entries

```cpp
auto compiler = instance->CreateShaderCompiler();
compiler->SetCacheDirectory("shader_cache_triangle");

ShaderCreateInfo shader;
shader.SourcePath = "hello_triangle.slang";
shader.EntryPoint = "mainVS";
shader.Stage = ShaderStage::Vertex;
auto vs = compiler->CompileOrLoad(device, shader);

shader.EntryPoint = "mainPS";
shader.Stage = ShaderStage::Fragment;
auto fs = compiler->CompileOrLoad(device, shader);
```

The shader inputs are `POSITION` and `COLOR`. Those names must be repeated in the vertex attributes because the builder default is `TEXCOORD`.

```cpp
struct Vertex { float position[2]; float color[3]; };

auto pipeline = device->CreateGraphicsPipeline(
    GraphicsPipelineBuilder()
        .SetShaders({vs, fs})
        .AddVertexBinding(0, sizeof(Vertex))
        .AddVertexAttribute(0, 0, Format::RG32_FLOAT,
                            offsetof(Vertex, position), "POSITION", 0)
        .AddVertexAttribute(1, 0, Format::RGB32_FLOAT,
                            offsetof(Vertex, color), "COLOR", 0)
        .SetTopology(PrimitiveTopology::TriangleList)
        .SetCullMode(CullMode::None)
        .SetDepthTest(false, false)
        .AddColorFormat(swapchain->GetFormat())
        .AddColorAttachmentDefault(false)
        .SetLayout(device->CreatePipelineLayout(PipelineLayoutBuilder().Build()))
        .Build());
```

The default depth state enables depth testing and writes. A triangle without a depth attachment must disable it. The pipeline layout must also be non-null even when it contains no bindings.

## Record a frame

```cpp
const uint32_t framesInFlight = std::max(1u, swapchain->GetImageCount() - 1);
auto sync = device->CreateSynchronization(framesInFlight);
auto graphicsQueue = device->GetQueue(QueueType::Graphics, 0);
auto presentQueue = surface->GetPresentQueue(device);

sync->WaitForFrame(frame);
int imageIndex = 0;
swapchain->AcquireNextImage(sync, static_cast<int>(frame), imageIndex);
sync->ResetFrameFence(frame);

auto cmd = device->CreateCommandBufferEncoder();
cmd->Begin({true});
auto backBuffer = swapchain->GetBackBuffer(static_cast<uint32_t>(imageIndex));
cmd->TransitionImage(backBuffer, ImageTransition::PresentToColorAttachment);

RenderingAttachmentInfo color;
color.Texture = backBuffer;
color.LoadOp = AttachmentLoadOp::Clear;
color.ClearValue = ClearValue::ColorFloat(0.08f, 0.08f, 0.10f, 1.0f);

RenderingInfo rendering;
rendering.RenderArea = {0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height};
rendering.ColorAttachments = {color};

cmd->BeginRendering(rendering);
cmd->SetViewport({0, 0,
    static_cast<float>(swapchain->GetExtent().width),
    static_cast<float>(swapchain->GetExtent().height)});
cmd->SetScissor({0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height});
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

Use `UndefinedToColorAttachment` for the first write and `PresentToColorAttachment` after the image has been presented. The frame index selects synchronization objects; the image index selects the back buffer.

## Add a uniform

```cpp
auto setLayout = device->CreateDescriptorSetLayout(
    DescriptorSetLayoutBuilder()
        .AddBinding(0, DescriptorType::UniformBuffer, 1, ShaderStage::Vertex)
        .Build());
auto layout = device->CreatePipelineLayout(
    PipelineLayoutBuilder().AddSetLayout(setLayout).Build());
auto pool = device->CreateDescriptorPool(
    DescriptorPoolBuilder()
        .SetMaxSets(framesInFlight)
        .AddPoolSize(DescriptorType::UniformBuffer, framesInFlight)
        .Build());
auto descriptorSet = pool->AllocateDescriptorSet(setLayout);
descriptorSet->WriteBuffer({
    0, uniformBuffer, 0, 0, sizeof(SceneData),
    DescriptorType::UniformBuffer, 0
});
descriptorSet->Update();
```

The matching shader declaration is:

```hlsl
cbuffer SceneData : register(b0, space0)
{
    float4x4 modelViewProjection;
};
```

`b0` is binding 0 and `space0` is the first descriptor set passed to `BindDescriptorSets`.

## Where to go next

- `demos/scene_3d.cpp` adds indexed drawing and a uniform transform.
- `demos/textured_quad.cpp` adds sampled textures.
- `demos/compute_demo.cpp` dispatches a compute shader. It includes a Vulkan texture header when `CACAO_USE_VULKAN` is defined and a D3D12 header otherwise. The current CMake target leaves that macro undefined.
- `demos/shadow_map.cpp` renders and samples depth through the public interface. CMake still defines `CACAO_USE_VULKAN` for the target, but the source does not use that macro and its backend enum remains D3D12.
- `demos/cornell_box.cpp` uses a ray-tracing pipeline. Android uses the separate ray-query compute path in `tests/android_cornell_query.cpp`.
- `tests/conformance_test.cpp` currently runs its checks for Vulkan only.

Before using ray tracing, mesh shaders, indirect counts, or timeline semaphores, check `Adapter::IsFeatureSupported` and test the factory result for null.

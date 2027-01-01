# Cacao

Cacao 是一个 C++20 图形 RHI。应用代码使用同一套设备、资源、管线和命令接口，编译期选择 Vulkan、Direct3D 12、Direct3D 11、OpenGL、OpenGL ES 或 WebGPU 后端。着色器统一用 Slang 编写，再编译成对应后端的字节码。

当前仓库以 Windows 桌面为主要验证环境。Metal 源码位于 `src/Impls/Metal`，但顶层 `CMakeLists.txt` 还没有 `CACAO_BACKEND_METAL` 选项，因此当前构建不会编入 Metal。

## 后端

| 后端 | CMake 选项 | 默认 | 当前范围 |
|------|------------|------|----------|
| Vulkan | `CACAO_BACKEND_VULKAN` | ON | 需要 Vulkan SDK 和 Vulkan-Hpp。默认着色器是 SPIR-V 1.3，运行时兼容 Vulkan 1.1 |
| Direct3D 12 | `CACAO_BACKEND_D3D12` | Windows ON | Windows SDK。DXIL Shader Model 6.6，内存分配使用 D3D12MA |
| Direct3D 11 | `CACAO_BACKEND_D3D11` | Windows ON | Windows SDK。DXBC Shader Model 5.0 |
| OpenGL 4.5 | `CACAO_BACKEND_OPENGL` | OFF | 使用仓库内的 glad |
| OpenGL ES 3.2 | `CACAO_BACKEND_OPENGLES` | OFF | 链接 `GLESv3` 和 `EGL`，用于 Android |
| WebGPU | `CACAO_BACKEND_WEBGPU` | ON | 目前只接受预编译的 Windows x64 Dawn 包，默认输出 WGSL |
| Metal | 无 | 不参与构建 | 源码和 Slang 的 MSL 目标存在，但 CMake 尚未接入 |

`BackendType::Auto` 在 Windows 上按 D3D12、Vulkan、D3D11、OpenGL、WebGPU 的顺序选择第一个编入的后端。Android 上会先尝试 Vulkan，失败或没有适配器时再使用 OpenGL ES。

### 浏览器 WebGPU Provider

H5/Skia Graphite WebAssembly 可以使用原生浏览器 GPUDevice、GPUQueue 与同一 GPUTexture。公开 ES module 位于 [web/cacao-webgpu.mjs](web/cacao-webgpu.mjs)，实际 GPU 纹理合成、呈现及资源生命周期见 [browser WebGPU provider](docs/browser-webgpu-provider.md)。它不引入第二套 native Dawn，也不代表完整 C++ RHI 已移植到浏览器。

WebGPU 不可用时，H5 可使用 [web/cacao-webgl.mjs](web/cacao-webgl.mjs) 提供的真实 WebGL2 context、RGBA8/深度模板 FBO 与 GPU 合成。同一套 retained-target 语义，见 [browser WebGL2 provider](docs/browser-webgl-provider.md)；不会自动以 CPU 整帧绘制替代。

## 依赖

- C++20 编译器和 CMake 4.0 以上。顶层工程使用 `cmake_minimum_required(VERSION 4.0)`。
- 能访问 GitHub。Slang `v2026.5.2` 由 CPM 获取。
- Vulkan 后端需要 Vulkan SDK，并且能够找到 `vulkan/vulkan.hpp`。找不到时设置 `VULKAN_HEADERS_ROOT`。
- Windows 上的 D3D11/D3D12 后端需要 Windows SDK。
- WebGPU 后端会下载 Slang 发布的 Dawn Windows x64 预编译包。

## 构建

Windows 上启用默认后端：

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug
```

只构建一个示例：

```powershell
cmake --build cmake-build-debug --target HelloTriangle
```

显式选择后端：

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug `
  -DCACAO_BACKEND_VULKAN=ON `
  -DCACAO_BACKEND_D3D12=ON `
  -DCACAO_BACKEND_D3D11=ON `
  -DCACAO_BACKEND_OPENGL=ON `
  -DCACAO_BACKEND_WEBGPU=OFF
```

非 Windows 构建会把两个 Direct3D 选项默认关闭。Android 构建还会生成 `cacao_android_smoke`，构建步骤见 [tests/android/README.md](tests/android/README.md)。

## 目标和示例

| 目标 | 源码 | 作用 |
|------|------|------|
| `Cacao` | `src/` | 动态库 |
| `Test` | `main.cpp` | Windows 精灵批处理示例，读取 `CACAO_BACKEND` |
| `HelloTriangle` | `demos/hello_triangle.cpp` | 彩色三角形 |
| `Scene3D` | `demos/scene_3d.cpp` | MVP 矩阵和索引绘制 |
| `TexturedQuad` | `demos/textured_quad.cpp` | 纹理上传与采样 |
| `ComputeDemo` | `demos/compute_demo.cpp` | Compute Shader 生成图像 |
| `ShadowMap` | `demos/shadow_map.cpp` | 深度预渲染和采样 |
| `CornellBox` | `demos/cornell_box.cpp` | Vulkan/D3D12 光线追踪 |
| `ConformanceTest` | `tests/conformance_test.cpp` | CTest 一致性测试 |
| `DX12Benchmark` | `DX12Benchmark.cpp` | 不经过 Cacao 的 D3D12 对照程序 |
| `cacao_android_smoke` | `tests/android_*.cpp` | Android Vulkan/GLES 冒烟测试 |

`CACAO_BACKEND` 只由 `main.cpp` 的 `Test` 目标解析，可用值是 `vulkan`、`vk`、`d3d12`、`dx12`、`directx12`、`d3d11`、`dx11`、`directx11`、`opengl`、`gl`、`opengles`、`gles`。`demos/` 中的桌面示例目前在源码里固定选择 `BackendType::DirectX12`，不会读取这个环境变量。

`ComputeDemo` 在定义 `CACAO_USE_VULKAN` 时包含 Vulkan 纹理实现头，否则包含 D3D12 纹理实现头。当前 CMake 没有给它定义这个宏，所以它走 D3D12 分支。`ShadowMap` 的源码只使用公共接口，但 CMake 仍给该目标定义了 `CACAO_USE_VULKAN`；这个宏目前不改变它的 D3D12 枚举。切换任何一个写死后端枚举的示例前，都要同时修改源码和对应的编译条件。

## 最小渲染流程

```cpp
#include "Cacao.hpp"
using namespace Cacao;

InstanceCreateInfo instanceInfo;
instanceInfo.type = BackendType::Auto;
instanceInfo.applicationName = "MyApp";
instanceInfo.enabledFeatures = {
    InstanceFeature::ValidationLayer,
    InstanceFeature::Surface
};
auto instance = Instance::Create(instanceInfo);

auto adapter = instance->EnumerateAdapters().front();
auto surface = instance->CreateSurface(nativeWindow);

DeviceCreateInfo deviceInfo;
deviceInfo.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
deviceInfo.CompatibleSurface = surface;
auto device = adapter->CreateDevice(deviceInfo);

auto caps = surface->GetCapabilities(adapter);
auto swapchain = device->CreateSwapchain(
    SwapchainBuilder()
        .SetExtent(caps.currentExtent)
        .SetFormat(Format::BGRA8_UNORM)
        .SetPresentMode(PresentMode::Fifo)
        .SetMinImageCount(caps.minImageCount + 1)
        .SetSurface(surface)
        .SetPreTransform(caps.currentTransform)
        .Build());

auto compiler = instance->CreateShaderCompiler();
ShaderCreateInfo shaderInfo;
shaderInfo.SourcePath = "triangle.slang";
shaderInfo.EntryPoint = "mainVS";
shaderInfo.Stage = ShaderStage::Vertex;
auto vs = compiler->CompileOrLoad(device, shaderInfo);
shaderInfo.EntryPoint = "mainPS";
shaderInfo.Stage = ShaderStage::Fragment;
auto fs = compiler->CompileOrLoad(device, shaderInfo);

auto layout = device->CreatePipelineLayout(PipelineLayoutBuilder().Build());
auto pipeline = device->CreateGraphicsPipeline(
    GraphicsPipelineBuilder()
        .SetShaders({vs, fs})
        .SetTopology(PrimitiveTopology::TriangleList)
        .SetCullMode(CullMode::None)
        .SetDepthTest(false, false)
        .AddColorFormat(swapchain->GetFormat())
        .AddColorAttachmentDefault(false)
        .SetLayout(layout)
        .Build());
```

记录一帧时，先等待飞行帧，获取交换链图像，转换后缓冲，再调用 `BeginRendering`：

```cpp
sync->WaitForFrame(frame);
int imageIndex = 0;
swapchain->AcquireNextImage(sync, frame, imageIndex);
sync->ResetFrameFence(frame);

auto cmd = device->CreateCommandBufferEncoder();
cmd->Begin({true});
auto backBuffer = swapchain->GetBackBuffer(imageIndex);
cmd->TransitionImage(backBuffer, ImageTransition::PresentToColorAttachment);

RenderingInfo rendering;
rendering.RenderArea = {0, 0, swapchain->GetExtent().width, swapchain->GetExtent().height};
RenderingAttachmentInfo color;
color.Texture = backBuffer;
color.LoadOp = AttachmentLoadOp::Clear;
color.ClearValue = ClearValue::ColorFloat(0.1f, 0.1f, 0.1f, 1.0f);
rendering.ColorAttachments = {color};

cmd->BeginRendering(rendering);
cmd->BindGraphicsPipeline(pipeline);
cmd->Draw(3, 1, 0, 0);
cmd->EndRendering();
cmd->TransitionImage(backBuffer, ImageTransition::ColorAttachmentToPresent);
cmd->End();

auto queue = device->GetQueue(QueueType::Graphics, 0);
queue->Submit(cmd, sync, frame);
swapchain->Present(queue, sync, frame);
```

`GraphicsPipelineBuilder` 的默认值会开启背面剔除和深度测试。没有深度附件的三角形必须显式调用 `SetCullMode(CullMode::None)` 和 `SetDepthTest(false, false)`。

## 文档

- [中文教程](docs/zh/tutorial.md)
- [中文快速入门](docs/zh/getting-started.md)
- [中文 API 参考](docs/zh/api-reference.md)
- [中文架构说明](docs/zh/architecture.md)
- [中文后端说明](docs/zh/backend-notes.md)
- [WebGPU 队列完成与延迟测试](docs/zh/webgpu-queue.md)
- [中文着色器指南](docs/zh/shader-guide.md)
- [English tutorial](docs/tutorial.md)
- [Getting started](docs/getting-started.md)
- [API reference](docs/api-reference.md)
- [Architecture](docs/architecture.md)
- [Backend notes](docs/backend-notes.md)
- [Shader guide](docs/shader-guide.md)

## 目录

```text
include/          公共 C++ 接口和 C API
src/              接口实现与各后端
demos/            桌面示例
tests/            一致性测试和 Android 冒烟测试
docs/             英文文档
docs/zh/          中文文档
third_party/      glad 与 D3D12MA
```

公共入口是 `include/Cacao.hpp`。`include/CacaoEasy.h` 提供窗口、交换链和帧循环的薄封装，但它没有被 `Cacao.hpp` 自动包含。`include/CacaoC.h` 和 `src/CacaoC.cpp` 提供 C 接口。

## 当前能力边界

Vulkan 与 D3D12 实现了查询池、时间线信号量、加速结构、光追管线和 Shader Binding Table。网格着色调度与间接绘制计数接口也由这两个后端实现。

D3D11 与 OpenGL 覆盖光栅化和计算主路径。显式屏障在这些后端由驱动隐式处理，光追管线、网格着色和设备地址不可用。

WebGPU 当前接入了 Dawn 的光栅化与计算路径。`WGPUAccelerationStructure` 只保存创建描述，不提供可用的设备地址或加速结构构建，不能把它当成可用的光追后端。

`Device` 可以创建 `GPUProfiler`、`BindlessDescriptorPool`、`SparseTexture` 和 `ShadingRateImage`。Vulkan 与 D3D12 提供实现；设备不支持对应特性时创建会抛出异常。D3D11、OpenGL、GLES、Metal 和 WebGPU 的工厂返回空指针。命令编码器提供 `BindSparseTexture`、`SetShadingRateImage` 和 `SetShadingRateCombiners`，只有 Vulkan 与 D3D12 覆写它们。

项目使用根目录 `LICENSE` 中的 MIT 许可证。

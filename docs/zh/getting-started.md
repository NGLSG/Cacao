# 快速入门

Cacao 是 C++20 RHI。应用代码通过 `Instance`、`Device`、`Swapchain`、资源和 `CommandBufferEncoder` 渲染，后端在编译期选入。

## 环境

- CMake 4.0 或更新版本，以及支持 C++20 的编译器。
- 可访问 GitHub，用于通过 CPM 获取 Slang `v2026.5.2`。
- Vulkan 后端需要 Vulkan SDK 和 `vulkan/vulkan.hpp`。必要时设置 `VULKAN_HEADERS_ROOT`。
- D3D11 与 D3D12 只在 Windows 上默认开启，并需要 Windows SDK。
- WebGPU 当前下载的是 Windows x64 Dawn 预编译包。
- OpenGL 使用仓库内的 `third_party/glad`，不需要 Python 重新生成。

## 配置和构建

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target HelloTriangle
```

非 Windows 平台会默认关闭 D3D11/D3D12。要关闭体积较大的 WebGPU 依赖，加入 `-DCACAO_BACKEND_WEBGPU=OFF`。OpenGL 和 OpenGL ES 默认关闭，分别用 `CACAO_BACKEND_OPENGL` 与 `CACAO_BACKEND_OPENGLES` 开启。

Android 同时启用 Vulkan 与 GLES 的构建、安装和日志检查命令写在 [tests/android/README.md](../../tests/android/README.md)。

## 运行哪个程序

`Test` 是唯一读取 `CACAO_BACKEND` 的桌面程序：

$env:CACAO_BACKEND = "vulkan"
.\cmake-build-debug\Test.exe
```

```powershell
可用字符串是 `vulkan`、`vk`、`d3d12`、`dx12`、`directx12`、`d3d11`、`dx11`、`directx11`、`opengl`、`gl`、`opengles`、`gles`。根目录的 `Test` 不识别 `metal` 或 `webgpu`。

`HelloTriangle`、`Scene3D`、`TexturedQuad`、`ComputeDemo`、`ShadowMap` 和 `CornellBox` 当前都在源码中把后端设为 `BackendType::DirectX12`。修改枚举前，目标后端必须已经由对应的 `CACAO_BACKEND_*` 选项编进库。

## 五个核心对象

| 对象 | 职责 |
|------|------|
| `Instance` | 初始化后端、枚举适配器、创建 Surface 和 ShaderCompiler |
| `Adapter` | 描述物理 GPU，查询功能和限制，创建逻辑设备 |
| `Device` | 创建队列、交换链、资源、描述符、管线和命令编码器 |
| `CommandBufferEncoder` | 记录绘制、计算、复制和资源状态转换 |
| `Swapchain` | 获取后缓冲并呈现 |

推荐的初始化顺序是 `Instance::Create`、`EnumerateAdapters`、`CreateSurface`、`Adapter::CreateDevice`、`Device::CreateSwapchain`。Surface 要在 Device 之前创建，因为 `DeviceCreateInfo::CompatibleSurface` 会影响队列选择。

## 头文件选择

普通 C++ 代码包含 `Cacao.hpp`。需要 `EasyContext` 时另外包含 `CacaoEasy.h`，它没有被总头文件包含。C 语言调用使用 `CacaoC.h`。

`EasyContext::Create` 使用 `BackendType::Auto`、两帧以上的交换链同步，并提供着色器加载、动态缓冲和简单管线辅助方法。它适合原型，但不能替代对描述符、资源状态和后端能力的理解。

## 下一篇

按调用顺序实现三角形见 [教程](tutorial.md)。对象字段和工厂方法见 [API 参考](api-reference.md)。着色器寄存器与后端字节码见 [着色器指南](shader-guide.md)。

## 最小循环

```cpp
auto cmd = device->CreateCommandBufferEncoder();
cmd->Begin();
auto backBuffer = swapchain->GetBackBuffer(imageIndex);
cmd->TransitionImage(backBuffer, ImageTransition::UndefinedToColorAttachment);

RenderingInfo rendering;
rendering.RenderArea = {0, 0, extent.width, extent.height};
RenderingAttachmentInfo color;
color.Texture = backBuffer;
color.LoadOp = AttachmentLoadOp::Clear;
color.ClearValue = ClearValue::ColorFloat(0.0f, 0.0f, 0.0f, 1.0f);
rendering.ColorAttachments = {color};

cmd->BeginRendering(rendering);
cmd->BindGraphicsPipeline(pipeline);
cmd->Draw(3, 1, 0, 0);
cmd->EndRendering();
cmd->TransitionImage(backBuffer, ImageTransition::ColorAttachmentToPresent);
cmd->End();
queue->Submit(cmd, sync, frame);
swapchain->Present(queue, sync, frame);
```

没有深度附件时，创建管线还要调用 `.SetDepthTest(false, false)`。默认状态会启用深度测试。

## 一致性测试

```powershell
cmake --build cmake-build-debug --target ConformanceTest
ctest --test-dir cmake-build-debug -R ConformanceTest --output-on-failure
```

该测试当前只运行 Vulkan。测试失败时先确认 Vulkan SDK、驱动和 `VULKAN_HEADERS_ROOT`，不要把它的结果解释成所有后端都已通过。

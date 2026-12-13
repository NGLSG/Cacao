# 后端说明

## 选择规则

编译选项决定某个 `BackendType` 是否存在。运行时选择只发生在应用代码中：

- `BackendType::Auto`：Windows 顺序为 D3D12、Vulkan、D3D11、OpenGL、WebGPU；Apple 代码顺序为 Metal、Vulkan；Android 先尝试 Vulkan，再回退 OpenGL ES；Linux 顺序为 Vulkan、OpenGL。
- `main.cpp` 默认 Vulkan，并用 `CACAO_BACKEND` 覆盖为 Vulkan、D3D12、D3D11、OpenGL 或 OpenGL ES。
- `demos/` 当前固定写 `BackendType::DirectX12`。

请求一个没有编译进 `Cacao.dll` 的后端会抛出 `Unsupported backend type`。

## Vulkan

CMake 默认开启。构建需要 Vulkan SDK 和 Vulkan-Hpp，运行路径兼容 Vulkan 1.1 加载器。

- 默认着色器是 SPIR-V 1.3。ray query 可通过 `ShaderCreateInfo::Profile` 请求 SPIR-V 1.4。
- Vulkan 1.1 使用传统 render pass 和二值信号量。设备提供新接口时才启用 dynamic rendering 与 timeline semaphore。
- 内存分配使用 VMA。
- 加速结构、光追管线、SBT、mesh shader 和 indirect count 都先检查设备功能。
- Android 冒烟测试使用同一套 Vulkan 后端，并可用属性强制 1.1 路径。

## Direct3D 12

Windows 默认开启，链接 `d3d12` 和 `dxgi`，并编译 `third_party/D3D12MA`。

- 着色器是 DXIL Shader Model 6.6。
- pipeline layout 映射为 root signature，描述符写入到 Cacao 管理的 descriptor heap。
- 支持 DXR 加速结构、光追管线、SBT、时间线 fence、查询堆和 pipeline library。
- 纹理上传需要遵守 D3D12 的 256 字节行对齐。`BufferImageCopy::BufferRowLength` 填写对齐后的像素宽度。
- 着色率图像要求设备支持二级可变着色率。D3D12 的图块大小由硬件决定，请用图像的 `GetTileSize()` 获取实际大小。`SetRate` 修改 CPU 侧网格，`Upload` 写入暂存缓冲区，`SetShadingRateImage` 录制复制并将纹理转换到 `ResourceState::ShadingRateSource`。再次使用暂存缓冲区前，先等待上次上传完成。
- `InstanceFeature::ValidationLayer` 打开 D3D12 调试层。

## Direct3D 11

Windows 默认开启，链接 `d3d11`。它适合作为旧硬件兼容路径。

- 着色器是 DXBC Shader Model 5.0。
- 命令编码器最终落到 D3D11 immediate 或 deferred context，没有 Vulkan/D3D12 那种原生多线程命令列表。
- 资源状态转换主要由驱动处理。
- 不提供 DXR、mesh shader、设备地址和间接计数。
- 图形阶段的读写 storage buffer 受 `QueryLimits()` 限制，提交前会被公共验证拒绝。

## OpenGL 4.5 与 OpenGL ES 3.2

两个选项默认关闭。OpenGL 编译 glad 和 `src/Impls/OpenGL`；GLES 复用这套源码，但定义 `CACAO_GLES` 并链接 `GLESv3` 与 `EGL`。

- Slang 输出 GLSL 450，OpenGL 后端再做入口和绑定修正。
- 命令先记录，再在提交时在拥有上下文的线程回放。
- barrier 映射到 GL 同步原语或由驱动隐式完成。
- 不提供光追管线、mesh shader 和设备地址。
- Android GLES 阶段使用 EGL。测试文档记录了一台只暴露 ES 2.0 的模拟器，它无法通过 ES 3 的 config 选择。

## WebGPU

默认开启，但 CMake 明确要求 Windows x64。它从 Slang 发布页下载 Dawn 预编译包，并在构建后复制 Dawn DLL。

- 普通着色器输出 WGSL。
- 后端实现了适配器、设备、缓冲、纹理、交换链、绑定组和光栅/计算管线。
- Dawn 使用单队列模型。
- `CreateAccelerationStructure` 返回占位对象，设备地址和 scratch 大小均为 0。它没有可用的光追管线或 SBT。
- 查询池、时间线信号量和 mesh shader 使用基类默认空实现。

非 Windows 或非 x64 配置在打开该选项时会直接产生 CMake 错误。

## Metal

`include/Impls/Metal` 与 `src/Impls/Metal` 包含 Objective-C++ 实现，Slang 目标也包含 MSL。当前缺失的是顶层 CMake 选项、源文件收集和链接设置，所以普通配置既不会定义 `CACAO_BACKEND_METAL`，也不会编译这些文件。

在接入构建前，文档和示例不应把 Metal 描述成可运行后端。

## 光追路径

桌面 `CornellBox` 使用光追管线和 SBT，因此需要 Vulkan 或 D3D12 设备功能。Android `android_cornell_query.cpp` 是另一条计算着色器路径，使用 Vulkan acceleration structure 和 `VK_KHR_ray_query`，不要求 `VK_KHR_ray_tracing_pipeline`。

两条路径不能互换。有 ray query 的移动 GPU 仍可能没有光追管线。

## 原生句柄

```cpp
void* native = cmd->GetNativeHandle();
cmd->ExecuteNative([](void* commandBuffer)
{
    // 这里的指针类型由当前后端决定。
});
```

原生调用会绕过 Cacao 的状态记录。调用后要恢复管线、描述符和渲染目标状态，再继续使用 Cacao 命令。

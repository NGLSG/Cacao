# 架构设计

## 代码边界

```text
应用（main.cpp、demos、tests）
        |
include/*.h          公共虚接口、创建描述和 Builder
src/*.cpp            Instance 分发、着色器编译、公共验证
src/Impls/<Backend>  后端实现
        |
Vulkan / D3D12 / D3D11 / OpenGL / GLES / Dawn
```

`Instance::Create` 是后端分发点。它读取 `InstanceCreateInfo::type`，创建对应实例。`BackendType::Auto` 由 `SelectBestBackend()` 在编译期可用后端中选择，不读取 `CACAO_BACKEND`。

公共对象使用 `Ref<T>`，定义是 `std::shared_ptr<T>`。应用通常只包含 `Cacao.hpp`。需要原生互操作时，`CommandBufferEncoder` 提供 `GetNativeHandle()` 和 `ExecuteNative()`。

## 所有权

| 对象 | 创建者 | 说明 |
|------|--------|------|
| `Instance` | `Instance::Create` | 持有后端全局对象 |
| `Adapter` | `Instance::EnumerateAdapters` | 描述物理适配器 |
| `Surface` | `Instance::CreateSurface` | 保存窗口系统连接 |
| `Device` | `Adapter::CreateDevice` | GPU 对象工厂 |
| `Queue` | `Device::GetQueue` | 按创建时的队列请求获取 |
| `Swapchain` | `Device::CreateSwapchain` | 持有后缓冲纹理 |
| `ShaderCompiler` | `Instance::CreateShaderCompiler` | 持有 Slang session 和缓存目录 |
| `CommandBufferEncoder` | `Device::CreateCommandBufferEncoder` | 可归还到设备的命令池 |

Surface 先于 Device 创建，因为 `DeviceCreateInfo::CompatibleSurface` 参与队列族选择。可选工厂在 `Device` 基类中默认返回空指针，包括查询池、时间线信号量、加速结构、光追管线和 Shader Binding Table。

## 后端映射

| Cacao | Vulkan | D3D12 | D3D11 | OpenGL/GLES | WebGPU |
|-------|--------|-------|-------|-------------|--------|
| Instance | `VkInstance` | DXGI Factory | DXGI Factory | GL/EGL 上下文 | `WGPUInstance` |
| Adapter | `VkPhysicalDevice` | DXGI Adapter | DXGI Adapter | GL renderer | `WGPUAdapter` |
| Device | `VkDevice` | `ID3D12Device` | `ID3D11Device` | 当前上下文 | `WGPUDevice` |
| Queue | `VkQueue` | Command Queue | Immediate Context | 隐式上下文队列 | `WGPUQueue` |
| Command encoder | `VkCommandBuffer` | Graphics Command List | Deferred Context | 延迟调用列表 | Command Encoder |
| Buffer | `VkBuffer` + VMA | Resource + D3D12MA | `ID3D11Buffer` | buffer object | `WGPUBuffer` |
| Texture | `VkImage` + VMA | Resource | `ID3D11Texture2D` | texture/renderbuffer | `WGPUTexture` |
| Descriptor set | `VkDescriptorSet` | descriptor table | 槽位绑定 | binding group | bind group |
| Pipeline layout | `VkPipelineLayout` | root signature | 内部布局 | 内部布局 | bind group layout |
| Graphics pipeline | `VkPipeline` | PSO | D3D11 状态组合 | program 与状态 | render pipeline |
| Shader | SPIR-V | DXIL | DXBC | GLSL | WGSL |

`src/Impls/Metal` 使用 Metal device、command queue 和 render pipeline state。顶层 CMake 没有 `CACAO_BACKEND_METAL`，这些 `.mm` 文件当前不进入构建。

## 帧同步

1. `Synchronization::WaitForFrame` 等待该飞行帧之前提交的 GPU 工作。
2. `Swapchain::AcquireNextImage` 返回可写入的后缓冲索引。
3. `ResetFrameFence` 后记录命令。
4. `Queue::Submit(cmd, sync, frame)` 提交该飞行帧。
5. `Swapchain::Present` 使用同一个飞行帧索引。

飞行帧数量是 CPU 可以提前记录的帧数，通常为 `max(1, imageCount - 1)`。它不是交换链图像索引，两者不能混用。

## 资源状态

常用代码使用 `ImageTransition` 和 `BufferTransition`，不直接填写 Vulkan access mask 或 D3D12 resource state。

| 场景 | 调用 |
|------|------|
| 首帧写入后缓冲 | `UndefinedToColorAttachment` |
| 后续帧写入后缓冲 | `PresentToColorAttachment` |
| 呈现 | `ColorAttachmentToPresent` |
| 纹理上传 | `UndefinedToTransferDst`，复制后 `TransferDstToShaderRead` |
| 深度附件 | `UndefinedToDepthAttachment`，采样前 `DepthAttachmentToShaderRead` |

需要更细的范围时使用 `PipelineBarrier`。D3D11、OpenGL 和 WebGPU 由驱动或实现消化这些转换，应用层仍保持同一调用序列。

## 着色器数据流

```text
.slang
  -> slang::IModule
  -> 指定入口的 linked program
  -> ShaderBlob
  -> Device::CreateShaderModule
  -> GraphicsPipeline 或 ComputePipeline
```

| 后端 | Slang 格式 | 默认 profile |
|------|------------|--------------|
| Vulkan | SPIR-V | `spirv_1_3` |
| D3D12 | DXIL | `sm_6_6` |
| D3D11 | DXBC | `sm_5_0` |
| OpenGL、OpenGL ES | GLSL | `glsl_450` |
| WebGPU | WGSL | 不设置默认 profile |
| Metal | MSL | `metal`，仅当 Metal 实例被创建 |

Vulkan 与 WebGPU 可以在 `ShaderCreateInfo::Profile` 中请求一次性 profile。ray query 用它选择 SPIR-V 1.4，不影响普通着色器的默认目标。

缓存键包含源路径、入口、阶段、profile、后端、源文件修改时间、源文件大小和 `Defines`。`Defines` 当前不传给 Slang 预处理器。`PruneCache()` 会删除缓存目录中的所有文件，不是按时间清理。

## 验证与功能

`ValidateGraphicsPipeline` 拒绝空着色器、空 pipeline layout、超出限制的颜色附件数量和 MSAA 样本数。`ValidateDescriptorSetLayout` 在设备不支持图形阶段写入时，拒绝片段着色器上的 `StorageBuffer`。

这不是完整的 GPU 状态跟踪。错误的资源转换、遗漏的描述符和语义名不匹配仍由后端验证层或驱动报告。

| 能力 | Vulkan | D3D12 | D3D11 | OpenGL/GLES | WebGPU |
|------|--------|-------|-------|-------------|--------|
| 光栅化与计算 | 是 | 是 | 是 | 是 | 是 |
| 显式 barrier | 是 | 是 | 驱动处理 | 驱动处理 | 实现内部处理 |
| 多队列 | 取决于设备和请求 | 取决于设备和请求 | 否 | 否 | 单队列 |
| 查询池 | 是 | 是 | 是 | 是 | 默认空 |
| 时间线信号量 | 设备支持时 | 是 | 仿真 | 仿真 | 默认空 |
| 光追管线与 SBT | 设备支持时 | 设备支持时 | 否 | 否 | 否 |
| Mesh shader dispatch | 设备支持时 | 设备支持时 | 空实现 | 空实现 | 空实现 |
| Indirect draw count | 设备支持时 | 设备支持时 | 空实现 | 空实现 | 空实现 |

功能判断使用 `Adapter::IsFeatureSupported` 和 `QueryLimits()`。Android 设备可能只有 Vulkan 1.1、可能支持 ray query，也可能没有光追管线。

## 可选高级功能

`GPUProfiler`、`BindlessDescriptorPool`、`SparseTexture` 和 `ShadingRateImage` 已分别实现在 `src/Profiler.cpp`、`src/Impls/Vulkan/VKAdvancedResources.cpp` 和 `src/Impls/D3D12/D3D12AdvancedResources.cpp`。`Device` 提供默认返回空指针的工厂，Vulkan 与 D3D12 覆写这些工厂。其他后端不模拟这些功能。

`InstanceFeature::BindlessDescriptors` 仍只是实例特性标志，本身不会分配 bindless 描述符池。

## C API 与构建

`include/CacaoC.h` 和 `src/CacaoC.cpp` 用 `shared_ptr` 包装公共 C++ 对象。C API 不实现独立后端，C 侧必须调用对应销毁函数释放包装指针。

构建开关是 `CACAO_BACKEND_VULKAN`、`CACAO_BACKEND_D3D12`、`CACAO_BACKEND_D3D11`、`CACAO_BACKEND_OPENGL`、`CACAO_BACKEND_OPENGLES` 和 `CACAO_BACKEND_WEBGPU`。对应的 `CACAO_BACKEND_*` 宏由 CMake 公开到依赖目标。新增后端需要源码、`Instance::Create` 分支和 CMake 源文件列表三处同时接入。

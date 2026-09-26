# API 参考

本页只记录 `include/` 中的公共 C++ API。后端头文件位于 `include/Impls`，不属于稳定的应用接口。

## 类型约定

```cpp
template <typename T>
using Ref = std::shared_ptr<T>;
```

工厂返回 `Ref<T>`。枚举标志提供 `|` 和 `&` 运算符。字符串名称通过各枚举的 `to_string` 特化提供，不依赖通用格式化库。

## Instance

```cpp
enum class BackendType
{
    Auto, Vulkan, DirectX12, DirectX11,
    Metal, OpenGL, OpenGLES, WebGPU
};

enum class InstanceFeature
{
    ValidationLayer = 0x00000001,
    Surface         = 0x00000002,
    RayTracing      = 0x00000004,
    MeshShader      = 0x00000008,
    BindlessDescriptors = 0x00000016
};

struct InstanceCreateInfo
{
    BackendType type = BackendType::Auto;
    std::string applicationName;
    uint32_t appVersion = 1;
    std::vector<InstanceFeature> enabledFeatures;
};
```

| 方法 | 行为 |
|------|------|
| `Instance::Create` | 创建并初始化具体后端，失败抛出 `std::runtime_error` |
| `GetType` | 返回实际后端，而不是请求中的 `Auto` |
| `EnumerateAdapters` | 返回可用物理适配器 |
| `IsFeatureEnabled` | 查询实例特性是否启用 |
| `CreateSurface` | 用平台窗口句柄创建 Surface |
| `CreateShaderCompiler` | 创建绑定到该实例后端的编译器 |

`NativeWindowHandle` 在 Windows 上包含 `hWnd` 和 `hInst`，Apple 上包含 `metalLayer`，Android 上包含 `aNativeWindow`。Linux 字段由 `USE_WAYLAND`、`USE_XCB` 或 `USE_XLIB` 决定。`IsValid()` 检查当前平台所需字段。

## Adapter

`AdapterProperties` 包含 `deviceID`、`vendorID`、`name`、`type` 和 `dedicatedVideoMemory`。适配器类型是 `Discrete`、`Integrated`、`Software` 或 `Unknown`。

| 方法 | 行为 |
|------|------|
| `GetProperties` | 返回适配器属性 |
| `GetAdapterType` | 返回离散、集成、软件或未知类型 |
| `IsFeatureSupported` | 查询一个 `DeviceFeature` |
| `QueryLimits` | 返回纹理、计算、描述符和队列限制 |
| `CreateDevice` | 创建逻辑设备 |
| `FindQueueFamilyIndex` | 返回队列类型对应的家族索引 |

`DeviceFeature` 包含多视口、间接绘制、几何/细分、各向异性、BC/ASTC、bindless、设备地址、mesh/task、光追管线、ray query、加速结构、VRS、条件渲染、16/64 位着色器类型和 pipeline statistics。枚举存在不等于当前后端实现了该功能。

`DeviceLimits` 包含纹理尺寸、颜色附件、viewport、compute workgroup、descriptor set、push constant、UBO/SSBO、各向异性、MSAA 和缓冲上限，以及异步计算、传输队列、pipeline cache 序列化和图形阶段 storage write 布尔值。

## Device

```cpp
struct QueueRequest
{
    QueueType Type;
    uint32_t Count = 1;
    float Priority = 1.0f;
};

struct DeviceCreateInfo
{
    std::vector<DeviceFeature> EnabledFeatures;
    std::vector<QueueRequest> QueueRequests;
    Ref<Surface> CompatibleSurface = nullptr;
    void* Next = nullptr;
};
```

必用工厂：

| 方法 | 返回 |
|------|------|
| `GetQueue(type, index)` | 队列 |
| `CreateSwapchain` | 交换链 |
| `CreateCommandBufferEncoder` | 主或辅助命令编码器 |
| `CreateBuffer` / `CreateTexture` / `CreateSampler` | GPU 资源 |
| `CreateDescriptorSetLayout` / `CreateDescriptorPool` | 描述符对象 |
| `CreatePipelineLayout` | 管线布局 |
| `CreateShaderModule` | 从字节码创建模块 |
| `CreateGraphicsPipeline` / `CreateComputePipeline` | 管线 |
| `CreateSynchronization` | 飞行帧同步对象 |
| `CreatePipelineCache` | 管线缓存 |

可选工厂默认返回 `nullptr`：`CreateQueryPool`、`CreateTimelineSemaphore`、`CreateAccelerationStructure`、`CreateRayTracingPipeline` 和 `CreateShaderBindingTable`。

命令池方法是 `ResetCommandPool`、`ReturnCommandBuffer`、`FreeCommandBuffer` 和 `ResetCommandBuffer`。

## Surface 与 Swapchain

`Surface::GetCapabilities` 返回最小/最大图像数、当前尺寸、尺寸范围和 `SurfaceTransform`。另外可查询支持的 `SurfaceFormat` 和 `PresentMode`。`GetPresentQueue` 返回用于 `Present` 的队列。

```cpp
struct SwapchainCreateInfo
{
    Extent2D Extent;
    Format Format = Format::BGRA8_UNORM;
    ColorSpace ColorSpace = ColorSpace::SRGB_NONLINEAR;
    PresentMode PresentMode = PresentMode::Mailbox;
    uint32_t MinImageCount = 3;
    SurfaceTransform PreTransform;
    CompositeAlpha CompositeAlpha = CompositeAlpha::Opaque;
    SwapchainUsageFlags Usage = SwapchainUsageFlags::ColorAttachment;
    bool Clipped = true;
    Ref<Surface> CompatibleSurface = nullptr;
    uint32_t ImageArrayLayers = 1;
};
```

`AcquireNextImage(sync, frameIndex, outImageIndex)` 把图像索引写到引用参数并返回 `Result`。`Present(queue, sync, frameIndex)` 呈现该飞行帧。`GetBackBuffer` 使用的是图像索引，不是飞行帧索引。

`Result` 的值是 `Success`、`Timeout`、`NotReady`、`Suboptimal`、`OutOfDate`、`DeviceLost` 和 `Error`。

## Buffer 与 Texture

`BufferCreateInfo` 包含 `Size`、`Usage`、`MemoryUsage`、`Name` 和 `InitialData`。内存用途是 `GpuOnly`、`CpuToGpu`、`GpuToCpu` 和 `CpuOnly`。

`Buffer` 提供 `Map`、`Unmap`、`Flush`、`GetDeviceAddress` 和模板 `Write<T>()`。`Write` 调用 `Map`，但不会自动 `Unmap`。

常用 usage 是 `TransferSrc`、`TransferDst`、`UniformBuffer`、`StorageBuffer`、`IndexBuffer`、`VertexBuffer`、`IndirectBuffer`、`ShaderDeviceAddress`、`AccelerationStructure` 和 `ShaderBindingTable`。`StorageBufferReadOnly` 与 `StorageBuffer` 当前是同一位，`StorageBufferReadWrite` 额外设置 bit 9。

`TextureCreateInfo` 包含类型、尺寸、数组层、mip、格式、usage、初始状态、采样数、名称和初始数据。`Texture::CreateView` 使用 `TextureViewDesc`，`GetDefaultView` 返回默认视图。

`Format` 定义在 `Core.h`，覆盖 8 到 32 位颜色、深度模板、BC 压缩和若干 HDR 格式。`Format::D24S8` 是 `D24_UNORM_S8_UINT` 的别名，`Format::D32F` 是 `D32_FLOAT` 的别名。

## Sampler、描述符和布局

`SamplerCreateInfo` 包含 min/mag filter、mipmap、UVW 地址模式、LOD、各向异性、比较器和边框色。

`DescriptorType` 包含 `Sampler`、`CombinedImageSampler`、`SampledImage`、`StorageImage`、`UniformBuffer`、`StorageBuffer`、动态 UBO/SSBO、`InputAttachment` 和 `AccelerationStructure`。

```cpp
DescriptorSetLayoutBuilder()
    .AddBinding(binding, type, count, stages);
DescriptorPoolBuilder()
    .SetMaxSets(maxSets)
    .AddPoolSize(type, count);
PipelineLayoutBuilder()
    .AddSetLayout(setLayout)
    .AddPushConstant(stages, offset, size);
```

`DescriptorSet::WriteBuffer` 使用 `BufferWriteInfo`：binding、buffer、offset、stride、size、type、array element。纹理写入包含 texture view、资源状态、类型、可选 sampler 和 array element。所有写入完成后调用 `Update()`。

## 管线

`GraphicsPipelineCreateInfo` 包含着色器、顶点绑定和属性、输入装配、光栅化、深度模板、混合、MSAA、颜色格式、深度格式、pipeline layout 和 pipeline cache。

Builder 默认值继承这些结构体：

- topology 是 `TriangleList`；
- cull mode 是 `Back`，front face 是逆时针；
- depth test 和 depth write 都开启，比较函数是 `Less`；
- blend 关闭，颜色写掩码是 `All`；
- MSAA 是 1 倍。

因此没有深度附件的全屏三角形要显式 `SetCullMode(CullMode::None)` 和 `SetDepthTest(false, false)`。

`ComputePipelineCreateInfo` 只包含 compute shader、layout 和 cache。`RayTracingPipelineCreateInfo` 包含 shader libraries、最大递归深度、layout 和 cache。

## 命令编码器

生命周期方法是 `Begin`、`End`、`Reset`、`ReturnToPool` 和 `Free`。`CommandBufferBeginInfo` 默认 `OneTimeSubmit = true`。

| 分组 | 方法 |
|------|------|
| 渲染 | `BeginRendering`、`EndRendering`、`BindGraphicsPipeline`、`SetViewport`、`SetScissor` |
| 绘制 | `BindVertexBuffer`、`BindIndexBuffer`、`Draw`、`DrawIndexed` |
| 间接 | `DrawIndirect`、`DrawIndexedIndirect`、`DispatchIndirect` |
| 可选间接 | `DrawIndirectCount`、`DrawIndexedIndirectCount`、`DispatchMesh` |
| 描述符 | `BindDescriptorSets`、`PushConstants` |
| 计算 | `BindComputePipeline`、`BindComputeDescriptorSets`、`ComputePushConstants`、`Dispatch` |
| 复制 | `CopyBuffer`、`CopyBufferToImage`、`CopyTexture2D`、`ResolveTexture` |
| 状态 | `TransitionImage`、`TransitionBuffer`、`MemoryBarrierFast`、`PipelineBarrier` |
| 查询 | `ResetQueryPool`、`BeginQuery`、`EndQuery`、`WriteTimestamp` |
| 光追 | `BuildAccelerationStructure`、`BindRayTracingPipeline`、`BindRayTracingDescriptorSets`、`TraceRays` |
| 调试 | `BeginDebugLabel`、`EndDebugLabel`、`InsertDebugLabel` |
| 原生 | `GetNativeHandle`、`ExecuteNative` |

可选命令在基类中是空函数。调用前要用设备功能和工厂返回值确认后端支持。

`RenderingAttachmentInfo` 包含纹理、load/store op、颜色清除值和深度模板清除值。`RenderingInfo` 包含区域、颜色附件、可选深度附件、可选模板附件和层数。

## 同步、查询和光追

`Synchronization` 提供 `WaitForFrame`、`ResetFrameFence`、`AcquireNextImageIndex`、`GetMaxFramesInFlight` 和 `WaitIdle`。

`TimelineSemaphore` 提供 `Signal`、`Wait` 和 `GetValue`。`QueryPool` 提供 `Reset`、`GetResults`、`GetType` 和 `GetCount`，类型是 `Occlusion`、`Timestamp` 和 `PipelineStatistics`。

`AccelerationStructureCreateInfo` 包含 BLAS/TLAS 类型、几何体、实例、是否允许更新和是否偏向快速追踪。几何体描述包含顶点缓冲、索引缓冲、transform 和 opaque 标志。

`ShaderBindingTable` 返回底层 buffer 以及 ray generation、miss、hit group、callable 的偏移和入口大小。

## ShaderCompiler

| 方法 | 行为 |
|------|------|
| `ShaderCompiler::Create(backend)` | 创建并初始化 session |
| `CompileOrLoad(device, info)` | 读取缓存或编译一个入口 |
| `CompileLibrary(device, path, entries)` | 编译多入口 shader library |
| `SetCacheDirectory(path)` | 设置并创建缓存目录 |
| `PruneCache` | 删除缓存目录中的所有文件 |
| `ExtractReflection` | 从 Slang program 提取绑定 |
| `CreateLayoutsFromReflection` | 生成描述符布局 |
| `ValidateShaderAgainstLayout` | 比较反射结果和手工布局 |

`ShaderCreateInfo` 包含 `SourcePath`、`EntryPoint`、`Stage`、`Defines` 和 `Profile`。`Defines` 当前只影响缓存键。

## Builder

| Builder | 创建信息 |
|---------|----------|
| `BufferBuilder` | `BufferCreateInfo` |
| `TextureBuilder` | `TextureCreateInfo` |
| `SamplerBuilder` | `SamplerCreateInfo` |
| `DescriptorSetLayoutBuilder` | `DescriptorSetLayoutCreateInfo` |
| `DescriptorPoolBuilder` | `DescriptorPoolCreateInfo` |
| `PipelineLayoutBuilder` | `PipelineLayoutCreateInfo` |
| `GraphicsPipelineBuilder` | `GraphicsPipelineCreateInfo` |
| `ComputePipelineBuilder` | `ComputePipelineCreateInfo` |
| `SwapchainBuilder` | `SwapchainCreateInfo` |

每个 `Build()` 返回内部描述的 const 引用。描述对象可以一直传给工厂，但不要保存悬空引用后再修改临时 builder。

## EasyContext

`CacaoEasy.h` 提供 `EasyConfig` 和 `EasyContext`。`Create` 枚举第一个适配器，请求一个图形队列，创建 BGRA8 交换链、同步对象和编译器。

辅助方法有 `BeginFrame`、`EndFrame`、`LoadShader`、`CreateVertexBuffer`、`CreateIndexBuffer`、`CreateStorageBuffer`、`CreateUniformBuffer`、`CreateQuickPipeline`、`ClearAndBeginRendering` 和 `EndRendering`。

`CreateQuickPipeline` 使用调用方给出的 bindings 和交换链颜色格式，不会自动从 Slang 反射生成布局，也不会关闭默认深度测试。它适合原型，正式渲染应直接使用 Builder。

## 可选设备功能

`Device::CreateGPUProfiler` 创建基于时间戳 `QueryPool` 的分析器。`CreateBindlessDescriptorPool`、`CreateSparseTexture` 和 `CreateShadingRateImage` 由 Vulkan 与 D3D12 实现，其余后端返回空指针。Vulkan 在创建 bindless 或着色率图像前检查对应 `DeviceFeature`，稀疏纹理会查询图像格式的 sparse 属性。D3D12 分别检查 Resource Binding Tier 2、Tiled Resources 和 Variable Shading Rate。设备不支持时抛出异常，不返回假对象。

`CommandBufferEncoder::BindSparseTexture`、`SetShadingRateImage` 和 `SetShadingRateCombiners` 在 Vulkan 与 D3D12 上记录后端命令，基类实现为空操作。

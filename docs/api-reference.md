# API Reference

This page describes the public C++ headers in `include/`. Headers below `include/Impls` are backend implementation details.

## Conventions

`Ref<T>` is `std::shared_ptr<T>`. Factories return `Ref<T>`, and flag enums define `|` and `&`. `Instance::Create` throws `std::runtime_error` when initialization fails or the requested backend was not compiled.

## Instance

`BackendType` is `Auto`, `Vulkan`, `DirectX12`, `DirectX11`, `Metal`, `OpenGL`, `OpenGLES`, or `WebGPU`.

`InstanceFeature` values are `ValidationLayer` (`0x1`), `Surface` (`0x2`), `RayTracing` (`0x4`), `MeshShader` (`0x8`), and `BindlessDescriptors` (`0x16`).

`InstanceCreateInfo` contains `type`, `applicationName`, `appVersion`, and `enabledFeatures`. The default type is `Auto`.

| Method | Behavior |
|--------|----------|
| `Create` | Constructs and initializes the concrete instance |
| `GetType` | Returns the resolved backend, not `Auto` |
| `EnumerateAdapters` | Lists physical adapters |
| `IsFeatureEnabled` | Tests an instance feature |
| `CreateSurface` | Creates a surface from `NativeWindowHandle` |
| `CreateShaderCompiler` | Creates a compiler bound to the instance backend |

On Windows, `NativeWindowHandle` requires both `hWnd` and `hInst`. Apple uses `metalLayer`, Android uses `aNativeWindow`, and Linux fields depend on `USE_WAYLAND`, `USE_XCB`, or `USE_XLIB`.

## Adapter and device

`AdapterProperties` contains device ID, vendor ID, name, adapter type, and dedicated video memory. Adapter types are `Discrete`, `Integrated`, `Software`, and `Unknown`.

`IsFeatureSupported` tests one `DeviceFeature`. The enum includes indirect drawing, tessellation, compression, bindless resources, device address, mesh and task shaders, ray tracing, ray query, acceleration structures, variable-rate shading, and shader numeric formats. An enumerator is not evidence that every backend implements it.

`QueryLimits()` returns maximum sizes and counts plus flags for async compute, transfer queues, pipeline-cache serialization, and graphics-stage storage writes.

```cpp
struct DeviceCreateInfo
{
    std::vector<DeviceFeature> EnabledFeatures;
    std::vector<QueueRequest> QueueRequests;
    Ref<Surface> CompatibleSurface = nullptr;
    void* Next = nullptr;
};
```

`QueueRequest` is queue type, count, and priority. Queue types are `Graphics`, `Compute`, `Transfer`, and `Present`.

Core factories create queues, swapchains, command encoders, buffers, textures, samplers, descriptor layouts and pools, shader modules, pipeline layouts, pipeline caches, graphics pipelines, compute pipelines, and frame synchronization.

`CreateQueryPool`, `CreateTimelineSemaphore`, `CreateAccelerationStructure`, `CreateRayTracingPipeline`, and `CreateShaderBindingTable` return null unless overridden by the backend.

## Surface and swapchain

`GetCapabilities` returns image-count limits, current and maximum extents, and the current transform. `GetSupportedFormats`, `GetSupportedPresentModes`, and `GetPresentQueue` expose the remaining presentation information.

`SwapchainCreateInfo` defaults to `BGRA8_UNORM`, `SRGB_NONLINEAR`, `Mailbox`, three images, opaque alpha, color-attachment usage, and clipping enabled. `CompatibleSurface` must be set.

`AcquireNextImage(sync, frameIndex, outImageIndex)` writes the image index and returns `Result`. `Present(queue, sync, frameIndex)` presents that in-flight frame. `GetBackBuffer` takes the image index, not the in-flight index.

`Result` is `Success`, `Timeout`, `NotReady`, `Suboptimal`, `OutOfDate`, `DeviceLost`, or `Error`.

## Resources

`BufferCreateInfo` contains size, usage, memory usage, name, and optional initial data. Memory usage is `GpuOnly`, `CpuToGpu`, `GpuToCpu`, or `CpuOnly`.

`Buffer` exposes `Map`, `Unmap`, `Flush`, `GetDeviceAddress`, and templated `Write`. `Write` maps but does not unmap.

Usage flags include transfer, uniform, storage, index, vertex, indirect, device address, acceleration structure, and shader binding table. `StorageBufferReadOnly` currently aliases `StorageBuffer`; `StorageBufferReadWrite` also sets bit 9.

`TextureCreateInfo` contains type, dimensions, array layers, mip count, format, usage, initial state, sample count, name, and optional initial data. Views are created with `TextureViewDesc`; `GetDefaultView()` returns the default view.

`Format` is defined in `Core.h`. `D24S8` aliases `D24_UNORM_S8_UINT`, and `D32F` aliases `D32_FLOAT`.

Sampler creation covers min/mag filters, mip mode, UVW addressing, LOD range, anisotropy, comparison, and border color.

## Descriptors and pipelines

`DescriptorType` covers sampler, combined image sampler, sampled image, storage image, uniform and storage buffers, their dynamic forms, input attachment, and acceleration structure.

```cpp
DescriptorSetLayoutBuilder().AddBinding(binding, type, count, stages);
DescriptorPoolBuilder().SetMaxSets(count).AddPoolSize(type, count);
PipelineLayoutBuilder().AddSetLayout(layout).AddPushConstant(stage, offset, size);
```

`BufferWriteInfo` fields are binding, buffer, offset, stride, size, type, and array element. Texture writes contain a view, state, type, optional sampler, and array element. Call `DescriptorSet::Update()` after writing.

`GraphicsPipelineCreateInfo` contains shaders, vertex layout, input assembly, rasterization, depth/stencil, blending, multisampling, attachment formats, pipeline layout, and cache.

Important defaults are triangle list, back-face culling, counterclockwise front face, enabled depth test and write, disabled blending, and one raster sample. A depth-free pass must disable depth explicitly. Validation rejects an empty shader list or null layout.

`ComputePipelineCreateInfo` contains one shader, a layout, and an optional cache. `RayTracingPipelineCreateInfo` contains shader modules, maximum recursion depth, a layout, and an optional cache.

## Commands

`Begin`, `End`, `Reset`, `ReturnToPool`, and `Free` control the encoder. `CommandBufferBeginInfo::OneTimeSubmit` defaults to true.

| Group | Methods |
|-------|---------|
| Rendering | `BeginRendering`, `EndRendering`, `BindGraphicsPipeline`, `SetViewport`, `SetScissor` |
| Drawing | `BindVertexBuffer`, `BindIndexBuffer`, `Draw`, `DrawIndexed` |
| Indirect | `DrawIndirect`, `DrawIndexedIndirect`, `DispatchIndirect` |
| Optional indirect | `DrawIndirectCount`, `DrawIndexedIndirectCount`, `DispatchMesh` |
| Descriptors | `BindDescriptorSets`, `PushConstants` |
| Compute | `BindComputePipeline`, `BindComputeDescriptorSets`, `ComputePushConstants`, `Dispatch` |
| Copies | `CopyBuffer`, `CopyBufferToImage`, `CopyTexture2D`, `ResolveTexture` |
| State | `TransitionImage`, `TransitionBuffer`, `MemoryBarrierFast`, `PipelineBarrier` |
| Queries | `ResetQueryPool`, `BeginQuery`, `EndQuery`, `WriteTimestamp` |
| Ray tracing | `BuildAccelerationStructure`, `BindRayTracingPipeline`, `BindRayTracingDescriptorSets`, `TraceRays` |
| Debug | `BeginDebugLabel`, `EndDebugLabel`, `InsertDebugLabel` |
| Native | `GetNativeHandle`, `ExecuteNative` |

Optional commands are empty in the base encoder. Guard them with feature queries and non-null factory results.

`RenderingAttachmentInfo` contains the texture, load and store operations, color clear, and depth/stencil clear. `RenderingInfo` contains the rectangle, color attachments, optional depth and stencil attachments, and layer count.

## Synchronization and ray tracing

`Synchronization` provides `WaitForFrame`, `ResetFrameFence`, `AcquireNextImageIndex`, `GetMaxFramesInFlight`, and `WaitIdle`.

`TimelineSemaphore` provides `Signal`, `Wait`, and `GetValue`. `QueryPool` provides `Reset`, `GetResults`, type, and count. Query types are `Occlusion`, `Timestamp`, and `PipelineStatistics`.

Acceleration-structure creation describes bottom-level or top-level type, geometry, instances, update support, and trace preference. Geometry contains vertex, index, and transform buffers. `ShaderBindingTable` exposes its buffer, entry offsets, and entry size.

## ShaderCompiler

| Method | Behavior |
|--------|----------|
| `Create(backend)` | Creates the Slang session |
| `CompileOrLoad` | Loads one cached or freshly compiled entry |
| `CompileLibrary` | Compiles several entries as one library |
| `SetCacheDirectory` | Creates and selects the cache directory |
| `PruneCache` | Deletes every file in that directory |
| `ExtractReflection` | Reads bindings from a linked Slang program |
| `CreateLayoutsFromReflection` | Converts reflection to layout descriptors |
| `ValidateShaderAgainstLayout` | Compares reflection with a manual layout |

`ShaderCreateInfo` contains source path, entry, stage, defines, and profile. Defines affect the cache key only.

## Builders

| Builder | Info type |
|---------|-----------|
| `BufferBuilder` | `BufferCreateInfo` |
| `TextureBuilder` | `TextureCreateInfo` |
| `SamplerBuilder` | `SamplerCreateInfo` |
| `DescriptorSetLayoutBuilder` | `DescriptorSetLayoutCreateInfo` |
| `DescriptorPoolBuilder` | `DescriptorPoolCreateInfo` |
| `PipelineLayoutBuilder` | `PipelineLayoutCreateInfo` |
| `GraphicsPipelineBuilder` | `GraphicsPipelineCreateInfo` |
| `ComputePipelineBuilder` | `ComputePipelineCreateInfo` |
| `SwapchainBuilder` | `SwapchainCreateInfo` |

`Build()` returns a const reference to the builder's stored info. Pass it directly to a factory; do not retain the reference after the temporary builder is destroyed.

## EasyContext

`CacaoEasy.h` defines `EasyConfig` and `EasyContext`. `Create` selects the first adapter, requests one graphics queue, creates a BGRA8 swapchain, synchronization, and compiler.

Helpers create basic buffers, load one shader entry, create a simple graphics pipeline, and bracket rendering. `CreateQuickPipeline` uses the bindings supplied by the caller and the swapchain color format. It neither reflects the shader nor disables depth testing.

## Optional device features

`CreateGPUProfiler` returns a timestamp profiler backed by `QueryPool`. `CreateBindlessDescriptorPool`, `CreateSparseTexture`, and `CreateShadingRateImage` are implemented by Vulkan and D3D12 and return `nullptr` from the other backends. Vulkan requires `DeviceFeature::BindlessDescriptors` or `DeviceFeature::VariableRateShading` when the corresponding object is created; sparse creation queries the image format's sparse properties. D3D12 checks resource-binding tier 2, tiled-resource support, and variable-shading-rate tier. Unsupported requests throw rather than returning a fake object.

`CommandBufferEncoder::BindSparseTexture`, `SetShadingRateImage`, and `SetShadingRateCombiners` record backend commands on Vulkan and D3D12. Their base implementations are no-ops.

# Architecture

## Boundaries

```text
Application (main.cpp, demos, tests)
        |
include/*.h          virtual interfaces, descriptors, builders
src/*.cpp            backend dispatch, Slang compilation, shared validation
src/Impls/<Backend>  backend implementations
        |
Vulkan / D3D12 / D3D11 / OpenGL / GLES / Dawn
```

`Instance::Create` is the dispatch point. `BackendType::Auto` resolves through compile-time backend availability in `SelectBestBackend()`; it does not read `CACAO_BACKEND`.

Public objects are returned as `Ref<T>`, an alias for `std::shared_ptr<T>`. Applications normally include only `Cacao.hpp`. Native interoperation goes through `CommandBufferEncoder::GetNativeHandle()` and `ExecuteNative()`.

## Ownership

| Object | Created by | Role |
|--------|------------|------|
| `Instance` | `Instance::Create` | Owns backend global state |
| `Adapter` | `EnumerateAdapters` | Describes one physical adapter |
| `Surface` | `CreateSurface` | Connects an existing window |
| `Device` | `Adapter::CreateDevice` | Factory for GPU objects |
| `Queue` | `Device::GetQueue` | Submits recorded work |
| `Swapchain` | `Device::CreateSwapchain` | Owns back-buffer textures |
| `ShaderCompiler` | `CreateShaderCompiler` | Owns the Slang session and cache directory |
| `CommandBufferEncoder` | `CreateCommandBufferEncoder` | Records commands and can return to a pool |

The surface is created before the device because `DeviceCreateInfo::CompatibleSurface` participates in queue selection. Optional device factories return null from the base class unless a backend overrides them.

## Backend mapping

| Cacao | Vulkan | D3D12 | D3D11 | OpenGL/GLES | WebGPU |
|-------|--------|-------|-------|-------------|--------|
| Instance | `VkInstance` | DXGI factory | DXGI factory | GL/EGL context | `WGPUInstance` |
| Adapter | `VkPhysicalDevice` | DXGI adapter | DXGI adapter | GL renderer | `WGPUAdapter` |
| Device | `VkDevice` | `ID3D12Device` | `ID3D11Device` | current context | `WGPUDevice` |
| Queue | `VkQueue` | command queue | immediate context | implicit context | `WGPUQueue` |
| Commands | `VkCommandBuffer` | command list | deferred context | deferred call list | command encoder |
| Buffer | VMA buffer | D3D12MA resource | `ID3D11Buffer` | buffer object | `WGPUBuffer` |
| Texture | VMA image | D3D12 resource | `ID3D11Texture2D` | texture/renderbuffer | `WGPUTexture` |
| Descriptors | descriptor set | descriptor table | slot bindings | binding group | bind group |
| Layout | pipeline layout | root signature | internal layout | internal layout | bind group layout |
| Pipeline | `VkPipeline` | PSO | D3D11 state objects | program and state | render pipeline |
| Shader | SPIR-V | DXIL | DXBC | GLSL | WGSL |

The Metal sources use Metal device, queue, and pipeline objects, but the top-level CMake file does not compile them.

## Frames

1. `WaitForFrame` waits for the previous GPU submission associated with that in-flight slot.
2. `AcquireNextImage` returns a swapchain image index.
3. `ResetFrameFence` opens the slot for recording.
4. `Queue::Submit(cmd, sync, frame)` submits against the in-flight index.
5. `Swapchain::Present` uses that same in-flight index.

The in-flight count is normally `max(1, imageCount - 1)`. It is not interchangeable with the swapchain image index.

## Resource state

Application code uses `ImageTransition` and `BufferTransition` rather than backend-specific state enums.

| Operation | Transition |
|-----------|------------|
| First write to a back buffer | `UndefinedToColorAttachment` |
| Write after presentation | `PresentToColorAttachment` |
| Presentation | `ColorAttachmentToPresent` |
| Texture upload | `UndefinedToTransferDst`, then `TransferDstToShaderRead` |
| Depth sampling | `UndefinedToDepthAttachment`, then `DepthAttachmentToShaderRead` |

`PipelineBarrier` remains available for explicit stage and subresource control. D3D11, OpenGL, and WebGPU absorb or emulate these calls, but portable code still records them.

## Shader flow

```text
.slang -> slang::IModule -> linked entry -> ShaderBlob
       -> Device::CreateShaderModule -> pipeline
```

| Backend | Output | Default profile |
|---------|--------|-----------------|
| Vulkan | SPIR-V | `spirv_1_3` |
| D3D12 | DXIL | `sm_6_6` |
| D3D11 | DXBC | `sm_5_0` |
| OpenGL and GLES | GLSL | `glsl_450` |
| WebGPU | WGSL | no default profile |
| Metal | MSL | `metal`, when a Metal instance exists |

A non-empty `ShaderCreateInfo::Profile` creates a one-off session for Vulkan and WebGPU. Ray-query shaders use this to request SPIR-V 1.4 without changing the default Vulkan target.

The disk cache key contains source path, entry, stage, profile, backend, source modification time, source size, and `Defines`. `Defines` is not forwarded to the Slang preprocessor. `PruneCache()` removes every file in the cache directory.

## Validation and capabilities

`ValidateGraphicsPipeline` rejects missing shaders, a null pipeline layout, too many color attachments, and unsupported MSAA counts. `ValidateDescriptorSetLayout` rejects fragment `StorageBuffer` bindings when `supportsStorageBufferWriteInGraphics` is false.

These checks do not replace backend validation. Missing descriptor writes, illegal image transitions, and mismatched vertex semantics are still diagnosed by the backend or driver.

| Capability | Vulkan | D3D12 | D3D11 | GL/GLES | WebGPU |
|------------|--------|-------|-------|---------|--------|
| Raster and compute | yes | yes | yes | yes | yes |
| Explicit barriers | yes | yes | driver | driver | implementation |
| Multiple queues | device dependent | device dependent | no | no | one queue |
| Query pool | yes | yes | yes | yes | base null |
| Timeline semaphore | when supported | yes | emulated | emulated | base null |
| Ray pipeline and SBT | when supported | when supported | no | no | no |
| Mesh dispatch | when supported | when supported | no-op | no-op | no-op |
| Indirect draw count | when supported | when supported | no-op | no-op | no-op |

Use `IsFeatureSupported` and `QueryLimits()` for runtime decisions. An Android Vulkan 1.3 device may expose ray query without exposing a ray-tracing pipeline.

## Optional advanced features

`GPUProfiler`, `BindlessDescriptorPool`, `SparseTexture`, and `ShadingRateImage` are implemented in `src/Profiler.cpp`, `src/Impls/Vulkan/VKAdvancedResources.cpp`, and `src/Impls/D3D12/D3D12AdvancedResources.cpp`. `Device` exposes factories with `nullptr` defaults, and the Vulkan and D3D12 devices override them. The other backends do not emulate these features.

`InstanceFeature::BindlessDescriptors` remains an instance feature flag. It does not by itself allocate a bindless descriptor pool.

## C API and build integration

`src/CacaoC.cpp` wraps the C++ objects in opaque pointers defined by `include/CacaoC.h`. It does not contain a separate renderer. Every C creation call has a matching destruction call because the wrapper owns a `shared_ptr`.

A new backend is integrated only when its sources are added to CMake, its public `CACAO_BACKEND_*` macro is defined, and a case is added to `Instance::Create`. Metal currently has the third piece in source form but neither of the CMake pieces.

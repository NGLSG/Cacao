# Backend Notes

## Selection

The compiled library determines which values of `BackendType` work:

- `Auto` on Windows resolves to D3D12, Vulkan, D3D11, OpenGL, then WebGPU.
- `Auto` on Android tries Vulkan and falls back to OpenGL ES when initialization fails or no adapter exists.
- `Auto` on Linux resolves to Vulkan, then OpenGL.
- The Apple source order is Metal, then Vulkan, but Metal is not installed by the current CMake build.
- `main.cpp` starts at Vulkan and accepts only Vulkan, D3D12, D3D11, OpenGL, and OpenGL ES names through `CACAO_BACKEND`.
- Desktop demos currently hard-code D3D12.

Requesting a backend that was not compiled raises `Unsupported backend type`.

## Vulkan

The backend is ON by default and requires Vulkan-Hpp at build time. Its runtime path supports a Vulkan 1.1 loader.

- Normal shaders compile to SPIR-V 1.3. `ShaderCreateInfo::Profile` can request SPIR-V 1.4 for ray-query shaders.
- Vulkan 1.1 uses a legacy render pass and binary semaphores. Dynamic rendering and timeline semaphores are enabled only when the selected device supports them.
- Allocation uses VMA.
- Acceleration structures, ray pipelines, shader binding tables, mesh dispatch, and indirect count are capability gated.
- Android tests can force the 1.1 path with the property documented in `tests/android/README.md`.

## Direct3D 12

This backend is ON by default on Windows. It links `d3d12` and `dxgi`, and compiles `third_party/D3D12MA`.

- Shaders compile to DXIL Shader Model 6.6.
- Pipeline layouts become root signatures, with descriptor writes placed in heaps managed by Cacao.
- DXR acceleration structures, ray pipelines, SBTs, timeline fences, query heaps, and the pipeline library are implemented.
- Texture uploads observe D3D12's 256-byte row pitch. `BufferRowLength` receives the aligned width in pixels.
- Shading-rate images require tier 2 VRS. D3D12 fixes the tile size in hardware. Query `GetTileSize()` on the image before choosing tile coordinates. `SetRate` edits the CPU grid, `Upload` stages it, and `SetShadingRateImage` records the copy and transitions the texture to `ResourceState::ShadingRateSource`. Wait for the previous upload to finish before reusing the staging buffer.
- `InstanceFeature::ValidationLayer` enables the D3D12 debug layer.

## Direct3D 11

This backend is ON by default on Windows and links `d3d11`.

- Shaders compile to DXBC Shader Model 5.0.
- Command recording maps to an immediate or deferred D3D11 context, not a native multi-queue command list.
- Resource transitions are mostly implicit.
- DXR, mesh shaders, buffer device addresses, and indirect counts are unavailable.
- A fragment-stage writable storage buffer is rejected when the reported limits disallow it.

## OpenGL 4.5 and OpenGL ES 3.2

Both options default OFF. Desktop GL compiles glad. GLES reuses the OpenGL implementation, defines `CACAO_GLES`, and links `GLESv3` and `EGL`.

- Slang emits GLSL 450 and the GL backend applies its entry and binding fixups.
- Calls are recorded and replayed on the thread that owns the context.
- Barriers map to GL synchronization or are handled by the driver.
- Ray pipelines, mesh shaders, and device addresses are unavailable.
- Android EGL setup requires a real ES 3 configuration. The Android test notes call out an ES 2.0 emulator that fails config selection.

## WebGPU

The option defaults ON, but configuration succeeds only for Windows x64. CMake downloads the prebuilt Dawn package published by Slang and copies the Dawn DLL after the build.

- Ordinary shaders compile to WGSL.
- Adapter, device, buffer, texture, swapchain, bind group, raster pipeline, and compute pipeline paths are implemented.
- Dawn exposes one queue.
- `CreateAccelerationStructure` returns a placeholder whose device address and scratch size are zero. There is no working ray pipeline or SBT.
- Query pools, timeline semaphores, and mesh dispatch retain the base no-op or null behavior.

## Metal

Objective-C++ implementation files and a Slang MSL target exist. The top-level `CMakeLists.txt` has no `CACAO_BACKEND_METAL` option, no Metal source glob, and no Apple framework link. A normal configuration therefore neither defines `CACAO_BACKEND_METAL` nor compiles `src/Impls/Metal`.

## Ray tracing

`demos/cornell_box.cpp` uses a ray-tracing pipeline and shader binding table. It requires a Vulkan or D3D12 device that actually supports those features.

`tests/android_cornell_query.cpp` traces through a compute shader using a Vulkan acceleration structure and `VK_KHR_ray_query`. It does not require `VK_KHR_ray_tracing_pipeline`. A mobile GPU can support one path and not the other.

## Native handles

```cpp
void* native = cmd->GetNativeHandle();
cmd->ExecuteNative([](void* commandBuffer)
{
    // The concrete pointer type belongs to the active backend.
});
```

Native calls bypass Cacao state tracking. Restore pipeline, descriptor, and render-target state before recording more Cacao commands.

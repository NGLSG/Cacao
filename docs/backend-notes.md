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

## Portable raster applications: write the pipeline once

For ordinary raster rendering choose the backend at context creation. Do not change the shader source, descriptor layout, vertex bindings, draw calls or synchronization sequence for different backends:

```cpp
#include <CacaoEasy.h>
// Set windowHandle from your window system; it is a host handle, not a GPU handle.
Cacao::EasyConfig config{};
config.backend = Cacao::BackendType::Vulkan; // change to DirectX12, DirectX11, WebGPU, OpenGL
config.windowHandle = windowHandle;
auto ctx = Cacao::EasyContext::Create(config);
auto pipelineInfo = Cacao::GraphicsPipelineCreateInfo{};
// ... same Slang entries, vertex layout, descriptors, depth and blending ...
pipelineInfo.ColorAttachmentFormats = {ctx->swapchain->GetFormat()};
auto pipeline = ctx->device->CreateGraphicsPipeline(pipelineInfo);
auto cmd = ctx->BeginFrame();
ctx->ClearAndBeginRendering(cmd);
cmd->BindGraphicsPipeline(pipeline);
// bind the same vertex/index buffers and descriptor sets; then Draw/DrawIndexed
ctx->EndRendering(cmd);
ctx->EndFrame(cmd);
```

The complete matching C++/Slang example is `tests/portable_scene.cpp` (common `CreateScene`, `RecordScene`, and `PresentScene` functions) and `tests/portable_scene.slang`. Native calls in the test are only for independent pixel readback. CTest runs the same fixture for each compiled Windows backend.

- Cacao's ordinary clip-space convention is +Y up and depth 0..1; viewport/scissor and CPU texture row zero are top-left in the presentation/image coordinates. Backend viewport/clip control implements the conversion.
- Specify a unique binding number within a descriptor set across resource kinds. A Slang `: register(tN/sN/bN/uN, spaceM)` maps to Cacao set M/binding N. Compilers emit the backend representation (DXBC/DXIL, SPIR-V, WGSL or GLSL); shader and Cacao layout remain the same. Use separate `SampledImage` and `Sampler`; GL combines only the actual shader texture/sampler pairs. For vertex attributes, provide semantic name/index and the common declared location; WebGPU maps the real generated WGSL vertex interface instead of assuming its location numbering matches Vulkan.
- Use `BufferRowLength=0` / `BufferImageHeight=0` for tightly packed ordinary texture data, with offset/explicit row and image heights in the shared transfer region. DX12/WebGPU transparent GPU repacking handles native row alignment where representable; DX11 stages from the actual source buffer and GL uploads via PBO. Transfer source/destination usage is still mandatory.
- Use ordinary uniform buffers, single-sampled RGBA8 textures, D32 depth, indexed or nonindexed triangles, vertex/instance inputs, and ordinary source/destination blend factors. Query real swapchain format/present mode; don't hard-code a native format. GL now exposes actual Cacao backbuffer textures, and WebGPU waits actual completion futures. Use the same acquire/submit/present contract. Call `EasyContext::WaitIdle()` before destroying external frame resources; EasyContext also drains graphics/present queues before its own swapchain is destroyed, rather than assuming the render fence includes later presentation.
- Directly mapped resources or native extensions follow their own capabilities. Query `Adapter::IsFeatureSupported` and `QueryLimits` before requesting optional functionality. This is not a promise that ray tracing, mesh shaders, bindless arrays, push constants, all texture formats, dynamic offsets, custom subresource views, all sampling modes or all GPU limits are common. WebGPU and GL reject native push constants; use a UBO. DX11/GL legacy descriptor restrictions and WebGPU feature limitations still apply. See per-backend notes.

## Presentation and vertex inputs

- DXGI/D3D11 and D3D12: query Factory5's PRESENT_ALLOW_TEARING. Flip-model windowed swapchains are created with ALLOW_TEARING when available. `PresentMode::Immediate` means sync interval 0 and DXGI_PRESENT_ALLOW_TEARING only while windowed and when that creation flag is present. FIFO uses interval 1 and no presentation tearing flag. This does not guarantee a VRR-capable panel or uncapped application frame rate. DXGI is not an implementation of Vulkan Mailbox/FifoRelaxed: unsupported requests fall back to FIFO and `GetPresentMode()` returns the effective mode. Cacao currently recreates swapchains (no public in-place ResizeBuffers); after releasing old images and waiting for GPU, create again, which rechecks the flag. External native ResizeBuffers must retain the original creation flags but is not supported while Cacao owns cached back-buffer wrappers.
- Vulkan and WebGPU: choose from the real surface present-mode set and report the effective mode. Vulkan also enables VK_KHR_surface whenever its platform WSI extension is enabled (including default instance creation), and creates and uses the distinct present queue if required by the compatible surface. Unsupported requests fall back to FIFO. WebGPU uses Dawn's actual capabilities rather than a static mode list.
- OpenGL desktop: apply WGL_EXT_swap_control when available; GLES/Android applies the selected EGL swap interval allowed by its config. FIFO is the conservative fallback. Without a working swap-interval extension, immediate mode cannot be promised. Linux GL window/context integration is not implemented by this source.
- A vertex binding's `Binding` is a native slot (not its position in the declaration vector), `Stride` is in bytes and must be positive, and `InputRate::Instance` advances one stream record per instance. Attributes refer to that slot, with byte offsets and independent shader locations. Current C and C++ interfaces do not represent arbitrary divisors (2, 3, …), zero stride/constant-rate or per-draw data; use shader storage or separate instance data for those patterns.
- D3D12, D3D11, Vulkan, WebGPU and OpenGL validate duplicate locations/slots, missing bindings, invalid formats, out-of-stride attributes and device limits. D3D vertex input formats additionally require actual IA support from the selected device. Cacao's GL/GLES vertex input implementation now uses separate attribute locations and stream slots, integer vs normalized vs float formats and instance divisors. GL desktop supports core base-instance draws; GLES core does not, so a nonzero `firstInstance` is explicitly rejected rather than silently ignored.
- D3D12 no longer maps every topology to a triangle list or every blend to source alpha. MRT write masks, blend factors/ops/constants, sample masks, rasterizer depth bias and shader stage routing are honored. DX11 stream strides and semantics are independent per slot; zero-instance draws are no-ops. D3D12/Vulkan have no portable triangle-fan/patch guarantee across all APIs: D3D12 rejects fans; patch draws require HS/DS. D3D11 rejects triangle fans and unimplemented hull/domain stages; WebGPU rejects fans, patches and non-representable rasterization options. Indexed strip restart width is not represented in the public Cacao pipeline, so D3D12/WebGPU explicit restart is rejected rather than guessed.
- Metal source is **not built by CMake** and is not a shipping backend. Its swapchain has no working drawable lifecycle or window layer attachment; its vertex descriptor can express per-instance stepping, but no actual Metal runtime or presentation parity is claimed.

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
- Cacao accepts tightly packed uncompressed color data; the backend uses direct native footprints when compatible, or GPU-repacks rows for the 256-byte pitch and 512-byte placement rules. The application no longer pads D3D12 transfers.
- Shading-rate images require tier 2 VRS. D3D12 fixes the tile size in hardware. Query `GetTileSize()` on the image before choosing tile coordinates. `SetRate` edits the CPU grid, `Upload` stages it, and `SetShadingRateImage` records the copy and transitions the texture to `ResourceState::ShadingRateSource`. Wait for the previous upload to finish before reusing the staging buffer.
- `InstanceFeature::ValidationLayer` enables the global D3D12 debug layer before creating the first D3D12 device. Late enabling is rejected instead of removing a live device; native texture-view staging descriptors are kept in CPU-only heaps before copying into GPU-visible sets.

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
- Dawn exposes one queue; frame/idle waits are actual completion futures, not no-ops. Optional native BC/f16/subgroup features are queried and requested rather than hard-coded.
- Acceleration structure creation now explicitly rejects the unsupported operation; there is no working ray pipeline or SBT.
- Query pools, timeline semaphores, and mesh dispatch retain the base no-op or null behavior.

## Metal

Other limits identified by the audit: DXGI does not fully expose HDR/color-space swapchain management; desktop GL implements per-target blend factors, masks, operations and constants; logic operations and GLES independent blend are not part of the common path; GLES still uses the desktop GLSL 450 compiler target, so compiling its C++ backend does not prove ES shader execution. Native OpenGL shader instance builtins do not automatically include the base-instance offset. Vulkan ray tracing, mesh and bindless are device features, not instance extensions.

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

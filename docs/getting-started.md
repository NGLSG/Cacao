# Getting Started

Cacao is a C++20 rendering hardware interface. Application code creates an instance, device, resources, and command encoder; CMake selects which backend implementations are compiled into the shared library.

## Requirements

- CMake 4.0 or newer and a C++20 compiler. The project calls `cmake_minimum_required(VERSION 4.0)`.
- GitHub access so CPM can fetch Slang `v2026.5.2`.
- A Vulkan SDK and Vulkan-Hpp for the default Vulkan backend. Set `VULKAN_HEADERS_ROOT` if `vulkan/vulkan.hpp` is not found automatically.
- A Windows SDK for the Windows-default D3D11 and D3D12 backends.
- The WebGPU backend downloads a prebuilt Windows x64 Dawn package. It fails configuration on other platforms.

OpenGL uses the bundled loader in `third_party/glad`; no Python generator step is required.

## Configure and build

```powershell
cmake -S . -B cmake-build-debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --target HelloTriangle
```

Useful options are `CACAO_BACKEND_VULKAN`, `CACAO_BACKEND_D3D12`, `CACAO_BACKEND_D3D11`, `CACAO_BACKEND_OPENGL`, `CACAO_BACKEND_OPENGLES`, and `CACAO_BACKEND_WEBGPU`. D3D defaults are ON only on Windows. OpenGL and OpenGL ES default to OFF. There is no Metal CMake option yet.

The Android smoke target and device commands are documented in [tests/android/README.md](../tests/android/README.md).

## Run the correct executable

Only the `Test` target built from `main.cpp` reads `CACAO_BACKEND`:

```powershell
$env:CACAO_BACKEND = "d3d12"
.\cmake-build-debug\Test.exe
```

Accepted names are `vulkan`, `vk`, `d3d12`, `dx12`, `directx12`, `d3d11`, `dx11`, `directx11`, `opengl`, `gl`, `opengles`, and `gles`. Unrecognized values stay on `Test`'s Vulkan default. The names `metal` and `webgpu` are not parsed by `main.cpp`.

All current desktop demos assign `BackendType::DirectX12` directly. Enabling another backend in CMake does not by itself switch those demos.

## Initialization order

1. Fill `NativeWindowHandle` for the platform window.
2. Create an `Instance`.
3. Enumerate adapters and create a `Surface`.
4. Create a `Device` with the surface as `CompatibleSurface`.
5. Query surface capabilities and create a `Swapchain`.
6. Create a `ShaderCompiler`, shaders, pipeline layout, and pipeline.
7. Create one `Synchronization` object for the number of frames in flight.

`BackendType::Auto` selects the first compiled backend in platform order. On Windows that order is D3D12, Vulkan, D3D11, OpenGL, WebGPU. It does not consult `CACAO_BACKEND`.

## Headers

Include `Cacao.hpp` for the normal C++ API. Include `CacaoEasy.h` separately for `EasyContext`; it is not included by the umbrella header. C callers use `CacaoC.h`.

`EasyContext` creates the instance, first adapter, one graphics queue, swapchain, synchronization, and shader compiler. Its quick pipeline helper does not infer descriptor layouts from shader reflection and does not disable the default depth test.

## A minimal recorded frame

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

For a pipeline without a depth attachment, call `.SetDepthTest(false, false)` as well. The depth state defaults to enabled.

## Verify the build

```powershell
cmake --build cmake-build-debug --target ConformanceTest
ctest --test-dir cmake-build-debug -R ConformanceTest --output-on-failure
```

The conformance executable currently adds only Vulkan to its runtime list. Its result does not certify D3D, OpenGL, GLES, or WebGPU.

## Next reading

- [Tutorial](tutorial.md) for the triangle flow.
- [API reference](api-reference.md) for factories and structs.
- [Architecture](architecture.md) for ownership and backend mapping.
- [Backend notes](backend-notes.md) for feature boundaries.
- [Shader guide](shader-guide.md) for Slang targets and bindings.

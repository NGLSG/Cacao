# Shared Dawn provider for Skia Graphite

Cacao's regular Windows build keeps the original standalone Dawn package when
`CACAO_DAWN_SDK` is empty. The optional shared-provider profile must use the
exact SDK that built the application's Skia Graphite library. Two different Dawn
runtime implementations must **not** exchange opaque `WGPU*` handles.

## Configure
Windows x64, with the actual matching SDK root:
```
cmake -S . -B cmake-build-graphite-provider -G Ninja \
  -DCACAO_DAWN_SDK=<Skia SDK root> -DCACAO_BACKEND_WEBGPU=ON
cmake --build cmake-build-graphite-provider --target Cacao --parallel 1
```
The provider validates both generated and upstream Dawn include roots; it links
`dawn_native.dll.lib`, `dawn_proc.dll.lib`, and `dawn_platform.dll.lib`. Stage
their matching DLLs and Slang next to the executable. Do not also stage
`dawn.dll` or `webgpu_dawn.dll` in this process. Shared-provider CMake exposes
`CACAO_DAWN_PROVIDER_SKIA=1`, `WGPU_SHARED_LIBRARY`, and
`DAWN_NATIVE_SHARED_LIBRARY` to consumers and initializes the shared Dawn
proc table once.

For Android arm64-v8a, use the normal NDK CMake toolchain and set
`CACAO_DAWN_SDK` to the exact Android Skia SDK. The optional
`CACAO_DAWN_RUNTIME_DIR` points to the same original Dawn-revision relinked
libraries. The directory must contain `relink-proof.json` listing
`targets.libdawn_*.so.original.sha256`, `relinked.sha256`, and
`exportsExact: true`; Cacao verifies the original SDK and runtime file SHA256.
APK packaging must also verify actual AArch64 ELF PT_LOAD alignment (16 KiB)
and dynamic dependencies. A relink proof is not a device-rendering guarantee.
The Android provider supports actual `ANativeWindow` and tries Vulkan core,
Vulkan compatibility, then OpenGLES compatibility (only when available).
Set `CACAO_DAWN_BACKEND=vulkan` or `gles` to test one real backend without
silent substitution. Cacao reports unavailable adapters instead of inventing
one. Existing Android Auto priority Vulkan then GLES is unchanged; only a
WebGPU-only Android build selects WebGPU for Auto.

## Interoperation contract
A Cacao-created `WGPUDevice` exposes:
```cpp
auto native = std::dynamic_pointer_cast<Cacao::WGPUDevice>(device);
if (!native || native->GetNativeProcIdentity() !=
               reinterpret_cast<const void*>(&wgpuCreateInstance)) {
    throw std::runtime_error("incompatible Dawn runtime");
}
```
Use `GetNativeInstance()`, `GetHandle()`, and `GetNativeQueue()` for the
matching Skia Graphite DawnBackendContext; obtain the same actual renderable
texture from Cacao's `WGPUTextureImpl::GetNativeTexture()`. These handles are
borrowed; add a native reference for independently owned lifetimes. Keep the
Cacao instance/device/queue/texture alive until Graphite has completed uses.
Graphite records against the shared texture and submits to the same Dawn
queue; ordered subsequent Cacao commands/present must use that queue. Do not
call a second native proc-table initializer with an unrelated runtime.
`GetNativeProviderName()` is diagnostic only; pointer equality is authoritative.

When linking Skia static archives, ensure they do not introduce a second
definition of `dawnProcSetProcs` or `wgpu*` entrypoints. Inspect the final
binary's imports/exports: the actual public WebGPU entrypoints must be resolved
from the same shared `dawn_proc` and native implementation. Do not delete or
modify the upstream Skia SDK's archive to accomplish this; use an independently
derived, verified archive if the original embeds redundant Dawn dispatch
objects.

The normal existing standalone provider remains separately supported. Mixing
provider binaries, unsupported platforms, or foreign opaque handles is not
accepted.

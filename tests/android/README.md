# Android render smoke test

`android_render_smoke.cpp` runs both Cacao backends through the same NativeActivity
window. Vulkan draws a white triangle on red for ten seconds, releases its
swapchain and surface, then GLES draws a white triangle on green for ten
seconds. A `FIRST_FRAME` log alone is insufficient: verify the screen capture
and the final `PASS frames=N` log for each backend.

Build with Android NDK 30, CMake 4+, a Vulkan-Hpp checkout, and host-built
Slang generators. Slang generators must be Windows executables when building
from Windows; target-built Android generators cannot run on the host. For this
workspace, the following command builds the arm64 version:

```powershell
$ndk = 'E:/Android/sdk/ndk/30.0.15729638'
cmake -S . -B cmake-build-android-arm64 -G Ninja `
  -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" `
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-32 `
  -DCMAKE_BUILD_TYPE=Release `
  -DFETCHCONTENT_SOURCE_DIR_SLANG="$PWD/cmake-build-debug/_deps/slang-src" `
  -DSLANG_GENERATORS_PATH="$PWD/cmake-build-release/generators/Release/bin" `
  -DVULKAN_HEADERS_ROOT="$PWD/cmake-build-debug/_deps/vulkan_headers-src" `
  -DCACAO_BACKEND_VULKAN=ON -DCACAO_BACKEND_OPENGLES=ON
cmake --build cmake-build-android-arm64 --target cacao_android_smoke -j 8
./tests/android/run.ps1 -SdkRoot E:/Android/sdk `
  -BuildDir cmake-build-android-arm64 -Abi arm64-v8a `
  -Device 192.168.1.3:35687
```

For an x86_64 emulator, use a separate build directory, set
`-DANDROID_ABI=x86_64`, and pass `-Abi x86_64` to `run.ps1`. The script packages
`libCacao.so`, `libslang-compiler.so`, and the NativeActivity library, signs
the APK with the Android debug key, installs it, and launches it.

Read results with `adb -s <device> logcat -b main -d -s CacaoAndroidSmoke:I`.
Capture the active phase with `adb -s <device> shell screencap -p
/sdcard/cacao.png`, then `adb -s <device> pull /sdcard/cacao.png`. The center
pixel should be white. Outside the triangle, the background should be
approximately `(230, 26, 38)` for Vulkan and `(26, 204, 51)` for GLES.
The triangle's vertical orientation currently differs between Vulkan and GLES.

The `vulkan_probe.cpp` program can distinguish a working Vulkan loader from a
device with an actual Vulkan physical adapter. The x86_64 emulator at
`localhost:16384` reported loader 1.1.0 and zero physical devices, so it
cannot validate Vulkan rendering. The arm64 device at `192.168.1.3:35687`
reported Mali-G720-Immortalis MC12, Vulkan 1.3.247, and passed both backends.

On an emulator without a Vulkan physical device, set
`debug.cacao.test_auto` to `1` before launching the APK to add a third phase.
It must log `AUTO SELECTED GLES` and `AUTO PASS frames=N`; reset the property
to `0` afterward. An explicit Vulkan phase will report `No GPU adapter` on
this emulator, while the GLES phase should render normally.

To exercise the Vulkan 1.1 compatibility path on a newer device, set the test
property before launching the APK:

```powershell
adb -s 192.168.1.3:35687 shell setprop debug.cacao.vk_force_1_1 1
./tests/android/run.ps1 -SdkRoot E:/Android/sdk `
  -BuildDir cmake-build-android-arm64 -Abi arm64-v8a `
  -Device 192.168.1.3:35687
adb -s 192.168.1.3:35687 logcat -b main -d -s CacaoVulkan:I CacaoAndroidSmoke:I
adb -s 192.168.1.3:35687 shell setprop debug.cacao.vk_force_1_1 0
```

The forced run should report `device API 1.1, render path legacy RenderPass,
timeline off`; the normal run should report `device API 1.3, render path dynamic
core`. This verifies both paths on the same GPU. It does not replace a test on
hardware whose physical device actually supports only Vulkan 1.1. Cacao uses
SPIR-V 1.3 for its default Vulkan shaders and resolves newer optional Vulkan
commands at runtime so the Android library can load against a Vulkan 1.1
loader. `BackendType::Auto` selects GLES when Vulkan initialization fails or no
Vulkan 1.1 physical device is available.

An Android 10 (API 29) Google Play x86_64 AVD named `Cacao_API29_VK11` is also
available in this workspace. Launch it with `emulator -avd Cacao_API29_VK11
-gpu host -feature Vulkan,GLDirectMem -no-snapshot`. Build the smoke target in
a separate directory with `-DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-29`,
then run `run.ps1 -BuildDir cmake-build-android-api29-x64 -Abi x86_64 -Device
emulator-5554 -SdkRoot E:/Android/sdk`. Its loader reports Vulkan 1.1, while
the virtual physical GPU reports Vulkan 1.3; Cacao therefore selects the 1.1
legacy RenderPass path without the force flag. On 2026-09-26 the Vulkan phase
passed 308 frames in ten seconds, and a screenshot showed the white triangle
on the red background. This validates the 1.1 loader and render path, but still
does not exercise a physical device limited to 1.1. This particular manually
created AVD reports OpenGL ES 2.0 to applications, so the ES3 smoke phase fails
at `eglChooseConfig`; that is a separate AVD graphics configuration limitation.

This smoke test exercises instance, surface, adapter, device, swapchain,
shader modules, graphics pipelines, command encoding, queue submission, and
presentation. Vulkan compiles its test shader with Slang; GLES uses embedded
GLSL ES shaders.

## Ray tracing capability and Cornell Box

The Windows Cornell Box uses a Vulkan ray tracing pipeline. Android has a
compute path in `android_cornell_query.cpp` that traces the same room with
`VK_KHR_ray_query` and an acceleration structure. It performs path bounces,
area-light shadow sampling, and progressive accumulation. It does not need
`VK_KHR_ray_tracing_pipeline` or a shader binding table.

The phone at `192.168.1.3:35841` has a Mali-G720-Immortalis MC12 with Vulkan
1.3.247, acceleration structures, and ray queries, but no ray tracing pipeline.
The Android 10 AVD has none of these ray tracing features. To run the Cornell
test on a capable device, enable its test property before launching the APK:

```powershell
adb -s 192.168.1.3:35841 shell setprop debug.cacao.cornell_query 1
./tests/android/run.ps1 -SdkRoot E:/Android/sdk `
  -BuildDir cmake-build-android-arm64 -Abi arm64-v8a `
  -Device 192.168.1.3:35841
adb -s 192.168.1.3:35841 logcat -d -s CacaoAndroidRayQuery:I CacaoAndroidCornell:I '*:S'
```

Expect `CacaoAndroidRayQuery PASS hit=1 miss=0`, then
`CacaoAndroidCornell PATH_TRACER_READY`, `FIRST_FRAME`, increasing `SAMPLES`,
and `PASS frames=N`. The path tracer accumulates for 30 seconds and leaves the
last image visible. A portrait phone shows the square room in the center, with
unused space above and below it. Set `debug.cacao.cornell_query` back to `0`
to run the Vulkan and GLES triangle phases again.

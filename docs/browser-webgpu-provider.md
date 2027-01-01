# Cacao browser WebGPU provider

The independent ES module [web/cacao-webgpu.mjs](../web/cacao-webgpu.mjs) owns an actual browser GPUDevice, its default GPUQueue, retained color textures, and a configured GPUCanvasContext. It is a browser-specific integration surface, not a WebAssembly build of Cacao's entire native C++ RHI.

```js
import { createCacaoWebGPU } from './web/cacao-webgpu.mjs';
const provider = await createCacaoWebGPU(document.querySelector('canvas'), {
  width: 640, height: 480,
});
const target = provider.createRenderTarget(640, 480);
// Use provider.device, provider.queue and the real target GPUTexture to render.
// Optional: give these exact JS objects to a Wasm WebGPU import adapter.
provider.present(target); // GPU sampling, not a CPU upload/readback.
// Only diagnostic use:
const rgba = await provider.readPixels(target);
await provider.queue.onSubmittedWorkDone();
provider.destroyTexture(target);
await provider.dispose();
```

- One device/queue dispatch domain. Consumers must import or borrow these exact browser objects; independently created devices and unrelated native Dawn opaque handles are incompatible.
- `createRenderTarget(w,h,{format})` creates a single-sampled two-dimensional RGBA8/BGRA8 UNORM texture with render, sampling, copy-source and copy-destination usage.
- `present(texture)` samples a retained texture into the actual current canvas attachment. `composite(base,overlay,target?)` uses premultiplied source-over in a GPU render pass, either into an owned retained target or the canvas. Both reject feedback and foreign target resources.
- `acquireFrame()` returns the browser's **current** swapchain texture for immediate rendering only. Never retain it across canvas presentation or resize. Use retained targets for UI caches.
- `readPixels(texture)` explicitly performs asynchronous GPU copy/readback, handles 256-byte row alignment and BGRA conversion, and returns packed premultiplied RGBA. It is not part of routine presentation.
- `resize(w,h)` reconfigures the original canvas, invalidates its current attachment and retains explicitly owned textures until callers release them. Draw new appropriately sized targets after resizing.
- Callers must finish external rendering and release borrowed handles before destroying retained textures or calling `dispose()`. Disposal awaits the actual queue, unconfigures the canvas, releases owned textures and destroys the device.
- Browser WebGPU requires a secure context (HTTPS or localhost). Device acquisition, unsupported features, ownership errors and device loss are reported; there is no silent fallback to WebGL or CPU rendering.

Built-in test:

```powershell
# Install Playwright in your own test project and point at its module if needed.
$env:CACAO_PLAYWRIGHT = '<path to playwright>'
$env:CACAO_CHROME = '<path to Chrome executable>'
node tests/webgpu_browser_provider.mjs
```

The browser fixture exercises a real GPU texture, asymmetric alpha/source-over, format conversion, present, resize, ownership, feedback and resource lifetimes. For Skia Graphite Wasm consumers, browser-side import must use the exact compatible WebGPU ABI and retain the underlying JavaScript device/queue and textures. No Skia or CanvasKit binary is included by this module; it supplies the actual WebGPU objects that a compatible renderer can borrow.

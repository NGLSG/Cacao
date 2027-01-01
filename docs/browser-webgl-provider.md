# Cacao browser WebGL2 provider

[web/cacao-webgl.mjs](../web/cacao-webgl.mjs) provides a real WebGL2 context, color textures and framebuffers using the browser's native GPU implementation. This is a browser-specific integration with the same retained-target and premultiplied-composition model as the browser WebGPU provider, not the full native C++ RHI.

```js
import {createCacaoWebGL} from './web/cacao-webgl.mjs';
const provider=createCacaoWebGL(document.querySelector('canvas'),{width:640,height:480});
const target=provider.createRenderTarget(640,480);
const gl=provider.gl;
gl.bindFramebuffer(gl.FRAMEBUFFER,target.framebuffer);
gl.clearColor(0.1,0.2,0.3,1); gl.clear(gl.COLOR_BUFFER_BIT);
provider.present(target);
await provider.wait(); // optional explicit completion
provider.destroyTexture(target);
await provider.dispose();
```

- A retained target contains a WebGLTexture (RGBA8), WebGLFramebuffer and DEPTH24_STENCIL8 renderbuffer, all from the one context. No multisampling is enabled. Borrow these actual objects from the same context, not a second GL context. A renderer that caches GL state must reset its state before subsequent draws after a Cacao operation.
- `present(target)` and `composite(base,overlay,target?)` sample color textures entirely on the GPU; the latter uses premultiplied source-over. Feedback loops, stale and foreign resources are rejected.
- `readPixels(target)` is explicit readback only, returning top-down packed premultiplied RGBA8 (the same convention as Cacao WebGPU). It is never used by ordinary GPU composition/presentation.
- `wait()` waits on a real WebGL2 fence, yielding to the browser event loop; no per-frame blocking wait is imposed. `dispose()` waits before deleting resources, but does not call WEBGL_lose_context or disable future users of the canvas.
- Resize changes the drawing buffer; retained resources stay owned until the caller releases them. The caller must submit a matching new target before presentation. Context lost, missing WebGL2 or allocation errors are surfaced.
- WebGPU and WebGL2 cannot share a single canvas context. The application should choose an available backend before initialization and can explicitly replace a canvas whose GPU context was claimed by an unsuccessful startup attempt. Skia Graphite uses WebGPU; WebGL2 consumers use a compatible renderer such as Skia Ganesh. No CanvasKit or CPU full-frame fallback is required by this module.

Real browser test:

```powershell
$env:CACAO_PLAYWRIGHT = '<path to playwright>'
$env:CACAO_CHROME = '<path to Chrome executable>'
node tests/webgl_browser_provider.mjs
```

The test runs asymmetric composition, actual default-frame presentation, an 8-bit stencil attachment, shared-state perturbation, foreign/stale/feedback rejection, explicit fence, resize and reopening the same canvas. The browser chooses the actual GL implementation; the adapter diagnostic is exposed without pretending all implementations are hardware-backed.

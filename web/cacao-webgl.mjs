// Cacao browser WebGL 2 provider. All retained GPU objects belong to one
// real WebGL2RenderingContext, which may be borrowed by Wasm Skia Ganesh.
// UI painting, composition, and presentation stay on this context. readPixels
// is explicit diagnostic/readback only: not part of the presentation path.
export function createCacaoWebGL(canvas,{width=canvas.width,height=canvas.height,label='Cacao browser WebGL2',powerPreference='high-performance'}={}) {
  if(!canvas || typeof canvas.getContext!=='function')throw TypeError('Cacao: invalid canvas');
  const gl=canvas.getContext('webgl2',{alpha:true,premultipliedAlpha:true,depth:false,stencil:false,antialias:false,preserveDrawingBuffer:false,powerPreference});
  if(!gl)throw Error('Cacao: WebGL2 context unavailable');
  const targets=new Set();
  let alive=true,closing=null,program=null,vao=null,sampler=null;
  const ext=gl.getExtension('WEBGL_debug_renderer_info');
  const adapterInfo=Object.freeze({description:ext?gl.getParameter(ext.UNMASKED_RENDERER_WEBGL):gl.getParameter(gl.RENDERER),vendor:ext?gl.getParameter(ext.UNMASKED_VENDOR_WEBGL):gl.getParameter(gl.VENDOR),version:gl.getParameter(gl.VERSION),device:'',architecture:'',isFallbackAdapter:null});
  const adapter=adapterInfo.description;
  const max=Math.min(gl.getParameter(gl.MAX_TEXTURE_SIZE),gl.getParameter(gl.MAX_RENDERBUFFER_SIZE),...gl.getParameter(gl.MAX_VIEWPORT_DIMS));
  const check=()=>{if(!alive||gl.isContextLost())throw Error('Cacao: WebGL2 provider closed/lost');};
  function extent(w,h){if(!Number.isInteger(w)||!Number.isInteger(h)||w<1||h<1||w>max||h>max)throw RangeError('Cacao: invalid WebGL2 texture extent');}
  const compile=(type,src)=>{const s=gl.createShader(type);if(!s)throw Error('Cacao: WebGL2 shader allocation failed');gl.shaderSource(s,src);gl.compileShader(s);if(!gl.getShaderParameter(s,gl.COMPILE_STATUS)){const log=gl.getShaderInfoLog(s);gl.deleteShader(s);throw Error('Cacao: WebGL2 shader compilation failed: '+log);}return s;};
  const vert=`#version 300 es
out vec2 uv;
void main() { vec2 p=vec2(float((gl_VertexID << 1) & 2),float(gl_VertexID & 2)); uv=p; gl_Position=vec4(p*2.-1.,0.,1.); }`;
  const frag=`#version 300 es
precision highp float;
in vec2 uv;
uniform sampler2D baseTex;
uniform sampler2D overTex;
uniform bool useOverlay;
out vec4 color;
void main(){vec4 b=texture(baseTex,uv); if(useOverlay){vec4 o=texture(overTex,uv);color=o+b*(1.-o.a);}else color=b;}`;
  try {
    let vs=null,fs=null;
    try {vs=compile(gl.VERTEX_SHADER,vert);fs=compile(gl.FRAGMENT_SHADER,frag);
      program=gl.createProgram();if(!program)throw Error('Cacao: WebGL2 program allocation failed');
      gl.attachShader(program,vs);gl.attachShader(program,fs);gl.linkProgram(program);
      if(!gl.getProgramParameter(program,gl.LINK_STATUS))throw Error('Cacao: WebGL2 program link failed: '+gl.getProgramInfoLog(program));
    }finally{if(vs)gl.deleteShader(vs);if(fs)gl.deleteShader(fs);}
    vao=gl.createVertexArray();sampler=gl.createSampler();
    if(!vao||!sampler)throw Error('Cacao: WebGL2 present resource allocation failed');
    for(const p of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])gl.samplerParameteri(sampler,p,gl.NEAREST);
    for(const p of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T])gl.samplerParameteri(sampler,p,gl.CLAMP_TO_EDGE);
    resize(width,height);
  }catch(e){alive=false;if(program)gl.deleteProgram(program);if(vao)gl.deleteVertexArray(vao);if(sampler)gl.deleteSampler(sampler);throw e;}
  const locations={base:gl.getUniformLocation(program,'baseTex'),over:gl.getUniformLocation(program,'overTex'),mode:gl.getUniformLocation(program,'useOverlay')};
  function resize(w,h){check();extent(w,h);canvas.width=w;canvas.height=h;if(gl.drawingBufferWidth!==w||gl.drawingBufferHeight!==h)throw Error('Cacao: WebGL2 drawing buffer extent unavailable');}
  function createRenderTarget(w,h,{format='rgba8unorm',label='Cacao retained WebGL2 target'}={}){
    check();extent(w,h);if(format!=='rgba8unorm')throw RangeError('Cacao: unsupported WebGL2 color format '+format);
    const texture=gl.createTexture(),framebuffer=gl.createFramebuffer(),depthStencil=gl.createRenderbuffer();
    try {
      if(!texture||!framebuffer||!depthStencil)throw Error('Cacao: WebGL2 target allocation failed');
      gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,texture);
      gl.texStorage2D(gl.TEXTURE_2D,1,gl.RGBA8,w,h);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
      gl.bindRenderbuffer(gl.RENDERBUFFER,depthStencil);
      gl.renderbufferStorage(gl.RENDERBUFFER,gl.DEPTH24_STENCIL8,w,h);
      gl.bindFramebuffer(gl.FRAMEBUFFER,framebuffer);
      gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,texture,0);
      gl.framebufferRenderbuffer(gl.FRAMEBUFFER,gl.DEPTH_STENCIL_ATTACHMENT,gl.RENDERBUFFER,depthStencil);
      const status=gl.checkFramebufferStatus(gl.FRAMEBUFFER);
      if(status!==gl.FRAMEBUFFER_COMPLETE)throw Error('Cacao: incomplete WebGL2 framebuffer '+status);
      gl.drawBuffers([gl.COLOR_ATTACHMENT0]);gl.readBuffer(gl.COLOR_ATTACHMENT0);
      clearState();
      gl.clearColor(0,0,0,0);gl.clearDepth(1);gl.clearStencil(0);gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT|gl.STENCIL_BUFFER_BIT);
      const target=Object.freeze({texture,framebuffer,depthStencil,width:w,height:h,format,label});targets.add(target);return target;
    }catch(e){if(texture)gl.deleteTexture(texture);if(framebuffer)gl.deleteFramebuffer(framebuffer);if(depthStencil)gl.deleteRenderbuffer(depthStencil);throw e;}
    finally{gl.bindTexture(gl.TEXTURE_2D,null);gl.bindRenderbuffer(gl.RENDERBUFFER,null);gl.bindFramebuffer(gl.FRAMEBUFFER,null);}
  }
  function ownsTexture(t){return targets.has(t);}
  function requireTexture(t){check();if(!ownsTexture(t))throw Error('Cacao: foreign or stale WebGL2 target');return t;}
  function deleteTarget(t){targets.delete(t);gl.deleteFramebuffer(t.framebuffer);gl.deleteRenderbuffer(t.depthStencil);gl.deleteTexture(t.texture);}
  function destroyTexture(t){requireTexture(t);deleteTarget(t);}
  // Other real clients (e.g. Skia and a renderer) borrow this GL context.
  // The submit path always explicitly establishes every raster state it uses.
  function clearState(){gl.disable(gl.SCISSOR_TEST);gl.colorMask(true,true,true,true);gl.depthMask(true);gl.stencilMask(0xff);}
  function draw(base,over,target,composite){
    requireTexture(base);requireTexture(over);if(target!==null){requireTexture(target);if(target===base||target===over)throw Error('Cacao: WebGL2 render feedback loop');}
    gl.bindFramebuffer(gl.FRAMEBUFFER,target?.framebuffer||null);gl.drawBuffers([target?gl.COLOR_ATTACHMENT0:gl.BACK]);
    gl.viewport(0,0,target?.width||canvas.width,target?.height||canvas.height);
    clearState();for(const state of [gl.DEPTH_TEST,gl.STENCIL_TEST,gl.CULL_FACE,gl.BLEND,gl.RASTERIZER_DISCARD,gl.DITHER,gl.POLYGON_OFFSET_FILL,gl.SAMPLE_ALPHA_TO_COVERAGE,gl.SAMPLE_COVERAGE])gl.disable(state);
    gl.bindVertexArray(vao);gl.useProgram(program);
    gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,base.texture);gl.bindSampler(0,sampler);gl.uniform1i(locations.base,0);
    gl.activeTexture(gl.TEXTURE1);gl.bindTexture(gl.TEXTURE_2D,over.texture);gl.bindSampler(1,sampler);gl.uniform1i(locations.over,1);
    gl.uniform1i(locations.mode,composite?1:0);gl.drawArrays(gl.TRIANGLES,0,3);
    gl.bindTexture(gl.TEXTURE_2D,null);gl.bindSampler(1,null);gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,null);gl.bindSampler(0,null);
    gl.bindVertexArray(null);gl.useProgram(null);gl.bindFramebuffer(gl.FRAMEBUFFER,null);
  }
  function present(texture){draw(texture,texture,null,false);}
  function composite(base,over,target=null){draw(base,over,target,true);}
  async function wait(){
    check();const sync=gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE,0);if(!sync)throw Error('Cacao: WebGL2 GPU fence unavailable');
    try{
      gl.flush();const deadline=performance.now()+15000;
      while(true){check();const state=gl.clientWaitSync(sync,0,0);if(state===gl.ALREADY_SIGNALED||state===gl.CONDITION_SATISFIED)return;if(state!==gl.TIMEOUT_EXPIRED)throw Error('Cacao: WebGL2 GPU wait failed');if(performance.now()>deadline)throw Error('Cacao: WebGL2 GPU wait timed out');await new Promise(resolve=>setTimeout(resolve,0));}
    }finally{gl.deleteSync(sync);}
  }
  async function readPixels(t){
    requireTexture(t);
    // WebGL reads bottom-up; expose the same top-down premultiplied RGBA8
    // convention as Cacao WebGPU. Finish/readback is explicit only.
    const w=t.width,h=t.height,raw=new Uint8Array(w*h*4),rgba=new Uint8Array(raw.length);
    gl.bindFramebuffer(gl.READ_FRAMEBUFFER,t.framebuffer);gl.readBuffer(gl.COLOR_ATTACHMENT0);
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER,null);gl.pixelStorei(gl.PACK_ALIGNMENT,1);
    gl.pixelStorei(gl.PACK_ROW_LENGTH,0);gl.pixelStorei(gl.PACK_SKIP_PIXELS,0);gl.pixelStorei(gl.PACK_SKIP_ROWS,0);
    try{gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,raw);}finally{gl.bindFramebuffer(gl.READ_FRAMEBUFFER,null);}
    for(let i=0;i<h;i++)rgba.set(raw.subarray((h-1-i)*w*4,(h-i)*w*4),i*w*4);
    return rgba;
  }
  function dispose(){
    if(closing)return closing;
    if(!alive)return Promise.resolve();
    closing=(async()=>{try{if(!gl.isContextLost())await wait();}finally{alive=false;for(const t of [...targets])deleteTarget(t);gl.deleteSampler(sampler);gl.deleteVertexArray(vao);gl.deleteProgram(program);}})();
    return closing;
  }
  return Object.freeze({backend:'webgl2',gl,context:gl,adapter,adapterInfo,format:'rgba8unorm',createRenderTarget,destroyTexture,ownsTexture,present,composite,readPixels,resize,wait,dispose});
}

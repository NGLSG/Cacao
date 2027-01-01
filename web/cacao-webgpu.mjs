// Cacao browser WebGPU provider. The GPU device and its queue are the only
// dispatch domain. Consumers (including native Wasm Skia) borrow actual JS
// WebGPU objects, never handles from a different WebGPU implementation.
export async function createCacaoDevice({label='Cacao browser WebGPU',powerPreference='high-performance',requiredFeatures=[],requiredLimits={}}={}) {
  if(!globalThis.navigator?.gpu) throw Error('Cacao: WebGPU unavailable (secure context required)');
  const adapter=await navigator.gpu.requestAdapter({powerPreference});
  if(!adapter) throw Error('Cacao: no WebGPU adapter');
  for(const feature of requiredFeatures) if(!adapter.features.has(feature)) throw Error('Cacao: missing GPU feature '+feature);
  const device=await adapter.requestDevice({label,requiredFeatures,requiredLimits});
  return {adapter,device,queue:device.queue};
}
const shader=`
@group(0) @binding(0) var base: texture_2d<f32>;
@group(0) @binding(1) var over: texture_2d<f32>;
@group(0) @binding(2) var smp: sampler;
struct VOut { @builtin(position) pos: vec4f, @location(0) uv: vec2f };
@vertex fn vs(@builtin(vertex_index) i:u32)->VOut{
  let p=array<vec2f,3>(vec2f(-1.,-1.),vec2f(3.,-1.),vec2f(-1.,3.))[i];
  return VOut(vec4f(p,0.,1.),vec2f((p.x+1.)*.5,(1.-p.y)*.5));
}
@fragment fn copy(v:VOut)->@location(0) vec4f {return textureSample(base,smp,v.uv);}
@fragment fn composite(v:VOut)->@location(0) vec4f {
  let b=textureSample(base,smp,v.uv);let o=textureSample(over,smp,v.uv);
  return o+b*(1.-o.a);
}
`;
export async function createCacaoWebGPU(canvas,{width=canvas.width,height=canvas.height,label='Cacao browser WebGPU',format=navigator.gpu?.getPreferredCanvasFormat(),alphaMode='premultiplied',...deviceOptions}={}) {
  const {adapter,device,queue}=await createCacaoDevice({label,...deviceOptions});
  const context=canvas.getContext('webgpu');
  if(!context){device.destroy();throw Error('Cacao: GPUCanvasContext unavailable');}
  const textures=new Set(), pipelines=new Map();
  let alive=true,lost=null,currentFrame=null;
  device.lost.then(info=>{lost=info;});
  const check=()=>{if(!alive||lost)throw Error('Cacao: GPU provider closed/lost '+(lost?.message||''));};
  function extent(w,h){if(!Number.isInteger(w)||!Number.isInteger(h)||w<1||h<1||w>device.limits.maxTextureDimension2D||h>device.limits.maxTextureDimension2D)throw RangeError('Cacao: invalid texture extent');}
  function targetFormat(f){if(f!=='rgba8unorm'&&f!=='bgra8unorm')throw RangeError('Cacao: unsupported color format '+f);}
  function resize(w,h){check();extent(w,h);currentFrame=null;canvas.width=w;canvas.height=h;context.configure({device,format,alphaMode,usage:GPUTextureUsage.RENDER_ATTACHMENT|GPUTextureUsage.COPY_SRC});}
  try{targetFormat(format);resize(width,height);}catch(e){alive=false;device.destroy();throw e;}
  function createRenderTarget(w,h,{format='rgba8unorm',label='Cacao retained render target'}={}){
    check();extent(w,h);targetFormat(format);
    const texture=device.createTexture({label,size:[w,h,1],format,usage:GPUTextureUsage.RENDER_ATTACHMENT|GPUTextureUsage.TEXTURE_BINDING|GPUTextureUsage.COPY_SRC|GPUTextureUsage.COPY_DST});
    textures.add(texture);return texture;
  }
  function ownsTexture(t){return !!t&&(textures.has(t)||t===currentFrame);}
  function requireTexture(t){check();if(!ownsTexture(t))throw Error('Cacao: foreign texture');return t;}
  function destroyTexture(t){check();if(!textures.delete(t))throw Error('Cacao: not an owned retained texture');t.destroy();}
  function acquireFrame(){check();const t=context.getCurrentTexture();currentFrame=t;return t;}
  const module=device.createShaderModule({label:'Cacao texture presentation',code:shader});
  const sampler=device.createSampler({minFilter:'nearest',magFilter:'nearest'});
  const layout=device.createBindGroupLayout({entries:[{binding:0,visibility:GPUShaderStage.FRAGMENT,texture:{}},{binding:1,visibility:GPUShaderStage.FRAGMENT,texture:{}},{binding:2,visibility:GPUShaderStage.FRAGMENT,sampler:{}}]});
  function draw(base,overlay,target,mode){
    requireTexture(base);requireTexture(overlay);requireTexture(target);
    if(base===target||overlay===target)throw Error('Cacao: render feedback loop');
    const key=target.format+'/'+mode;
    if(!pipelines.has(key))pipelines.set(key,device.createRenderPipeline({label:'Cacao '+key,layout:device.createPipelineLayout({bindGroupLayouts:[layout]}),vertex:{module,entryPoint:'vs'},fragment:{module,entryPoint:mode,targets:[{format:target.format}]},primitive:{topology:'triangle-list'}}));
    const bg=device.createBindGroup({layout,entries:[{binding:0,resource:base.createView()},{binding:1,resource:overlay.createView()},{binding:2,resource:sampler}]});
    const enc=device.createCommandEncoder({label:'Cacao present'});
    const pass=enc.beginRenderPass({colorAttachments:[{view:target.createView(),loadOp:'clear',storeOp:'store',clearValue:{r:0,g:0,b:0,a:0}}]});
    pass.setPipeline(pipelines.get(key));pass.setBindGroup(0,bg);pass.draw(3);pass.end();queue.submit([enc.finish()]);
  }
  function present(texture){draw(texture,texture,acquireFrame(),'copy');}
  function composite(base,overlay,target=null){draw(base,overlay,target||acquireFrame(),'composite');}
  async function readPixels(texture){
    requireTexture(texture);const w=texture.width,h=texture.height;
    const pitch=Math.ceil(w*4/256)*256,buffer=device.createBuffer({size:pitch*h,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
    try{const enc=device.createCommandEncoder();enc.copyTextureToBuffer({texture},{buffer,bytesPerRow:pitch,rowsPerImage:h},[w,h,1]);queue.submit([enc.finish()]);await buffer.mapAsync(GPUMapMode.READ);
      const source=new Uint8Array(buffer.getMappedRange()),rgba=new Uint8Array(w*h*4);
      for(let y=0;y<h;y++){rgba.set(source.subarray(y*pitch,y*pitch+w*4),y*w*4);}
      if(texture.format==='bgra8unorm')for(let i=0;i<rgba.length;i+=4){const r=rgba[i];rgba[i]=rgba[i+2];rgba[i+2]=r;}
      buffer.unmap();return rgba;
    }finally{buffer.destroy();}
  }
  async function dispose(){if(!alive)return;alive=false;try{await queue.onSubmittedWorkDone();}finally{for(const texture of textures)texture.destroy();textures.clear();currentFrame=null;context.unconfigure();device.destroy();}}
  return Object.freeze({adapter,device,queue,format,context,createRenderTarget,destroyTexture,ownsTexture,acquireFrame,present,composite,readPixels,resize,dispose});
}

import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {readFileSync} from 'node:fs';
import {createRequire} from 'node:module';
const {chromium}=createRequire(import.meta.url)(process.env.CACAO_PLAYWRIGHT||'playwright');
const server=createServer((req,res)=>{
  if(req.url==='/'){res.setHeader('Content-Type','text/html');res.end('<canvas id="c" width="67" height="35"></canvas>');}
  else if(req.url==='/cacao-webgl.mjs'){res.setHeader('Content-Type','text/javascript');res.end(readFileSync(new URL('../web/cacao-webgl.mjs',import.meta.url)));}
  else if(req.url==='/favicon.ico'){res.statusCode=204;res.end();}else{res.statusCode=404;res.end();}
});
await new Promise(r=>server.listen(0,'127.0.0.1',r));
const browser=await chromium.launch({headless:true,executablePath:process.env.CACAO_CHROME,args:['--disable-background-networking','--use-angle=d3d11','--ignore-gpu-blocklist']});
try {
 const page=await browser.newPage();const errors=[];
 page.on('pageerror',e=>errors.push(String(e)));page.on('console',e=>{if(e.type()==='error')errors.push(e.text());});
 await page.goto('http://127.0.0.1:'+server.address().port);
 const result=await page.evaluate(async()=>{
  const {createCacaoWebGL}=await import('/cacao-webgl.mjs'),canvas=document.querySelector('canvas');
  const p=createCacaoWebGL(canvas,{width:67,height:35}),g=p.gl;
  const a=p.createRenderTarget(67,35),b=p.createRenderTarget(67,35),out=p.createRenderTarget(67,35);
  const identity=g===canvas.getContext('webgl2')&&p.context===g;
  g.bindFramebuffer(g.FRAMEBUFFER,a.framebuffer);
  const stencilBits=g.getParameter(g.STENCIL_BITS),samples=g.getParameter(g.SAMPLES);
  g.clearColor(0,0,1,1);g.clear(g.COLOR_BUFFER_BIT);
  g.enable(g.SCISSOR_TEST);g.scissor(0,35-17,67,17);g.clearColor(1,0,0,1);g.clear(g.COLOR_BUFFER_BIT);
  g.bindFramebuffer(g.FRAMEBUFFER,b.framebuffer);
  g.scissor(0,0,32,35);g.clearColor(0,128/255,0,128/255);g.clear(g.COLOR_BUFFER_BIT);
  // Deliberately perturb shared state before provider submits:
  g.enable(g.BLEND);g.enable(g.DEPTH_TEST);g.enable(g.CULL_FACE);g.colorMask(false,false,false,false);
  p.composite(a,b,out);const read=await p.readPixels(out);
  let wrong=0,max=0;
  for(let y=0;y<35;y++)for(let x=0;x<67;x++){
   const i=(y*67+x)*4,e=x<32?(y<17?[127,128,0,255]:[0,128,127,255]):(y<17?[255,0,0,255]:[0,0,255,255]);
   for(let c=0;c<4;c++){const d=Math.abs(e[c]-read[i+c]);if(d)wrong++;max=Math.max(max,d);}
  }
  p.present(out);
  g.bindFramebuffer(g.READ_FRAMEBUFFER,null);const screen=new Uint8Array(read.length);g.readPixels(0,0,67,35,g.RGBA,g.UNSIGNED_BYTE,screen);
  let presentDiff=0;for(let y=0;y<35;y++)for(let x=0;x<67*4;x++)if(read[y*67*4+x]!==screen[(34-y)*67*4+x])presentDiff++;
  let foreignRejected=false,feedbackRejected=false,staleRejected=false;
  try{p.present({...a})}catch{foreignRejected=true;}
  try{p.composite(a,b,a)}catch{feedbackRejected=true;}
  p.destroyTexture(a);try{p.present(a)}catch{staleRejected=true;}
  p.resize(19,23);const r=p.createRenderTarget(19,23);
  g.bindFramebuffer(g.FRAMEBUFFER,r.framebuffer);g.clearColor(1,0,1,1);g.clear(g.COLOR_BUFFER_BIT);p.present(r);
  const resizeRead=await p.readPixels(r);let resizeWrong=0;for(let i=0;i<resizeRead.length;i+=4)if(resizeRead.slice(i,i+4).join()!=='255,0,255,255')resizeWrong++;
  await p.wait();const glError=g.getError();await p.dispose();
  let disposedRejected=false;try{p.present(out)}catch{disposedRejected=true;}
  const q=createCacaoWebGL(canvas,{width:19,height:23});const sameCanvas=q.gl===g;const rt=q.createRenderTarget(19,23);g.bindFramebuffer(g.FRAMEBUFFER,rt.framebuffer);g.clearColor(0,1,0,1);g.clear(g.COLOR_BUFFER_BIT);q.present(rt);const reopened=await q.readPixels(rt);await q.dispose();
  return {width:67,height:35,channels:read.length,wrong,max,presentDiff,resizeWrong,foreignRejected,feedbackRejected,staleRejected,disposedRejected,identity,sameCanvas,stencilBits,samples,glError,reopened:Array.from(reopened.slice(0,4)),adapter:p.adapterInfo};
 });
 for(const k of ['wrong','presentDiff','resizeWrong','glError'])assert.equal(result[k],0,k);
 for(const k of ['foreignRejected','feedbackRejected','staleRejected','disposedRejected','identity','sameCanvas'])assert.equal(result[k],true,k);
 assert.equal(result.stencilBits,8);assert.equal(result.samples,0);assert.deepEqual(result.reopened,[0,255,0,255]);assert.deepEqual(errors,[]);
 console.log(JSON.stringify({result,pageErrors:errors},null,2));
}finally{await browser.close();await new Promise(r=>server.close(r));}

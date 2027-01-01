import assert from 'node:assert/strict';
import {createServer} from 'node:http';
import {readFileSync} from 'node:fs';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
const require=createRequire(import.meta.url);
const {chromium}=require(process.env.CACAO_PLAYWRIGHT||'playwright');
const source=fileURLToPath(new URL('../web/cacao-webgpu.mjs',import.meta.url));
const server=createServer((req,res)=>{
  if(req.url==='/'){res.setHeader('Content-Type','text/html');res.end('<canvas id="c" width="67" height="35"></canvas>');}
  else if(req.url==='/cacao-webgpu.mjs'){res.setHeader('Content-Type','text/javascript');res.end(readFileSync(source));}
  else if(req.url==='/favicon.ico'){res.statusCode=204;res.end();}else{res.statusCode=404;res.end();}
});
await new Promise(r=>server.listen(0,'127.0.0.1',r));
const browser=await chromium.launch({headless:true,executablePath:process.env.CACAO_CHROME,args:['--disable-background-networking','--enable-unsafe-webgpu','--use-angle=d3d11']});
try{
  const page=await browser.newPage();
  const errors=[];page.on('pageerror',e=>errors.push(String(e)));page.on('console',e=>{if(e.type()==='error'&&!e.text().includes('favicon'))errors.push(e.text())});
  await page.goto('http://127.0.0.1:'+server.address().port);
  const result=await page.evaluate(async()=>{
    const {createCacaoWebGPU}=await import('/cacao-webgpu.mjs');
    const p=await createCacaoWebGPU(document.querySelector('canvas'),{width:67,height:35});
    const err=[];p.device.addEventListener('uncapturederror',e=>err.push(e.error.message));
    const base=p.createRenderTarget(67,35),over=p.createRenderTarget(67,35),out=p.createRenderTarget(67,35,{format:'bgra8unorm'});
    // Write an asymmetric pattern via the same Cacao queue. This is only an
    // independent provider test fixture (not the Graphite UI render path).
    const bytes=new Uint8Array(67*35*4),alpha=new Uint8Array(bytes.length);
    for(let y=0;y<35;y++)for(let x=0;x<67;x++){
      const i=(y*67+x)*4;bytes.set(y<17?[255,0,0,255]:[0,0,255,255],i);
      alpha.set(x<32?[0,128,0,128]:[0,0,0,0],i);
    }
    p.queue.writeTexture({texture:base},bytes,{bytesPerRow:67*4,rowsPerImage:35},[67,35,1]);
    p.queue.writeTexture({texture:over},alpha,{bytesPerRow:67*4,rowsPerImage:35},[67,35,1]);
    p.composite(base,over,out);
    const read=await p.readPixels(out);
    let wrong=0,max=0;
    for(let y=0;y<35;y++)for(let x=0;x<67;x++){
      const i=(y*67+x)*4,expected=x<32?(y<17?[127,128,0,255]:[0,128,127,255]):(y<17?[255,0,0,255]:[0,0,255,255]);
      for(let c=0;c<4;c++){const d=Math.abs(expected[c]-read[i+c]);max=Math.max(max,d);if(d>1)wrong++;}
    }
    p.present(out);
    const frame=p.acquireFrame(),presented=await p.readPixels(frame);
    let presentDiff=0;for(let i=0;i<read.length;i++)if(read[i]!==presented[i])presentDiff++;
    const alien=p.device.createTexture({size:[67,35],format:'rgba8unorm',usage:GPUTextureUsage.TEXTURE_BINDING});
    let foreignRejected=false,feedbackRejected=false;try{p.present(alien)}catch{foreignRejected=true}try{p.composite(base,over,base)}catch{feedbackRejected=true}
    alien.destroy();p.destroyTexture(base);let staleRejected=false;try{p.present(base)}catch{staleRejected=true}
    p.resize(19,23);const resized=p.createRenderTarget(19,23);
    const e=p.device.createCommandEncoder();const pass=e.beginRenderPass({colorAttachments:[{view:resized.createView(),loadOp:'clear',storeOp:'store',clearValue:{r:1,g:0,b:1,a:1}}]});pass.end();p.queue.submit([e.finish()]);p.present(resized);
    const resizedRead=await p.readPixels(p.acquireFrame());let resizeWrong=0;for(let i=0;i<resizedRead.length;i+=4)if(resizedRead[i]!==255||resizedRead[i+1]!==0||resizedRead[i+2]!==255||resizedRead[i+3]!==255)resizeWrong++;
    const identity=p.queue===p.device.queue,adapter={vendor:p.adapter.info.vendor,architecture:p.adapter.info.architecture,device:p.adapter.info.device,description:p.adapter.info.description,isFallbackAdapter:p.adapter.info.isFallbackAdapter},sameOwner=p.ownsTexture(over);
    await p.dispose();let disposedRejected=false;try{p.present(out)}catch{disposedRejected=true}
    return {width:67,height:35,channels:read.length,wrong,max,presentDiff,resizeWrong,foreignRejected,feedbackRejected,staleRejected,disposedRejected,identity,sameOwner,adapter,errors:err};
  });
  assert.equal(result.wrong,0);assert.equal(result.presentDiff,0);assert.equal(result.resizeWrong,0);
  for(const k of ['foreignRejected','feedbackRejected','staleRejected','disposedRejected','identity','sameOwner'])assert.equal(result[k],true,k);
  assert.deepEqual(result.errors,[]);assert.deepEqual(errors,[]);
  console.log(JSON.stringify({result,pageErrors:errors},null,2));
}finally{await browser.close();await new Promise(r=>server.close(r));}

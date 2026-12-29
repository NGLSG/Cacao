#include "Cacao.hpp"
#include "CacaoEasy.h"
#include "CacaoC.h"
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string_view>
#ifdef _WIN32
#include <windows.h>
#endif
#if CACAO_BACKEND_D3D11
#include "Impls/D3D11/D3D11Device.h"
#include "Impls/D3D11/D3D11Swapchain.h"
#include "Impls/D3D11/D3D11Texture.h"
#endif
#if CACAO_BACKEND_D3D12
#include "Impls/D3D12/D3D12Swapchain.h"
#include "Impls/D3D12/D3D12Device.h"
#include <d3d12sdklayers.h>
#include "Impls/D3D12/D3D12Texture.h"
#endif
#if CACAO_BACKEND_VULKAN
#include "Impls/Vulkan/VKInstance.h"
#include "Impls/Vulkan/VKAdapter.h"
#include "Impls/Vulkan/VKSurface.h"
#include "Impls/Vulkan/VKBuffer.h"
#include "Impls/Vulkan/VKTexture.h"
#endif
#if CACAO_BACKEND_WEBGPU
#include "Impls/WebGPU/WGPUDevice.h"
#include "Impls/WebGPU/WGPUTexture.h"
#endif
#if CACAO_GL
#include "Impls/OpenGL/GLCommon.h"
#endif
#if defined(_WIN32) && (CACAO_BACKEND_D3D11 || CACAO_BACKEND_D3D12)
#include "../src/Impls/DXGIPresentation.h"
#endif

using namespace Cacao;
constexpr uint32_t W = 64, H = 64, Row = 256;
using Pixels = std::array<unsigned char, Row * H>;
static void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

#ifdef _WIN32
using HiddenWindow = std::unique_ptr<std::remove_pointer_t<HWND>, decltype(&DestroyWindow)>;
static HiddenWindow MakeWindow()
{
    HiddenWindow win(CreateWindowExW(0, L"STATIC", L"Cacao backend regression", WS_POPUP,
        0, 0, W, H, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr), DestroyWindow);
    Check(win != nullptr, "Could not create hidden test HWND");
    return win;
}
#endif

static Ref<Buffer> DataBuffer(const Ref<Device>& device, const void* data, size_t bytes, BufferUsageFlags usage)
{
    BufferCreateInfo info{};
    info.Size = bytes;
    info.Usage = usage;
    auto buffer = device->CreateBuffer(info);
    Check(buffer != nullptr, "buffer creation failed");
    auto dst = buffer->Map();
    Check(dst != nullptr, "buffer map failed");
    std::memcpy(dst, data, bytes);
    buffer->Flush();
    buffer->Unmap();
    return buffer;
}


// All drawing and resource code is portable. Only the readback oracle below knows about native APIs.
struct Vertex { float x,y,u,v; };
struct InstanceData { float ox,oy,sx,sy,z,r,g,b,a; };
constexpr Vertex quad[] = {
    {-1,-1,0,1},{1,-1,1,1},{1,1,1,0}, {-1,-1,0,1},{1,1,1,0},{-1,1,0,0}
};
constexpr InstanceData instances[] = {
    {0,0,1,1,0.6f,1,1,1,1},
    {-0.50f,0.30f,0.27f,0.27f,0.2f,1,0.5f,1,0.50f},
    {0.35f,-0.35f,0.30f,0.25f,0.3f,0.5f,1,1,0.50f},
    {0,0,1,1,0.9f,1,0,1,1}
};
struct Scene {
    Ref<Buffer> vertices, instanceData, globals, uploadA, uploadB;
    Ref<Texture> texA, texB, color, depth;
    Ref<DescriptorSet> descriptors;
    Ref<DescriptorPool> pool;
    Ref<GraphicsPipeline> opaque, alpha;
    std::array<Ref<Sampler>,2> samplers;
};
static std::array<unsigned char,64> TextureBytes(bool second)
{
    std::array<unsigned char,64> bytes{};
    bytes[0]=255; bytes[1]=17; bytes[2]=223; bytes[3]=191; // not image pixels
    for(unsigned y=0;y<5;++y) for(unsigned x=0;x<3;++x) {
        auto* p=&bytes[4+(y*3+x)*4];
        p[0]=static_cast<unsigned char>(second?160-20*x-7*y:30+50*x+10*y);
        p[1]=static_cast<unsigned char>(second?20+60*x+5*y:25+12*x+40*y);
        p[2]=static_cast<unsigned char>(second?30+15*x+40*y:210-20*x-17*y);
        p[3]=255;
    }
    return bytes;
}
#if CACAO_BACKEND_D3D12
struct DxDebugLog {
    Microsoft::WRL::ComPtr<ID3D12InfoQueue1> queue;
    DWORD cookie=0;bool active=false;std::atomic<uint32_t> errors{0};
    static void CALLBACK Log(D3D12_MESSAGE_CATEGORY,D3D12_MESSAGE_SEVERITY severity,D3D12_MESSAGE_ID id,LPCSTR message,void* user){
        if(severity<=D3D12_MESSAGE_SEVERITY_ERROR)static_cast<DxDebugLog*>(user)->errors.fetch_add(1);
        if(severity<=D3D12_MESSAGE_SEVERITY_WARNING){
            std::fprintf(stderr,"D3D12 native debug severity=%d id=%d: %s\n",static_cast<int>(severity),static_cast<int>(id),message);
            std::fflush(stderr);
        }
    }
    explicit DxDebugLog(const Ref<Device>& device){
        if(std::dynamic_pointer_cast<D3D12Device>(device)){
            TextureCreateInfo probeInfo{};probeInfo.Width=probeInfo.Height=1;
            probeInfo.Format=Format::RGBA8_UNORM;probeInfo.Usage=TextureUsageFlags::ColorAttachment;
            auto probe=std::dynamic_pointer_cast<D3D12Texture>(device->CreateTexture(probeInfo));
            Microsoft::WRL::ComPtr<ID3D12Device> native;
            if(probe&&SUCCEEDED(probe->GetHandle()->GetDevice(IID_PPV_ARGS(&native)))&&
                SUCCEEDED(native->QueryInterface(IID_PPV_ARGS(&queue)))){
                active=SUCCEEDED(queue->RegisterMessageCallback(Log,D3D12_MESSAGE_CALLBACK_FLAG_NONE,this,&cookie));
                std::cerr<<"D3D12 test debug callback="<<active<<'\n';
            }
        }
    }
    void Verify() const {if(active)Check(errors.load()==0,"D3D12 native debug reported errors");}
    ~DxDebugLog(){if(active)queue->UnregisterMessageCallback(cookie);}
};
#endif
static Scene CreateScene(const Ref<Device>& device,const Ref<ShaderCompiler>& compiler,const char* shaderPath,Format renderFormat=Format::RGBA8_UNORM,bool createColor=true)
{
    Scene s;
    s.vertices=DataBuffer(device,quad,sizeof(quad),BufferUsageFlags::VertexBuffer);
    s.instanceData=DataBuffer(device,instances,sizeof(instances),BufferUsageFlags::VertexBuffer);
    const float tint[]={1,0.75f,0.50f,1};
    s.globals=DataBuffer(device,tint,sizeof(tint),BufferUsageFlags::UniformBuffer);
    auto a=TextureBytes(false),b=TextureBytes(true);
    s.uploadA=DataBuffer(device,a.data(),a.size(),BufferUsageFlags::TransferSrc);
    s.uploadB=DataBuffer(device,b.data(),b.size(),BufferUsageFlags::TransferSrc);
    TextureCreateInfo ti{};
    ti.Width=3;ti.Height=5;ti.Format=Format::RGBA8_UNORM;
    ti.Usage=TextureUsageFlags::Sampled|TextureUsageFlags::TransferDst;
    s.texA=device->CreateTexture(ti);s.texB=device->CreateTexture(ti);
    Check(s.texA&&s.texB,"sampled texture creation failed");
    s.texA->CreateDefaultViewIfNeeded();s.texB->CreateDefaultViewIfNeeded();
    ti.Width=W;ti.Height=H;ti.Format=renderFormat;ti.Usage=TextureUsageFlags::ColorAttachment|TextureUsageFlags::TransferSrc;
    if(createColor){s.color=device->CreateTexture(ti);s.color->CreateDefaultViewIfNeeded();}
    ti.Format=Format::D32_FLOAT;ti.Usage=TextureUsageFlags::DepthStencilAttachment;
    s.depth=device->CreateTexture(ti);s.depth->CreateDefaultViewIfNeeded();
    auto upload=device->CreateCommandBufferEncoder();
    upload->Begin(); BufferImageCopy region{};region.BufferOffset=4;region.ImageExtentWidth=3;region.ImageExtentHeight=5;
    for(auto [staging,tex]:{std::pair{s.uploadA,s.texA},std::pair{s.uploadB,s.texB}}) {
        upload->TransitionImage(tex,ImageTransition::UndefinedToTransferDst);
        upload->CopyBufferToImage(staging,tex,ResourceState::CopyDest,std::span<const BufferImageCopy>(&region,1));
        upload->TransitionImage(tex,ImageTransition::TransferDstToShaderRead);
    }
    upload->End();
    auto queue=device->GetQueue(QueueType::Graphics,0);queue->Submit(upload);queue->WaitIdle();

    DescriptorSetLayoutCreateInfo dl{};
    dl.Bindings={{0,DescriptorType::SampledImage,1,ShaderStage::Fragment},
        {1,DescriptorType::Sampler,1,ShaderStage::Fragment},
        {2,DescriptorType::UniformBuffer,1,ShaderStage::Fragment},
        {3,DescriptorType::SampledImage,1,ShaderStage::Fragment},
        {4,DescriptorType::Sampler,1,ShaderStage::Fragment}};
    auto layout=device->CreateDescriptorSetLayout(dl);
    DescriptorPoolCreateInfo dp{};dp.MaxSets=1;dp.PoolSizes={{DescriptorType::SampledImage,2},{DescriptorType::Sampler,2},{DescriptorType::UniformBuffer,1}};
    s.pool=device->CreateDescriptorPool(dp);
    s.descriptors=s.pool->AllocateDescriptorSet(layout);
    SamplerCreateInfo sp{};
    sp.MagFilter=sp.MinFilter=Filter::Nearest;sp.MipmapMode=SamplerMipmapMode::Nearest;sp.AnisotropyEnable=false;sp.MaxAnisotropy=1;
    sp.MaxLod=0;
    sp.AddressModeU=sp.AddressModeV=sp.AddressModeW=SamplerAddressMode::ClampToEdge;
    auto clamp=device->CreateSampler(sp);
    sp.AddressModeU=sp.AddressModeV=sp.AddressModeW=SamplerAddressMode::Repeat;
    auto repeat=device->CreateSampler(sp);
    // Explicit retention also covers descriptor implementations that retain only native handles.
    TextureWriteInfo tw{};tw.Type=DescriptorType::SampledImage;tw.TextureView=s.texA->GetDefaultView();tw.Binding=0;s.descriptors->WriteTexture(tw);
    tw.TextureView=s.texB->GetDefaultView();tw.Binding=3;s.descriptors->WriteTexture(tw);
    s.descriptors->WriteSampler({1,clamp,0});s.descriptors->WriteSampler({4,repeat,0});
    BufferWriteInfo bw{};bw.Binding=2;bw.Buffer=s.globals;bw.Size=sizeof(tint);bw.Type=DescriptorType::UniformBuffer;s.descriptors->WriteBuffer(bw);
    s.descriptors->Update();
    s.samplers={clamp,repeat};

    GraphicsPipelineCreateInfo pi{};
    pi.Shaders={compiler->CompileOrLoad(device,ShaderCreateInfo{shaderPath,"portableVS",ShaderStage::Vertex}),
                compiler->CompileOrLoad(device,ShaderCreateInfo{shaderPath,"portablePS",ShaderStage::Fragment})};
    Check(pi.Shaders[0]&&pi.Shaders[1],"portable shader compile failed");
    pi.Layout=device->CreatePipelineLayout({{layout},{}});
    pi.VertexBindings={{0,sizeof(Vertex),VertexInputRate::Vertex},{1,sizeof(InstanceData),VertexInputRate::Instance}};
    pi.VertexAttributes={{0,0,Format::RG32_FLOAT,0,"POSITION",0},{1,0,Format::RG32_FLOAT,8,"TEXCOORD",0},
        {2,1,Format::RG32_FLOAT,0,"TEXCOORD",1},{3,1,Format::RG32_FLOAT,8,"TEXCOORD",2},
        {4,1,Format::R32_FLOAT,16,"TEXCOORD",3},{5,1,Format::RGBA32_FLOAT,20,"COLOR",0}};
    pi.Rasterizer.CullMode=CullMode::None;
    pi.DepthStencilFormat=Format::D32_FLOAT;
    pi.ColorAttachmentFormats={renderFormat};
    pi.DepthStencil.DepthTestEnable=true;pi.DepthStencil.DepthWriteEnable=true;pi.DepthStencil.DepthCompareOp=CompareOp::Less;
    pi.ColorBlend.Attachments.resize(1);
    s.opaque=device->CreateGraphicsPipeline(pi);
    auto& blend=pi.ColorBlend.Attachments[0];blend.BlendEnable=true;
    blend.SrcColorBlendFactor=BlendFactor::SrcAlpha;blend.DstColorBlendFactor=BlendFactor::OneMinusSrcAlpha;
    blend.SrcAlphaBlendFactor=BlendFactor::One;blend.DstAlphaBlendFactor=BlendFactor::OneMinusSrcAlpha;
    s.alpha=device->CreateGraphicsPipeline(pi);
    Check(s.opaque&&s.alpha,"portable pipeline creation failed");
    return s;
}
static void RecordScene(const Ref<CommandBufferEncoder>& cmd,const Scene& s,
                        const std::function<void()>& beforeEnd,bool begin=true)
{
    if(begin)cmd->Begin();
    cmd->TransitionImage(s.color,s.color->GetCurrentState()==ResourceState::Present?
        ImageTransition::PresentToColorAttachment:ImageTransition::UndefinedToColorAttachment);
    if(s.depth->GetCurrentState()!=ResourceState::DepthWrite)
        cmd->TransitionImage(s.depth,ImageTransition::UndefinedToDepthAttachment,{0,1,0,1,ImageAspectFlags::Depth});
    RenderingInfo pass{};pass.RenderArea={0,0,W,H};
    RenderingAttachmentInfo a{};a.Texture=s.color;a.ClearValue=ClearValue::ColorFloat(0.04f,0.08f,0.12f,1);
    pass.ColorAttachments={a};
    pass.DepthAttachment=std::make_shared<RenderingAttachmentInfo>();pass.DepthAttachment->Texture=s.depth;
    pass.DepthAttachment->ClearDepthStencil={1,0};
    cmd->BeginRendering(pass);cmd->SetViewport({8,4,48,56});cmd->SetScissor({10,7,42,49});
    cmd->BindVertexBuffer(0,s.vertices);cmd->BindVertexBuffer(1,s.instanceData);
    std::span<const Ref<DescriptorSet>> sets(&s.descriptors,1);
    cmd->BindGraphicsPipeline(s.opaque);cmd->BindDescriptorSets(s.opaque,0,sets);cmd->Draw(6,1,0,0);
    cmd->BindGraphicsPipeline(s.alpha);cmd->BindDescriptorSets(s.alpha,0,sets);cmd->Draw(6,2,0,1);
    // Far full-screen quad: depth must reject it. It would paint magenta otherwise.
    cmd->BindGraphicsPipeline(s.opaque);cmd->BindDescriptorSets(s.opaque,0,sets);cmd->Draw(6,1,0,3);
    beforeEnd();
}
static Pixels ReadScene(const Ref<Device>& device,BackendType backend,const Scene& s)
{
    auto queue=device->GetQueue(QueueType::Graphics,0);
    auto tex=s.color; auto cmd=device->CreateCommandBufferEncoder(); Pixels pixels{};
    RecordScene(cmd,s,[&]{
#if CACAO_GL
        if(backend==BackendType::OpenGL)
            cmd->ExecuteNative([&](void*) {glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());Check(glGetError()==GL_NO_ERROR,"GL readback error");});
#endif
    });
        cmd->EndRendering();
        cmd->TransitionImage(tex, ImageTransition::ColorAttachmentToTransferSrc);
#if CACAO_BACKEND_D3D12
        Microsoft::WRL::ComPtr<ID3D12Resource> dx12Readback;
        if (backend == BackendType::DirectX12)
        {
            auto* native = std::dynamic_pointer_cast<D3D12Texture>(tex)->GetHandle();
            Microsoft::WRL::ComPtr<ID3D12Device> d;
            CACAO_D3D12_CHECK(native->GetDevice(IID_PPV_ARGS(&d)));
            D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_READBACK;
            D3D12_RESOURCE_DESC desc{}; desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
            desc.Width=Row*H; desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
            desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            CACAO_D3D12_CHECK(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&dx12Readback)));
            cmd->ExecuteNative([&](void* nativeCmd){
                auto* list=static_cast<ID3D12GraphicsCommandList*>(nativeCmd);
                D3D12_TEXTURE_COPY_LOCATION src{}; src.pResource=native; src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource=dx12Readback.Get(); dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                dst.PlacedFootprint.Footprint={DXGI_FORMAT_R8G8B8A8_UNORM,W,H,1,Row};
                list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            });
        }
#endif
#if CACAO_BACKEND_VULKAN
        Ref<Buffer> vkReadback;
        if (backend == BackendType::Vulkan)
        {
            BufferCreateInfo ci{}; ci.Size=Row*H; ci.Usage=BufferUsageFlags::TransferDst; ci.MemoryUsage=BufferMemoryUsage::GpuToCpu;
            vkReadback=device->CreateBuffer(ci);
            auto image=std::dynamic_pointer_cast<VKTexture>(tex)->GetHandle();
            auto buffer=std::dynamic_pointer_cast<VKBuffer>(vkReadback)->GetHandle();
            cmd->ExecuteNative([&](void* nativeCmd){
                VkBufferImageCopy region{}; region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
                region.imageExtent={W,H,1};
                vkCmdCopyImageToBuffer(static_cast<VkCommandBuffer>(*static_cast<vk::CommandBuffer*>(nativeCmd)),
                    static_cast<VkImage>(image),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,static_cast<VkBuffer>(buffer),1,&region);
            });
        }
#endif
#if CACAO_BACKEND_WEBGPU
        ::WGPUBuffer webReadback = nullptr;
        if (backend == BackendType::WebGPU)
        {
            auto nativeDevice = std::dynamic_pointer_cast<Cacao::WGPUDevice>(device)->GetHandle();
            WGPUBufferDescriptor db = WGPU_BUFFER_DESCRIPTOR_INIT;
            db.size=Row*H; db.usage=WGPUBufferUsage_CopyDst|WGPUBufferUsage_MapRead;
            webReadback=wgpuDeviceCreateBuffer(nativeDevice,&db);
            auto image=std::dynamic_pointer_cast<Cacao::WGPUTextureImpl>(tex)->GetNativeTexture();
            cmd->ExecuteNative([&](void* nativeCmd){
                WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; src.texture=image;
                WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT; dst.buffer=webReadback;
                dst.layout.bytesPerRow=Row; dst.layout.rowsPerImage=H;
                WGPUExtent3D extent{W,H,1};
                wgpuCommandEncoderCopyTextureToBuffer(static_cast<::WGPUCommandEncoder>(nativeCmd),&src,&dst,&extent);
            });
        }
#endif
        cmd->End();
        queue->Submit(cmd);
        queue->WaitIdle();
#if CACAO_BACKEND_D3D11
        if (backend == BackendType::DirectX11)
        {
            auto dx = std::dynamic_pointer_cast<D3D11Device>(device);
            auto native = std::dynamic_pointer_cast<D3D11Texture>(tex)->GetNativeTexture();
            D3D11_TEXTURE2D_DESC td{}; native->GetDesc(&td); td.Usage=D3D11_USAGE_STAGING;
            td.BindFlags=0; td.CPUAccessFlags=D3D11_CPU_ACCESS_READ; td.MiscFlags=0;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
            CACAO_D3D11_CHECK(dx->GetNativeDevice()->CreateTexture2D(&td,nullptr,&staging));
            dx->GetImmediateContext()->CopyResource(staging.Get(),native);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            CACAO_D3D11_CHECK(dx->GetImmediateContext()->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
            for (uint32_t y=0;y<H;++y) memcpy(pixels.data()+y*Row,static_cast<const uint8_t*>(mapped.pData)+y*mapped.RowPitch,Row);
            dx->GetImmediateContext()->Unmap(staging.Get(),0);
        }
#endif
#if CACAO_BACKEND_D3D12
        if (dx12Readback)
        {
            void* data=nullptr; D3D12_RANGE read{0,Row*H};
            CACAO_D3D12_CHECK(dx12Readback->Map(0,&read,&data));
            memcpy(pixels.data(),data,pixels.size());
            D3D12_RANGE written{0,0}; dx12Readback->Unmap(0,&written);
        }
#endif
#if CACAO_BACKEND_VULKAN
        if (vkReadback)
        {
            void* data=vkReadback->Map(); Check(data!=nullptr,"Vulkan readback map failed");
            memcpy(pixels.data(),data,pixels.size()); vkReadback->Unmap();
        }
#endif
#if CACAO_BACKEND_WEBGPU
        if (webReadback)
        {
            bool done=false, success=false;
            struct State { bool* done; bool* success; } state{&done,&success};
            WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
            cb.mode=WGPUCallbackMode_AllowProcessEvents; cb.userdata1=&state;
            cb.callback=[](WGPUMapAsyncStatus status,WGPUStringView,void* u,void*){
                auto* state=static_cast<State*>(u); *state->success=status==WGPUMapAsyncStatus_Success; *state->done=true;
            };
            auto future=wgpuBufferMapAsync(webReadback,WGPUMapMode_Read,0,Row*H,cb);
            WGPUFutureWaitInfo wait = WGPU_FUTURE_WAIT_INFO_INIT; wait.future=future;
            auto instance=std::dynamic_pointer_cast<Cacao::WGPUDevice>(device)->GetNativeInstance();
            Check(wgpuInstanceWaitAny(instance,1,&wait,10000000000ull)==WGPUWaitStatus_Success && done && success,
                "WebGPU map failed");
            memcpy(pixels.data(),wgpuBufferGetConstMappedRange(webReadback,0,Row*H),pixels.size());
            wgpuBufferUnmap(webReadback); wgpuBufferRelease(webReadback);
        }
#endif

    return pixels;
}
static std::array<float,4> ShaderOracle(float u,float v,const InstanceData& i)
{
    auto a=TextureBytes(false),b=TextureBytes(true);
    int ax=std::clamp(int(std::floor(u*3)),0,2),ay=std::clamp(int(std::floor(v*5)),0,4);
    float uu=u+1.15f;uu-=std::floor(uu);float vv=v-0.20f;vv-=std::floor(vv);
    int bx=std::clamp(int(std::floor(uu*3)),0,2),by=std::clamp(int(std::floor(vv*5)),0,4);
    const auto* p=&a[4+(ay*3+ax)*4];const auto* q=&b[4+(by*3+bx)*4];
    return {(0.625f*p[0]+0.375f*q[0])*i.r,
        (0.625f*p[1]+0.375f*q[1])*0.75f*i.g,
        (0.625f*p[2]+0.375f*q[2])*0.50f*i.b,255*i.a};
}
static bool NearEdge(float x,float scale)
{
    float n=x*scale;return std::abs(n-std::round(n))<0.04f;
}
static void CheckScene(const Pixels& p)
{
    unsigned tested=0,wrong=0,baseCount=0,blendCount=0,backgroundCount=0,maxError=0;
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
        float nx=2*(x+0.5f-8)/48-1,ny=1-2*(y+0.5f-4)/56;
        std::array<float,4> expected={10,20,31,255};bool skip=false;
        if(x>=10&&x<52&&y>=7&&y<56){
            float u=(nx+1)*0.5f,v=(1-ny)*0.5f;
            if(NearEdge(u,3)||NearEdge(v,5)||NearEdge(u+1.15f,3)||NearEdge(v-0.2f,5))continue;
            expected=ShaderOracle(u,v,instances[0]);bool covered=false;
            for(unsigned j=1;j<=2;++j){
                const auto& i=instances[j];float lx=(nx-i.ox)/i.sx,ly=(ny-i.oy)/i.sy;
                if(std::abs(std::abs(lx)-1)<0.10f||std::abs(std::abs(ly)-1)<0.10f){skip=true;break;}
                if(std::abs(lx)<1&&std::abs(ly)<1){
                    float su=(lx+1)*0.5f,sv=(1-ly)*0.5f;
                    if(NearEdge(su,3)||NearEdge(sv,5)||NearEdge(su+1.15f,3)||NearEdge(sv-0.2f,5)){skip=true;break;}
                    auto overlay=ShaderOracle(su,sv,i);
                    for(unsigned c=0;c<3;++c)expected[c]=overlay[c]*i.a+std::round(expected[c])*(1-i.a);
                    covered=true;
                }
            }
            if(skip)continue;if(covered)++blendCount;else ++baseCount;
        }else ++backgroundCount;
        unsigned err=0;for(unsigned c=0;c<4;++c)err=(std::max)(err,static_cast<unsigned>(std::abs(int(p[y*Row+x*4+c])-int(std::round(expected[c])))));
        maxError=(std::max)(maxError,err);++tested;if(err>3)++wrong;
    }
    std::cout<<"oracle tested="<<tested<<" background="<<backgroundCount<<" base="<<baseCount<<" blended="<<blendCount<<" wrong="<<wrong<<" max channel error="<<maxError<<'\n';
    Check(baseCount>500&&blendCount>100&&backgroundCount>1000&&wrong==0,"portable scene oracle mismatch");
}
// The same pipeline and shader draw to the actual acquired back buffer; only its
// format comes from the common Swapchain interface. No backend-specific draw logic.
static void PresentScene(BackendType backend,const char* shaderPath,const char* cacheDir)
{
#ifdef _WIN32
    auto window=MakeWindow();
    EasyConfig config{};config.backend=backend;config.width=W;config.height=H;
    config.windowHandle={window.get(),GetModuleHandleW(nullptr)};
    std::cout<<"present: create context\n";
    auto context=EasyContext::Create(config);
#if CACAO_BACKEND_D3D12
    DxDebugLog debug(context->device);
#endif
    context->compiler->SetCacheDirectory(cacheDir);
    std::cout<<"present: create portable pipeline format="<<static_cast<int>(context->swapchain->GetFormat())<<'\n';
    auto scene=CreateScene(context->device,context->compiler,shaderPath,context->swapchain->GetFormat(),false);
    for(uint32_t frame=0;frame<3;++frame){
        std::cout<<"present frame "<<frame<<": acquire\n";
        auto cmd=context->BeginFrame();
        scene.color=context->swapchain->GetBackBuffer(context->imageIndex);
        Check(scene.color!=nullptr,"portable present has no backbuffer");
        std::cout<<"present frame "<<frame<<": record\n";
        RecordScene(cmd,scene,[]{},false);
        context->EndRendering(cmd);
        std::cout<<"present frame "<<frame<<": submit/present\n";
        context->EndFrame(cmd);
        std::cout<<"present frame "<<frame<<": wait\n";
        context->sync->WaitIdle(); // Reuse one depth texture only after prior GPU use.
    }
    std::cout<<"presented=3 actual raster frames via common EasyContext"<<'\n';
    scene=Scene{};
    std::cout<<"present: release context\n";
    context.reset();
    std::cout<<"present: context released\n";
#if CACAO_BACKEND_D3D12
    debug.Verify();
#endif
#endif
}
int main(int argc,char** argv)
try{
    std::cout.setf(std::ios::unitbuf);std::cerr.setf(std::ios::unitbuf);
    if(argc!=5)throw std::runtime_error("usage: PortableSceneTest backend shader cache rgba-output");
    std::string_view name=argv[1];BackendType backend;
    if(name=="d3d11")backend=BackendType::DirectX11;else if(name=="d3d12")backend=BackendType::DirectX12;
    else if(name=="vulkan")backend=BackendType::Vulkan;else if(name=="webgpu")backend=BackendType::WebGPU;
    else if(name=="opengl")backend=BackendType::OpenGL;else throw std::invalid_argument("unknown backend");
    {
    InstanceCreateInfo ii{};ii.type=backend;
    // Native QA uses the D3D12 debug layer before the first device. All shared
    // rendering code above remains independent of any backend.
    if(backend==BackendType::DirectX12)ii.enabledFeatures={InstanceFeature::ValidationLayer};
    auto instance=Instance::Create(ii);
    auto adapters=instance->EnumerateAdapters();if(adapters.empty())return 77;
#ifdef _WIN32
    auto window=MakeWindow();auto surface=instance->CreateSurface({window.get(),GetModuleHandleW(nullptr)});
#if CACAO_GL
    if(backend==BackendType::OpenGL)Check(gladLoadGL()!=0,"test GL loader");
#endif
#endif
    auto adapter=adapters.front();std::cout<<"adapter="<<adapter->GetProperties().name<<'\n';
    DeviceCreateInfo di{};di.QueueRequests={{QueueType::Graphics,1,1.0f}};
    auto device=adapter->CreateDevice(di);
#if CACAO_BACKEND_D3D12
    DxDebugLog debug(device);
#endif
    auto compiler=ShaderCompiler::Create(backend);compiler->SetCacheDirectory(argv[3]);
    auto scene=CreateScene(device,compiler,argv[2]);auto pixels=ReadScene(device,backend,scene);
    std::ofstream stream(argv[4],std::ios::binary);stream.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());Check(bool(stream),"write pixels");
    CheckScene(pixels);
    scene=Scene{};compiler.reset();device.reset();
#if CACAO_BACKEND_D3D12
    debug.Verify();
#endif
    }
    PresentScene(backend,argv[2],argv[3]);
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

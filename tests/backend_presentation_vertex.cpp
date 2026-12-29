#include "Cacao.hpp"
#include "CacaoC.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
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

static bool HasMode(const std::vector<PresentMode>& modes, PresentMode mode)
{
    return std::find(modes.begin(), modes.end(), mode) != modes.end();
}

#ifdef _WIN32
static void TestCPresentation(BackendType backend)
{
    auto window = MakeWindow();
    CacaoInstance ci = nullptr;
    CacaoInstanceCreateInfo ici{};
    ici.backend_type = static_cast<uint32_t>(backend);
    Check(cacao_instance_create(&ici, &ci) == CACAO_OK, cacao_get_last_error());
    uint32_t count=0;
    Check(cacao_instance_enumerate_adapters(ci, nullptr,&count)==CACAO_ERROR_INSUFFICIENT_BUFFER && count>0,"C adapter query");
    std::vector<CacaoAdapter> adapters(count);
    Check(cacao_instance_enumerate_adapters(ci,adapters.data(),&count)==CACAO_OK,"C adapter enumeration");
    CacaoNativeWindowHandle nw{}; nw.hwnd=window.get(); nw.hinstance=GetModuleHandleW(nullptr);
    CacaoSurface surface=nullptr;
    Check(cacao_instance_create_surface(ci,&nw,&surface)==CACAO_OK,"C surface");
    count=0;
    Check(cacao_surface_get_supported_present_modes(surface,adapters[0],nullptr,&count)==CACAO_ERROR_INSUFFICIENT_BUFFER && count>0,"C mode query");
    std::vector<uint32_t> modes(count);
    Check(cacao_surface_get_supported_present_modes(surface,adapters[0],modes.data(),&count)==CACAO_OK,"C mode list");
    CacaoQueueRequest queue{0,1,1};
    CacaoDeviceCreateInfo di{}; di.queue_requests=&queue; di.queue_request_count=1; di.compatible_surface=surface;
    CacaoDevice device=nullptr;
    Check(cacao_adapter_create_device(adapters[0],&di,&device)==CACAO_OK,"C device");
    CacaoSwapchainCreateInfo si{}; si.extent={W,H}; si.format=static_cast<uint32_t>(Format::BGRA8_UNORM);
    si.present_mode=static_cast<uint32_t>(PresentMode::Immediate); si.min_image_count=2;
    si.usage=static_cast<uint32_t>(SwapchainUsageFlags::ColorAttachment); si.image_array_layers=1; si.clipped=true;
    si.compatible_surface=surface;
    CacaoSwapchain swapchain=nullptr;
    Check(cacao_device_create_swapchain(device,&si,&swapchain)==CACAO_OK,"C swapchain");
    uint32_t effective=UINT32_MAX;
    Check(cacao_swapchain_get_present_mode(swapchain,&effective)==CACAO_OK,"C mode read");
    auto expected=std::find(modes.begin(),modes.end(),si.present_mode)!=modes.end()
        ? si.present_mode : static_cast<uint32_t>(PresentMode::Fifo);
    Check(effective==expected,"C effective mode mismatch");
    cacao_swapchain_release(swapchain); cacao_device_release(device); cacao_surface_release(surface);
    for (auto a : adapters) cacao_adapter_release(a);
    cacao_instance_release(ci);
    std::cout << "C ABI mode discovery and effective query PASS\n";
}

static bool TestSwapchain(const Ref<Device>& device, const Ref<Surface>& surface, BackendType backend, HWND hwnd)
{
#if CACAO_BACKEND_VULKAN
    if (backend == BackendType::Vulkan)
    {
        auto vkAdapter=std::dynamic_pointer_cast<VKAdapter>(device->GetParentAdapter());
        auto vkSurface=std::dynamic_pointer_cast<VKSurface>(surface);
        std::array<VkPresentModeKHR,64> nativeModes{};
        uint32_t count=static_cast<uint32_t>(nativeModes.size());
        auto result=vkGetPhysicalDeviceSurfacePresentModesKHR(vkAdapter->GetNativePhysicalDevice(),vkSurface->GetNativeSurface(),&count,nativeModes.data());
        std::cout<<"Raw Vulkan WSI query VkResult="<<int(result)<<" count="<<count<<std::endl;
        Check(result==VK_SUCCESS && count<=nativeModes.size(),"Native Vulkan WSI mode query failed");
        std::cout<<"Native modes:";
        for(uint32_t i=0;i<count;++i) std::cout<<" "<<int(nativeModes[i]);
        std::cout<<std::endl;
        const bool hasFifo=std::find(nativeModes.begin(),nativeModes.begin()+count,VK_PRESENT_MODE_FIFO_KHR)!=nativeModes.begin()+count;
        const auto cacaoModes=surface->GetSupportedPresentModes(device->GetParentAdapter());
        Check(HasMode(cacaoModes, PresentMode::Fifo)==hasFifo,"Cacao native FIFO mode mismatch");
        if (!count)
        {
            std::cout<<"Vulkan presentation unavailable in native runner WSI; offscreen test remains independent\n";
            return false;
        }
        if (!hasFifo) std::cout<<"Native WSI reports no FIFO; testing actual modes and rejection\n";
    }
#endif
    auto modes = surface->GetSupportedPresentModes(device->GetParentAdapter());
    Check(HasMode(modes, PresentMode::Fifo) || backend == BackendType::Vulkan, "FIFO unavailable");
    const bool immediate = HasMode(modes, PresentMode::Immediate);
#if CACAO_BACKEND_D3D11 || CACAO_BACKEND_D3D12
    Check(DXGIPresentation::SelectMode(PresentMode::Immediate,false)==PresentMode::Fifo &&
          DXGIPresentation::CreationFlags(false)==0 &&
          !HasMode(DXGIPresentation::SupportedModes(false),PresentMode::Immediate), "unsupported DXGI fallback");
#endif
    for (auto requested : {PresentMode::Immediate, PresentMode::Fifo, PresentMode::Mailbox, PresentMode::Immediate})
    {
        SwapchainCreateInfo info{};
        info.Extent = {W, H};
        info.Format = Format::BGRA8_UNORM;
        if (backend == BackendType::OpenGL) info.Format = Format::RGBA8_UNORM;
        info.CompatibleSurface = surface;
        info.PresentMode = requested;
        info.MinImageCount = 2;
        if (backend == BackendType::Vulkan)
        {
            const auto caps = surface->GetCapabilities(device->GetParentAdapter());
            info.MinImageCount = (std::max)(info.MinImageCount,caps.minImageCount);
            if (caps.maxImageCount) info.MinImageCount = (std::min)(info.MinImageCount,caps.maxImageCount);
        }
        if (!HasMode(modes, requested) && !HasMode(modes, PresentMode::Fifo))
        {
            bool rejected = false;
            try { (void)device->CreateSwapchain(info); } catch (const std::runtime_error&) { rejected = true; }
            Check(rejected, "Unsupported mode accepted without a supported fallback");
            continue;
        }
        auto swapchain = device->CreateSwapchain(info);
        Check(swapchain != nullptr, "Swapchain creation failed");
        const auto expected = HasMode(modes, requested) ? requested : PresentMode::Fifo;
        Check(swapchain->GetPresentMode() == expected, "Incorrect effective present mode");
#if CACAO_BACKEND_D3D11 || CACAO_BACKEND_D3D12
        IDXGISwapChain1* native = nullptr;
#if CACAO_BACKEND_D3D11
        if (backend == BackendType::DirectX11) native = std::dynamic_pointer_cast<D3D11Swapchain>(swapchain)->GetNativeSwapchain();
#endif
#if CACAO_BACKEND_D3D12
        if (backend == BackendType::DirectX12) native = std::dynamic_pointer_cast<D3D12Swapchain>(swapchain)->GetNativeSwapchain();
#endif
        if (native)
        {
            DXGI_SWAP_CHAIN_DESC1 desc{};
            Check(SUCCEEDED(native->GetDesc1(&desc)), "DXGI descriptor unavailable");
            Check(bool(desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) == immediate, "DXGI tearing creation flag mismatch");
            const UINT interval = expected == PresentMode::Immediate ? 0 : 1;
            Check(DXGIPresentation::PresentFlags(native, interval, desc.Flags) ==
                ((interval == 0 && immediate) ? DXGI_PRESENT_ALLOW_TEARING : 0), "DXGI present flags invalid");
            std::cout << "DXGI requested=" << int(requested) << " active=" << int(expected)
                      << " flags=" << desc.Flags << " sync=" << interval << '\n';
        }
#endif
        auto queue = device->GetQueue(QueueType::Graphics, 0);
        // Real acquire/render/present, and release/recreate (Cacao currently has no in-place resize API).
        auto sync = device->CreateSynchronization(1);
        sync->WaitForFrame(0);
        int index = -1;
        auto acquired = swapchain->AcquireNextImage(sync, 0, index);
        Check(acquired == Result::Success || acquired == Result::Suboptimal, "Acquire failed");
        sync->ResetFrameFence(0);
        auto back = swapchain->GetBackBuffer(index);
        auto cmd = device->CreateCommandBufferEncoder();
        cmd->Begin();
        if (back) cmd->TransitionImage(back, ImageTransition::UndefinedToColorAttachment);
        RenderingInfo pass{};
        pass.RenderArea = {0, 0, W, H};
        RenderingAttachmentInfo attachment{};
        attachment.Texture = back;
        attachment.ClearValue = ClearValue::ColorFloat(0.1f, 0.2f, 0.3f, 1.0f);
        pass.ColorAttachments.push_back(attachment);
        cmd->BeginRendering(pass);
        cmd->EndRendering();
        if (back) cmd->TransitionImage(back, ImageTransition::ColorAttachmentToPresent);
        cmd->End();
        queue->Submit(cmd, sync, 0);
        auto presentQueue=surface->GetPresentQueue(device);
        auto result = swapchain->Present(presentQueue, sync, 0);
        Check(result == Result::Success || result == Result::Suboptimal, "Present failed");
        queue->WaitIdle();
        presentQueue->WaitIdle();
        sync->WaitIdle();
    }
    std::cout << "presentation/recreation PASS immediate=" << immediate << '\n';
    return true;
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

static void CheckPixels(const Pixels& pixels, bool both)
{
    uint32_t red = 0, green = 0, unexpected = 0;
    for (uint32_t y = 0; y < H; ++y)
        for (uint32_t x = 0; x < W; ++x)
        {
            const auto* p = &pixels[y * Row + x * 4];
            if (p[0] > 230 && p[1] < 16 && p[2] < 16 && x < W / 2) ++red;
            else if (p[1] > 230 && p[0] < 16 && p[2] < 16 && x > W / 2) ++green;
            else if (p[0] > 16 || p[1] > 16 || p[2] > 16) ++unexpected;
        }
    std::cout << "actual pixels red=" << red << " green=" << green << " unexpected=" << unexpected << '\n';
    Check((both ? red >= 20 : red == 0) && green >= 20 && unexpected == 0,
        "Incorrect per-instance data/stride/slot/firstInstance/index offset or zero-instance draw");
}

static void TestVertexInputs(const Ref<Device>& device, BackendType backend, const char* shaderPath, const char* cachePath)
{
    // Sparse and out-of-order binding IDs, different strides, nonzero offsets. Slot 5 is instance data.
    GraphicsPipelineCreateInfo info{};
    auto compiler = ShaderCompiler::Create(backend);
    compiler->SetCacheDirectory(cachePath);
    ShaderCreateInfo vs{shaderPath, "testVS", ShaderStage::Vertex};
    ShaderCreateInfo ps{shaderPath, "testPS", ShaderStage::Fragment};
    info.Shaders = {compiler->CompileOrLoad(device, vs), compiler->CompileOrLoad(device, ps)};
    Check(info.Shaders[0] && info.Shaders[1], "Shader compile failed");
    info.Layout = device->CreatePipelineLayout({});
    info.VertexBindings = {{5, 32, VertexInputRate::Instance}, {2, 12, VertexInputRate::Vertex}};
    info.VertexAttributes = {
        {0, 2, Format::RG32_FLOAT, 4, "POSITION", 0},
        {1, 5, Format::RG32_FLOAT, 0, "TEXCOORD", 0},
        {2, 5, Format::RGBA32_FLOAT, 8, "COLOR", 0}};
    info.Rasterizer.CullMode = CullMode::None;
    info.DepthStencil.DepthTestEnable = info.DepthStencil.DepthWriteEnable = false;
    info.ColorAttachmentFormats = {Format::RGBA8_UNORM};
    auto pipeline = device->CreateGraphicsPipeline(info);
    Check(pipeline != nullptr, "Valid pipeline failed");
    for (auto broken : {0,1,2,3,4,5})
    {
        auto invalid = info;
        switch (broken) {
        case 0: invalid.VertexBindings.pop_back(); break;
        case 1: invalid.VertexBindings.push_back(invalid.VertexBindings.front()); break;
        case 2: invalid.VertexAttributes[0].Offset = 11; break;
        case 3: invalid.VertexAttributes[0].Location = invalid.VertexAttributes[1].Location; break;
        case 4: invalid.VertexBindings[0].InputRate = static_cast<VertexInputRate>(99); break;
        case 5: invalid.VertexBindings[0].Stride = 0; break;
        }
        bool rejected = false;
        try { (void)device->CreateGraphicsPipeline(invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected, "Invalid vertex layout silently accepted");
    }

    struct Vertex { float pad, x, y; };
    struct InstanceData { float x,y,r,g,b,a,pad0,pad1; };
    const Vertex vertices[] = {{0,9,9},{0,-0.24f,-0.24f},{0,0.24f,-0.24f},{0,0,0.24f}};
    const InstanceData instances[] = {
        {9,9,1,0,1,1,0,0}, // nonzero buffer-binding offset
        {0,0,1,0,1,1,0,0}, // draw of instance zero would cause unexpected magenta
        {-0.5f,0,1,0,0,1,0,0},
        {0.5f,0,0,1,0,1,0,0}};
    const uint16_t indices[] = {99,99,0,1,2,0};
    auto vb = DataBuffer(device, vertices, sizeof(vertices), BufferUsageFlags::VertexBuffer);
    auto ib = DataBuffer(device, indices, sizeof(indices), BufferUsageFlags::IndexBuffer);
    auto instanceBuffer = DataBuffer(device, instances, sizeof(instances), BufferUsageFlags::VertexBuffer);
    auto queue = device->GetQueue(QueueType::Graphics,0);

    for (bool both : {true,false})
    {
        TextureCreateInfo ti{};
        ti.Width = W; ti.Height = H; ti.Format = Format::RGBA8_UNORM;
        ti.Usage = TextureUsageFlags::ColorAttachment | TextureUsageFlags::TransferSrc;
        auto tex = device->CreateTexture(ti);
        tex->CreateDefaultViewIfNeeded();
        auto cmd = device->CreateCommandBufferEncoder();
        cmd->Begin();
        cmd->TransitionImage(tex, ImageTransition::UndefinedToColorAttachment);
        RenderingInfo pass{};
        pass.RenderArea = {0,0,W,H};
        RenderingAttachmentInfo attachment{};
        attachment.Texture = tex;
        attachment.ClearValue = ClearValue::ColorFloat(0,0,0,1);
        pass.ColorAttachments.push_back(attachment);
        cmd->BeginRendering(pass);
        cmd->BindVertexBuffer(2, vb, sizeof(Vertex));  // intentionally bind before pipeline
        cmd->BindVertexBuffer(5, instanceBuffer, sizeof(InstanceData));
        cmd->BindGraphicsPipeline(pipeline);
        cmd->SetViewport({0,0,W,H});
        cmd->SetScissor({0,0,W,H});
        cmd->BindIndexBuffer(ib, 2*sizeof(uint16_t), IndexType::UInt16);
        if (both) { cmd->Draw(3,2,0,1); cmd->Draw(3,0,0,0); }
        else { cmd->DrawIndexed(3,1,0,0,2); cmd->DrawIndexed(3,0,0,0,0); }

        Pixels pixels{};
#if CACAO_GL
        if (backend == BackendType::OpenGL)
            cmd->ExecuteNative([&](void*) { glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data()); Check(glGetError()==GL_NO_ERROR,"GL error during raster"); });
#endif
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
        CheckPixels(pixels,both);
    }
    std::cout << "instance vertex stream, indexed base instance, zero instances and 6 invalid layouts: PASS\n";
}

int main(int argc, char** argv)
try
{
    if (argc != 5) throw std::runtime_error("usage: backend shader cache present|vertex");
    const bool presentOnly=std::string_view(argv[4])=="present";
    if (!presentOnly && std::string_view(argv[4])!="vertex") throw std::invalid_argument("unknown test mode");
    std::string_view name=argv[1];
    BackendType backend;
    if (name=="d3d11") backend=BackendType::DirectX11;
    else if (name=="d3d12") backend=BackendType::DirectX12;
    else if (name=="vulkan") backend=BackendType::Vulkan;
    else if (name=="webgpu") backend=BackendType::WebGPU;
    else if (name=="opengl") backend=BackendType::OpenGL;
    else throw std::invalid_argument("unknown backend");
    InstanceCreateInfo ii{}; ii.type=backend;
    auto instance=Instance::Create(ii);
    if (backend == BackendType::Vulkan) Check(instance->IsFeatureEnabled(InstanceFeature::Surface),"Vulkan default instance must enable required VK_KHR_surface");
    auto adapters=instance->EnumerateAdapters();
    if (adapters.empty()) return 77;
#ifdef _WIN32
    auto window=MakeWindow();
    auto surface=instance->CreateSurface({window.get(),GetModuleHandleW(nullptr)});
#if CACAO_GL
    if (backend == BackendType::OpenGL) Check(gladLoadGL()!=0,"Test consumer GL loader initialization failed");
#endif
#endif
    auto adapter=adapters.front();
    std::cout << "adapter=" << adapter->GetProperties().name << '\n';
    DeviceCreateInfo di{}; di.QueueRequests={{QueueType::Graphics,1,1.0f}};
#ifdef _WIN32
    if (presentOnly) di.CompatibleSurface=surface;
#endif
    auto device=adapter->CreateDevice(di);
#ifdef _WIN32
    if (presentOnly)
    {
        if (!TestSwapchain(device,surface,backend,window.get())) return 77;
        if (backend == BackendType::DirectX12 || backend == BackendType::DirectX11) TestCPresentation(backend);
        return 0;
    }
#endif
    TestVertexInputs(device,backend,argv[2],argv[3]);
    return 0;
}
catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }

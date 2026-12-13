#include "CacaoEasy.h"
#include <iostream>
#include <stdexcept>
#include <string_view>

#if CACAO_BACKEND_D3D11
#include "Impls/D3D11/D3D11Device.h"
#include "Impls/D3D11/D3D11Texture.h"
#endif
#if CACAO_BACKEND_D3D12
#include "Impls/D3D12/D3D12Common.h"
#endif

using namespace Cacao;

static void Check(bool passed, const char* message)
{
    if (!passed)
        throw std::runtime_error(message);
}

static void TestReflection()
{
    ShaderReflectionData vs, fs;
    vs.ResourceBindings.push_back({0, 7, DescriptorType::StorageBuffer, 3, ShaderStage::Vertex, "objects"});
    fs.ResourceBindings.push_back({0, 7, DescriptorType::StorageBuffer, 3, ShaderStage::Fragment, "objects"});
    fs.ResourceBindings.push_back({2, 7, DescriptorType::SampledImage, 4, ShaderStage::Fragment, "images"});
    const auto layouts = ShaderCompiler::CreateLayoutsFromReflection({vs, fs});
    Check(layouts.size() == 2 && layouts[0].Bindings.size() == 1 && layouts[1].Bindings.size() == 1,
          "Reflection merged distinct sets or duplicated a binding");
    const auto& objects = layouts[0].Bindings[0];
    Check(objects.Binding == 7 && objects.Type == DescriptorType::StorageBuffer && objects.Count == 3 &&
          objects.StageFlags == (ShaderStage::Vertex | ShaderStage::Fragment), "Incorrect shared binding");
    const auto& images = layouts[1].Bindings[0];
    Check(images.Binding == 7 && images.Type == DescriptorType::SampledImage && images.Count == 4 &&
          images.StageFlags == ShaderStage::Fragment, "Incorrect single-stage binding");
}

#if CACAO_BACKEND_D3D11
static int TestD3D11()
{
    InstanceCreateInfo info{};
    info.type = BackendType::DirectX11;
    auto instance = Instance::Create(info);
    auto adapters = instance->EnumerateAdapters();
    if (adapters.empty())
        return 77;
    auto device = std::dynamic_pointer_cast<D3D11Device>(adapters.front()->CreateDevice({}));
    Check(device && device->GetNativeDevice(), "D3D11 device creation failed");
    Weak<Device> lifetime = device;
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = 32;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> native;
        CACAO_D3D11_CHECK(device->GetNativeDevice()->CreateTexture2D(&desc, nullptr, &native));
        D3D11Texture backBuffer(device, native, Format::BGRA8_UNORM);
        Check(backBuffer.GetUsage() == TextureUsageFlags::ColorAttachment &&
              backBuffer.GetRTV() && !backBuffer.GetSRV(), "Incorrect render-only backbuffer views");

        auto queue = device->GetQueue(QueueType::Graphics, 0);
        auto sync = device->CreateSynchronization(2);
        auto cmd = device->CreateCommandBufferEncoder(CommandBufferType::Primary);
        sync->WaitIdle();
        for (uint32_t i = 0; i < 4; ++i)
        {
            const auto frame = i % 2;
            sync->WaitForFrame(frame);
            sync->ResetFrameFence(frame);
            cmd->Begin();
            cmd->End();
            if (frame == 0)
                queue->Submit(cmd, sync, frame);
            else
                queue->Submit(std::span(&cmd, 1), sync, frame);
        }
        sync->WaitIdle();
        queue->WaitIdle();
        for (bool batch : {false, true})
        {
            try
            {
                if (batch)
                    queue->Submit(std::span(&cmd, 1), sync, 2);
                else
                    queue->Submit(cmd, sync, 2);
                throw std::runtime_error("Submit ignored the frame fence");
            }
            catch (const std::out_of_range&) {}
        }
    }
    device.reset();
    Check(lifetime.expired(), "Queue retained the device after its last owner was released");

    // Exercise the header-only API as a DLL consumer, including reuse of a swapchain frame.
    const auto module = GetModuleHandleW(nullptr);
    std::unique_ptr<std::remove_pointer_t<HWND>, decltype(&DestroyWindow)> window(
        CreateWindowExW(0, L"STATIC", L"Cacao D3D11", WS_POPUP, 0, 0, 96, 64,
                        nullptr, nullptr, module, nullptr), DestroyWindow);
    Check(window != nullptr, "Could not create the hidden test window");
    EasyConfig config;
    config.windowHandle = {window.get(), module};
    config.backend = BackendType::DirectX11;
    config.width = 96;
    config.height = 64;
    auto context = EasyContext::Create(config);
    for (uint32_t i = 0; i <= context->framesInFlight; ++i)
    {
        auto frame = context->BeginFrame();
        context->ClearAndBeginRendering(frame);
        context->EndRendering(frame);
        context->EndFrame(frame);
    }
    context->graphicsQueue->WaitIdle();
    return 0;
}
#endif

int main(int argc, char** argv)
try
{
    if (argc == 1)
    {
        TestReflection();
#if CACAO_BACKEND_D3D12
        Check(ToDXGIFormat(Format::R8_UINT) == DXGI_FORMAT_R8_UINT &&
              D3D12GetFormatBytesPerPixel(DXGI_FORMAT_R8_UINT) == 1, "Incorrect R8_UINT mapping");
#endif
        return 0;
    }
#if CACAO_BACKEND_D3D11
    if (std::string_view(argv[1]) == "d3d11")
        return TestD3D11();
#endif
    return 1;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}

#include "Cacao.hpp"
#include "Impls/D3D12/D3D12Texture.h"
#include "SparseTexture.h"
#include "VariableRateShading.h"
#include <d3d12sdklayers.h>
#include <iostream>
#include <string_view>

using namespace Cacao;

static int TestSparse(const Ref<Device>& device, ID3D12Device* native)
{
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    CACAO_D3D12_CHECK(native->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options)));
    if (options.TiledResourcesTier == D3D12_TILED_RESOURCES_TIER_NOT_SUPPORTED)
        return 77;
    SparseTextureCreateInfo info{};
    info.Width = info.Height = 512;
    auto sparse = device->CreateSparseTexture(info);
    if (!sparse->GetTileWidth() || !sparse->GetTileHeight() ||
        sparse->GetTileMemorySize() != D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES)
        throw std::runtime_error("Invalid sparse tile shape");
    auto queue = device->GetQueue(QueueType::Graphics);
    for (bool mapped : {true, false})
    {
        TileMapping mapping{};
        mapping.Mapped = mapped;
        sparse->UpdateTileMappings({mapping});
        auto cmd = device->CreateCommandBufferEncoder();
        cmd->Begin();
        cmd->BindSparseTexture(sparse);
        cmd->End();
        queue->Submit(cmd);
        queue->WaitIdle();
    }
    return 0;
}

static int TestShadingRate(const Ref<Device>& device, ID3D12Device* native)
{
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 options{};
    if (FAILED(native->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &options, sizeof(options))) ||
        options.VariableShadingRateTier < D3D12_VARIABLE_SHADING_RATE_TIER_2)
        return 77;
    if (!device->GetParentAdapter()->IsFeatureSupported(DeviceFeature::VariableRateShading))
        throw std::runtime_error("Adapter did not advertise tier 2 VRS");
    const auto tile = options.ShadingRateImageTileSize;
    auto rate = device->CreateShadingRateImage({tile * 2 + 1, tile + 1, 0});
    auto texture = std::static_pointer_cast<D3D12Texture>(rate->GetTexture());
    if (rate->GetTileSize() != tile || texture->GetWidth() != 3 || texture->GetHeight() != 2)
        throw std::runtime_error("Incorrect VRS tile grid");
    try
    {
        rate->SetRate(3, 0, ShadingRate::Rate2x2);
        throw std::runtime_error("Out-of-range column wrapped into the next row");
    }
    catch (const std::out_of_range&) {}

    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 bytes = 0;
    const auto desc = texture->GetHandle()->GetDesc();
    native->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &bytes);
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = bytes;
    buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    Microsoft::WRL::ComPtr<ID3D12Resource> readback;
    CACAO_D3D12_CHECK(native->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)));
    auto queue = device->GetQueue(QueueType::Graphics);
    auto checkUpload = [&](D3D12_SHADING_RATE expected) {
        auto cmd = device->CreateCommandBufferEncoder();
        cmd->Begin();
        cmd->SetShadingRateImage(rate);
        if (texture->GetCurrentState() != ResourceState::ShadingRateSource)
            throw std::runtime_error("Untracked VRS texture state");
        auto* list = static_cast<ID3D12GraphicsCommandList6*>(cmd->GetNativeHandle());
        list->RSSetShadingRateImage(nullptr);
        TextureBarrier barrier{texture, ResourceState::ShadingRateSource, ResourceState::CopySource};
        cmd->PipelineBarrier(SyncScope::AllCommands, SyncScope::AllCommands, std::span(&barrier, 1));
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = readback.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint = footprint;
        src.pResource = texture->GetHandle();
        src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        cmd->SetShadingRateImage(rate);
        cmd->End();
        queue->Submit(cmd);
        queue->WaitIdle();

        void* data = nullptr;
        CACAO_D3D12_CHECK(readback->Map(0, nullptr, &data));
        const auto* pixels = static_cast<const uint8_t*>(data);
        const auto pitch = footprint.Footprint.RowPitch;
        bool correct = true;
        for (unsigned y = 0; y < 2; ++y)
            for (unsigned x = 0; x < 3; ++x)
                correct &= pixels[pitch * y + x] == (x == 2 && y == 1 ? expected : D3D12_SHADING_RATE_1X1);
        readback->Unmap(0, nullptr);
        if (!correct)
            throw std::runtime_error("Unexpected shading-rate image bytes");
    };
    checkUpload(D3D12_SHADING_RATE_1X1);
    rate->SetRate(2, 1, ShadingRate::Rate2x2);
    rate->Upload();
    checkUpload(D3D12_SHADING_RATE_2X2);
    rate->SetRate(2, 1, ShadingRate::Rate1x2);
    rate->Upload();
    checkUpload(D3D12_SHADING_RATE_1X2);
    return 0;
}

int main(int argc, char** argv)
try
{
    if (argc != 2)
        return 1;
    InstanceCreateInfo info{};
    info.type = BackendType::DirectX12;
    info.enabledFeatures.push_back(InstanceFeature::ValidationLayer);
    auto instance = Instance::Create(info);
    auto adapters = instance->EnumerateAdapters();
    if (adapters.empty())
        return 77;
    DeviceCreateInfo request{};
    request.QueueRequests.push_back({QueueType::Graphics, 1, 1.0f});
    auto device = adapters.front()->CreateDevice(request);
    auto cmd = device->CreateCommandBufferEncoder();
    auto* list = static_cast<ID3D12GraphicsCommandList6*>(cmd->GetNativeHandle());
    Microsoft::WRL::ComPtr<ID3D12Device> native;
    CACAO_D3D12_CHECK(list->GetDevice(IID_PPV_ARGS(&native)));
    Microsoft::WRL::ComPtr<ID3D12InfoQueue> messages;
    if (SUCCEEDED(native.As(&messages)))
        messages->ClearStoredMessages();
    const int result = std::string_view(argv[1]) == "sparse"
        ? TestSparse(device, native.Get()) : TestShadingRate(device, native.Get());
    CACAO_D3D12_CHECK(native->GetDeviceRemovedReason());
    if (messages)
    {
        for (UINT64 i = 0; i < messages->GetNumStoredMessages(); ++i)
        {
            SIZE_T size = 0;
            CACAO_D3D12_CHECK(messages->GetMessage(i, nullptr, &size));
            std::vector<uint8_t> storage(size);
            auto* message = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
            CACAO_D3D12_CHECK(messages->GetMessage(i, message, &size));
            if (message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR)
                throw std::runtime_error(message->pDescription);
        }
    }
    return result;
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}

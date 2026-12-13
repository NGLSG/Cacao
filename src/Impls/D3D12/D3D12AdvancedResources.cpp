#include "BindlessDescriptors.h"
#include "SparseTexture.h"
#include "VariableRateShading.h"
#include "Impls/D3D12/D3D12Buffer.h"
#include "Impls/D3D12/D3D12CommandBufferEncoder.h"
#include "Impls/D3D12/D3D12Device.h"
#include "Impls/D3D12/D3D12Queue.h"
#include "Impls/D3D12/D3D12Sampler.h"
#include "Impls/D3D12/D3D12Texture.h"
#include <algorithm>
#include <stdexcept>

namespace Cacao
{
    namespace
    {
        uint32_t AcquireIndex(std::vector<uint32_t>& freeList, uint32_t& next, uint32_t capacity)
        {
            if (!freeList.empty())
            {
                const uint32_t index = freeList.back();
                freeList.pop_back();
                return index;
            }
            if (next >= capacity)
                throw std::runtime_error("Bindless descriptor pool is full");
            return next++;
        }

        D3D12_SHADING_RATE ToD3D12Rate(ShadingRate rate)
        {
            switch (rate)
            {
            case ShadingRate::Rate1x2: return D3D12_SHADING_RATE_1X2;
            case ShadingRate::Rate2x1: return D3D12_SHADING_RATE_2X1;
            case ShadingRate::Rate2x2: return D3D12_SHADING_RATE_2X2;
            case ShadingRate::Rate2x4: return D3D12_SHADING_RATE_2X4;
            case ShadingRate::Rate4x2: return D3D12_SHADING_RATE_4X2;
            case ShadingRate::Rate4x4: return D3D12_SHADING_RATE_4X4;
            case ShadingRate::Rate1x1:
            default: return D3D12_SHADING_RATE_1X1;
            }
        }

        D3D12_SHADING_RATE_COMBINER ToD3D12Combiner(ShadingRateCombiner combiner)
        {
            switch (combiner)
            {
            case ShadingRateCombiner::Override: return D3D12_SHADING_RATE_COMBINER_OVERRIDE;
            case ShadingRateCombiner::Min: return D3D12_SHADING_RATE_COMBINER_MIN;
            case ShadingRateCombiner::Max: return D3D12_SHADING_RATE_COMBINER_MAX;
            case ShadingRateCombiner::Sum: return D3D12_SHADING_RATE_COMBINER_SUM;
            case ShadingRateCombiner::Passthrough:
            default: return D3D12_SHADING_RATE_COMBINER_PASSTHROUGH;
            }
        }
    }

    class D3D12BindlessDescriptorPool final : public BindlessDescriptorPool
    {
    public:
        D3D12BindlessDescriptorPool(const Ref<D3D12Device>& device, const BindlessPoolCreateInfo& info)
            : m_device(device)
            , m_textureCapacity(std::max(1u, info.MaxTextures))
            , m_bufferCapacity(std::max(1u, info.MaxBuffers))
            , m_samplerCapacity(std::max(1u, info.MaxSamplers))
        {
            if (!device || !device->GetHandle())
                throw std::runtime_error("Bindless descriptor pool requires a D3D12 device");
            D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
            CACAO_D3D12_CHECK(device->GetHandle()->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options)));
            if (options.ResourceBindingTier < D3D12_RESOURCE_BINDING_TIER_2)
                throw std::runtime_error("D3D12 device does not support bindless resource binding");

            D3D12_DESCRIPTOR_HEAP_DESC resourceDesc{};
            resourceDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
            resourceDesc.NumDescriptors = m_textureCapacity + m_bufferCapacity;
            resourceDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
            CACAO_D3D12_CHECK(device->GetHandle()->CreateDescriptorHeap(
                &resourceDesc, IID_PPV_ARGS(&m_resourceHeap)));
            D3D12_DESCRIPTOR_HEAP_DESC samplerDesc = resourceDesc;
            samplerDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
            samplerDesc.NumDescriptors = m_samplerCapacity;
            CACAO_D3D12_CHECK(device->GetHandle()->CreateDescriptorHeap(
                &samplerDesc, IID_PPV_ARGS(&m_samplerHeap)));
            m_resourceIncrement = device->GetHandle()->GetDescriptorHandleIncrementSize(
                D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            m_samplerIncrement = device->GetHandle()->GetDescriptorHandleIncrementSize(
                D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        }

        uint32_t AddTexture(const Ref<CacaoTextureView>& view) override
        {
            auto d3dView = std::dynamic_pointer_cast<D3D12TextureView>(view);
            if (!d3dView || !d3dView->HasSRV())
                throw std::runtime_error("Bindless texture requires a D3D12 shader-resource view");
            const uint32_t index = AcquireIndex(m_freeTextures, m_nextTexture, m_textureCapacity);
            D3D12_CPU_DESCRIPTOR_HANDLE destination = m_resourceHeap->GetCPUDescriptorHandleForHeapStart();
            destination.ptr += static_cast<SIZE_T>(index) * m_resourceIncrement;
            m_device->GetHandle()->CopyDescriptorsSimple(
                1, destination, d3dView->GetSRVHandle(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            return index;
        }

        uint32_t AddBuffer(const Ref<Buffer>& buffer, uint64_t offset, uint64_t size) override
        {
            auto d3dBuffer = std::dynamic_pointer_cast<D3D12Buffer>(buffer);
            if (!d3dBuffer)
                throw std::runtime_error("Bindless buffer is not a D3D12 buffer");
            const uint32_t index = AcquireIndex(m_freeBuffers, m_nextBuffer, m_bufferCapacity);
            D3D12_CPU_DESCRIPTOR_HANDLE destination = m_resourceHeap->GetCPUDescriptorHandleForHeapStart();
            destination.ptr += static_cast<SIZE_T>(m_textureCapacity + index) * m_resourceIncrement;
            const uint64_t range = size == UINT64_MAX ? d3dBuffer->GetSize() - offset : size;
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = DXGI_FORMAT_R32_TYPELESS;
            view.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Buffer.FirstElement = offset / 4;
            view.Buffer.NumElements = static_cast<UINT>(std::max<uint64_t>(1, range / 4));
            view.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
            m_device->GetHandle()->CreateShaderResourceView(d3dBuffer->GetHandle(), &view, destination);
            return index;
        }

        uint32_t AddSampler(const Ref<Sampler>& sampler) override
        {
            auto d3dSampler = std::dynamic_pointer_cast<D3D12Sampler>(sampler);
            if (!d3dSampler)
                throw std::runtime_error("Bindless sampler is not a D3D12 sampler");
            const uint32_t index = AcquireIndex(m_freeSamplers, m_nextSampler, m_samplerCapacity);
            D3D12_CPU_DESCRIPTOR_HANDLE destination = m_samplerHeap->GetCPUDescriptorHandleForHeapStart();
            destination.ptr += static_cast<SIZE_T>(index) * m_samplerIncrement;
            m_device->GetHandle()->CopyDescriptorsSimple(
                1, destination, d3dSampler->GetCPUHandle(), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
            return index;
        }

        void RemoveTexture(uint32_t index) override { m_freeTextures.push_back(index); }
        void RemoveBuffer(uint32_t index) override { m_freeBuffers.push_back(index); }
        void RemoveSampler(uint32_t index) override { m_freeSamplers.push_back(index); }
        void Update() override {}

    private:
        Ref<D3D12Device> m_device;
        ComPtr<ID3D12DescriptorHeap> m_resourceHeap;
        ComPtr<ID3D12DescriptorHeap> m_samplerHeap;
        uint32_t m_resourceIncrement = 0;
        uint32_t m_samplerIncrement = 0;
        uint32_t m_textureCapacity = 0;
        uint32_t m_bufferCapacity = 0;
        uint32_t m_samplerCapacity = 0;
        uint32_t m_nextTexture = 0;
        uint32_t m_nextBuffer = 0;
        uint32_t m_nextSampler = 0;
        std::vector<uint32_t> m_freeTextures;
        std::vector<uint32_t> m_freeBuffers;
        std::vector<uint32_t> m_freeSamplers;
    };

    class D3D12SparseTexture final : public SparseTexture
    {
    public:
        D3D12SparseTexture(const Ref<D3D12Device>& device, const SparseTextureCreateInfo& info)
            : m_device(device)
        {
            if (!device || !device->GetHandle())
                throw std::runtime_error("Sparse texture requires a D3D12 device");
            D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
            CACAO_D3D12_CHECK(device->GetHandle()->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options)));
            if (options.TiledResourcesTier == D3D12_TILED_RESOURCES_TIER_NOT_SUPPORTED)
                throw std::runtime_error("D3D12 device does not support sparse textures");

            D3D12_RESOURCE_DESC desc{};
            desc.Dimension = info.Depth > 1 ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            desc.Width = info.Width;
            desc.Height = info.Height;
            desc.DepthOrArraySize = static_cast<UINT16>(std::max(info.Depth, info.ArrayLayers));
            desc.MipLevels = static_cast<UINT16>(info.MipLevels);
            desc.Format = ToDXGIFormat(info.TexFormat);
            desc.SampleDesc.Count = 1;
            desc.Layout = D3D12_TEXTURE_LAYOUT_64KB_UNDEFINED_SWIZZLE;
            if (info.Usage & TextureUsageFlags::ColorAttachment)
                desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            if (info.Usage & TextureUsageFlags::Storage)
                desc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
            CACAO_D3D12_CHECK(device->GetHandle()->CreateReservedResource(
                &desc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_resource)));

            UINT tileCount = 0;
            D3D12_TILE_SHAPE shape{};
            // Only the resource-wide tile count and standard shape are needed.
            device->GetHandle()->GetResourceTiling(
                m_resource.Get(), &tileCount, nullptr, &shape, nullptr, 0, nullptr);
            m_tileWidth = shape.WidthInTexels;
            m_tileHeight = shape.HeightInTexels;
            m_tileMemorySize = D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
            D3D12_HEAP_DESC heapDesc{};
            heapDesc.SizeInBytes = static_cast<UINT64>(std::max(1u, tileCount)) * m_tileMemorySize;
            heapDesc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
            heapDesc.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
            heapDesc.Flags = (desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)
                ? D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES : D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
            CACAO_D3D12_CHECK(device->GetHandle()->CreateHeap(&heapDesc, IID_PPV_ARGS(&m_heap)));

            TextureCreateInfo textureInfo{};
            textureInfo.Type = info.Depth > 1 ? TextureType::Texture3D : TextureType::Texture2D;
            textureInfo.Width = info.Width;
            textureInfo.Height = info.Height;
            textureInfo.Depth = info.Depth;
            textureInfo.MipLevels = info.MipLevels;
            textureInfo.ArrayLayers = info.ArrayLayers;
            textureInfo.Format = info.TexFormat;
            textureInfo.Usage = info.Usage;
            m_texture = std::make_shared<D3D12Texture>(device, m_resource, textureInfo);
        }

        Ref<Texture> GetTexture() const override { return m_texture; }
        uint32_t GetTileWidth() const override { return m_tileWidth; }
        uint32_t GetTileHeight() const override { return m_tileHeight; }
        uint64_t GetTileMemorySize() const override { return m_tileMemorySize; }
        void UpdateTileMappings(const std::vector<TileMapping>& mappings) override { m_pending = mappings; }

        void Bind(ID3D12CommandQueue* queue)
        {
            if (m_pending.empty())
                return;
            std::vector<D3D12_TILED_RESOURCE_COORDINATE> coordinates;
            std::vector<D3D12_TILE_REGION_SIZE> regions;
            std::vector<D3D12_TILE_RANGE_FLAGS> rangeFlags;
            std::vector<UINT> heapOffsets;
            std::vector<UINT> rangeCounts;
            for (const auto& mapping : m_pending)
            {
                D3D12_TILED_RESOURCE_COORDINATE coordinate{};
                coordinate.X = mapping.Region.X;
                coordinate.Y = mapping.Region.Y;
                coordinate.Z = mapping.Region.Z;
                coordinate.Subresource = mapping.Region.MipLevel + mapping.Region.ArrayLayer * m_texture->GetMipLevels();
                D3D12_TILE_REGION_SIZE region{};
                region.NumTiles = mapping.Region.Width * mapping.Region.Height * std::max(1u, mapping.Region.Depth);
                region.UseBox = TRUE;
                region.Width = mapping.Region.Width;
                region.Height = static_cast<UINT16>(mapping.Region.Height);
                region.Depth = static_cast<UINT16>(std::max(1u, mapping.Region.Depth));
                coordinates.push_back(coordinate);
                regions.push_back(region);
                rangeFlags.push_back(mapping.Mapped ? D3D12_TILE_RANGE_FLAG_NONE : D3D12_TILE_RANGE_FLAG_NULL);
                heapOffsets.push_back(static_cast<UINT>(mapping.MemoryOffset / m_tileMemorySize));
                rangeCounts.push_back(region.NumTiles);
            }
            ID3D12Heap* heap = m_heap.Get();
            queue->UpdateTileMappings(
                m_resource.Get(), static_cast<UINT>(coordinates.size()), coordinates.data(), regions.data(),
                heap, static_cast<UINT>(rangeFlags.size()), rangeFlags.data(), heapOffsets.data(),
                rangeCounts.data(), D3D12_TILE_MAPPING_FLAG_NONE);
            m_pending.clear();
        }

    private:
        Ref<D3D12Device> m_device;
        ComPtr<ID3D12Resource> m_resource;
        ComPtr<ID3D12Heap> m_heap;
        Ref<D3D12Texture> m_texture;
        uint32_t m_tileWidth = 1;
        uint32_t m_tileHeight = 1;
        uint64_t m_tileMemorySize = D3D12_TILED_RESOURCE_TILE_SIZE_IN_BYTES;
        std::vector<TileMapping> m_pending;
    };

    class D3D12ShadingRateImage final : public ShadingRateImage
    {
    public:
        D3D12ShadingRateImage(const Ref<D3D12Device>& device, const ShadingRateImageCreateInfo& info)
            : m_device(device)
        {
            if (!device || !device->GetHandle())
                throw std::runtime_error("Shading-rate image requires a D3D12 device");
            D3D12_FEATURE_DATA_D3D12_OPTIONS6 options{};
            CACAO_D3D12_CHECK(device->GetHandle()->CheckFeatureSupport(
                D3D12_FEATURE_D3D12_OPTIONS6, &options, sizeof(options)));
            if (options.VariableShadingRateTier < D3D12_VARIABLE_SHADING_RATE_TIER_2 ||
                !options.ShadingRateImageTileSize)
                throw std::runtime_error("D3D12 shading-rate images require variable-rate shading tier 2");
            // The rasterizer fixes the tile size on D3D12.
            m_tileSize = options.ShadingRateImageTileSize;
            const uint32_t tilesX = 1 + (std::max(1u, info.Width) - 1) / m_tileSize;
            const uint32_t tilesY = 1 + (std::max(1u, info.Height) - 1) / m_tileSize;
            m_rates.assign(static_cast<size_t>(tilesX) * tilesY, static_cast<uint8_t>(D3D12_SHADING_RATE_1X1));
            TextureCreateInfo textureInfo{};
            textureInfo.Width = tilesX;
            textureInfo.Height = tilesY;
            textureInfo.Format = Format::R8_UINT;
            textureInfo.Usage = TextureUsageFlags::Sampled | TextureUsageFlags::TransferDst;
            m_texture = std::static_pointer_cast<D3D12Texture>(device->CreateTexture(textureInfo));
            m_rowPitch = (tilesX + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1u);
            BufferCreateInfo bufferInfo{};
            bufferInfo.Size = static_cast<uint64_t>(m_rowPitch) * tilesY;
            bufferInfo.Usage = BufferUsageFlags::TransferSrc;
            bufferInfo.MemoryUsage = BufferMemoryUsage::CpuToGpu;
            m_staging = std::static_pointer_cast<D3D12Buffer>(device->CreateBuffer(bufferInfo));
            Upload();
        }

        Ref<Texture> GetTexture() const override { return m_texture; }
        uint32_t GetTileSize() const override { return m_tileSize; }
        void SetRate(uint32_t tileX, uint32_t tileY, ShadingRate rate) override
        {
            if (tileX >= m_texture->GetWidth() || tileY >= m_texture->GetHeight())
                throw std::out_of_range("Shading rate tile is outside the image");
            const size_t index = static_cast<size_t>(tileY) * m_texture->GetWidth() + tileX;
            m_rates[index] = static_cast<uint8_t>(ToD3D12Rate(rate));
        }
        void Upload() override
        {
            auto* mapped = static_cast<uint8_t*>(m_staging->Map());
            for (uint32_t y = 0; y < m_texture->GetHeight(); ++y)
                memcpy(mapped + static_cast<size_t>(y) * m_rowPitch, m_rates.data() + static_cast<size_t>(y) * m_texture->GetWidth(), m_texture->GetWidth());
            m_staging->Unmap();
            m_uploadPending = true;
        }
    private:
        friend class D3D12CommandBufferEncoder;

        void RecordUpload(ID3D12GraphicsCommandList5* commandList)
        {
            D3D12_TEXTURE_COPY_LOCATION source{};
            source.pResource = m_staging->GetHandle();
            source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            source.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8_UINT;
            source.PlacedFootprint.Footprint.Width = m_texture->GetWidth();
            source.PlacedFootprint.Footprint.Height = m_texture->GetHeight();
            source.PlacedFootprint.Footprint.Depth = 1;
            source.PlacedFootprint.Footprint.RowPitch = m_rowPitch;
            D3D12_TEXTURE_COPY_LOCATION destination{};
            destination.pResource = m_texture->GetHandle();
            destination.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            commandList->CopyTextureRegion(&destination, 0, 0, 0, &source, nullptr);
            m_uploadPending = false;
        }

        Ref<D3D12Device> m_device;
        Ref<D3D12Texture> m_texture;
        Ref<D3D12Buffer> m_staging;
        std::vector<uint8_t> m_rates;
        uint32_t m_tileSize = 16;
        UINT m_rowPitch = 0;
        bool m_uploadPending = false;
    };

    Ref<BindlessDescriptorPool> D3D12Device::CreateBindlessDescriptorPool(const BindlessPoolCreateInfo& info)
    {
        return std::make_shared<D3D12BindlessDescriptorPool>(std::static_pointer_cast<D3D12Device>(shared_from_this()), info);
    }
    Ref<SparseTexture> D3D12Device::CreateSparseTexture(const SparseTextureCreateInfo& info)
    {
        return std::make_shared<D3D12SparseTexture>(std::static_pointer_cast<D3D12Device>(shared_from_this()), info);
    }
    Ref<ShadingRateImage> D3D12Device::CreateShadingRateImage(const ShadingRateImageCreateInfo& info)
    {
        return std::make_shared<D3D12ShadingRateImage>(std::static_pointer_cast<D3D12Device>(shared_from_this()), info);
    }

    void D3D12CommandBufferEncoder::BindSparseTexture(const Ref<SparseTexture>& texture)
    {
        auto sparse = std::dynamic_pointer_cast<D3D12SparseTexture>(texture);
        auto device = std::dynamic_pointer_cast<D3D12Device>(m_device);
        auto queue = device ? std::dynamic_pointer_cast<D3D12Queue>(device->GetQueue(QueueType::Graphics, 0)) : Ref<D3D12Queue>{};
        if (!sparse || !queue)
            throw std::runtime_error("Sparse texture binding requires a D3D12 sparse texture and graphics queue");
        sparse->Bind(queue->GetHandle());
    }
    void D3D12CommandBufferEncoder::SetShadingRateImage(const Ref<ShadingRateImage>& image)
    {
        auto shading = std::dynamic_pointer_cast<D3D12ShadingRateImage>(image);
        if (!shading || shading->m_device != m_device)
            throw std::invalid_argument("Shading-rate image must belong to the command buffer's D3D12 device");
        auto& texture = *shading->m_texture;
        if (shading->m_uploadPending)
        {
            m_commandList->RSSetShadingRateImage(nullptr);
            TransitionTexture(texture, ResourceState::CopyDest);
            shading->RecordUpload(m_commandList.Get());
        }
        TransitionTexture(texture, ResourceState::ShadingRateSource);
        m_commandList->RSSetShadingRateImage(texture.GetHandle());
    }
    void D3D12CommandBufferEncoder::SetShadingRateCombiners(ShadingRateCombiner pipeline, ShadingRateCombiner primitive)
    {
        D3D12_SHADING_RATE_COMBINER combiners[2] = {ToD3D12Combiner(pipeline), ToD3D12Combiner(primitive)};
        m_commandList->RSSetShadingRate(D3D12_SHADING_RATE_1X1, combiners);
    }
}

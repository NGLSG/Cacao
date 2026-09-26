#include "BindlessDescriptors.h"
#include "SparseTexture.h"
#include "VariableRateShading.h"
#include "Impls/Vulkan/VKAdapter.h"
#include "Impls/Vulkan/VKBuffer.h"
#include "Impls/Vulkan/VKCommon.h"
#include "Impls/Vulkan/VKCommandBufferEncoder.h"
#include "Impls/Vulkan/VKDevice.h"
#include "Impls/Vulkan/VKOptionalCommands.h"
#include "Impls/Vulkan/VKSampler.h"
#include "Impls/Vulkan/VKTexture.h"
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

        struct PendingImage
        {
            uint32_t Index = 0;
            Ref<VKTextureView> View;
        };

        struct PendingBuffer
        {
            uint32_t Index = 0;
            Ref<VKBuffer> Buffer;
            uint64_t Offset = 0;
            uint64_t Size = 0;
        };

        struct PendingSampler
        {
            uint32_t Index = 0;
            Ref<VKSampler> Sampler;
        };
    }

    class VKBindlessDescriptorPool final : public BindlessDescriptorPool
    {
    public:
        VKBindlessDescriptorPool(const Ref<VKDevice>& device, const BindlessPoolCreateInfo& info)
            : m_device(device)
            , m_textureCapacity(std::max(1u, info.MaxTextures))
            , m_bufferCapacity(std::max(1u, info.MaxBuffers))
            , m_samplerCapacity(std::max(1u, info.MaxSamplers))
        {
            if (!device)
                throw std::runtime_error("Bindless descriptor pool requires a Vulkan device");
            if (!device->GetParentAdapter() ||
                !device->GetParentAdapter()->IsFeatureSupported(DeviceFeature::BindlessDescriptors))
                throw std::runtime_error("Vulkan device does not support bindless descriptors");

            const vk::DescriptorBindingFlags bindingFlags =
                vk::DescriptorBindingFlagBits::ePartiallyBound |
                vk::DescriptorBindingFlagBits::eUpdateAfterBind |
                vk::DescriptorBindingFlagBits::eVariableDescriptorCount;
            const std::array<vk::DescriptorBindingFlags, 3> flags = {bindingFlags, bindingFlags, bindingFlags};
            vk::DescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
            flagsInfo.bindingCount = static_cast<uint32_t>(flags.size());
            flagsInfo.pBindingFlags = flags.data();

            const vk::DescriptorSetLayoutBinding bindings[3] = {
                {0, vk::DescriptorType::eSampledImage, m_textureCapacity, vk::ShaderStageFlagBits::eAll, nullptr},
                {1, vk::DescriptorType::eStorageBuffer, m_bufferCapacity, vk::ShaderStageFlagBits::eAll, nullptr},
                {2, vk::DescriptorType::eSampler, m_samplerCapacity, vk::ShaderStageFlagBits::eAll, nullptr},
            };
            vk::DescriptorSetLayoutCreateInfo layoutInfo{};
            layoutInfo.pNext = &flagsInfo;
            layoutInfo.flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool;
            layoutInfo.bindingCount = 3;
            layoutInfo.pBindings = bindings;
            m_layout = device->GetHandle().createDescriptorSetLayout(layoutInfo);

            const vk::DescriptorPoolSize sizes[3] = {
                {vk::DescriptorType::eSampledImage, m_textureCapacity},
                {vk::DescriptorType::eStorageBuffer, m_bufferCapacity},
                {vk::DescriptorType::eSampler, m_samplerCapacity},
            };
            vk::DescriptorPoolCreateInfo poolInfo{};
            poolInfo.flags = vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind |
                vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet;
            poolInfo.maxSets = 1;
            poolInfo.poolSizeCount = 3;
            poolInfo.pPoolSizes = sizes;
            m_pool = device->GetHandle().createDescriptorPool(poolInfo);

            vk::DescriptorSetVariableDescriptorCountAllocateInfo variableCounts{};
            const uint32_t samplerCount = m_samplerCapacity;
            variableCounts.descriptorSetCount = 1;
            variableCounts.pDescriptorCounts = &samplerCount;
            vk::DescriptorSetAllocateInfo allocateInfo{};
            allocateInfo.pNext = &variableCounts;
            allocateInfo.descriptorPool = m_pool;
            allocateInfo.descriptorSetCount = 1;
            allocateInfo.pSetLayouts = &m_layout;
            m_set = device->GetHandle().allocateDescriptorSets(allocateInfo).front();
        }

        ~VKBindlessDescriptorPool() override
        {
            if (!m_device)
                return;
            if (m_pool)
                m_device->GetHandle().destroyDescriptorPool(m_pool);
            if (m_layout)
                m_device->GetHandle().destroyDescriptorSetLayout(m_layout);
        }

        uint32_t AddTexture(const Ref<CacaoTextureView>& view) override
        {
            auto vkView = std::dynamic_pointer_cast<VKTextureView>(view);
            if (!vkView)
                throw std::runtime_error("Bindless texture is not a Vulkan texture view");
            PendingImage pending;
            pending.Index = AcquireIndex(m_freeTextures, m_nextTexture, m_textureCapacity);
            pending.View = std::move(vkView);
            m_images.push_back(std::move(pending));
            return m_images.back().Index;
        }

        uint32_t AddBuffer(const Ref<Buffer>& buffer, uint64_t offset, uint64_t size) override
        {
            auto vkBuffer = std::dynamic_pointer_cast<VKBuffer>(buffer);
            if (!vkBuffer)
                throw std::runtime_error("Bindless buffer is not a Vulkan buffer");
            PendingBuffer pending;
            pending.Index = AcquireIndex(m_freeBuffers, m_nextBuffer, m_bufferCapacity);
            pending.Buffer = std::move(vkBuffer);
            pending.Offset = offset;
            pending.Size = size == UINT64_MAX ? pending.Buffer->GetSize() - offset : size;
            m_buffers.push_back(std::move(pending));
            return m_buffers.back().Index;
        }

        uint32_t AddSampler(const Ref<Sampler>& sampler) override
        {
            auto vkSampler = std::dynamic_pointer_cast<VKSampler>(sampler);
            if (!vkSampler)
                throw std::runtime_error("Bindless sampler is not a Vulkan sampler");
            PendingSampler pending;
            pending.Index = AcquireIndex(m_freeSamplers, m_nextSampler, m_samplerCapacity);
            pending.Sampler = std::move(vkSampler);
            m_samplers.push_back(std::move(pending));
            return m_samplers.back().Index;
        }

        void RemoveTexture(uint32_t index) override { m_freeTextures.push_back(index); }
        void RemoveBuffer(uint32_t index) override { m_freeBuffers.push_back(index); }
        void RemoveSampler(uint32_t index) override { m_freeSamplers.push_back(index); }

        void Update() override
        {
            std::vector<vk::DescriptorImageInfo> images;
            std::vector<vk::DescriptorBufferInfo> buffers;
            std::vector<vk::DescriptorImageInfo> samplers;
            std::vector<vk::WriteDescriptorSet> writes;
            images.reserve(m_images.size());
            buffers.reserve(m_buffers.size());
            samplers.reserve(m_samplers.size());
            for (const auto& item : m_images)
            {
                vk::DescriptorImageInfo image{};
                image.imageView = item.View->GetHandle();
                image.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
                images.push_back(image);
                vk::WriteDescriptorSet write{};
                write.dstSet = m_set;
                write.dstBinding = 0;
                write.dstArrayElement = item.Index;
                write.descriptorCount = 1;
                write.descriptorType = vk::DescriptorType::eSampledImage;
                write.pImageInfo = &images.back();
                writes.push_back(write);
            }
            for (const auto& item : m_buffers)
            {
                vk::DescriptorBufferInfo buffer{};
                buffer.buffer = item.Buffer->GetHandle();
                buffer.offset = item.Offset;
                buffer.range = item.Size;
                buffers.push_back(buffer);
                vk::WriteDescriptorSet write{};
                write.dstSet = m_set;
                write.dstBinding = 1;
                write.dstArrayElement = item.Index;
                write.descriptorCount = 1;
                write.descriptorType = vk::DescriptorType::eStorageBuffer;
                write.pBufferInfo = &buffers.back();
                writes.push_back(write);
            }
            for (const auto& item : m_samplers)
            {
                vk::DescriptorImageInfo sampler{};
                sampler.sampler = item.Sampler->GetHandle();
                samplers.push_back(sampler);
                vk::WriteDescriptorSet write{};
                write.dstSet = m_set;
                write.dstBinding = 2;
                write.dstArrayElement = item.Index;
                write.descriptorCount = 1;
                write.descriptorType = vk::DescriptorType::eSampler;
                write.pImageInfo = &samplers.back();
                writes.push_back(write);
            }
            if (!writes.empty())
                m_device->GetHandle().updateDescriptorSets(writes, {});
            m_images.clear();
            m_buffers.clear();
            m_samplers.clear();
        }

        vk::DescriptorSet GetHandle() const { return m_set; }

    private:
        Ref<VKDevice> m_device;
        vk::DescriptorPool m_pool;
        vk::DescriptorSetLayout m_layout;
        vk::DescriptorSet m_set;
        uint32_t m_textureCapacity = 0;
        uint32_t m_bufferCapacity = 0;
        uint32_t m_samplerCapacity = 0;
        uint32_t m_nextTexture = 0;
        uint32_t m_nextBuffer = 0;
        uint32_t m_nextSampler = 0;
        std::vector<uint32_t> m_freeTextures;
        std::vector<uint32_t> m_freeBuffers;
        std::vector<uint32_t> m_freeSamplers;
        std::vector<PendingImage> m_images;
        std::vector<PendingBuffer> m_buffers;
        std::vector<PendingSampler> m_samplers;
    };

    class VKSparseTexture final : public SparseTexture
    {
    public:
        VKSparseTexture(const Ref<VKDevice>& device, const SparseTextureCreateInfo& info)
            : m_device(device), m_info(info)
        {
            if (!device)
                throw std::runtime_error("Sparse texture requires a Vulkan device");
            auto adapter = std::dynamic_pointer_cast<VKAdapter>(device->GetParentAdapter());
            vk::PhysicalDeviceSparseImageFormatInfo2 formatInfo{};
            formatInfo.format = VKConverter::Convert(info.TexFormat);
            formatInfo.type = info.Depth > 1 ? vk::ImageType::e3D : vk::ImageType::e2D;
            formatInfo.samples = vk::SampleCountFlagBits::e1;
            formatInfo.usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
            formatInfo.tiling = vk::ImageTiling::eOptimal;
            const auto properties = adapter->GetPhysicalDevice().getSparseImageFormatProperties2(formatInfo);
            if (properties.empty())
                throw std::runtime_error("Vulkan image format does not support sparse residency");
            m_tileWidth = properties.front().properties.imageGranularity.width;
            m_tileHeight = properties.front().properties.imageGranularity.height;
            m_tileDepth = std::max(1u, properties.front().properties.imageGranularity.depth);

            vk::ImageCreateInfo imageInfo{};
            imageInfo.flags = vk::ImageCreateFlagBits::eSparseBinding |
                vk::ImageCreateFlagBits::eSparseResidency;
            imageInfo.imageType = formatInfo.type;
            imageInfo.format = formatInfo.format;
            imageInfo.extent = vk::Extent3D(info.Width, info.Height, std::max(1u, info.Depth));
            imageInfo.mipLevels = info.MipLevels;
            imageInfo.arrayLayers = info.ArrayLayers;
            imageInfo.samples = vk::SampleCountFlagBits::e1;
            imageInfo.tiling = vk::ImageTiling::eOptimal;
            imageInfo.usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst;
            imageInfo.initialLayout = vk::ImageLayout::eUndefined;
            m_image = device->GetHandle().createImage(imageInfo);

            const auto requirements = device->GetHandle().getImageSparseMemoryRequirements(m_image);
            if (requirements.empty())
                throw std::runtime_error("Vulkan sparse image has no memory requirements");
            m_requirement = requirements.front();
            m_tileMemorySize = m_requirement.formatProperties.imageGranularity.width == 0
                ? 0 : requirements.front().imageMipTailSize;
            if (m_requirement.formatProperties.imageGranularity.width != 0)
                m_tileMemorySize = device->GetHandle().getImageMemoryRequirements(m_image).alignment;
            const uint32_t tilesX = (info.Width + m_tileWidth - 1) / m_tileWidth;
            const uint32_t tilesY = (info.Height + m_tileHeight - 1) / m_tileHeight;
            const uint32_t tileCount = std::max(1u, tilesX * tilesY * info.MipLevels * info.ArrayLayers);
            VkBufferCreateInfo bufferInfo = static_cast<VkBufferCreateInfo>(vk::BufferCreateInfo(
                {}, tileCount * std::max<uint64_t>(m_tileMemorySize, 1),
                vk::BufferUsageFlagBits::eTransferSrc));
            VmaAllocationCreateInfo allocationInfo{};
            allocationInfo.usage = VMA_MEMORY_USAGE_GPU_ONLY;
            VkBuffer buffer = VK_NULL_HANDLE;
            if (vmaCreateBuffer(device->GetVmaAllocator(), &bufferInfo, &allocationInfo,
                    &buffer, &m_allocation, nullptr) != VK_SUCCESS)
                throw std::runtime_error("Failed to allocate Vulkan sparse tile memory");
            m_memoryBuffer = buffer;

            TextureCreateInfo textureInfo{};
            textureInfo.Type = info.Depth > 1 ? TextureType::Texture3D : TextureType::Texture2D;
            textureInfo.Width = info.Width;
            textureInfo.Height = info.Height;
            textureInfo.Depth = info.Depth;
            textureInfo.MipLevels = info.MipLevels;
            textureInfo.ArrayLayers = info.ArrayLayers;
            textureInfo.Format = info.TexFormat;
            textureInfo.Usage = info.Usage | TextureUsageFlags::TransferDst | TextureUsageFlags::Sampled;
            m_texture = VKTexture::CreateFromSwapchainImage(m_image, nullptr, textureInfo);
        }

        ~VKSparseTexture() override
        {
            m_texture.reset();
            if (m_device && m_allocation)
                vmaDestroyBuffer(m_device->GetVmaAllocator(), m_memoryBuffer, m_allocation);
            if (m_device && m_image)
                m_device->GetHandle().destroyImage(m_image);
        }

        Ref<Texture> GetTexture() const override { return m_texture; }
        uint32_t GetTileWidth() const override { return m_tileWidth; }
        uint32_t GetTileHeight() const override { return m_tileHeight; }
        uint64_t GetTileMemorySize() const override { return m_tileMemorySize; }

        void UpdateTileMappings(const std::vector<TileMapping>& mappings) override
        {
            m_pending = mappings;
        }

        void Bind(vk::CommandBuffer commandBuffer, vk::Queue queue)
        {
            if (m_pending.empty())
                return;
            VmaAllocationInfo allocationInfo{};
            vmaGetAllocationInfo(m_device->GetVmaAllocator(), m_allocation, &allocationInfo);
            std::vector<vk::SparseImageMemoryBind> binds;
            binds.reserve(m_pending.size());
            for (const auto& mapping : m_pending)
            {
                vk::SparseImageMemoryBind bind{};
                bind.subresource.aspectMask = vk::ImageAspectFlagBits::eColor;
                bind.subresource.mipLevel = mapping.Region.MipLevel;
                bind.subresource.arrayLayer = mapping.Region.ArrayLayer;
                bind.offset = vk::Offset3D(static_cast<int32_t>(mapping.Region.X * m_tileWidth),
                    static_cast<int32_t>(mapping.Region.Y * m_tileHeight),
                    static_cast<int32_t>(mapping.Region.Z * m_tileDepth));
                bind.extent = vk::Extent3D(mapping.Region.Width * m_tileWidth,
                    mapping.Region.Height * m_tileHeight,
                    std::max(1u, mapping.Region.Depth * m_tileDepth));
                if (mapping.Mapped)
                {
                    bind.memory = allocationInfo.deviceMemory;
                    bind.memoryOffset = allocationInfo.offset + mapping.MemoryOffset;
                }
                binds.push_back(bind);
            }
            vk::SparseImageMemoryBindInfo imageBind{};
            imageBind.image = m_image;
            imageBind.bindCount = static_cast<uint32_t>(binds.size());
            imageBind.pBinds = binds.data();
            vk::BindSparseInfo sparseInfo{};
            sparseInfo.imageBindCount = 1;
            sparseInfo.pImageBinds = &imageBind;
            queue.bindSparse(sparseInfo, nullptr);
            (void)commandBuffer;
            m_pending.clear();
        }

    private:
        Ref<VKDevice> m_device;
        SparseTextureCreateInfo m_info;
        vk::Image m_image;
        Ref<VKTexture> m_texture;
        VmaAllocation m_allocation = nullptr;
        vk::Buffer m_memoryBuffer;
        vk::SparseImageMemoryRequirements m_requirement{};
        uint32_t m_tileWidth = 1;
        uint32_t m_tileHeight = 1;
        uint32_t m_tileDepth = 1;
        uint64_t m_tileMemorySize = 0;
        std::vector<TileMapping> m_pending;
    };

    class VKShadingRateImage final : public ShadingRateImage
    {
    public:
        VKShadingRateImage(const Ref<VKDevice>& device, const ShadingRateImageCreateInfo& info)
            : m_device(device), m_tileSize(info.TileSize == 0 ? 16u : info.TileSize)
        {
            if (!device || !device->GetParentAdapter() ||
                !device->GetParentAdapter()->IsFeatureSupported(DeviceFeature::VariableRateShading))
                throw std::runtime_error("Vulkan device does not support variable-rate shading");
            const uint32_t tilesX = std::max(1u, (info.Width + m_tileSize - 1) / m_tileSize);
            const uint32_t tilesY = std::max(1u, (info.Height + m_tileSize - 1) / m_tileSize);
            m_rates.assign(static_cast<size_t>(tilesX) * tilesY, static_cast<uint8_t>(ShadingRate::Rate1x1));
            TextureCreateInfo textureInfo{};
            textureInfo.Width = tilesX;
            textureInfo.Height = tilesY;
            textureInfo.Format = Format::R8_UINT;
            textureInfo.Usage = TextureUsageFlags::Sampled | TextureUsageFlags::TransferDst |
                TextureUsageFlags::Storage;
            m_texture = std::static_pointer_cast<VKTexture>(device->CreateTexture(textureInfo));
            BufferCreateInfo bufferInfo{};
            bufferInfo.Size = m_rates.size();
            bufferInfo.Usage = BufferUsageFlags::TransferSrc;
            bufferInfo.MemoryUsage = BufferMemoryUsage::CpuToGpu;
            m_staging = std::static_pointer_cast<VKBuffer>(device->CreateBuffer(bufferInfo));
        }

        Ref<Texture> GetTexture() const override { return m_texture; }
        uint32_t GetTileSize() const override { return m_tileSize; }

        void SetRate(uint32_t tileX, uint32_t tileY, ShadingRate rate) override
        {
            const size_t index = static_cast<size_t>(tileY) * m_texture->GetWidth() + tileX;
            if (index >= m_rates.size())
                throw std::out_of_range("Shading rate tile is outside the image");
            m_rates[index] = static_cast<uint8_t>(rate);
        }

        void Upload() override
        {
            void* mapped = m_staging->Map();
            memcpy(mapped, m_rates.data(), m_rates.size());
            m_staging->Flush(0, m_rates.size());
            m_staging->Unmap();
            m_uploadPending = true;
        }

        static VkFragmentShadingRateCombinerOpKHR ToVkCombiner(ShadingRateCombiner combiner)
        {
            switch (combiner)
            {
            case ShadingRateCombiner::Override: return VK_FRAGMENT_SHADING_RATE_COMBINER_OP_REPLACE_KHR;
            case ShadingRateCombiner::Min: return VK_FRAGMENT_SHADING_RATE_COMBINER_OP_MIN_KHR;
            case ShadingRateCombiner::Max: return VK_FRAGMENT_SHADING_RATE_COMBINER_OP_MAX_KHR;
            case ShadingRateCombiner::Sum: return VK_FRAGMENT_SHADING_RATE_COMBINER_OP_MUL_KHR;
            case ShadingRateCombiner::Passthrough:
            default: return VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR;
            }
        }

        void SetCombiners(ShadingRateCombiner pipelineCombiner, ShadingRateCombiner primitiveCombiner)
        {
            m_pipelineCombiner = pipelineCombiner;
            m_primitiveCombiner = primitiveCombiner;
        }

        void Record(vk::CommandBuffer commandBuffer)
        {
            if (m_uploadPending)
            {
                vk::BufferImageCopy copy{};
                copy.imageExtent = vk::Extent3D(m_texture->GetWidth(), m_texture->GetHeight(), 1);
                copy.imageSubresource.aspectMask = vk::ImageAspectFlagBits::eColor;
                copy.imageSubresource.layerCount = 1;
                commandBuffer.copyBufferToImage(m_staging->GetHandle(), m_texture->GetHandle(),
                    vk::ImageLayout::eTransferDstOptimal, copy);
                m_uploadPending = false;
            }
            vk::ImageSubresourceLayers layers{};
            layers.aspectMask = vk::ImageAspectFlagBits::eColor;
            layers.layerCount = 1;
            auto command = ResolveVKOptionalCommand<PFN_vkCmdSetFragmentShadingRateKHR>(
                m_device->GetHandle(), "vkCmdSetFragmentShadingRateKHR", nullptr);
            const VkExtent2D fragmentSize{1, 1};
            const VkFragmentShadingRateCombinerOpKHR combiners[2] = {
                ToVkCombiner(m_pipelineCombiner),
                ToVkCombiner(m_primitiveCombiner)
            };
            command(static_cast<VkCommandBuffer>(commandBuffer), &fragmentSize, combiners);
            (void)layers;
        }

    private:
        Ref<VKDevice> m_device;
        Ref<VKTexture> m_texture;
        Ref<VKBuffer> m_staging;
        std::vector<uint8_t> m_rates;
        uint32_t m_tileSize = 16;
        bool m_uploadPending = false;
        ShadingRateCombiner m_pipelineCombiner = ShadingRateCombiner::Passthrough;
        ShadingRateCombiner m_primitiveCombiner = ShadingRateCombiner::Override;
    };

    Ref<BindlessDescriptorPool> VKDevice::CreateBindlessDescriptorPool(const BindlessPoolCreateInfo& info)
    {
        return std::make_shared<VKBindlessDescriptorPool>(
            std::static_pointer_cast<VKDevice>(shared_from_this()), info);
    }

    Ref<SparseTexture> VKDevice::CreateSparseTexture(const SparseTextureCreateInfo& info)
    {
        return std::make_shared<VKSparseTexture>(
            std::static_pointer_cast<VKDevice>(shared_from_this()), info);
    }

    Ref<ShadingRateImage> VKDevice::CreateShadingRateImage(const ShadingRateImageCreateInfo& info)
    {
        return std::make_shared<VKShadingRateImage>(
            std::static_pointer_cast<VKDevice>(shared_from_this()), info);
    }

    void VKCommandBufferEncoder::BindSparseTexture(const Ref<SparseTexture>& texture)
    {
        auto sparse = std::dynamic_pointer_cast<VKSparseTexture>(texture);
        if (!sparse)
            throw std::runtime_error("Sparse texture is not a Vulkan sparse texture");
        sparse->Bind(m_commandBuffer, m_device->GetHandle().getQueue(m_device->m_graphicsQueueFamilyIndex, 0));
    }

    void VKCommandBufferEncoder::SetShadingRateImage(const Ref<ShadingRateImage>& image)
    {
        auto shading = std::dynamic_pointer_cast<VKShadingRateImage>(image);
        if (!shading)
            throw std::runtime_error("Shading-rate image is not a Vulkan shading-rate image");
        shading->Record(m_commandBuffer);
        m_activeShadingRate = std::move(shading);
    }

    void VKCommandBufferEncoder::SetShadingRateCombiners(
        ShadingRateCombiner pipeline, ShadingRateCombiner primitive)
    {
        if (!m_activeShadingRate)
            throw std::runtime_error("Set a Vulkan shading-rate image before changing its combiners");
        m_activeShadingRate->SetCombiners(pipeline, primitive);
        m_activeShadingRate->Record(m_commandBuffer);
    }
}

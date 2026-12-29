#include "CacaoC.h"
#include "Cacao.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <limits>
#include <memory>
#include <string>
#include <vector>

struct CacaoInstance_T { Cacao::Ref<Cacao::Instance> value; };
struct CacaoAdapter_T { Cacao::Ref<Cacao::Adapter> value; };
struct CacaoDevice_T { Cacao::Ref<Cacao::Device> value; };
struct CacaoQueue_T { Cacao::Ref<Cacao::Queue> value; };
struct CacaoSurface_T { Cacao::Ref<Cacao::Surface> value; };
struct CacaoSwapchain_T { Cacao::Ref<Cacao::Swapchain> value; };
struct CacaoBuffer_T { Cacao::Ref<Cacao::Buffer> value; };
struct CacaoTexture_T { Cacao::Ref<Cacao::Texture> value; };
struct CacaoTextureView_T { Cacao::Ref<Cacao::CacaoTextureView> value; };
struct CacaoSampler_T { Cacao::Ref<Cacao::Sampler> value; };
struct CacaoShaderCompiler_T { Cacao::Ref<Cacao::ShaderCompiler> value; };
struct CacaoShaderModule_T { Cacao::Ref<Cacao::ShaderModule> value; };
struct CacaoDescriptorSetLayout_T { Cacao::Ref<Cacao::DescriptorSetLayout> value; };
struct CacaoDescriptorPool_T { Cacao::Ref<Cacao::DescriptorPool> value; };
struct CacaoDescriptorSet_T { Cacao::Ref<Cacao::DescriptorSet> value; };
struct CacaoPipelineLayout_T { Cacao::Ref<Cacao::PipelineLayout> value; };
struct CacaoGraphicsPipeline_T { Cacao::Ref<Cacao::GraphicsPipeline> value; };
struct CacaoComputePipeline_T { Cacao::Ref<Cacao::ComputePipeline> value; };
struct CacaoAccelerationStructure_T { Cacao::Ref<Cacao::AccelerationStructure> value; };
struct CacaoRayTracingPipeline_T { Cacao::Ref<Cacao::RayTracingPipeline> value; };
struct CacaoShaderBindingTable_T { Cacao::Ref<Cacao::ShaderBindingTable> value; };
struct CacaoCommandEncoder_T { Cacao::Ref<Cacao::CommandBufferEncoder> value; };
struct CacaoSynchronization_T { Cacao::Ref<Cacao::Synchronization> value; };
struct CacaoTimelineSemaphore_T { Cacao::Ref<Cacao::TimelineSemaphore> value; };
struct CacaoQueryPool_T { Cacao::Ref<Cacao::QueryPool> value; };

namespace
{
    thread_local std::string g_last_error;

    template <typename THandle, typename TObject>
    THandle* wrap(Cacao::Ref<TObject> value)
    {
        if (!value)
        {
            return nullptr;
        }
        auto* handle = new THandle();
        handle->value = std::move(value);
        return handle;
    }

    template <typename THandle>
    void release(THandle* handle)
    {
        delete handle;
    }

    CacaoResult set_error(CacaoResult result, const char* message)
    {
        g_last_error = message ? message : "";
        return result;
    }

    CacaoResult set_error(CacaoResult result, const std::string& message)
    {
        g_last_error = message;
        return result;
    }

    CacaoResult ok()
    {
        g_last_error.clear();
        return CACAO_OK;
    }

    CacaoResult invalid_argument(const char* message)
    {
        return set_error(CACAO_ERROR_INVALID_ARGUMENT, message);
    }

    CacaoResult null_handle(const char* message)
    {
        return set_error(CACAO_ERROR_NULL_HANDLE, message);
    }

    CacaoResult exception_result(const std::exception& e)
    {
        return set_error(CACAO_ERROR_EXCEPTION, e.what());
    }

    CacaoResult unknown_exception()
    {
        return set_error(CACAO_ERROR_UNKNOWN, "Unknown Cacao exception");
    }

    CacaoResult map_result(Cacao::Result result)
    {
        switch (result)
        {
        case Cacao::Result::Success: return CACAO_OK;
        case Cacao::Result::Timeout: return CACAO_STATUS_TIMEOUT;
        case Cacao::Result::NotReady: return CACAO_STATUS_NOT_READY;
        case Cacao::Result::Suboptimal: return CACAO_STATUS_SUBOPTIMAL;
        case Cacao::Result::OutOfDate: return CACAO_STATUS_OUT_OF_DATE;
        case Cacao::Result::DeviceLost: return CACAO_STATUS_DEVICE_LOST;
        case Cacao::Result::Error: return CACAO_STATUS_ERROR;
        default: return CACAO_ERROR_UNKNOWN;
        }
    }

    Cacao::Extent2D to_extent(const CacaoExtent2D& extent)
    {
        return {extent.width, extent.height};
    }

    CacaoExtent2D from_extent(const Cacao::Extent2D& extent)
    {
        return {extent.width, extent.height};
    }

    Cacao::Rect2D to_rect(const CacaoRect2D& rect)
    {
        return {rect.offset_x, rect.offset_y, rect.width, rect.height};
    }

    Cacao::SurfaceTransform to_surface_transform(const CacaoSurfaceTransform& transform)
    {
        Cacao::SurfaceTransform out;
        out.rotation = static_cast<Cacao::SurfaceRotation>(transform.rotation);
        out.flipHorizontal = transform.flip_horizontal;
        out.flipVertical = transform.flip_vertical;
        return out;
    }

    CacaoSurfaceTransform from_surface_transform(const Cacao::SurfaceTransform& transform)
    {
        return {
            static_cast<uint32_t>(transform.rotation),
            transform.flipHorizontal,
            transform.flipVertical,
        };
    }

    Cacao::NativeWindowHandle to_native_window(const CacaoNativeWindowHandle& window)
    {
        Cacao::NativeWindowHandle out;
#if defined(_WIN32)
        out.hWnd = window.hwnd;
        out.hInst = window.hinstance;
#elif defined(__APPLE__)
        out.metalLayer = window.metal_layer;
#elif defined(__linux__) && !defined(__ANDROID__)
#if defined(USE_WAYLAND)
        out.wlDisplay = static_cast<wl_display*>(window.wayland_display);
        out.wlSurface = static_cast<wl_surface*>(window.wayland_surface);
#elif defined(USE_XCB)
        out.xcbConnection = static_cast<xcb_connection_t*>(window.xcb_connection);
        out.xcbWindow = window.xcb_window;
#elif defined(USE_XLIB)
        out.x11Display = static_cast<Display*>(window.x11_display);
        out.x11Window = window.x11_window;
#endif
#elif defined(__ANDROID__)
        out.aNativeWindow = window.android_native_window;
#endif
        return out;
    }

    std::vector<Cacao::InstanceFeature> to_instance_features(const uint32_t* features, uint32_t count)
    {
        std::vector<Cacao::InstanceFeature> out;
        out.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            out.push_back(static_cast<Cacao::InstanceFeature>(features[i]));
        }
        return out;
    }

    std::vector<Cacao::DeviceFeature> to_device_features(const uint32_t* features, uint32_t count)
    {
        std::vector<Cacao::DeviceFeature> out;
        out.reserve(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            out.push_back(static_cast<Cacao::DeviceFeature>(features[i]));
        }
        return out;
    }

    Cacao::QueueRequest to_queue_request(const CacaoQueueRequest& request)
    {
        Cacao::QueueRequest out;
        out.Type = static_cast<Cacao::QueueType>(request.type);
        out.Count = request.count;
        out.Priority = request.priority;
        return out;
    }

    Cacao::DeviceCreateInfo to_device_create_info(const CacaoDeviceCreateInfo& info)
    {
        Cacao::DeviceCreateInfo out;
        out.EnabledFeatures = to_device_features(info.enabled_features, info.enabled_feature_count);
        out.QueueRequests.reserve(info.queue_request_count);
        for (uint32_t i = 0; i < info.queue_request_count; ++i)
        {
            out.QueueRequests.push_back(to_queue_request(info.queue_requests[i]));
        }
        out.CompatibleSurface = info.compatible_surface ? info.compatible_surface->value : nullptr;
        out.Next = info.next;
        return out;
    }

    Cacao::SwapchainCreateInfo to_swapchain_create_info(const CacaoSwapchainCreateInfo& info)
    {
        Cacao::SwapchainCreateInfo out;
        out.Extent = to_extent(info.extent);
        out.Format = static_cast<Cacao::Format>(info.format);
        out.ColorSpace = static_cast<Cacao::ColorSpace>(info.color_space);
        out.PresentMode = static_cast<Cacao::PresentMode>(info.present_mode);
        out.MinImageCount = info.min_image_count;
        out.PreTransform = to_surface_transform(info.pre_transform);
        out.CompositeAlpha = static_cast<Cacao::CompositeAlpha>(info.composite_alpha);
        out.Usage = static_cast<Cacao::SwapchainUsageFlags>(info.usage);
        out.Clipped = info.clipped;
        out.CompatibleSurface = info.compatible_surface ? info.compatible_surface->value : nullptr;
        out.ImageArrayLayers = info.image_array_layers;
        return out;
    }

    Cacao::BufferCreateInfo to_buffer_create_info(const CacaoBufferCreateInfo& info)
    {
        Cacao::BufferCreateInfo out;
        out.Size = info.size;
        out.Usage = static_cast<Cacao::BufferUsageFlags>(info.usage);
        out.MemoryUsage = static_cast<Cacao::BufferMemoryUsage>(info.memory_usage);
        out.Name = info.name ? info.name : "";
        out.InitialData = info.initial_data;
        return out;
    }

    Cacao::TextureCreateInfo to_texture_create_info(const CacaoTextureCreateInfo& info)
    {
        Cacao::TextureCreateInfo out;
        out.Type = static_cast<Cacao::TextureType>(info.type);
        out.Width = info.width;
        out.Height = info.height;
        out.Depth = info.depth;
        out.ArrayLayers = info.array_layers;
        out.MipLevels = info.mip_levels;
        out.Format = static_cast<Cacao::Format>(info.format);
        out.Usage = static_cast<Cacao::TextureUsageFlags>(info.usage);
        out.InitialState = static_cast<Cacao::ResourceState>(info.initial_state);
        out.SampleCount = static_cast<Cacao::SampleCount>(info.sample_count);
        out.Name = info.name ? info.name : "";
        out.InitialData = info.initial_data;
        return out;
    }

    Cacao::TextureViewDesc to_texture_view_desc(const CacaoTextureViewDesc& desc)
    {
        Cacao::TextureViewDesc out;
        out.ViewType = static_cast<Cacao::TextureType>(desc.view_type);
        out.FormatOverride = static_cast<Cacao::Format>(desc.format_override);
        out.BaseMipLevel = desc.base_mip_level;
        out.MipLevelCount = desc.mip_level_count;
        out.BaseArrayLayer = desc.base_array_layer;
        out.ArrayLayerCount = desc.array_layer_count;
        out.Aspect = static_cast<Cacao::AspectMask>(desc.aspect);
        out.Name = desc.name ? desc.name : "";
        return out;
    }

    CacaoTextureViewDesc from_texture_view_desc(const Cacao::TextureViewDesc& desc)
    {
        return {
            static_cast<uint32_t>(desc.ViewType),
            static_cast<uint32_t>(desc.FormatOverride),
            desc.BaseMipLevel,
            desc.MipLevelCount,
            desc.BaseArrayLayer,
            desc.ArrayLayerCount,
            static_cast<uint32_t>(desc.Aspect),
            nullptr,
        };
    }

    Cacao::SamplerCreateInfo to_sampler_create_info(const CacaoSamplerCreateInfo& info)
    {
        Cacao::SamplerCreateInfo out;
        out.MagFilter = static_cast<Cacao::Filter>(info.mag_filter);
        out.MinFilter = static_cast<Cacao::Filter>(info.min_filter);
        out.MipmapMode = static_cast<Cacao::SamplerMipmapMode>(info.mipmap_mode);
        out.AddressModeU = static_cast<Cacao::SamplerAddressMode>(info.address_mode_u);
        out.AddressModeV = static_cast<Cacao::SamplerAddressMode>(info.address_mode_v);
        out.AddressModeW = static_cast<Cacao::SamplerAddressMode>(info.address_mode_w);
        out.MipLodBias = info.mip_lod_bias;
        out.MinLod = info.min_lod;
        out.MaxLod = info.max_lod;
        out.AnisotropyEnable = info.anisotropy_enable;
        out.MaxAnisotropy = info.max_anisotropy;
        out.CompareEnable = info.compare_enable;
        out.CompareOp = static_cast<Cacao::CompareOp>(info.compare_op);
        out.BorderColor = static_cast<Cacao::BorderColor>(info.border_color);
        out.UnnormalizedCoordinates = info.unnormalized_coordinates;
        out.Name = info.name ? info.name : "";
        return out;
    }

    Cacao::ShaderCreateInfo to_shader_create_info(const CacaoShaderCreateInfo& info)
    {
        Cacao::ShaderCreateInfo out;
        out.SourcePath = info.source_path ? info.source_path : "";
        out.EntryPoint = info.entry_point ? info.entry_point : "main";
        out.Stage = static_cast<Cacao::ShaderStage>(info.stage);
        out.Profile = info.profile ? info.profile : "";
        return out;
    }

    Cacao::DescriptorSetLayoutBinding to_descriptor_set_layout_binding(const CacaoDescriptorSetLayoutBinding& binding)
    {
        Cacao::DescriptorSetLayoutBinding out;
        out.Binding = binding.binding;
        out.Type = static_cast<Cacao::DescriptorType>(binding.type);
        out.Count = binding.count;
        out.StageFlags = static_cast<Cacao::ShaderStage>(binding.stage_flags);
        return out;
    }

    Cacao::DescriptorSetLayoutCreateInfo to_descriptor_set_layout_create_info(const CacaoDescriptorSetLayoutCreateInfo& info)
    {
        Cacao::DescriptorSetLayoutCreateInfo out;
        out.SupportBindless = info.support_bindless;
        out.Bindings.reserve(info.binding_count);
        for (uint32_t i = 0; i < info.binding_count; ++i)
        {
            out.Bindings.push_back(to_descriptor_set_layout_binding(info.bindings[i]));
        }
        return out;
    }

    Cacao::DescriptorPoolCreateInfo to_descriptor_pool_create_info(const CacaoDescriptorPoolCreateInfo& info)
    {
        Cacao::DescriptorPoolCreateInfo out;
        out.MaxSets = info.max_sets;
        out.PoolSizes.reserve(info.pool_size_count);
        for (uint32_t i = 0; i < info.pool_size_count; ++i)
        {
            out.PoolSizes.push_back({static_cast<Cacao::DescriptorType>(info.pool_sizes[i].type), info.pool_sizes[i].count});
        }
        return out;
    }

    Cacao::BufferWriteInfo to_buffer_write_info(const CacaoBufferWriteInfo& info)
    {
        Cacao::BufferWriteInfo out;
        out.Binding = info.binding;
        out.Buffer = info.buffer ? info.buffer->value : nullptr;
        out.Offset = info.offset;
        out.Stride = info.stride;
        out.Size = info.size;
        out.Type = static_cast<Cacao::DescriptorType>(info.type);
        out.ArrayElement = info.array_element;
        return out;
    }

    Cacao::TextureWriteInfo to_texture_write_info(const CacaoTextureWriteInfo& info)
    {
        Cacao::TextureWriteInfo out;
        out.Binding = info.binding;
        out.TextureView = info.texture_view ? info.texture_view->value : nullptr;
        out.Layout = static_cast<Cacao::ResourceState>(info.layout);
        out.Type = static_cast<Cacao::DescriptorType>(info.type);
        out.Sampler = info.sampler ? info.sampler->value : nullptr;
        out.ArrayElement = info.array_element;
        return out;
    }

    Cacao::SamplerWriteInfo to_sampler_write_info(const CacaoSamplerWriteInfo& info)
    {
        Cacao::SamplerWriteInfo out;
        out.Binding = info.binding;
        out.Sampler = info.sampler ? info.sampler->value : nullptr;
        out.ArrayElement = info.array_element;
        return out;
    }

    Cacao::PipelineLayoutCreateInfo to_pipeline_layout_create_info(const CacaoPipelineLayoutCreateInfo& info)
    {
        Cacao::PipelineLayoutCreateInfo out;
        out.SetLayouts.reserve(info.set_layout_count);
        for (uint32_t i = 0; i < info.set_layout_count; ++i)
        {
            out.SetLayouts.push_back(info.set_layouts[i] ? info.set_layouts[i]->value : nullptr);
        }
        out.PushConstantRanges.reserve(info.push_constant_range_count);
        for (uint32_t i = 0; i < info.push_constant_range_count; ++i)
        {
            out.PushConstantRanges.push_back({
                static_cast<Cacao::ShaderStage>(info.push_constant_ranges[i].stage_flags),
                info.push_constant_ranges[i].offset,
                info.push_constant_ranges[i].size,
            });
        }
        return out;
    }

    Cacao::VertexInputBinding to_vertex_input_binding(const CacaoVertexInputBinding& binding)
    {
        return {binding.binding, binding.stride, static_cast<Cacao::VertexInputRate>(binding.input_rate)};
    }

    Cacao::VertexInputAttribute to_vertex_input_attribute(const CacaoVertexInputAttribute& attribute)
    {
        Cacao::VertexInputAttribute out;
        out.Location = attribute.location;
        out.Binding = attribute.binding;
        out.Format = static_cast<Cacao::Format>(attribute.format);
        out.Offset = attribute.offset;
        out.SemanticName = attribute.semantic_name ? attribute.semantic_name : "TEXCOORD";
        out.SemanticIndex = attribute.semantic_index;
        return out;
    }

    Cacao::ColorBlendAttachmentState to_color_blend_attachment(const CacaoColorBlendAttachmentState& attachment)
    {
        Cacao::ColorBlendAttachmentState out;
        out.BlendEnable = attachment.blend_enable;
        out.SrcColorBlendFactor = static_cast<Cacao::BlendFactor>(attachment.src_color_blend_factor);
        out.DstColorBlendFactor = static_cast<Cacao::BlendFactor>(attachment.dst_color_blend_factor);
        out.ColorBlendOp = static_cast<Cacao::BlendOp>(attachment.color_blend_op);
        out.SrcAlphaBlendFactor = static_cast<Cacao::BlendFactor>(attachment.src_alpha_blend_factor);
        out.DstAlphaBlendFactor = static_cast<Cacao::BlendFactor>(attachment.dst_alpha_blend_factor);
        out.AlphaBlendOp = static_cast<Cacao::BlendOp>(attachment.alpha_blend_op);
        out.ColorWriteMask = static_cast<Cacao::ColorComponentFlags>(attachment.color_write_mask);
        return out;
    }

    Cacao::StencilOpState to_stencil_op_state(const CacaoStencilOpState& state)
    {
        Cacao::StencilOpState out;
        out.FailOp = static_cast<Cacao::StencilOp>(state.fail_op);
        out.PassOp = static_cast<Cacao::StencilOp>(state.pass_op);
        out.DepthFailOp = static_cast<Cacao::StencilOp>(state.depth_fail_op);
        out.CompareOp = static_cast<Cacao::CompareOp>(state.compare_op);
        out.CompareMask = state.compare_mask;
        out.WriteMask = state.write_mask;
        out.Reference = state.reference;
        return out;
    }

    Cacao::GraphicsPipelineCreateInfo to_graphics_pipeline_create_info(const CacaoGraphicsPipelineCreateInfo& info)
    {
        Cacao::GraphicsPipelineCreateInfo out;
        out.Shaders.reserve(info.shader_count);
        for (uint32_t i = 0; i < info.shader_count; ++i)
        {
            out.Shaders.push_back(info.shaders[i] ? info.shaders[i]->value : nullptr);
        }
        out.VertexBindings.reserve(info.vertex_binding_count);
        for (uint32_t i = 0; i < info.vertex_binding_count; ++i)
        {
            out.VertexBindings.push_back(to_vertex_input_binding(info.vertex_bindings[i]));
        }
        out.VertexAttributes.reserve(info.vertex_attribute_count);
        for (uint32_t i = 0; i < info.vertex_attribute_count; ++i)
        {
            out.VertexAttributes.push_back(to_vertex_input_attribute(info.vertex_attributes[i]));
        }
        out.InputAssembly.Topology = static_cast<Cacao::PrimitiveTopology>(info.topology);
        out.InputAssembly.PrimitiveRestartEnable = info.primitive_restart_enable;
        out.Rasterizer.PolygonMode = static_cast<Cacao::PolygonMode>(info.polygon_mode);
        out.Rasterizer.CullMode = static_cast<Cacao::CullMode>(info.cull_mode);
        out.Rasterizer.FrontFace = static_cast<Cacao::FrontFace>(info.front_face);
        out.Rasterizer.LineWidth = info.line_width;
        out.DepthStencil.DepthTestEnable = info.depth_test_enable;
        out.DepthStencil.DepthWriteEnable = info.depth_write_enable;
        out.DepthStencil.DepthCompareOp = static_cast<Cacao::CompareOp>(info.depth_compare_op);
        out.DepthStencil.StencilTestEnable = info.stencil_test_enable;
        out.DepthStencil.Front = to_stencil_op_state(info.stencil_front);
        out.DepthStencil.Back = to_stencil_op_state(info.stencil_back);
        out.DepthStencil.StencilReadMask = info.stencil_read_mask;
        out.DepthStencil.StencilWriteMask = info.stencil_write_mask;
        out.ColorBlend.Attachments.reserve(info.color_blend_attachment_count);
        for (uint32_t i = 0; i < info.color_blend_attachment_count; ++i)
        {
            out.ColorBlend.Attachments.push_back(to_color_blend_attachment(info.color_blend_attachments[i]));
        }
        out.ColorAttachmentFormats.reserve(info.color_attachment_format_count);
        for (uint32_t i = 0; i < info.color_attachment_format_count; ++i)
        {
            out.ColorAttachmentFormats.push_back(static_cast<Cacao::Format>(info.color_attachment_formats[i]));
        }
        out.DepthStencilFormat = static_cast<Cacao::Format>(info.depth_stencil_format);
        out.Multisample.RasterizationSamples = info.sample_count;
        out.Layout = info.layout ? info.layout->value : nullptr;
        return out;
    }

    Cacao::ComputePipelineCreateInfo to_compute_pipeline_create_info(const CacaoComputePipelineCreateInfo& info)
    {
        Cacao::ComputePipelineCreateInfo out;
        out.ComputeShader = info.compute_shader ? info.compute_shader->value : nullptr;
        out.Layout = info.layout ? info.layout->value : nullptr;
        return out;
    }

    Cacao::RenderingAttachmentInfo to_rendering_attachment(const CacaoRenderingAttachmentInfo& attachment)
    {
        Cacao::RenderingAttachmentInfo out;
        out.Texture = attachment.texture ? attachment.texture->value : nullptr;
        out.LoadOp = static_cast<Cacao::AttachmentLoadOp>(attachment.load_op);
        out.StoreOp = static_cast<Cacao::AttachmentStoreOp>(attachment.store_op);
        out.ClearValue.Color[0] = attachment.clear_value.color[0];
        out.ClearValue.Color[1] = attachment.clear_value.color[1];
        out.ClearValue.Color[2] = attachment.clear_value.color[2];
        out.ClearValue.Color[3] = attachment.clear_value.color[3];
        out.ClearDepthStencil.Depth = attachment.clear_value.depth;
        out.ClearDepthStencil.Stencil = attachment.clear_value.stencil;
        return out;
    }

    Cacao::RenderingInfo to_rendering_info(const CacaoRenderingInfo& info)
    {
        Cacao::RenderingInfo out;
        out.RenderArea = to_rect(info.render_area);
        out.ColorAttachments.reserve(info.color_attachment_count);
        for (uint32_t i = 0; i < info.color_attachment_count; ++i)
        {
            out.ColorAttachments.push_back(to_rendering_attachment(info.color_attachments[i]));
        }
        if (info.depth_attachment)
        {
            out.DepthAttachment = std::make_shared<Cacao::RenderingAttachmentInfo>(to_rendering_attachment(*info.depth_attachment));
        }
        if (info.stencil_attachment)
        {
            out.StencilAttachment = std::make_shared<Cacao::RenderingAttachmentInfo>(to_rendering_attachment(*info.stencil_attachment));
        }
        out.LayerCount = info.layer_count;
        return out;
    }

    Cacao::AccelerationStructureGeometryDesc to_acceleration_structure_geometry_desc(const CacaoAccelerationStructureGeometryDesc& desc)
    {
        Cacao::AccelerationStructureGeometryDesc out;
        out.VertexBuffer = desc.vertex_buffer ? desc.vertex_buffer->value : nullptr;
        out.VertexOffset = desc.vertex_offset;
        out.VertexStride = desc.vertex_stride;
        out.VertexCount = desc.vertex_count;
        out.VertexFormat = static_cast<Cacao::Format>(desc.vertex_format);
        out.IndexBuffer = desc.index_buffer ? desc.index_buffer->value : nullptr;
        out.IndexOffset = desc.index_offset;
        out.IndexCount = desc.index_count;
        out.IndexFormat = static_cast<Cacao::IndexType>(desc.index_format);
        out.TransformBuffer = desc.transform_buffer ? desc.transform_buffer->value : nullptr;
        out.TransformOffset = desc.transform_offset;
        out.Opaque = desc.opaque;
        return out;
    }

    Cacao::AccelerationStructureInstance to_acceleration_structure_instance(const CacaoAccelerationStructureInstance& instance)
    {
        Cacao::AccelerationStructureInstance out;
        for (uint32_t row = 0; row < 3; ++row)
        {
            for (uint32_t col = 0; col < 4; ++col)
            {
                out.Transform[row][col] = instance.transform[row * 4 + col];
            }
        }
        out.InstanceID = instance.instance_id;
        out.Mask = instance.mask;
        out.ShaderBindingTableOffset = instance.shader_binding_table_offset;
        out.Flags = instance.flags;
        out.AccelerationStructureAddress = instance.acceleration_structure_address;
        return out;
    }

    Cacao::AccelerationStructureCreateInfo to_acceleration_structure_create_info(const CacaoAccelerationStructureCreateInfo& info)
    {
        Cacao::AccelerationStructureCreateInfo out;
        out.Type = static_cast<Cacao::AccelerationStructureType>(info.type);
        out.Geometries.reserve(info.geometry_count);
        for (uint32_t i = 0; i < info.geometry_count; ++i)
        {
            out.Geometries.push_back(to_acceleration_structure_geometry_desc(info.geometries[i]));
        }
        out.Instances.reserve(info.instance_count);
        for (uint32_t i = 0; i < info.instance_count; ++i)
        {
            out.Instances.push_back(to_acceleration_structure_instance(info.instances[i]));
        }
        out.AllowUpdate = info.allow_update;
        out.PreferFastTrace = info.prefer_fast_trace;
        return out;
    }

    Cacao::RayTracingPipelineCreateInfo to_ray_tracing_pipeline_create_info(const CacaoRayTracingPipelineCreateInfo& info)
    {
        Cacao::RayTracingPipelineCreateInfo out;
        out.Shaders.reserve(info.shader_count);
        for (uint32_t i = 0; i < info.shader_count; ++i)
        {
            out.Shaders.push_back(info.shaders[i] ? info.shaders[i]->value : nullptr);
        }
        out.MaxRecursionDepth = info.max_recursion_depth;
        out.Layout = info.layout ? info.layout->value : nullptr;
        return out;
    }

    Cacao::CMemoryBarrier to_memory_barrier(const CacaoMemoryBarrier& barrier)
    {
        return {
            static_cast<Cacao::ResourceState>(barrier.old_state),
            static_cast<Cacao::ResourceState>(barrier.new_state),
        };
    }

    Cacao::BufferBarrier to_buffer_barrier(const CacaoBufferBarrier& barrier)
    {
        Cacao::BufferBarrier out;
        out.Buffer = barrier.buffer ? barrier.buffer->value : nullptr;
        out.OldState = static_cast<Cacao::ResourceState>(barrier.old_state);
        out.NewState = static_cast<Cacao::ResourceState>(barrier.new_state);
        out.Offset = barrier.offset;
        out.Size = barrier.size;
        out.SrcQueueFamily = barrier.src_queue_family;
        out.DstQueueFamily = barrier.dst_queue_family;
        return out;
    }

    Cacao::TextureBarrier to_texture_barrier(const CacaoTextureBarrier& barrier)
    {
        Cacao::TextureBarrier out;
        out.Texture = barrier.texture ? barrier.texture->value : nullptr;
        out.OldState = static_cast<Cacao::ResourceState>(barrier.old_state);
        out.NewState = static_cast<Cacao::ResourceState>(barrier.new_state);
        out.SubresourceRange.BaseMipLevel = barrier.base_mip_level;
        out.SubresourceRange.LevelCount = barrier.level_count;
        out.SubresourceRange.BaseArrayLayer = barrier.base_array_layer;
        out.SubresourceRange.LayerCount = barrier.layer_count;
        out.SubresourceRange.AspectMask = static_cast<Cacao::ImageAspectFlags>(barrier.aspect_mask);
        out.SrcQueueFamily = barrier.src_queue_family;
        out.DstQueueFamily = barrier.dst_queue_family;
        return out;
    }

    Cacao::QueryPoolCreateInfo to_query_pool_create_info(const CacaoQueryPoolCreateInfo& info)
    {
        Cacao::QueryPoolCreateInfo out;
        out.Type = static_cast<Cacao::QueryType>(info.type);
        out.Count = info.count;
        return out;
    }

    Cacao::BufferImageCopy to_buffer_image_copy(const CacaoBufferImageCopy& copy)
    {
        Cacao::BufferImageCopy out;
        out.BufferOffset = copy.buffer_offset;
        out.BufferRowLength = copy.buffer_row_length;
        out.BufferImageHeight = copy.buffer_image_height;
        out.ImageSubresource.AspectMask = static_cast<Cacao::ImageAspectFlags>(copy.aspect_mask);
        out.ImageSubresource.MipLevel = copy.mip_level;
        out.ImageSubresource.BaseArrayLayer = copy.base_array_layer;
        out.ImageSubresource.LayerCount = copy.layer_count;
        out.ImageOffsetX = copy.image_offset_x;
        out.ImageOffsetY = copy.image_offset_y;
        out.ImageOffsetZ = copy.image_offset_z;
        out.ImageExtentWidth = copy.image_extent_width;
        out.ImageExtentHeight = copy.image_extent_height;
        out.ImageExtentDepth = copy.image_extent_depth;
        return out;
    }

    template <typename F>
    CacaoResult guard(F&& f)
    {
        try
        {
            return f();
        }
        catch (const std::exception& e)
        {
            return exception_result(e);
        }
        catch (...)
        {
            return unknown_exception();
        }
    }
}

extern "C"
{
    CACAO_C_API uint32_t CACAO_CALL cacao_get_abi_version(void)
    {
        return 1;
    }

    CACAO_C_API const char* CACAO_CALL cacao_get_last_error(void)
    {
        return g_last_error.c_str();
    }

    CACAO_C_API void CACAO_CALL cacao_clear_last_error(void)
    {
        g_last_error.clear();
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_instance_create(const CacaoInstanceCreateInfo* info, CacaoInstance* out_instance)
    {
        return guard([&]() -> CacaoResult {
            if (!info || !out_instance) return invalid_argument("cacao_instance_create requires info and out_instance");
            Cacao::InstanceCreateInfo create_info;
            create_info.type = static_cast<Cacao::BackendType>(info->backend_type);
            create_info.applicationName = info->application_name ? info->application_name : "Cacao App";
            create_info.appVersion = info->app_version;
            create_info.enabledFeatures = to_instance_features(info->enabled_features, info->enabled_feature_count);
            auto instance = Cacao::Instance::Create(create_info);
            if (!instance) return set_error(CACAO_ERROR_BACKEND, "Cacao::Instance::Create returned null");
            *out_instance = wrap<CacaoInstance_T>(instance);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_instance_release(CacaoInstance instance)
    {
        release(instance);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_instance_get_backend_type(CacaoInstance instance, uint32_t* out_backend_type)
    {
        return guard([&]() -> CacaoResult {
            if (!instance) return null_handle("cacao_instance_get_backend_type requires instance");
            if (!out_backend_type) return invalid_argument("cacao_instance_get_backend_type requires out_backend_type");
            *out_backend_type = static_cast<uint32_t>(instance->value->GetType());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_instance_enumerate_adapters(CacaoInstance instance, CacaoAdapter* out_adapters, uint32_t* inout_count)
    {
        return guard([&]() -> CacaoResult {
            if (!instance) return null_handle("cacao_instance_enumerate_adapters requires instance");
            if (!inout_count) return invalid_argument("cacao_instance_enumerate_adapters requires inout_count");
            auto adapters = instance->value->EnumerateAdapters();
            const uint32_t required = static_cast<uint32_t>(adapters.size());
            if (!out_adapters || *inout_count < required)
            {
                *inout_count = required;
                return CACAO_ERROR_INSUFFICIENT_BUFFER;
            }
            for (uint32_t i = 0; i < required; ++i)
            {
                out_adapters[i] = wrap<CacaoAdapter_T>(adapters[i]);
            }
            *inout_count = required;
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_instance_create_surface(CacaoInstance instance, const CacaoNativeWindowHandle* native_window, CacaoSurface* out_surface)
    {
        return guard([&]() -> CacaoResult {
            if (!instance) return null_handle("cacao_instance_create_surface requires instance");
            if (!native_window || !out_surface) return invalid_argument("cacao_instance_create_surface requires native_window and out_surface");
            auto surface = instance->value->CreateSurface(to_native_window(*native_window));
            if (!surface) return set_error(CACAO_ERROR_BACKEND, "CreateSurface returned null");
            *out_surface = wrap<CacaoSurface_T>(surface);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_instance_create_shader_compiler(CacaoInstance instance, CacaoShaderCompiler* out_compiler)
    {
        return guard([&]() -> CacaoResult {
            if (!instance) return null_handle("cacao_instance_create_shader_compiler requires instance");
            if (!out_compiler) return invalid_argument("cacao_instance_create_shader_compiler requires out_compiler");
            auto compiler = instance->value->CreateShaderCompiler();
            if (!compiler) return set_error(CACAO_ERROR_BACKEND, "CreateShaderCompiler returned null");
            *out_compiler = wrap<CacaoShaderCompiler_T>(compiler);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_adapter_release(CacaoAdapter adapter)
    {
        release(adapter);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_adapter_get_properties(CacaoAdapter adapter, CacaoAdapterProperties* out_properties)
    {
        return guard([&]() -> CacaoResult {
            if (!adapter) return null_handle("cacao_adapter_get_properties requires adapter");
            if (!out_properties) return invalid_argument("cacao_adapter_get_properties requires out_properties");
            auto props = adapter->value->GetProperties();
            out_properties->device_id = props.deviceID;
            out_properties->vendor_id = props.vendorID;
            std::memset(out_properties->name, 0, sizeof(out_properties->name));
            std::strncpy(out_properties->name, props.name.c_str(), sizeof(out_properties->name) - 1);
            out_properties->adapter_type = static_cast<uint32_t>(props.type);
            out_properties->dedicated_video_memory = props.dedicatedVideoMemory;
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_adapter_get_type(CacaoAdapter adapter, uint32_t* out_type)
    {
        return guard([&]() -> CacaoResult {
            if (!adapter) return null_handle("cacao_adapter_get_type requires adapter");
            if (!out_type) return invalid_argument("cacao_adapter_get_type requires out_type");
            *out_type = static_cast<uint32_t>(adapter->value->GetAdapterType());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_adapter_is_feature_supported(CacaoAdapter adapter, uint32_t feature, bool* out_supported)
    {
        return guard([&]() -> CacaoResult {
            if (!adapter) return null_handle("cacao_adapter_is_feature_supported requires adapter");
            if (!out_supported) return invalid_argument("cacao_adapter_is_feature_supported requires out_supported");
            *out_supported = adapter->value->IsFeatureSupported(static_cast<Cacao::DeviceFeature>(feature));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_adapter_find_queue_family_index(CacaoAdapter adapter, uint32_t queue_type, uint32_t* out_index)
    {
        return guard([&]() -> CacaoResult {
            if (!adapter) return null_handle("cacao_adapter_find_queue_family_index requires adapter");
            if (!out_index) return invalid_argument("cacao_adapter_find_queue_family_index requires out_index");
            *out_index = adapter->value->FindQueueFamilyIndex(static_cast<Cacao::QueueType>(queue_type));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_adapter_create_device(CacaoAdapter adapter, const CacaoDeviceCreateInfo* info, CacaoDevice* out_device)
    {
        return guard([&]() -> CacaoResult {
            if (!adapter) return null_handle("cacao_adapter_create_device requires adapter");
            if (!info || !out_device) return invalid_argument("cacao_adapter_create_device requires info and out_device");
            auto device = adapter->value->CreateDevice(to_device_create_info(*info));
            if (!device) return set_error(CACAO_ERROR_BACKEND, "CreateDevice returned null");
            *out_device = wrap<CacaoDevice_T>(device);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_device_release(CacaoDevice device)
    {
        release(device);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_get_queue(CacaoDevice device, uint32_t queue_type, uint32_t index, CacaoQueue* out_queue)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_get_queue requires device");
            if (!out_queue) return invalid_argument("cacao_device_get_queue requires out_queue");
            auto queue = device->value->GetQueue(static_cast<Cacao::QueueType>(queue_type), index);
            if (!queue) return set_error(CACAO_ERROR_BACKEND, "GetQueue returned null");
            *out_queue = wrap<CacaoQueue_T>(queue);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_swapchain(CacaoDevice device, const CacaoSwapchainCreateInfo* info, CacaoSwapchain* out_swapchain)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_swapchain requires device");
            if (!info || !out_swapchain) return invalid_argument("cacao_device_create_swapchain requires info and out_swapchain");
            auto swapchain = device->value->CreateSwapchain(to_swapchain_create_info(*info));
            if (!swapchain) return set_error(CACAO_ERROR_BACKEND, "CreateSwapchain returned null");
            *out_swapchain = wrap<CacaoSwapchain_T>(swapchain);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_synchronization(CacaoDevice device, uint32_t max_frames_in_flight, CacaoSynchronization* out_sync)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_synchronization requires device");
            if (!out_sync) return invalid_argument("cacao_device_create_synchronization requires out_sync");
            auto sync = device->value->CreateSynchronization(max_frames_in_flight);
            if (!sync) return set_error(CACAO_ERROR_BACKEND, "CreateSynchronization returned null");
            *out_sync = wrap<CacaoSynchronization_T>(sync);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_timeline_semaphore(CacaoDevice device, uint64_t initial_value, CacaoTimelineSemaphore* out_semaphore)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_timeline_semaphore requires device");
            if (!out_semaphore) return invalid_argument("cacao_device_create_timeline_semaphore requires out_semaphore");
            auto semaphore = device->value->CreateTimelineSemaphore(initial_value);
            if (!semaphore) return set_error(CACAO_ERROR_BACKEND, "CreateTimelineSemaphore returned null");
            *out_semaphore = wrap<CacaoTimelineSemaphore_T>(semaphore);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_query_pool(CacaoDevice device, const CacaoQueryPoolCreateInfo* info, CacaoQueryPool* out_pool)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_query_pool requires device");
            if (!info || !out_pool) return invalid_argument("cacao_device_create_query_pool requires info and out_pool");
            auto pool = device->value->CreateQueryPool(to_query_pool_create_info(*info));
            if (!pool) return set_error(CACAO_ERROR_BACKEND, "CreateQueryPool returned null");
            *out_pool = wrap<CacaoQueryPool_T>(pool);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_buffer(CacaoDevice device, const CacaoBufferCreateInfo* info, CacaoBuffer* out_buffer)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_buffer requires device");
            if (!info || !out_buffer) return invalid_argument("cacao_device_create_buffer requires info and out_buffer");
            auto buffer = device->value->CreateBuffer(to_buffer_create_info(*info));
            if (!buffer) return set_error(CACAO_ERROR_BACKEND, "CreateBuffer returned null");
            *out_buffer = wrap<CacaoBuffer_T>(buffer);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_texture(CacaoDevice device, const CacaoTextureCreateInfo* info, CacaoTexture* out_texture)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_texture requires device");
            if (!info || !out_texture) return invalid_argument("cacao_device_create_texture requires info and out_texture");
            auto texture = device->value->CreateTexture(to_texture_create_info(*info));
            if (!texture) return set_error(CACAO_ERROR_BACKEND, "CreateTexture returned null");
            *out_texture = wrap<CacaoTexture_T>(texture);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_sampler(CacaoDevice device, const CacaoSamplerCreateInfo* info, CacaoSampler* out_sampler)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_sampler requires device");
            if (!info || !out_sampler) return invalid_argument("cacao_device_create_sampler requires info and out_sampler");
            auto sampler = device->value->CreateSampler(to_sampler_create_info(*info));
            if (!sampler) return set_error(CACAO_ERROR_BACKEND, "CreateSampler returned null");
            *out_sampler = wrap<CacaoSampler_T>(sampler);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_descriptor_set_layout(CacaoDevice device, const CacaoDescriptorSetLayoutCreateInfo* info, CacaoDescriptorSetLayout* out_layout)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_descriptor_set_layout requires device");
            if (!info || !out_layout) return invalid_argument("cacao_device_create_descriptor_set_layout requires info and out_layout");
            auto layout = device->value->CreateDescriptorSetLayout(to_descriptor_set_layout_create_info(*info));
            if (!layout) return set_error(CACAO_ERROR_BACKEND, "CreateDescriptorSetLayout returned null");
            *out_layout = wrap<CacaoDescriptorSetLayout_T>(layout);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_descriptor_pool(CacaoDevice device, const CacaoDescriptorPoolCreateInfo* info, CacaoDescriptorPool* out_pool)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_descriptor_pool requires device");
            if (!info || !out_pool) return invalid_argument("cacao_device_create_descriptor_pool requires info and out_pool");
            auto pool = device->value->CreateDescriptorPool(to_descriptor_pool_create_info(*info));
            if (!pool) return set_error(CACAO_ERROR_BACKEND, "CreateDescriptorPool returned null");
            *out_pool = wrap<CacaoDescriptorPool_T>(pool);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_pipeline_layout(CacaoDevice device, const CacaoPipelineLayoutCreateInfo* info, CacaoPipelineLayout* out_layout)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_pipeline_layout requires device");
            if (!info || !out_layout) return invalid_argument("cacao_device_create_pipeline_layout requires info and out_layout");
            auto layout = device->value->CreatePipelineLayout(to_pipeline_layout_create_info(*info));
            if (!layout) return set_error(CACAO_ERROR_BACKEND, "CreatePipelineLayout returned null");
            *out_layout = wrap<CacaoPipelineLayout_T>(layout);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_graphics_pipeline(CacaoDevice device, const CacaoGraphicsPipelineCreateInfo* info, CacaoGraphicsPipeline* out_pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_graphics_pipeline requires device");
            if (!info || !out_pipeline) return invalid_argument("cacao_device_create_graphics_pipeline requires info and out_pipeline");
            auto pipeline = device->value->CreateGraphicsPipeline(to_graphics_pipeline_create_info(*info));
            if (!pipeline) return set_error(CACAO_ERROR_BACKEND, "CreateGraphicsPipeline returned null");
            *out_pipeline = wrap<CacaoGraphicsPipeline_T>(pipeline);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_compute_pipeline(CacaoDevice device, const CacaoComputePipelineCreateInfo* info, CacaoComputePipeline* out_pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_compute_pipeline requires device");
            if (!info || !out_pipeline) return invalid_argument("cacao_device_create_compute_pipeline requires info and out_pipeline");
            auto pipeline = device->value->CreateComputePipeline(to_compute_pipeline_create_info(*info));
            if (!pipeline) return set_error(CACAO_ERROR_BACKEND, "CreateComputePipeline returned null");
            *out_pipeline = wrap<CacaoComputePipeline_T>(pipeline);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_acceleration_structure(CacaoDevice device, const CacaoAccelerationStructureCreateInfo* info, CacaoAccelerationStructure* out_acceleration_structure)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_acceleration_structure requires device");
            if (!info || !out_acceleration_structure) return invalid_argument("cacao_device_create_acceleration_structure requires info and out_acceleration_structure");
            if (!info->geometries && info->geometry_count > 0) return invalid_argument("cacao_device_create_acceleration_structure requires geometries when geometry_count > 0");
            if (!info->instances && info->instance_count > 0) return invalid_argument("cacao_device_create_acceleration_structure requires instances when instance_count > 0");
            auto acceleration_structure = device->value->CreateAccelerationStructure(to_acceleration_structure_create_info(*info));
            if (!acceleration_structure) return set_error(CACAO_ERROR_BACKEND, "CreateAccelerationStructure returned null");
            *out_acceleration_structure = wrap<CacaoAccelerationStructure_T>(acceleration_structure);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_ray_tracing_pipeline(CacaoDevice device, const CacaoRayTracingPipelineCreateInfo* info, CacaoRayTracingPipeline* out_pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_ray_tracing_pipeline requires device");
            if (!info || !out_pipeline) return invalid_argument("cacao_device_create_ray_tracing_pipeline requires info and out_pipeline");
            if (!info->shaders && info->shader_count > 0) return invalid_argument("cacao_device_create_ray_tracing_pipeline requires shaders when shader_count > 0");
            auto pipeline = device->value->CreateRayTracingPipeline(to_ray_tracing_pipeline_create_info(*info));
            if (!pipeline) return set_error(CACAO_ERROR_BACKEND, "CreateRayTracingPipeline returned null");
            *out_pipeline = wrap<CacaoRayTracingPipeline_T>(pipeline);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_shader_binding_table(CacaoDevice device, CacaoRayTracingPipeline pipeline, uint32_t ray_gen_count, uint32_t miss_count, uint32_t hit_group_count, uint32_t callable_count, CacaoShaderBindingTable* out_sbt)
    {
        return guard([&]() -> CacaoResult {
            if (!device || !pipeline) return null_handle("cacao_device_create_shader_binding_table requires device and pipeline");
            if (!out_sbt) return invalid_argument("cacao_device_create_shader_binding_table requires out_sbt");
            auto sbt = device->value->CreateShaderBindingTable(pipeline->value, ray_gen_count, miss_count, hit_group_count, callable_count);
            if (!sbt) return set_error(CACAO_ERROR_BACKEND, "CreateShaderBindingTable returned null");
            *out_sbt = wrap<CacaoShaderBindingTable_T>(sbt);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_device_create_command_encoder(CacaoDevice device, uint32_t command_buffer_type, CacaoCommandEncoder* out_encoder)
    {
        return guard([&]() -> CacaoResult {
            if (!device) return null_handle("cacao_device_create_command_encoder requires device");
            if (!out_encoder) return invalid_argument("cacao_device_create_command_encoder requires out_encoder");
            auto encoder = device->value->CreateCommandBufferEncoder(static_cast<Cacao::CommandBufferType>(command_buffer_type));
            if (!encoder) return set_error(CACAO_ERROR_BACKEND, "CreateCommandBufferEncoder returned null");
            *out_encoder = wrap<CacaoCommandEncoder_T>(encoder);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_queue_release(CacaoQueue queue)
    {
        release(queue);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_queue_submit(CacaoQueue queue, CacaoCommandEncoder command, CacaoSynchronization sync, uint32_t frame_index)
    {
        return guard([&]() -> CacaoResult {
            if (!queue || !command || !sync) return null_handle("cacao_queue_submit requires queue, command and sync");
            queue->value->Submit(command->value, sync->value, frame_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_queue_submit_simple(CacaoQueue queue, CacaoCommandEncoder command)
    {
        return guard([&]() -> CacaoResult {
            if (!queue || !command) return null_handle("cacao_queue_submit_simple requires queue and command");
            queue->value->Submit(command->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_queue_wait_idle(CacaoQueue queue)
    {
        return guard([&]() -> CacaoResult {
            if (!queue) return null_handle("cacao_queue_wait_idle requires queue");
            queue->value->WaitIdle();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_surface_release(CacaoSurface surface)
    {
        release(surface);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_surface_get_capabilities(CacaoSurface surface, CacaoAdapter adapter, CacaoSurfaceCapabilities* out_caps)
    {
        return guard([&]() -> CacaoResult {
            if (!surface || !adapter) return null_handle("cacao_surface_get_capabilities requires surface and adapter");
            if (!out_caps) return invalid_argument("cacao_surface_get_capabilities requires out_caps");
            auto caps = surface->value->GetCapabilities(adapter->value);
            out_caps->min_image_count = caps.minImageCount;
            out_caps->max_image_count = caps.maxImageCount;
            out_caps->current_extent = from_extent(caps.currentExtent);
            out_caps->min_image_extent = from_extent(caps.minImageExtent);
            out_caps->max_image_extent = from_extent(caps.maxImageExtent);
            out_caps->current_transform = from_surface_transform(caps.currentTransform);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_surface_get_supported_present_modes(CacaoSurface surface, CacaoAdapter adapter, uint32_t* out_modes, uint32_t* inout_count)
    {
        return guard([&]() -> CacaoResult {
            if (!surface || !adapter) return null_handle("cacao_surface_get_supported_present_modes requires surface and adapter");
            if (!inout_count) return invalid_argument("cacao_surface_get_supported_present_modes requires inout_count");
            const auto modes = surface->value->GetSupportedPresentModes(adapter->value);
            const auto required = static_cast<uint32_t>(modes.size());
            if (!out_modes || *inout_count < required)
            {
                *inout_count = required;
                return CACAO_ERROR_INSUFFICIENT_BUFFER;
            }
            for (uint32_t i = 0; i < required; ++i) out_modes[i] = static_cast<uint32_t>(modes[i]);
            *inout_count = required;
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_swapchain_release(CacaoSwapchain swapchain)
    {
        release(swapchain);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_acquire_next_image(CacaoSwapchain swapchain, CacaoSynchronization sync, uint32_t frame_index, uint32_t* out_image_index)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain || !sync) return null_handle("cacao_swapchain_acquire_next_image requires swapchain and sync");
            if (!out_image_index) return invalid_argument("cacao_swapchain_acquire_next_image requires out_image_index");
            int image_index = 0;
            auto result = swapchain->value->AcquireNextImage(sync->value, static_cast<int>(frame_index), image_index);
            *out_image_index = static_cast<uint32_t>(image_index);
            return map_result(result);
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_present(CacaoSwapchain swapchain, CacaoQueue queue, CacaoSynchronization sync, uint32_t frame_index)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain || !queue || !sync) return null_handle("cacao_swapchain_present requires swapchain, queue and sync");
            return map_result(swapchain->value->Present(queue->value, sync->value, frame_index));
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_get_back_buffer(CacaoSwapchain swapchain, uint32_t index, CacaoTexture* out_texture)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain) return null_handle("cacao_swapchain_get_back_buffer requires swapchain");
            if (!out_texture) return invalid_argument("cacao_swapchain_get_back_buffer requires out_texture");
            auto texture = swapchain->value->GetBackBuffer(index);
            if (!texture) return set_error(CACAO_ERROR_BACKEND, "GetBackBuffer returned null");
            *out_texture = wrap<CacaoTexture_T>(texture);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_get_image_count(CacaoSwapchain swapchain, uint32_t* out_count)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain) return null_handle("cacao_swapchain_get_image_count requires swapchain");
            if (!out_count) return invalid_argument("cacao_swapchain_get_image_count requires out_count");
            *out_count = swapchain->value->GetImageCount();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_get_extent(CacaoSwapchain swapchain, CacaoExtent2D* out_extent)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain) return null_handle("cacao_swapchain_get_extent requires swapchain");
            if (!out_extent) return invalid_argument("cacao_swapchain_get_extent requires out_extent");
            *out_extent = from_extent(swapchain->value->GetExtent());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_get_format(CacaoSwapchain swapchain, uint32_t* out_format)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain) return null_handle("cacao_swapchain_get_format requires swapchain");
            if (!out_format) return invalid_argument("cacao_swapchain_get_format requires out_format");
            *out_format = static_cast<uint32_t>(swapchain->value->GetFormat());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_swapchain_get_present_mode(CacaoSwapchain swapchain, uint32_t* out_mode)
    {
        return guard([&]() -> CacaoResult {
            if (!swapchain) return null_handle("cacao_swapchain_get_present_mode requires swapchain");
            if (!out_mode) return invalid_argument("cacao_swapchain_get_present_mode requires out_mode");
            *out_mode = static_cast<uint32_t>(swapchain->value->GetPresentMode());
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_sync_release(CacaoSynchronization sync)
    {
        release(sync);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_sync_wait_for_frame(CacaoSynchronization sync, uint32_t frame_index)
    {
        return guard([&]() -> CacaoResult {
            if (!sync) return null_handle("cacao_sync_wait_for_frame requires sync");
            sync->value->WaitForFrame(frame_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_sync_reset_frame_fence(CacaoSynchronization sync, uint32_t frame_index)
    {
        return guard([&]() -> CacaoResult {
            if (!sync) return null_handle("cacao_sync_reset_frame_fence requires sync");
            sync->value->ResetFrameFence(frame_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_sync_wait_idle(CacaoSynchronization sync)
    {
        return guard([&]() -> CacaoResult {
            if (!sync) return null_handle("cacao_sync_wait_idle requires sync");
            sync->value->WaitIdle();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_sync_get_max_frames_in_flight(CacaoSynchronization sync, uint32_t* out_count)
    {
        return guard([&]() -> CacaoResult {
            if (!sync) return null_handle("cacao_sync_get_max_frames_in_flight requires sync");
            if (!out_count) return invalid_argument("cacao_sync_get_max_frames_in_flight requires out_count");
            *out_count = sync->value->GetMaxFramesInFlight();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_timeline_semaphore_release(CacaoTimelineSemaphore semaphore)
    {
        release(semaphore);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_timeline_semaphore_signal(CacaoTimelineSemaphore semaphore, uint64_t value)
    {
        return guard([&]() -> CacaoResult {
            if (!semaphore) return null_handle("cacao_timeline_semaphore_signal requires semaphore");
            semaphore->value->Signal(value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_timeline_semaphore_wait(CacaoTimelineSemaphore semaphore, uint64_t value, uint64_t timeout_ns)
    {
        return guard([&]() -> CacaoResult {
            if (!semaphore) return null_handle("cacao_timeline_semaphore_wait requires semaphore");
            semaphore->value->Wait(value, timeout_ns);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_timeline_semaphore_get_value(CacaoTimelineSemaphore semaphore, uint64_t* out_value)
    {
        return guard([&]() -> CacaoResult {
            if (!semaphore) return null_handle("cacao_timeline_semaphore_get_value requires semaphore");
            if (!out_value) return invalid_argument("cacao_timeline_semaphore_get_value requires out_value");
            *out_value = semaphore->value->GetValue();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_query_pool_release(CacaoQueryPool pool)
    {
        release(pool);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_query_pool_reset(CacaoQueryPool pool, uint32_t first_query, uint32_t count)
    {
        return guard([&]() -> CacaoResult {
            if (!pool) return null_handle("cacao_query_pool_reset requires pool");
            pool->value->Reset(first_query, count);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_query_pool_get_results(CacaoQueryPool pool, uint32_t first_query, uint32_t query_count, uint64_t* out_results, bool wait)
    {
        return guard([&]() -> CacaoResult {
            if (!pool) return null_handle("cacao_query_pool_get_results requires pool");
            if (!out_results && query_count > 0) return invalid_argument("cacao_query_pool_get_results requires out_results when query_count > 0");
            std::vector<uint64_t> results;
            pool->value->GetResults(first_query, query_count, results, wait);
            if (results.size() < query_count) return set_error(CACAO_ERROR_BACKEND, "GetResults returned fewer values than requested");
            std::memcpy(out_results, results.data(), sizeof(uint64_t) * query_count);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_query_pool_get_type(CacaoQueryPool pool, uint32_t* out_type)
    {
        return guard([&]() -> CacaoResult {
            if (!pool) return null_handle("cacao_query_pool_get_type requires pool");
            if (!out_type) return invalid_argument("cacao_query_pool_get_type requires out_type");
            *out_type = static_cast<uint32_t>(pool->value->GetType());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_query_pool_get_count(CacaoQueryPool pool, uint32_t* out_count)
    {
        return guard([&]() -> CacaoResult {
            if (!pool) return null_handle("cacao_query_pool_get_count requires pool");
            if (!out_count) return invalid_argument("cacao_query_pool_get_count requires out_count");
            *out_count = pool->value->GetCount();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_buffer_release(CacaoBuffer buffer)
    {
        release(buffer);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_map(CacaoBuffer buffer, void** out_data)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_map requires buffer");
            if (!out_data) return invalid_argument("cacao_buffer_map requires out_data");
            *out_data = buffer->value->Map();
            return *out_data ? ok() : set_error(CACAO_ERROR_BACKEND, "Buffer::Map returned null");
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_unmap(CacaoBuffer buffer)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_unmap requires buffer");
            buffer->value->Unmap();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_flush(CacaoBuffer buffer, uint64_t offset, uint64_t size)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_flush requires buffer");
            buffer->value->Flush(offset, size);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_get_size(CacaoBuffer buffer, uint64_t* out_size)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_get_size requires buffer");
            if (!out_size) return invalid_argument("cacao_buffer_get_size requires out_size");
            *out_size = buffer->value->GetSize();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_get_usage(CacaoBuffer buffer, uint32_t* out_usage)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_get_usage requires buffer");
            if (!out_usage) return invalid_argument("cacao_buffer_get_usage requires out_usage");
            *out_usage = static_cast<uint32_t>(buffer->value->GetUsage());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_get_memory_usage(CacaoBuffer buffer, uint32_t* out_memory_usage)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_get_memory_usage requires buffer");
            if (!out_memory_usage) return invalid_argument("cacao_buffer_get_memory_usage requires out_memory_usage");
            *out_memory_usage = static_cast<uint32_t>(buffer->value->GetMemoryUsage());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_get_device_address(CacaoBuffer buffer, uint64_t* out_address)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_get_device_address requires buffer");
            if (!out_address) return invalid_argument("cacao_buffer_get_device_address requires out_address");
            *out_address = buffer->value->GetDeviceAddress();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_buffer_write(CacaoBuffer buffer, const void* data, uint64_t size, uint64_t offset)
    {
        return guard([&]() -> CacaoResult {
            if (!buffer) return null_handle("cacao_buffer_write requires buffer");
            if (!data && size > 0) return invalid_argument("cacao_buffer_write requires data when size > 0");
            if (offset > buffer->value->GetSize() || size > buffer->value->GetSize() - offset) return invalid_argument("cacao_buffer_write range exceeds buffer size");
            auto* mapped = static_cast<uint8_t*>(buffer->value->Map());
            if (!mapped) return set_error(CACAO_ERROR_BACKEND, "Buffer::Map returned null");
            std::memcpy(mapped + offset, data, static_cast<size_t>(size));
            buffer->value->Flush(offset, size);
            buffer->value->Unmap();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_texture_release(CacaoTexture texture)
    {
        release(texture);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_width(CacaoTexture texture, uint32_t* out_width)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_width requires texture");
            if (!out_width) return invalid_argument("cacao_texture_get_width requires out_width");
            *out_width = texture->value->GetWidth();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_height(CacaoTexture texture, uint32_t* out_height)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_height requires texture");
            if (!out_height) return invalid_argument("cacao_texture_get_height requires out_height");
            *out_height = texture->value->GetHeight();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_depth(CacaoTexture texture, uint32_t* out_depth)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_depth requires texture");
            if (!out_depth) return invalid_argument("cacao_texture_get_depth requires out_depth");
            *out_depth = texture->value->GetDepth();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_mip_levels(CacaoTexture texture, uint32_t* out_mip_levels)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_mip_levels requires texture");
            if (!out_mip_levels) return invalid_argument("cacao_texture_get_mip_levels requires out_mip_levels");
            *out_mip_levels = texture->value->GetMipLevels();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_array_layers(CacaoTexture texture, uint32_t* out_array_layers)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_array_layers requires texture");
            if (!out_array_layers) return invalid_argument("cacao_texture_get_array_layers requires out_array_layers");
            *out_array_layers = texture->value->GetArrayLayers();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_format(CacaoTexture texture, uint32_t* out_format)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_format requires texture");
            if (!out_format) return invalid_argument("cacao_texture_get_format requires out_format");
            *out_format = static_cast<uint32_t>(texture->value->GetFormat());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_type(CacaoTexture texture, uint32_t* out_type)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_type requires texture");
            if (!out_type) return invalid_argument("cacao_texture_get_type requires out_type");
            *out_type = static_cast<uint32_t>(texture->value->GetType());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_sample_count(CacaoTexture texture, uint32_t* out_sample_count)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_sample_count requires texture");
            if (!out_sample_count) return invalid_argument("cacao_texture_get_sample_count requires out_sample_count");
            *out_sample_count = static_cast<uint32_t>(texture->value->GetSampleCount());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_usage(CacaoTexture texture, uint32_t* out_usage)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_usage requires texture");
            if (!out_usage) return invalid_argument("cacao_texture_get_usage requires out_usage");
            *out_usage = static_cast<uint32_t>(texture->value->GetUsage());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_current_state(CacaoTexture texture, uint32_t* out_state)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_current_state requires texture");
            if (!out_state) return invalid_argument("cacao_texture_get_current_state requires out_state");
            *out_state = static_cast<uint32_t>(texture->value->GetCurrentState());
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_create_view(CacaoTexture texture, const CacaoTextureViewDesc* desc, CacaoTextureView* out_view)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_create_view requires texture");
            if (!desc || !out_view) return invalid_argument("cacao_texture_create_view requires desc and out_view");
            auto view = texture->value->CreateView(to_texture_view_desc(*desc));
            if (!view) return set_error(CACAO_ERROR_BACKEND, "CreateView returned null");
            *out_view = wrap<CacaoTextureView_T>(view);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_create_default_view_if_needed(CacaoTexture texture)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_create_default_view_if_needed requires texture");
            texture->value->CreateDefaultViewIfNeeded();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_get_default_view(CacaoTexture texture, CacaoTextureView* out_view)
    {
        return guard([&]() -> CacaoResult {
            if (!texture) return null_handle("cacao_texture_get_default_view requires texture");
            if (!out_view) return invalid_argument("cacao_texture_get_default_view requires out_view");
            auto view = texture->value->GetDefaultView();
            if (!view) return set_error(CACAO_ERROR_BACKEND, "GetDefaultView returned null");
            *out_view = wrap<CacaoTextureView_T>(view);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_texture_view_release(CacaoTextureView view)
    {
        release(view);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_view_get_texture(CacaoTextureView view, CacaoTexture* out_texture)
    {
        return guard([&]() -> CacaoResult {
            if (!view) return null_handle("cacao_texture_view_get_texture requires view");
            if (!out_texture) return invalid_argument("cacao_texture_view_get_texture requires out_texture");
            auto texture = view->value->GetTexture();
            if (!texture) return set_error(CACAO_ERROR_BACKEND, "GetTexture returned null");
            *out_texture = wrap<CacaoTexture_T>(texture);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_texture_view_get_desc(CacaoTextureView view, CacaoTextureViewDesc* out_desc)
    {
        return guard([&]() -> CacaoResult {
            if (!view) return null_handle("cacao_texture_view_get_desc requires view");
            if (!out_desc) return invalid_argument("cacao_texture_view_get_desc requires out_desc");
            *out_desc = from_texture_view_desc(view->value->GetDesc());
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_sampler_release(CacaoSampler sampler)
    {
        release(sampler);
    }

    CACAO_C_API void CACAO_CALL cacao_shader_compiler_release(CacaoShaderCompiler compiler)
    {
        release(compiler);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_shader_compiler_set_cache_directory(CacaoShaderCompiler compiler, const char* path)
    {
        return guard([&]() -> CacaoResult {
            if (!compiler) return null_handle("cacao_shader_compiler_set_cache_directory requires compiler");
            if (!path) return invalid_argument("cacao_shader_compiler_set_cache_directory requires path");
            compiler->value->SetCacheDirectory(path);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_shader_compiler_compile_or_load(CacaoShaderCompiler compiler, CacaoDevice device, const CacaoShaderCreateInfo* info, CacaoShaderModule* out_shader)
    {
        return guard([&]() -> CacaoResult {
            if (!compiler || !device) return null_handle("cacao_shader_compiler_compile_or_load requires compiler and device");
            if (!info || !out_shader) return invalid_argument("cacao_shader_compiler_compile_or_load requires info and out_shader");
            auto shader = compiler->value->CompileOrLoad(device->value, to_shader_create_info(*info));
            if (!shader) return set_error(CACAO_ERROR_BACKEND, "CompileOrLoad returned null");
            *out_shader = wrap<CacaoShaderModule_T>(shader);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_shader_module_release(CacaoShaderModule shader)
    {
        release(shader);
    }

    CACAO_C_API void CACAO_CALL cacao_descriptor_set_layout_release(CacaoDescriptorSetLayout layout)
    {
        release(layout);
    }

    CACAO_C_API void CACAO_CALL cacao_descriptor_pool_release(CacaoDescriptorPool pool)
    {
        release(pool);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_pool_allocate_set(CacaoDescriptorPool pool, CacaoDescriptorSetLayout layout, CacaoDescriptorSet* out_set)
    {
        return guard([&]() -> CacaoResult {
            if (!pool || !layout) return null_handle("cacao_descriptor_pool_allocate_set requires pool and layout");
            if (!out_set) return invalid_argument("cacao_descriptor_pool_allocate_set requires out_set");
            auto set = pool->value->AllocateDescriptorSet(layout->value);
            if (!set) return set_error(CACAO_ERROR_BACKEND, "AllocateDescriptorSet returned null");
            *out_set = wrap<CacaoDescriptorSet_T>(set);
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_descriptor_set_release(CacaoDescriptorSet set)
    {
        release(set);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_set_write_buffer(CacaoDescriptorSet set, const CacaoBufferWriteInfo* info)
    {
        return guard([&]() -> CacaoResult {
            if (!set) return null_handle("cacao_descriptor_set_write_buffer requires set");
            if (!info) return invalid_argument("cacao_descriptor_set_write_buffer requires info");
            set->value->WriteBuffer(to_buffer_write_info(*info));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_set_write_texture(CacaoDescriptorSet set, const CacaoTextureWriteInfo* info)
    {
        return guard([&]() -> CacaoResult {
            if (!set) return null_handle("cacao_descriptor_set_write_texture requires set");
            if (!info) return invalid_argument("cacao_descriptor_set_write_texture requires info");
            set->value->WriteTexture(to_texture_write_info(*info));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_set_write_sampler(CacaoDescriptorSet set, const CacaoSamplerWriteInfo* info)
    {
        return guard([&]() -> CacaoResult {
            if (!set) return null_handle("cacao_descriptor_set_write_sampler requires set");
            if (!info) return invalid_argument("cacao_descriptor_set_write_sampler requires info");
            set->value->WriteSampler(to_sampler_write_info(*info));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_set_write_acceleration_structure(CacaoDescriptorSet set, uint32_t binding, CacaoAccelerationStructure acceleration_structure, uint32_t type)
    {
        return guard([&]() -> CacaoResult {
            if (!set || !acceleration_structure) return null_handle("cacao_descriptor_set_write_acceleration_structure requires set and acceleration_structure");
            Cacao::AccelerationStructureWriteInfo info;
            info.Binding = binding;
            info.AccelerationStructureHandle = acceleration_structure->value.get();
            info.Type = static_cast<Cacao::DescriptorType>(type);
            set->value->WriteAccelerationStructure(info);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_descriptor_set_update(CacaoDescriptorSet set)
    {
        return guard([&]() -> CacaoResult {
            if (!set) return null_handle("cacao_descriptor_set_update requires set");
            set->value->Update();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_pipeline_layout_release(CacaoPipelineLayout layout)
    {
        release(layout);
    }

    CACAO_C_API void CACAO_CALL cacao_graphics_pipeline_release(CacaoGraphicsPipeline pipeline)
    {
        release(pipeline);
    }

    CACAO_C_API void CACAO_CALL cacao_compute_pipeline_release(CacaoComputePipeline pipeline)
    {
        release(pipeline);
    }

    CACAO_C_API void CACAO_CALL cacao_acceleration_structure_release(CacaoAccelerationStructure acceleration_structure)
    {
        release(acceleration_structure);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_acceleration_structure_get_device_address(CacaoAccelerationStructure acceleration_structure, uint64_t* out_address)
    {
        return guard([&]() -> CacaoResult {
            if (!acceleration_structure) return null_handle("cacao_acceleration_structure_get_device_address requires acceleration_structure");
            if (!out_address) return invalid_argument("cacao_acceleration_structure_get_device_address requires out_address");
            *out_address = acceleration_structure->value->GetDeviceAddress();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_acceleration_structure_get_scratch_size(CacaoAccelerationStructure acceleration_structure, uint64_t* out_size)
    {
        return guard([&]() -> CacaoResult {
            if (!acceleration_structure) return null_handle("cacao_acceleration_structure_get_scratch_size requires acceleration_structure");
            if (!out_size) return invalid_argument("cacao_acceleration_structure_get_scratch_size requires out_size");
            *out_size = acceleration_structure->value->GetScratchSize();
            return ok();
        });
    }

    CACAO_C_API void CACAO_CALL cacao_ray_tracing_pipeline_release(CacaoRayTracingPipeline pipeline)
    {
        release(pipeline);
    }

    CACAO_C_API void CACAO_CALL cacao_shader_binding_table_release(CacaoShaderBindingTable sbt)
    {
        release(sbt);
    }

    CACAO_C_API void CACAO_CALL cacao_command_encoder_release(CacaoCommandEncoder command)
    {
        release(command);
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_reset(CacaoCommandEncoder command)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_reset requires command");
            command->value->Reset();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_begin(CacaoCommandEncoder command, bool one_time_submit, bool simultaneous_use)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_begin requires command");
            Cacao::CommandBufferBeginInfo info;
            info.OneTimeSubmit = one_time_submit;
            info.SimultaneousUse = simultaneous_use;
            command->value->Begin(info);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_end(CacaoCommandEncoder command)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_end requires command");
            command->value->End();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_begin_rendering(CacaoCommandEncoder command, const CacaoRenderingInfo* info)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_begin_rendering requires command");
            if (!info) return invalid_argument("cacao_cmd_begin_rendering requires info");
            command->value->BeginRendering(to_rendering_info(*info));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_end_rendering(CacaoCommandEncoder command)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_end_rendering requires command");
            command->value->EndRendering();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_set_viewport(CacaoCommandEncoder command, float x, float y, float width, float height, float min_depth, float max_depth)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_set_viewport requires command");
            command->value->SetViewport({x, y, width, height, min_depth, max_depth});
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_set_scissor(CacaoCommandEncoder command, const CacaoRect2D* rect)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_set_scissor requires command");
            if (!rect) return invalid_argument("cacao_cmd_set_scissor requires rect");
            command->value->SetScissor(to_rect(*rect));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_transition_image(CacaoCommandEncoder command, CacaoTexture texture, uint32_t transition)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !texture) return null_handle("cacao_cmd_transition_image requires command and texture");
            command->value->TransitionImage(texture->value, static_cast<Cacao::ImageTransition>(transition));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_transition_buffer(CacaoCommandEncoder command, CacaoBuffer buffer, uint32_t transition, uint64_t offset, uint64_t size)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !buffer) return null_handle("cacao_cmd_transition_buffer requires command and buffer");
            command->value->TransitionBuffer(buffer->value, static_cast<Cacao::BufferTransition>(transition), offset, size);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_copy_buffer(CacaoCommandEncoder command, CacaoBuffer src, CacaoBuffer dst, uint64_t src_offset, uint64_t dst_offset, uint64_t size)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !src || !dst) return null_handle("cacao_cmd_copy_buffer requires command, src and dst");
            command->value->CopyBuffer(src->value, dst->value, src_offset, dst_offset, size);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_copy_buffer_to_image(CacaoCommandEncoder command, CacaoBuffer src, CacaoTexture dst, uint32_t dst_image_layout, const CacaoBufferImageCopy* regions, uint32_t region_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !src || !dst) return null_handle("cacao_cmd_copy_buffer_to_image requires command, src and dst");
            if (!regions && region_count > 0) return invalid_argument("cacao_cmd_copy_buffer_to_image requires regions when region_count > 0");
            std::vector<Cacao::BufferImageCopy> copies;
            copies.reserve(region_count);
            for (uint32_t i = 0; i < region_count; ++i)
            {
                copies.push_back(to_buffer_image_copy(regions[i]));
            }
            command->value->CopyBufferToImage(src->value, dst->value, static_cast<Cacao::ImageLayout>(dst_image_layout), copies);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_build_acceleration_structure(CacaoCommandEncoder command, CacaoAccelerationStructure acceleration_structure)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !acceleration_structure) return null_handle("cacao_cmd_build_acceleration_structure requires command and acceleration_structure");
            command->value->BuildAccelerationStructure(acceleration_structure->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_memory_barrier_fast(CacaoCommandEncoder command, uint32_t transition)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_memory_barrier_fast requires command");
            command->value->MemoryBarrierFast(static_cast<Cacao::MemoryTransition>(transition));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_pipeline_barrier(CacaoCommandEncoder command, uint32_t src_scope, uint32_t dst_scope, const CacaoMemoryBarrier* memory_barriers, uint32_t memory_barrier_count, const CacaoBufferBarrier* buffer_barriers, uint32_t buffer_barrier_count, const CacaoTextureBarrier* texture_barriers_in, uint32_t texture_barrier_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_pipeline_barrier requires command");
            if (!memory_barriers && memory_barrier_count > 0) return invalid_argument("cacao_cmd_pipeline_barrier requires memory_barriers when memory_barrier_count > 0");
            if (!buffer_barriers && buffer_barrier_count > 0) return invalid_argument("cacao_cmd_pipeline_barrier requires buffer_barriers when buffer_barrier_count > 0");
            if (!texture_barriers_in && texture_barrier_count > 0) return invalid_argument("cacao_cmd_pipeline_barrier requires texture_barriers when texture_barrier_count > 0");
            std::vector<Cacao::CMemoryBarrier> memory;
            std::vector<Cacao::BufferBarrier> buffers;
            std::vector<Cacao::TextureBarrier> textures;
            memory.reserve(memory_barrier_count);
            buffers.reserve(buffer_barrier_count);
            textures.reserve(texture_barrier_count);
            for (uint32_t i = 0; i < memory_barrier_count; ++i) memory.push_back(to_memory_barrier(memory_barriers[i]));
            for (uint32_t i = 0; i < buffer_barrier_count; ++i) buffers.push_back(to_buffer_barrier(buffer_barriers[i]));
            for (uint32_t i = 0; i < texture_barrier_count; ++i) textures.push_back(to_texture_barrier(texture_barriers_in[i]));
            command->value->PipelineBarrier(static_cast<Cacao::PipelineStage>(src_scope), static_cast<Cacao::PipelineStage>(dst_scope), memory, buffers, textures);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_pipeline_barrier_textures(CacaoCommandEncoder command, uint32_t src_scope, uint32_t dst_scope, const CacaoTextureBarrier* barriers, uint32_t barrier_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_pipeline_barrier_textures requires command");
            if (!barriers && barrier_count > 0) return invalid_argument("cacao_cmd_pipeline_barrier_textures requires barriers when barrier_count > 0");
            std::vector<Cacao::TextureBarrier> texture_barriers;
            texture_barriers.reserve(barrier_count);
            for (uint32_t i = 0; i < barrier_count; ++i)
            {
                texture_barriers.push_back(to_texture_barrier(barriers[i]));
            }
            command->value->PipelineBarrier(static_cast<Cacao::PipelineStage>(src_scope), static_cast<Cacao::PipelineStage>(dst_scope), texture_barriers);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_copy_texture_2d(CacaoCommandEncoder command, CacaoTexture src, CacaoTexture dst)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !src || !dst) return null_handle("cacao_cmd_copy_texture_2d requires command, src and dst");
            command->value->CopyTexture2D(src->value, dst->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_graphics_pipeline(CacaoCommandEncoder command, CacaoGraphicsPipeline pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_graphics_pipeline requires command and pipeline");
            command->value->BindGraphicsPipeline(pipeline->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_compute_pipeline(CacaoCommandEncoder command, CacaoComputePipeline pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_compute_pipeline requires command and pipeline");
            command->value->BindComputePipeline(pipeline->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_dispatch(CacaoCommandEncoder command, uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_dispatch requires command");
            command->value->Dispatch(group_count_x, group_count_y, group_count_z);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_compute_descriptor_sets(CacaoCommandEncoder command, CacaoComputePipeline pipeline, uint32_t first_set, const CacaoDescriptorSet* sets, uint32_t set_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_compute_descriptor_sets requires command and pipeline");
            if (!sets && set_count > 0) return invalid_argument("cacao_cmd_bind_compute_descriptor_sets requires sets when set_count > 0");
            std::vector<Cacao::Ref<Cacao::DescriptorSet>> descriptor_sets;
            descriptor_sets.reserve(set_count);
            for (uint32_t i = 0; i < set_count; ++i)
            {
                descriptor_sets.push_back(sets[i] ? sets[i]->value : nullptr);
            }
            command->value->BindComputeDescriptorSets(pipeline->value, first_set, descriptor_sets);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_compute_push_constants(CacaoCommandEncoder command, CacaoComputePipeline pipeline, uint32_t stage_flags, uint32_t offset, uint32_t size, const void* data)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_compute_push_constants requires command and pipeline");
            if (!data && size > 0) return invalid_argument("cacao_cmd_compute_push_constants requires data when size > 0");
            command->value->ComputePushConstants(pipeline->value, static_cast<Cacao::ShaderStage>(stage_flags), offset, size, data);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_dispatch_indirect(CacaoCommandEncoder command, CacaoBuffer arg_buffer, uint64_t offset)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !arg_buffer) return null_handle("cacao_cmd_dispatch_indirect requires command and arg_buffer");
            command->value->DispatchIndirect(arg_buffer->value, offset);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw_indirect(CacaoCommandEncoder command, CacaoBuffer arg_buffer, uint64_t offset, uint32_t draw_count, uint32_t stride)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !arg_buffer) return null_handle("cacao_cmd_draw_indirect requires command and arg_buffer");
            command->value->DrawIndirect(arg_buffer->value, offset, draw_count, stride);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw_indexed_indirect(CacaoCommandEncoder command, CacaoBuffer arg_buffer, uint64_t offset, uint32_t draw_count, uint32_t stride)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !arg_buffer) return null_handle("cacao_cmd_draw_indexed_indirect requires command and arg_buffer");
            command->value->DrawIndexedIndirect(arg_buffer->value, offset, draw_count, stride);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw_indirect_count(CacaoCommandEncoder command, CacaoBuffer arg_buffer, uint64_t offset, CacaoBuffer count_buffer, uint64_t count_buffer_offset, uint32_t max_draw_count, uint32_t stride)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !arg_buffer || !count_buffer) return null_handle("cacao_cmd_draw_indirect_count requires command, arg_buffer and count_buffer");
            command->value->DrawIndirectCount(arg_buffer->value, offset, count_buffer->value, count_buffer_offset, max_draw_count, stride);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw_indexed_indirect_count(CacaoCommandEncoder command, CacaoBuffer arg_buffer, uint64_t offset, CacaoBuffer count_buffer, uint64_t count_buffer_offset, uint32_t max_draw_count, uint32_t stride)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !arg_buffer || !count_buffer) return null_handle("cacao_cmd_draw_indexed_indirect_count requires command, arg_buffer and count_buffer");
            command->value->DrawIndexedIndirectCount(arg_buffer->value, offset, count_buffer->value, count_buffer_offset, max_draw_count, stride);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_dispatch_mesh(CacaoCommandEncoder command, uint32_t group_count_x, uint32_t group_count_y, uint32_t group_count_z)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_dispatch_mesh requires command");
            command->value->DispatchMesh(group_count_x, group_count_y, group_count_z);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_begin_debug_label(CacaoCommandEncoder command, const char* name, float r, float g, float b, float a)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_begin_debug_label requires command");
            command->value->BeginDebugLabel(name ? name : "", r, g, b, a);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_end_debug_label(CacaoCommandEncoder command)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_end_debug_label requires command");
            command->value->EndDebugLabel();
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_insert_debug_label(CacaoCommandEncoder command, const char* name, float r, float g, float b, float a)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_insert_debug_label requires command");
            command->value->InsertDebugLabel(name ? name : "", r, g, b, a);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_begin_query(CacaoCommandEncoder command, CacaoQueryPool pool, uint32_t query_index)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pool) return null_handle("cacao_cmd_begin_query requires command and pool");
            command->value->BeginQuery(pool->value, query_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_end_query(CacaoCommandEncoder command, CacaoQueryPool pool, uint32_t query_index)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pool) return null_handle("cacao_cmd_end_query requires command and pool");
            command->value->EndQuery(pool->value, query_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_write_timestamp(CacaoCommandEncoder command, CacaoQueryPool pool, uint32_t query_index)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pool) return null_handle("cacao_cmd_write_timestamp requires command and pool");
            command->value->WriteTimestamp(pool->value, query_index);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_reset_query_pool(CacaoCommandEncoder command, CacaoQueryPool pool, uint32_t first_query, uint32_t count)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pool) return null_handle("cacao_cmd_reset_query_pool requires command and pool");
            command->value->ResetQueryPool(pool->value, first_query, count);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_ray_tracing_pipeline(CacaoCommandEncoder command, CacaoRayTracingPipeline pipeline)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_ray_tracing_pipeline requires command and pipeline");
            command->value->BindRayTracingPipeline(pipeline->value);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_ray_tracing_descriptor_sets(CacaoCommandEncoder command, CacaoRayTracingPipeline pipeline, uint32_t first_set, const CacaoDescriptorSet* sets, uint32_t set_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_ray_tracing_descriptor_sets requires command and pipeline");
            if (!sets && set_count > 0) return invalid_argument("cacao_cmd_bind_ray_tracing_descriptor_sets requires sets when set_count > 0");
            std::vector<Cacao::Ref<Cacao::DescriptorSet>> descriptor_sets;
            descriptor_sets.reserve(set_count);
            for (uint32_t i = 0; i < set_count; ++i)
            {
                descriptor_sets.push_back(sets[i] ? sets[i]->value : nullptr);
            }
            command->value->BindRayTracingDescriptorSets(pipeline->value, first_set, descriptor_sets);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_trace_rays(CacaoCommandEncoder command, CacaoShaderBindingTable sbt, uint32_t width, uint32_t height, uint32_t depth)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !sbt) return null_handle("cacao_cmd_trace_rays requires command and sbt");
            command->value->TraceRays(sbt->value, width, height, depth);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_vertex_buffer(CacaoCommandEncoder command, uint32_t binding, CacaoBuffer buffer, uint64_t offset)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !buffer) return null_handle("cacao_cmd_bind_vertex_buffer requires command and buffer");
            command->value->BindVertexBuffer(binding, buffer->value, offset);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_index_buffer(CacaoCommandEncoder command, CacaoBuffer buffer, uint64_t offset, uint32_t index_type)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !buffer) return null_handle("cacao_cmd_bind_index_buffer requires command and buffer");
            command->value->BindIndexBuffer(buffer->value, offset, static_cast<Cacao::IndexType>(index_type));
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_bind_descriptor_sets(CacaoCommandEncoder command, CacaoGraphicsPipeline pipeline, uint32_t first_set, const CacaoDescriptorSet* sets, uint32_t set_count)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_bind_descriptor_sets requires command and pipeline");
            if (!sets && set_count > 0) return invalid_argument("cacao_cmd_bind_descriptor_sets requires sets when set_count > 0");
            std::vector<Cacao::Ref<Cacao::DescriptorSet>> descriptor_sets;
            descriptor_sets.reserve(set_count);
            for (uint32_t i = 0; i < set_count; ++i)
            {
                descriptor_sets.push_back(sets[i] ? sets[i]->value : nullptr);
            }
            command->value->BindDescriptorSets(pipeline->value, first_set, descriptor_sets);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_push_constants(CacaoCommandEncoder command, CacaoGraphicsPipeline pipeline, uint32_t stage_flags, uint32_t offset, uint32_t size, const void* data)
    {
        return guard([&]() -> CacaoResult {
            if (!command || !pipeline) return null_handle("cacao_cmd_push_constants requires command and pipeline");
            if (!data && size > 0) return invalid_argument("cacao_cmd_push_constants requires data when size > 0");
            command->value->PushConstants(pipeline->value, static_cast<Cacao::ShaderStage>(stage_flags), offset, size, data);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw(CacaoCommandEncoder command, uint32_t vertex_count, uint32_t instance_count, uint32_t first_vertex, uint32_t first_instance)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_draw requires command");
            command->value->Draw(vertex_count, instance_count, first_vertex, first_instance);
            return ok();
        });
    }

    CACAO_C_API CacaoResult CACAO_CALL cacao_cmd_draw_indexed(CacaoCommandEncoder command, uint32_t index_count, uint32_t instance_count, uint32_t first_index, int32_t vertex_offset, uint32_t first_instance)
    {
        return guard([&]() -> CacaoResult {
            if (!command) return null_handle("cacao_cmd_draw_indexed requires command");
            command->value->DrawIndexed(index_count, instance_count, first_index, vertex_offset, first_instance);
            return ok();
        });
    }
}

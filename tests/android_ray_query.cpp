#include "Cacao.hpp"
#include <android/asset_manager.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
using namespace Cacao;
constexpr const char* tag = "CacaoAndroidRayQuery";

std::filesystem::path copyShaderAsset(android_app* app) {
    AAsset* asset = AAssetManager_open(app->activity->assetManager,
                                      "ray_query.slang", AASSET_MODE_BUFFER);
    if (!asset) throw std::runtime_error("ray_query.slang asset missing");
    const auto path = std::filesystem::path(app->activity->internalDataPath) /
                      "ray_query.slang";
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        AAsset_close(asset);
        throw std::runtime_error("cannot create ray_query.slang");
    }
    std::array<char, 4096> bytes{};
    int count = 0;
    while ((count = AAsset_read(asset, bytes.data(), bytes.size())) > 0)
        output.write(bytes.data(), count);
    AAsset_close(asset);
    output.close();
    if (count < 0 || !output) throw std::runtime_error("cannot copy ray_query.slang");
    return path;
}

void run(android_app* app) {
    InstanceCreateInfo instanceInfo{};
    instanceInfo.type = BackendType::Vulkan;
    instanceInfo.applicationName = "CacaoRayQueryProbe";
    auto instance = Instance::Create(instanceInfo);
    auto adapters = instance->EnumerateAdapters();
    if (adapters.empty()) throw std::runtime_error("no Vulkan adapter");
    auto adapter = adapters.front();
    if (!adapter->IsFeatureSupported(DeviceFeature::RayTracingQuery)) {
        __android_log_print(ANDROID_LOG_INFO, tag, "SKIP ray query unsupported");
        return;
    }

    DeviceCreateInfo deviceInfo{};
    deviceInfo.QueueRequests = {{QueueType::Graphics, 1, 1.0f}};
    deviceInfo.EnabledFeatures = {DeviceFeature::RayTracingQuery};
    auto device = adapter->CreateDevice(deviceInfo);
    auto queue = device->GetQueue(QueueType::Graphics, 0);
    __android_log_print(ANDROID_LOG_INFO, tag, "DEVICE ray query enabled");

    constexpr std::array<float, 9> triangle = {
        0.0f, 0.0f, 1.0f,
        1.0f, 0.0f, 1.0f,
        0.0f, 1.0f, 1.0f
    };
    auto vertices = device->CreateBuffer(BufferBuilder()
        .SetSize(sizeof(triangle))
        .SetUsage(BufferUsageFlags::ShaderDeviceAddress |
                  BufferUsageFlags::AccelerationStructure)
        .SetMemoryUsage(BufferMemoryUsage::CpuToGpu).Build());
    void* mappedVertices = vertices->Map();
    if (!mappedVertices) throw std::runtime_error("vertex buffer mapping failed");
    std::memcpy(mappedVertices, triangle.data(), sizeof(triangle));
    vertices->Flush();
    vertices->Unmap();

    AccelerationStructureCreateInfo blasInfo{};
    blasInfo.Type = AccelerationStructureType::BottomLevel;
    AccelerationStructureGeometryDesc geometry{};
    geometry.VertexBuffer = vertices;
    geometry.VertexStride = 3 * sizeof(float);
    geometry.VertexCount = 3;
    geometry.VertexFormat = Format::RGB32_FLOAT;
    blasInfo.Geometries.push_back(geometry);
    auto blas = device->CreateAccelerationStructure(blasInfo);

    AccelerationStructureCreateInfo tlasInfo{};
    tlasInfo.Type = AccelerationStructureType::TopLevel;
    AccelerationStructureInstance identity{};
    identity.Transform[0][0] = 1.0f;
    identity.Transform[1][1] = 1.0f;
    identity.Transform[2][2] = 1.0f;
    identity.AccelerationStructureAddress = blas->GetDeviceAddress();
    if (!identity.AccelerationStructureAddress)
        throw std::runtime_error("BLAS device address unavailable");
    tlasInfo.Instances.push_back(identity);
    auto tlas = device->CreateAccelerationStructure(tlasInfo);

    auto build = device->CreateCommandBufferEncoder();
    build->Begin();
    build->BuildAccelerationStructure(blas);
    build->MemoryBarrierFast(MemoryTransition::AllWriteToAllRead);
    build->BuildAccelerationStructure(tlas);
    build->MemoryBarrierFast(MemoryTransition::AllWriteToAllRead);
    build->End();
    queue->Submit(build);
    queue->WaitIdle();
    __android_log_print(ANDROID_LOG_INFO, tag, "BLAS_TLAS built");

    auto results = device->CreateBuffer(BufferBuilder()
        .SetSize(2 * sizeof(uint32_t))
        .SetUsage(BufferUsageFlags::StorageBuffer)
        .SetMemoryUsage(BufferMemoryUsage::GpuToCpu).Build());
    auto layout = device->CreateDescriptorSetLayout(DescriptorSetLayoutBuilder()
        .AddBinding(0, DescriptorType::AccelerationStructure, 1, ShaderStage::Compute)
        .AddBinding(1, DescriptorType::StorageBuffer, 1, ShaderStage::Compute)
        .Build());
    auto pool = device->CreateDescriptorPool(DescriptorPoolBuilder()
        .SetMaxSets(1)
        .AddPoolSize(DescriptorType::AccelerationStructure, 1)
        .AddPoolSize(DescriptorType::StorageBuffer, 1)
        .Build());
    auto descriptors = pool->AllocateDescriptorSet(layout);
    descriptors->WriteAccelerationStructure({0, tlas.get(), DescriptorType::AccelerationStructure});
    descriptors->WriteBuffer({1, results, 0, sizeof(uint32_t), 2 * sizeof(uint32_t),
                              DescriptorType::StorageBuffer, 0});
    descriptors->Update();

    auto compiler = instance->CreateShaderCompiler();
    compiler->SetCacheDirectory(std::filesystem::path(app->activity->internalDataPath) /
                                "ray_query_cache");
    ShaderCreateInfo shaderInfo{};
    shaderInfo.SourcePath = copyShaderAsset(app).string();
    shaderInfo.EntryPoint = "main";
    shaderInfo.Stage = ShaderStage::Compute;
    shaderInfo.Profile = "spirv_1_4";
    auto shader = compiler->CompileOrLoad(device, shaderInfo);
    if (!shader) throw std::runtime_error("ray query shader compilation failed");
    auto pipelineLayout = device->CreatePipelineLayout(
        PipelineLayoutBuilder().AddSetLayout(layout).Build());
    ComputePipelineCreateInfo pipelineInfo{};
    pipelineInfo.ComputeShader = shader;
    pipelineInfo.Layout = pipelineLayout;
    auto pipeline = device->CreateComputePipeline(pipelineInfo);

    auto dispatch = device->CreateCommandBufferEncoder();
    dispatch->Begin();
    dispatch->BindComputePipeline(pipeline);
    const std::array<Ref<DescriptorSet>, 1> sets = {descriptors};
    dispatch->BindComputeDescriptorSets(pipeline, 0, sets);
    dispatch->Dispatch(1, 1, 1);
    dispatch->End();
    queue->Submit(dispatch);
    queue->WaitIdle();

    const auto* values = static_cast<const uint32_t*>(results->Map());
    if (!values) throw std::runtime_error("result buffer mapping failed");
    const uint32_t hit = values[0];
    const uint32_t miss = values[1];
    results->Unmap();
    if (hit != 1 || miss != 0)
        throw std::runtime_error("unexpected ray query hit/miss result: " +
                                 std::to_string(hit) + "/" + std::to_string(miss));
    __android_log_print(ANDROID_LOG_INFO, tag, "PASS hit=%u miss=%u", hit, miss);
}
}

void runRayQueryProbe(android_app* app) {
    try {
        run(app);
    } catch (const std::exception& error) {
        __android_log_print(ANDROID_LOG_ERROR, tag, "FAIL %s", error.what());
    }
}

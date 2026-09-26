# 着色器指南

Cacao 使用 Slang `v2026.5.2`。一个 `.slang` 文件可以包含多个入口，C++ 按入口和阶段分别调用 `CompileOrLoad`。

## 编译目标

| `BackendType` | 输出 | 默认 profile |
|----------------|------|--------------|
| Vulkan | SPIR-V | `spirv_1_3` |
| DirectX12 | DXIL | `sm_6_6` |
| DirectX11 | DXBC | `sm_5_0` |
| OpenGL、OpenGLES | GLSL | `glsl_450` |
| WebGPU | WGSL | 默认不指定 |
| Metal | MSL | `metal` |

普通 Vulkan 着色器保持 SPIR-V 1.3，是为了兼容 Vulkan 1.1 路径。需要 ray query 时单独设置：

```cpp
ShaderCreateInfo info;
info.SourcePath = "ray_query.slang";
info.EntryPoint = "mainCS";
info.Stage = ShaderStage::Compute;
info.Profile = "spirv_1_4";
auto shader = compiler->CompileOrLoad(device, info);
```

只有 Vulkan 和 WebGPU 会为非空 `Profile` 创建临时 Slang session。WebGPU 的临时 session 输出 SPIR-V，用于专门的 ray-query 着色器，不代表 Dawn 光栅化路径改用 SPIR-V。

## 编译和缓存

```cpp
auto compiler = instance->CreateShaderCompiler();
compiler->SetCacheDirectory("shader_cache");

ShaderCreateInfo info;
info.SourcePath = "shader.slang";
info.EntryPoint = "mainVS";
info.Stage = ShaderStage::Vertex;
auto module = compiler->CompileOrLoad(device, info);
```

缓存命中时直接读取 `.bin` 并调用 `Device::CreateShaderModule`。缓存未命中时依次加载模块、查找入口、link，再取入口字节码。源文件不存在、入口不存在或 link 失败时返回空指针，并在标准错误输出诊断。

缓存键包含：

- 源路径、入口名、profile、阶段和后端；
- Vulkan 默认目标标记；
- 源文件修改时间与大小；
- `Defines` 中每个键值。

`Defines` 当前没有传入 Slang preprocessor。改变它只会改变缓存文件名，不会改变着色器编译结果。`PruneCache()` 删除缓存目录里的全部文件。

## 入口和阶段

```hlsl
[shader("vertex")]
VSOutput mainVS(VSInput input) { return output; }

[shader("fragment")]
float4 mainPS(VSOutput input) : SV_Target { return float4(input.color, 1); }

[shader("compute")]
[numthreads(8, 8, 1)]
void mainCS(uint3 id : SV_DispatchThreadID) {}
```

`ShaderStage` 还定义了 geometry、tessellation、ray tracing、mesh 和 task 位。是否能创建对应管线不由枚举决定，而由后端实现和 `Adapter::IsFeatureSupported` 决定。

## 顶点语义

`AddVertexAttribute` 的默认 semantic name 是 `TEXCOORD`，默认 semantic index 是 `UINT32_MAX`。Slang 输入使用 `POSITION` 或 `COLOR` 时必须写明：

```cpp
.AddVertexAttribute(0, 0, Format::RG32_FLOAT, 0, "POSITION", 0)
.AddVertexAttribute(1, 0, Format::RGB32_FLOAT, 8, "COLOR", 0)
```

位置格式必须与 C++ 结构匹配。两个 `float` 使用 `Format::RG32_FLOAT`，三个 `float` 使用 `Format::RGB32_FLOAT`。

## 资源绑定

Slang 的 `register` 编号对应 binding，`spaceN` 对应 descriptor set。

| HLSL 寄存器 | Cacao 类型 | 典型对象 |
|-------------|------------|----------|
| `bN` | `UniformBuffer` | `cbuffer` |
| `tN` | `SampledImage` 或只读 `StorageBuffer` | `Texture2D`、`StructuredBuffer` |
| `uN` | `StorageImage` 或读写 `StorageBuffer` | `RWTexture2D`、`RWStructuredBuffer` |
| `sN` | `Sampler` | `SamplerState` |

```hlsl
cbuffer Scene : register(b0, space0)
{
    float4x4 modelViewProjection;
};

StructuredBuffer<Particle> particles : register(t1, space0);
Texture2D albedo : register(t2, space0);
SamplerState albedoSampler : register(s3, space0);
```

```cpp
auto setLayout = device->CreateDescriptorSetLayout(
    DescriptorSetLayoutBuilder()
        .AddBinding(0, DescriptorType::UniformBuffer, 1, ShaderStage::Vertex)
        .AddBinding(1, DescriptorType::StorageBuffer, 1, ShaderStage::Vertex)
        .AddBinding(2, DescriptorType::SampledImage, 1, ShaderStage::Fragment)
        .AddBinding(3, DescriptorType::Sampler, 1, ShaderStage::Fragment)
        .Build());
```

写入描述符后调用 `Update()`，绘制前再绑定：

```cpp
descriptorSet->WriteBuffer({
    0, uniformBuffer, 0, 0, sizeof(SceneData),
    DescriptorType::UniformBuffer, 0
});
descriptorSet->WriteBuffer({
    1, particleBuffer, 0, sizeof(Particle), particleBytes,
    DescriptorType::StorageBuffer, 0
});
descriptorSet->WriteTexture({
    2, albedo->GetDefaultView(), ResourceState::ShaderRead,
    DescriptorType::SampledImage, nullptr, 0
});
descriptorSet->WriteSampler({3, sampler, 0});
descriptorSet->Update();
```

`BufferWriteInfo` 的顺序是 binding、buffer、offset、stride、size、type、array element。不要把 size 和 stride 对调。

## 反射辅助

`ShaderCompiler::ExtractReflection` 从已 link 的 Slang program 读取绑定。`CreateLayoutsFromReflection` 可以把反射结果转成 `DescriptorSetLayoutCreateInfo`。`ValidateShaderAgainstLayout` 比较反射绑定和手工布局，并在不匹配时返回错误字符串。

这些方法不会在 `CompileOrLoad` 中自动修改管线布局。应用要显式调用它们，再创建 descriptor set layout 和 pipeline layout。

## 光追库

多个光追入口需要作为同一个 shader library 编译时，使用 `CompileLibrary`：

```cpp
auto library = compiler->CompileLibrary(
    device,
    "cornell_box.slang",
    {"rayGeneration", "miss", "closestHit"});
```

随后把库交给 `RayTracingPipelineCreateInfo`，并用 `CreateShaderBindingTable` 生成 SBT。Android ray-query 示例走的是 compute shader 和 Vulkan ray query，不使用这个 SBT 路径。

## 矩阵

示例采用列主序矩阵，并在 Slang 中使用 HLSL 风格乘法：

```hlsl
output.position = mul(modelViewProjection, float4(input.position, 1.0));
```

C++ 侧要使用与该乘法约定一致的矩阵构建顺序。发现三角形镜像或裁剪异常时，先核对 `mul` 的参数顺序、`FrontFace` 和视口高度方向，不要同时修改所有后端代码。

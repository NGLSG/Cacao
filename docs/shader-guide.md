# Shader Guide

Cacao compiles Slang `v2026.5.2`. One `.slang` file may contain several entries; call `CompileOrLoad` once per entry and stage.

## Targets

| Backend | Output | Default profile |
|---------|--------|-----------------|
| Vulkan | SPIR-V | `spirv_1_3` |
| DirectX12 | DXIL | `sm_6_6` |
| DirectX11 | DXBC | `sm_5_0` |
| OpenGL, OpenGLES | GLSL | `glsl_450` |
| WebGPU | WGSL | none |
| Metal | MSL | `metal` |

The Vulkan default remains SPIR-V 1.3 so the Vulkan 1.1 path can load it. A ray-query shader can opt into a newer profile:

```cpp
ShaderCreateInfo info;
info.SourcePath = "ray_query.slang";
info.EntryPoint = "mainCS";
info.Stage = ShaderStage::Compute;
info.Profile = "spirv_1_4";
auto shader = compiler->CompileOrLoad(device, info);
```

Only Vulkan and WebGPU create a one-off session for a non-empty profile. On WebGPU that session emits SPIR-V for the specialized shader; it does not switch Dawn's normal raster path away from WGSL.

## Cache behavior

```cpp
auto compiler = instance->CreateShaderCompiler();
compiler->SetCacheDirectory("shader_cache");

ShaderCreateInfo info;
info.SourcePath = "shader.slang";
info.EntryPoint = "mainVS";
info.Stage = ShaderStage::Vertex;
auto shader = compiler->CompileOrLoad(device, info);
```

A hit reads the cached blob and calls `Device::CreateShaderModule`. A miss loads the module, finds the entry, links it, and stores the generated code. A missing file, missing entry, or link error returns null and prints Slang diagnostics.

The key contains source path, entry, profile, stage, backend, Vulkan default-target marker, source timestamp, source size, and every entry in `Defines`.

`Defines` is not sent to the Slang preprocessor. Changing it changes only the cache filename. `PruneCache()` deletes all files in the cache directory.

## Entries

```hlsl
[shader("vertex")]
VSOutput mainVS(VSInput input) { return output; }

[shader("fragment")]
float4 mainPS(VSOutput input) : SV_Target { return float4(input.color, 1); }

[shader("compute")]
[numthreads(8, 8, 1)]
void mainCS(uint3 id : SV_DispatchThreadID) {}
```

`ShaderStage` also defines geometry, tessellation, ray-tracing, mesh, and task bits. Those bits do not guarantee that the active backend can create such a pipeline.

## Vertex semantics

The default semantic in `AddVertexAttribute` is `TEXCOORD`, with index `UINT32_MAX`. Name every semantic used by Slang:

```cpp
.AddVertexAttribute(0, 0, Format::RG32_FLOAT, 0, "POSITION", 0)
.AddVertexAttribute(1, 0, Format::RGB32_FLOAT, 8, "COLOR", 0)
```

Two floats use `RG32_FLOAT`; three floats use `RGB32_FLOAT`.

## Bindings

The HLSL register number is the Cacao binding. `spaceN` is the descriptor-set number.

| Register | Descriptor | Usual shader object |
|----------|------------|---------------------|
| `bN` | `UniformBuffer` | `cbuffer` |
| `tN` | `SampledImage` or read-only `StorageBuffer` | `Texture2D`, `StructuredBuffer` |
| `uN` | `StorageImage` or read-write `StorageBuffer` | `RWTexture2D`, `RWStructuredBuffer` |
| `sN` | `Sampler` | `SamplerState` |

```hlsl
cbuffer Scene : register(b0, space0) { float4x4 modelViewProjection; };
StructuredBuffer<Particle> particles : register(t1, space0);
Texture2D albedo : register(t2, space0);
SamplerState albedoSampler : register(s3, space0);
```

```cpp
DescriptorSetLayoutBuilder()
    .AddBinding(0, DescriptorType::UniformBuffer, 1, ShaderStage::Vertex)
    .AddBinding(1, DescriptorType::StorageBuffer, 1, ShaderStage::Vertex)
    .AddBinding(2, DescriptorType::SampledImage, 1, ShaderStage::Fragment)
    .AddBinding(3, DescriptorType::Sampler, 1, ShaderStage::Fragment);
```

`BufferWriteInfo` is ordered as binding, buffer, offset, stride, size, descriptor type, array element. Call `Update()` after the writes and bind the set before drawing.

## Reflection helpers

`ExtractReflection` reads bindings from a linked Slang program. `CreateLayoutsFromReflection` turns that data into descriptor-layout descriptors, and `ValidateShaderAgainstLayout` compares it with a hand-written layout.

`CompileOrLoad` does not call these helpers automatically. Application code creates the descriptor and pipeline layouts explicitly.

## Ray-tracing libraries

Use `CompileLibrary` when several ray-tracing entries must form one shader library:

```cpp
auto library = compiler->CompileLibrary(
    device,
    "cornell_box.slang",
    {"rayGeneration", "miss", "closestHit"});
```

Pass that library through `RayTracingPipelineCreateInfo`, then create its shader binding table. The Android Cornell test does not use this path; it uses a compute shader and Vulkan ray query.

## Matrices

The examples use column-major data and HLSL-style multiplication:

```hlsl
output.position = mul(modelViewProjection, float4(input.position, 1.0));
```

If clipping or facing is wrong, check the `mul` argument order, `FrontFace`, and viewport orientation before making backend-specific changes.

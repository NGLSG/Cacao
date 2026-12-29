# 后端说明

## 选择规则

编译选项决定某个 `BackendType` 是否存在。运行时选择只发生在应用代码中：

- `BackendType::Auto`：Windows 顺序为 D3D12、Vulkan、D3D11、OpenGL、WebGPU；Apple 代码顺序为 Metal、Vulkan；Android 先尝试 Vulkan，再回退 OpenGL ES；Linux 顺序为 Vulkan、OpenGL。
- `main.cpp` 默认 Vulkan，并用 `CACAO_BACKEND` 覆盖为 Vulkan、D3D12、D3D11、OpenGL 或 OpenGL ES。
- `demos/` 当前固定写 `BackendType::DirectX12`。

请求一个没有编译进 `Cacao.dll` 的后端会抛出 `Unsupported backend type`。

## 普通图形应用：一次编写，只选后端

普通渲染程序不应在应用侧重写 shader、pipeline、descriptor、顶点布局或 draw/submit。只在上下文创建时选择后端：

```cpp
#include <CacaoEasy.h>
Cacao::EasyConfig config{};
config.backend = Cacao::BackendType::Vulkan; // 换为 DirectX12 / DirectX11 / WebGPU / OpenGL
config.windowHandle = windowHandle;
auto ctx = Cacao::EasyContext::Create(config);
Cacao::GraphicsPipelineCreateInfo pipelineInfo{};
// ... 同一套 Slang 顶点/片元入口、顶点流、描述符、深度及混合 ...
pipelineInfo.ColorAttachmentFormats = {ctx->swapchain->GetFormat()};
auto pipeline = ctx->device->CreateGraphicsPipeline(pipelineInfo);
auto cmd = ctx->BeginFrame();
ctx->ClearAndBeginRendering(cmd);
cmd->BindGraphicsPipeline(pipeline);
// 同一套 BindVertexBuffer、BindIndexBuffer、BindDescriptorSets、Draw/DrawIndexed
ctx->EndRendering(cmd);
ctx->EndFrame(cmd);
```

可直接参考完整的单源 `tests/portable_scene.cpp`（`CreateScene`、`RecordScene`、`PresentScene`）与 `tests/portable_scene.slang`。测试只有独立像素读回使用原生后端，不是换一套应用渲染代码。CTest 针对每个实际编译进来的 Windows 后端运行同一场景。

- 公共约定：clip-space 的 +Y 向上、深度 0..1；视口/裁剪、纹理 CPU 首行和呈现图像坐标为左上原点。坐标转化由各后端负责。
- 一个 descriptor set 内不同资源种类的 binding 号也必须唯一。Slang 的普通 `: register(tN/sN/bN/uN, spaceM)` 对应 Cacao 的 set M / binding N；应用不用另写 WGSL、GLSL、HLSL。纹理使用分离的 `SampledImage` 和 `Sampler`；GL 根据实际 shader 配对生成组合 sampler，而不是把一个 sampler 绑定给所有纹理。顶点 attribute 建议填写明确的 semantic 与 index、公共 location，WebGPU 对真实生成的 WGSL 输入位置做映射，不要求用户重新排序。
- 普通非压缩颜色纹理紧密排列时填 `BufferRowLength=0`、`BufferImageHeight=0`；显式行长/图像高的单位为像素/行，不是字节。DX12 和 WebGPU 在后端做真实 GPU 行对齐重排，DX11 读取实际源缓冲，GL 使用真正 PBO。源/目标分别声明 TransferSrc/TransferDst。
- 单采样 RGBA8、D32 深度、UBO、三角形、顶点与实例流、深度测试、普通 Alpha 混合以及 acquire/submit/present 均走共同接口。交换链的真实格式和有效呈现模式由设备报告，不硬编码；GL 现在提供真实后台图像对象，WebGPU 等待真实完成 future。销毁外部帧资源前可调用 `EasyContext::WaitIdle()`；EasyContext 析构会先等待 graphics/present 队列（而非只有 present 前的渲染 fence），再释放交换链。
- 高级功能仍须用 `Adapter::IsFeatureSupported` 和 `QueryLimits` 查询。光追、mesh、bindless、push constants、任意纹理视图/动态偏移/压缩格式/特殊采样选项等不是所有后端的公共能力；WebGPU/GL 的原生 push constants 明确不支持，请用 uniform buffer。不能把某个平台没有的功能静默当成成功。Metal 尚未接入完整构建，GLES 暂不声明完整 shader 实机等价。

## 呈现模式与实例顶点输入

- DXGI/D3D11 与 D3D12：通过 Factory5 实际查询 tearing 支持。支持时，flip model 交换链设置 `DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING`；窗口/无边框模式 Immediate 才使用 sync interval 0 和 `DXGI_PRESENT_ALLOW_TEARING`，FIFO 使用 interval 1、无 present tearing flag。不保证面板本身支持 VRR，也不保证应用无帧率上限。DXGI 不等价于 Vulkan Mailbox/FifoRelaxed；不支持时回落 FIFO，`GetPresentMode()` 返回真实有效模式。当前公共接口通过等待 GPU、释放旧交换链及其图像后重建来调整大小，并重新检查 tearing；没有公开原地 ResizeBuffers。若外部直接调原生 ResizeBuffers，必须沿用原创建 flags，但不能在 Cacao 持有缓存图像包装时这么做。
- Vulkan、WebGPU：查询实际 surface 的 present modes，不支持时回落 FIFO，并返回真实有效值。Vulkan 默认 instance 也会启用平台 WSI 所依赖的 VK_KHR_surface，针对 CompatibleSurface 创建并使用实际 present queue。WebGPU 不再硬编码宣称支持 Mailbox/Immediate。
- GL：Windows 原生 WGL 有 swap-control 时设置 interval；Android GLES 使用 EGL config 允许的 interval；不支持 Immediate 时保守回落 FIFO。Linux GL 原生窗口/上下文接入尚缺。
- `VertexInputBinding.Binding` 是真实槽号而非声明数组下标，`Stride` 为正的字节步长，`InputRate::Instance` 每实例前进一条记录。attribute 的 offset 为槽内字节位置，location 为独立 shader 输入位置。当前 C/C++ ABI 无任意 divisor（2、3 等）、stride=0 或 per-draw 模式，不会假装支持；可用存储缓冲或分离数据实现其它步进。
- D3D12/D3D11/Vulkan/WebGPU/GL 校验重复槽和位置、缺失槽、无效格式、超步长偏移及设备限制；DX11/12 进一步查询设备 IA 格式支持。GL/GLES 现在使用独立 slot、attribute location、integer/normalized/float 格式和原生实例步进。桌面 GL 支持 base-instance draw；GLES 核心无该能力，非零 `firstInstance` 明确拒绝而非忽略。
- DX12 不再硬编码三角列表、alpha 混合；单个/多渲染目标的写掩码、实际混合因子/操作、常量、采样 mask、深度偏移、shader stage 等按真实声明设置。DX11 修复独立 stride、semantic 及单实例 baseInstance/零次实例。DX12 不支持 triangle fan，patch 需 HS/DS；DX11 不支持 fan 和未接入的 hull/domain shader；WebGPU 明确拒绝 fan、patch 和不能表达的光栅化选项。公共 pipeline 无 strip restart 所需 index width，DX12/WebGPU 显式 restart 暂拒绝。
- Metal 目前没有进入 CMake 的可用后端，源文件的实例步进映射不等于可执行实现；swapchain drawable 生命周期、窗口 layer 绑定仍是占位，不声称已实现 Metal 实机呈现。

## Vulkan

CMake 默认开启。构建需要 Vulkan SDK 和 Vulkan-Hpp，运行路径兼容 Vulkan 1.1 加载器。

- 默认着色器是 SPIR-V 1.3。ray query 可通过 `ShaderCreateInfo::Profile` 请求 SPIR-V 1.4。
- Vulkan 1.1 使用传统 render pass 和二值信号量。设备提供新接口时才启用 dynamic rendering 与 timeline semaphore。
- 内存分配使用 VMA。
- 加速结构、光追管线、SBT、mesh shader 和 indirect count 都先检查设备功能。
- Android 冒烟测试使用同一套 Vulkan 后端，并可用属性强制 1.1 路径。

## Direct3D 12

Windows 默认开启，链接 `d3d12` 和 `dxgi`，并编译 `third_party/D3D12MA`。

- 着色器是 DXIL Shader Model 6.6。
- pipeline layout 映射为 root signature，描述符写入到 Cacao 管理的 descriptor heap。
- 支持 DXR 加速结构、光追管线、SBT、时间线 fence、查询堆和 pipeline library。
- 公共接口允许普通非压缩颜色纹理紧密排列；D3D12 内部直接使用合法 footprint 或者 GPU 重排至 256 字节行对齐和 512 字节起点对齐，应用无需手工补齐。
- 着色率图像要求设备支持二级可变着色率。D3D12 的图块大小由硬件决定，请用图像的 `GetTileSize()` 获取实际大小。`SetRate` 修改 CPU 侧网格，`Upload` 写入暂存缓冲区，`SetShadingRateImage` 录制复制并将纹理转换到 `ResourceState::ShadingRateSource`。再次使用暂存缓冲区前，先等待上次上传完成。
- `InstanceFeature::ValidationLayer` 在首个 D3D12 设备创建前开启全局调试层，晚开启明确拒绝而不让正在使用的设备被移除。原生纹理 view 暂存描述符位于 CPU-only heap，再复制到实际 GPU-visible descriptor set。

## Direct3D 11

Windows 默认开启，链接 `d3d11`。它适合作为旧硬件兼容路径。

- 着色器是 DXBC Shader Model 5.0。
- 命令编码器最终落到 D3D11 immediate 或 deferred context，没有 Vulkan/D3D12 那种原生多线程命令列表。
- 资源状态转换主要由驱动处理。
- 不提供 DXR、mesh shader、设备地址和间接计数。
- 图形阶段的读写 storage buffer 受 `QueryLimits()` 限制，提交前会被公共验证拒绝。

## OpenGL 4.5 与 OpenGL ES 3.2

两个选项默认关闭。OpenGL 编译 glad 和 `src/Impls/OpenGL`；GLES 复用这套源码，但定义 `CACAO_GLES` 并链接 `GLESv3` 与 `EGL`。

- Slang 输出 GLSL 450，OpenGL 后端再做入口和绑定修正。
- 命令先记录，再在提交时在拥有上下文的线程回放。
- barrier 映射到 GL 同步原语或由驱动隐式完成。
- 不提供光追管线、mesh shader 和设备地址。
- Android GLES 阶段使用 EGL。测试文档记录了一台只暴露 ES 2.0 的模拟器，它无法通过 ES 3 的 config 选择。

## WebGPU

默认开启，但 CMake 明确要求 Windows x64。它从 Slang 发布页下载 Dawn 预编译包，并在构建后复制 Dawn DLL。

- 普通着色器输出 WGSL。
- 后端实现了适配器、设备、缓冲、纹理、交换链、绑定组和光栅/计算管线。
- Dawn 使用单队列模型，帧等待与 WaitIdle 为实际完成 future。BC、f16、subgroup 等功能按真实可用性查询/请求，而非固定硬编码。
- `CreateAccelerationStructure` 明确拒绝不支持的操作，不再以占位对象假装成功。无可用的光追管线或 SBT。
- 查询池、时间线信号量和 mesh shader 使用基类默认空实现。

非 Windows 或非 x64 配置在打开该选项时会直接产生 CMake 错误。

## Metal

`include/Impls/Metal` 与 `src/Impls/Metal` 包含 Objective-C++ 实现，Slang 目标也包含 MSL。当前缺失的是顶层 CMake 选项、源文件收集和链接设置，所以普通配置既不会定义 `CACAO_BACKEND_METAL`，也不会编译这些文件。

在接入构建前，文档和示例不应把 Metal 描述成可运行后端。

其它已确认边界：DXGI 颜色空间/HDR 没有完整的交换链色彩管理；GL 的多颜色附件/独立混合与逻辑操作尚不具备完整跨后端一致性；GLES 着色器目标仍沿用桌面 GLSL 450，不能据 C++ 后端交叉编译声称 GLES shader 运行已验收；原生 GL shader instance 内建变量语义不必然等同 native base instance。Vulkan ray tracing、mesh、bindless 属于 device features，不应当作 instance extensions。

## 光追路径

桌面 `CornellBox` 使用光追管线和 SBT，因此需要 Vulkan 或 D3D12 设备功能。Android `android_cornell_query.cpp` 是另一条计算着色器路径，使用 Vulkan acceleration structure 和 `VK_KHR_ray_query`，不要求 `VK_KHR_ray_tracing_pipeline`。

两条路径不能互换。有 ray query 的移动 GPU 仍可能没有光追管线。

## 原生句柄

```cpp
void* native = cmd->GetNativeHandle();
cmd->ExecuteNative([](void* commandBuffer)
{
    // 这里的指针类型由当前后端决定。
});
```

原生调用会绕过 Cacao 的状态记录。调用后要恢复管线、描述符和渲染目标状态，再继续使用 Cacao 命令。

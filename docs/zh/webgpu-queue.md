# WebGPU 队列完成与延迟测试

## 正确使用同步

- 不需要读回结果、覆盖仍被 GPU 使用的资源或销毁设备时，不要在每次 Submit 后调用 Queue::WaitIdle。
- 有每帧资源时，以 2–3 个 frame slot 提交；在重用对应的 slot 之前调用 Synchronization::WaitForFrame，录制命令、提交并关联该 slot，之后再 Present。可以用 Submit(span, sync, slot) 将同一帧的独立命令缓冲一起提交。
- 等待路径先读取真实 callback 状态；尚未观察到完成时用零超时查询原始 native future，仍未完成则阻塞等待同一个 future。不会创建额外 GPU 命令、改计时器设置或持续忙等。
- 同一原生队列的全帧 drain 先等待按实际记录顺序最新的 completion，再独立检查早先的 callback 与状态；帧槽号不代表提交顺序。
- Queue::WaitIdle 是显式完成屏障，必须覆盖调用前已经进入同一原生队列的工作，包括原生接口提交和内部上传；不能仅凭 Vyx/Cacao 包装层的提交计数推断队列已经完成。
- Synchronization::WaitIdle 等待该同步对象记录的所有帧。它与全队列 WaitIdle 的范围不同。
- 测吞吐的窗口程序应先查询实际 PresentMode。EasyConfig.vsync 默认 true（FIFO）；不需要垂直同步的独立吞吐 benchmark 可设 vsync=false，并核实 swapchain->GetPresentMode() 实际为 Immediate 或 Mailbox，不能仅相信请求参数。FIFO 可能将实帧等待转移到 frame reuse、Acquire 或 Present；增加 in-flight 不会消除显示节拍。仓库历史 main.cpp 明确请求 FIFO，但不推断其他用户程序的配置。
- 原生异步 callback 的状态才是完成依据；设备丢失/错误不是成功，即使底层 Dawn 的 WorkDone 通知为 Success。

## 复现与记录

Windows 启用 WebGPU 后，由同一 CMake 目标构建 WebGPUQueueCompletionTest。

- WebGPUQueueCompletionTest --correctness：小型精确 RGBA8 检查、帧重用、替换 fence、批量命令、直接原生队列提交的完成检查。
- WebGPUQueueCompletionTest --lost：显式销毁设备后，检查队列/帧等待是否拒绝将设备丢失视为成功。
- WebGPUQueueCompletionTest --diagnostic：对比相同 Dawn 队列中的 timed WaitAny、WaitAnyOnly、有限 250 µs / 2 ms 非阻塞探测和 DeviceTick/ProcessEvents；另有 Cacao WaitIdle / WaitForFrame。诊断不改变生产等待模式。
- WebGPUQueueCompletionTest --drain：每个样本提交 3 个独立命令缓冲，按 slot 2、0、1 的顺序关联帧，等待整个帧同步对象。instances 是每个命令缓冲的实例数（总实例数 3 倍）；GPU pass 统计留空而非误把最后一个 GPU pass 的时间算成三个。
- WebGPUQueueCompletionTest --present：无焦点 Win32 隐藏窗口，比较 Dawn 原生 Immediate / FIFO（以实际支持模式为准）以及 1/2/3 帧在途下的 slot reuse wait、acquire、submit、present call。支持 CopySrc 时每个 slot 逐像素核验真实交换链图像 canary；隐藏窗口并不能代表可见窗口的显示器 VSync/扫描输出延迟。
- WebGPUQueueCompletionTest --short：真实 10k、1M 与空命令测试。
- WebGPUQueueCompletionTest：长版再运行实际 10M 个 quad 实例。无窗口、无 VSync、固定 128×128 色彩目标，程序化顶点，不创建千万级 CPU 资源；每个 instance 提交实际 6 个顶点。循环将绘制单像素 quad 重复覆盖固定目标位置。这不是其他应用里的精灵/材质 benchmark，绝不能将两者耗时直接混用。
- 标准输出为带注释元数据的 CSV。instances=-2 是真实色彩附件 clear + copy，instances=-1 是已经空闲、没有新提交的队列，instances=0 是仍提交真实空命令缓冲，三者不混淆。submit_ms 单独计入 CPU 提交；queue_ms 从提交返回计到真正等待完成；GPU pass 用实际 TimestampQuery（设备支持时），包括光栅 pass，不包含拷贝和读回。队列完成仍覆盖命令缓冲中的真实图像与 timestamp 拷贝。CPU 映射和实际逐像素校验在单独阶段，不计进队列等待。
- 每个真实绘制/clear 的颜色 canary 不断变化（不改变几何/实例数），16384 像素全部与 CPU 参考值逐通道相等，记录逐样本 canary 与 FNV-1a；独立原生 completion future 先于公共 Wait 注册，公共 Wait 返回后以零超时验证已经完成，避免之后阻塞式 map 掩盖提前返回。
- python tests/webgpu_queue_report.py before.csv after.csv --json comparison.json（原生呈现单独加 --present）：检查设备、后端、真实 workload、样本数、逐样本 canary 和精确像素 hash 一致，输出 median、p95、最大值，以及 submit-to-complete 和 GPU pass 的独立分布。

同一主机、同一驱动/SDK、同一电源/系统负载下交替运行旧版/新版。避免同时启动别的 GPU 程序；性能数据不等于功能测试，不能把异步提交返回时间冒充 GPU 完成。


## 当前验证记录（2026-12-29）

**结论**：在独立 RTX 5080 / Dawn D3D12（驱动 32.0.16.3020）实测，本机并没有普遍性的固定 6 ms WorkDone/WaitAny 代价。下列是独立程序化 128×128 raster/clear/copy 结果，不能直接用来替代另一应用的精灵、上传或呈现 workload。

同一最终 probe 二进制、同一 Dawn DLL、同一机器，ABBA（旧→新→新→旧），运行前 GPU 利用率 0–1%；每个真实 raster/clear 的逐样本变化 canary 和 16384 像素完全一致，所有样本对照通过。`Queue::WaitIdle` 的真实等待时间如下（毫秒，不含 CPU 提交和读回 map）：

| Workload | 每版样本 | 旧中位 | 新中位 | 旧 p95 | 新 p95 | GPU pass 中位（旧=新） |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 无新提交，已 idle | 82 | 0.00020 | 0.00030 | 0.000495 | 0.000500 | 无 |
| 空 command buffer | 82 | 0.00030 | 0.00030 | 0.000400 | 0.000400 | 无 |
| 真实 clear + copy | 82 | 0.04480 | 0.04380 | 0.125190 | 0.055460 | 低于 0.065536ms 时间戳量化精度 |
| 10k quad | 82 | 0.05090 | 0.04860 | 0.074640 | 0.093055 | 低于 0.065536ms 时间戳量化精度 |
| 1M quad | 42 | 0.56435 | 0.56185 | 0.642615 | 0.599440 | 0.524288 |
| 10M quad | 22 | 5.18580 | 5.17520 | 5.400970 | 5.213265 | 5.111808 |

普通短等待改善是微量的，较重 workload 主要由真实 GPU 时间决定。3×1M 三帧 drain 中位 wait 1.51505→1.53035ms，略退化；submit-to-complete 1.72795→1.71960ms（没有显著加速），不要把结构上的减少重复阻塞宣传为必然吞吐提升。实际 frame 10k p95 0.12110→0.07616ms，而 queue 10k p95 0.07464→0.093055ms，尾部波动不同。Dawn timed / 250us / 2ms / Tick 独立探测的早期对照表明长忙等无显著收益，因此未采用持续忙等。

隐藏 Win32 原生表面（真实提交/呈现、CopySrc 真读回 canary），FIFO 1/2 帧 slot reuse wait 中位旧 3.68415/3.67430ms，新 3.75595/3.68745ms；3 帧时 reuse wait 均约 0.00330ms，但 acquire 约 3.69110→3.74900ms。Immediate 的 1/2/3 帧 reuse wait 仅约 0.00700/0.00130/0.00130→0.00155/0.00120/0.00110ms。实际 FIFO 节流可从 frame reuse 转移到 acquire；它不是固定的 callback CPU 附加时间。隐藏窗口不是可见屏幕的实际 VSync/扫描延迟测量。

可靠性：旧版 `--lost` 实测错误地接受已销毁设备的 queue/frame wait（退出 1）；新版 2/2 均明确报告设备丢失（退出 0）。22/22 CTest 实过、无 skip；D3D11/D3D12/Vulkan/WebGPU/OpenGL 普通 raster/呈现回归通过，五端 4096 像素两两比较全 10 项 max Δ=0。旧/新 Windows Cacao DLL 导出符号 2292/2292，新增/删除均 0。源测试、ABBA 原始 CSV、详细 JSON、资源快照和交付 SDK 的验收记录一同保留。

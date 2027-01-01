// Real off-screen raster/queue completion timing probe, no presentation/vsync.
// Full runs are opt-in; CTest uses small correctness-only workloads.
#include "Cacao.hpp"
#include "Impls/WebGPU/WGPUQueue.h"
#include "Impls/WebGPU/WGPUInstance.h"
#include "Impls/WebGPU/WGPUCommandBufferEncoder.h"
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <iostream>
#include <iomanip>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
constexpr uint64_t TimeoutNs = 30'000'000'000ull;
constexpr uint32_t W = 128, H = 128, RowPitch = W*4;
constexpr uint64_t PixelBytes = uint64_t(RowPitch)*H;
void Check(bool ok, const char* msg) { if (!ok) throw std::runtime_error(msg); }
double Ms(Clock::duration elapsed) { return std::chrono::duration<double,std::milli>(elapsed).count(); }
WGPUStringView Str(const char* s) { return {s, WGPU_STRLEN}; }
std::string S(WGPUStringView v) {
    return !v.data ? "" : v.length==WGPU_STRLEN ? std::string(v.data) : std::string(v.data,v.length);
}
template <class T, auto Release> struct Owned {
    T value{};
    Owned()=default;
    explicit Owned(T v):value(v){}
    ~Owned(){ if(value) Release(value); }
    Owned(const Owned&)=delete; Owned& operator=(const Owned&)=delete;
    operator T() const { return value; }
};
void WaitFuture(WGPUInstance instance,WGPUFuture future) {
    WGPUFutureWaitInfo wi=WGPU_FUTURE_WAIT_INFO_INIT;
    wi.future=future;
    Check(wgpuInstanceWaitAny(instance,1,&wi,TimeoutNs)==WGPUWaitStatus_Success && wi.completed,
        "Dawn future did not complete");
}
template<class T> using CallbackState=std::shared_ptr<T>;
template<class T> void* Hold(const CallbackState<T>& state) {
    return new CallbackState<T>(state);
}
template<class T> std::unique_ptr<CallbackState<T>> Take(void* p) {
    return std::unique_ptr<CallbackState<T>>(static_cast<CallbackState<T>*>(p));
}

struct AdapterResult { WGPUAdapter handle{}; };
struct DeviceResult { WGPUDevice handle{}; };
struct MapResult { WGPUMapAsyncStatus status{}; };
struct Health {
    std::atomic<unsigned> errors{0};
};

struct Setup {
    // callbacks may run on release, so health outlives all owned handles.
    Health health;
    Owned<WGPUInstance,wgpuInstanceRelease> instance;
    Owned<WGPUAdapter,wgpuAdapterRelease> adapter;
    Owned<WGPUDevice,wgpuDeviceRelease> device;
    Owned<WGPUQueue,wgpuQueueRelease> queue;
    bool timestamps=false;
    explicit Setup(bool installLostCallback=true) {
#if defined(CACAO_DAWN_PROVIDER_SKIA)
        Cacao::InstanceCreateInfo create{};create.type=Cacao::BackendType::WebGPU;
        auto owner=std::dynamic_pointer_cast<Cacao::WGPUInstance>(Cacao::Instance::Create(create));
        Check(bool(owner),"create Cacao shared provider instance");
        instance.value=owner->GetNativeInstance();wgpuInstanceAddRef(instance.value);
#else
        WGPUInstanceDescriptor id=WGPU_INSTANCE_DESCRIPTOR_INIT;
        id.capabilities.timedWaitAnyEnable=true; id.capabilities.timedWaitAnyMaxCount=8;
        instance.value=wgpuCreateInstance(&id);
#endif
        Check(instance.value,"create instance");
        auto ar=std::make_shared<AdapterResult>();
        WGPURequestAdapterOptions options=WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
        options.powerPreference=WGPUPowerPreference_HighPerformance;
        options.featureLevel=WGPUFeatureLevel_Core;
        WGPURequestAdapterCallbackInfo ac=WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
        ac.mode=WGPUCallbackMode_WaitAnyOnly; ac.userdata1=Hold(ar);
        ac.callback=[](WGPURequestAdapterStatus status,WGPUAdapter a,WGPUStringView msg,void* p,void*){
            auto state=Take<AdapterResult>(p);
            if(status==WGPURequestAdapterStatus_Success) (*state)->handle=a;
            else std::cerr<<"adapter: "<<S(msg)<<'\n';
        };
        WaitFuture(instance,wgpuInstanceRequestAdapter(instance,&options,ac));
        adapter.value=ar->handle;
        if(!adapter.value) return;
        WGPUAdapterInfo info=WGPU_ADAPTER_INFO_INIT;
        Check(wgpuAdapterGetInfo(adapter,&info)==WGPUStatus_Success,"adapter info");
        std::cout<<"# adapter="<<S(info.description)<<",device="<<S(info.device)
                 <<",backend="<<static_cast<unsigned>(info.backendType)
                 <<",vendor="<<info.vendorID<<",deviceId="<<info.deviceID<<"\n";
        wgpuAdapterInfoFreeMembers(info);
        WGPUFeatureName tf=WGPUFeatureName_TimestampQuery;
        timestamps=wgpuAdapterHasFeature(adapter,tf);
        WGPUDeviceDescriptor desc=WGPU_DEVICE_DESCRIPTOR_INIT;
        if(timestamps) { desc.requiredFeatureCount=1; desc.requiredFeatures=&tf; }
        if(installLostCallback) {
            desc.deviceLostCallbackInfo.mode=WGPUCallbackMode_AllowSpontaneous;
            desc.deviceLostCallbackInfo.userdata1=&health;
            desc.deviceLostCallbackInfo.callback=[](WGPUDevice const*,WGPUDeviceLostReason reason,WGPUStringView msg,void* p,void*){
#if defined(CACAO_DAWN_PROVIDER_SKIA)
                if(reason!=WGPUDeviceLostReason_Destroyed && reason!=WGPUDeviceLostReason_CallbackCancelled) {
#else
                if(reason!=WGPUDeviceLostReason_Destroyed && reason!=WGPUDeviceLostReason_InstanceDropped) {
#endif
                    static_cast<Health*>(p)->errors.fetch_add(1);
                    std::cerr<<"device lost: "<<S(msg)<<'\n';
                }
            };
        }
        desc.uncapturedErrorCallbackInfo.userdata1=&health;
        desc.uncapturedErrorCallbackInfo.callback=[](WGPUDevice const*,WGPUErrorType,WGPUStringView msg,void* p,void*){
            static_cast<Health*>(p)->errors.fetch_add(1);
            std::cerr<<"Dawn validation: "<<S(msg)<<'\n';
        };
        auto dr=std::make_shared<DeviceResult>();
        WGPURequestDeviceCallbackInfo cb=WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
        cb.mode=WGPUCallbackMode_WaitAnyOnly; cb.userdata1=Hold(dr);
        cb.callback=[](WGPURequestDeviceStatus status,WGPUDevice d,WGPUStringView msg,void* p,void*){
            auto state=Take<DeviceResult>(p);
            if(status==WGPURequestDeviceStatus_Success) (*state)->handle=d;
            else std::cerr<<"device request: "<<S(msg)<<'\n';
        };
        WaitFuture(instance,wgpuAdapterRequestDevice(adapter,&desc,cb));
        device.value=dr->handle;
        Check(device.value,"create device");
        queue.value=wgpuDeviceGetQueue(device);
        Check(queue.value,"create queue");
        std::cout<<"# timestamp_queries="<<timestamps<<'\n';
    }
};

struct WorkDone {
    std::atomic<unsigned> status{};
};
WGPUFuture WorkFuture(WGPUQueue queue,const CallbackState<WorkDone>& state,WGPUCallbackMode mode) {
    WGPUQueueWorkDoneCallbackInfo ci=WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    ci.mode=mode; ci.userdata1=Hold(state);
#if defined(CACAO_DAWN_PROVIDER_SKIA)
    ci.callback=[](WGPUQueueWorkDoneStatus status,WGPUStringView,void* p,void*){
#else
    ci.callback=[](WGPUQueueWorkDoneStatus status,void* p,void*){
#endif
        auto state=Take<WorkDone>(p);
        (*state)->status.store(static_cast<unsigned>(status),std::memory_order_release);
    };
    return wgpuQueueOnSubmittedWorkDone(queue,ci);
}
enum class Mode { CacaoIdle,CacaoFrame,Timed,Poll250us,Poll2ms,Tick250us,TimedOnly };
const char* Name(Mode m) {
    switch(m) {
        case Mode::CacaoIdle: return "cacao_idle";
        case Mode::CacaoFrame: return "cacao_frame";
        case Mode::Timed: return "native_timed";
        case Mode::Poll250us: return "native_poll_250us";
        case Mode::Poll2ms: return "native_poll_2ms";
        case Mode::Tick250us: return "native_tick_250us";
        case Mode::TimedOnly: return "native_timed_waitany_only";
    }
    return "?";
}
struct NativeTiming { double registerMs{},waitMs{}; unsigned polls{}; };
NativeTiming RawWait(Setup& s,Mode m) {
    auto state=std::make_shared<WorkDone>();
    auto from=Clock::now();
    auto future=WorkFuture(s.queue,state,m==Mode::TimedOnly?WGPUCallbackMode_WaitAnyOnly:WGPUCallbackMode_AllowSpontaneous);
    auto registered=Clock::now();
    unsigned polls=0;
    if(m!=Mode::Timed && m!=Mode::TimedOnly) {
        const auto deadline=registered+(m==Mode::Poll2ms?2ms:250us);
        while(!state->status.load(std::memory_order_acquire) && Clock::now()<deadline) {
            if(m==Mode::Tick250us) {
                wgpuDeviceTick(s.device); wgpuInstanceProcessEvents(s.instance);
            } else {
                WGPUFutureWaitInfo wi=WGPU_FUTURE_WAIT_INFO_INIT; wi.future=future;
                auto status=wgpuInstanceWaitAny(s.instance,1,&wi,0);
                Check(status==WGPUWaitStatus_Success||status==WGPUWaitStatus_TimedOut,"poll failed");
            }
            ++polls;
            // Deliberately bounded diagnostic spin, not a background event pump.
            std::atomic_signal_fence(std::memory_order_seq_cst);
        }
    }
    if(!state->status.load(std::memory_order_acquire)) WaitFuture(s.instance,future);
    // WaitAny can return while an independent spontaneous callback is finishing.
    auto end=Clock::now()+1s;
    while(!state->status.load(std::memory_order_acquire) && Clock::now()<end) std::this_thread::yield();
    auto completed=Clock::now();
    Check(state->status.load(std::memory_order_acquire)==WGPUQueueWorkDoneStatus_Success,"queue completion failed");
    return {Ms(registered-from),Ms(completed-registered),polls};
}
struct Raster {
    Setup& s;
    Owned<WGPUTexture,wgpuTextureRelease> tex;
    Owned<WGPUTextureView,wgpuTextureViewRelease> view;
    Owned<WGPUShaderModule,wgpuShaderModuleRelease> shader;
    Owned<WGPURenderPipeline,wgpuRenderPipelineRelease> pipeline;
    Owned<WGPUQuerySet,wgpuQuerySetRelease> queries;
    Owned<WGPUBuffer,wgpuBufferRelease> queryResolve;
    Owned<WGPUBuffer,wgpuBufferRelease> cpu;
    uint32_t nextCanary=0;
    uint32_t expectedCanary=0;
    Raster(Setup& ss):s(ss) {
        WGPUTextureDescriptor td=WGPU_TEXTURE_DESCRIPTOR_INIT;
        td.dimension=WGPUTextureDimension_2D; td.size={W,H,1};
        td.format=WGPUTextureFormat_RGBA8Unorm;
        td.usage=WGPUTextureUsage_RenderAttachment|WGPUTextureUsage_CopySrc;
        tex.value=wgpuDeviceCreateTexture(s.device,&td); Check(tex.value,"create target");
        view.value=wgpuTextureCreateView(tex,nullptr); Check(view.value,"create view");
        static const char* wgsl=R"wgsl(
struct VsOut {
    @builtin(position) position:vec4f,
    @location(0) @interpolate(flat) canary:u32,
};
@vertex fn vs(@builtin(vertex_index) vid:u32,@builtin(instance_index) iid:u32)->VsOut {
    let corners=array<vec2f,6>(vec2f(0,0),vec2f(1,0),vec2f(0,1),vec2f(0,1),vec2f(1,0),vec2f(1,1));
    let p=vec2f(f32(iid%128u),f32((iid/128u)%128u))+corners[vid];
    return VsOut(vec4f(p.x/64.0-1.0,1.0-p.y/64.0,0.0,1.0),iid>>24u);
}
@fragment fn fs(i:VsOut)->@location(0) vec4f {
    return vec4f(f32(i.canary)/255.0,101.0/255.0,231.0/255.0,1.0);
}
)wgsl";
        WGPUShaderSourceWGSL source=WGPU_SHADER_SOURCE_WGSL_INIT; source.code=Str(wgsl);
        WGPUShaderModuleDescriptor sd=WGPU_SHADER_MODULE_DESCRIPTOR_INIT; sd.nextInChain=&source.chain;
        shader.value=wgpuDeviceCreateShaderModule(s.device,&sd); Check(shader.value,"create shader");
        pipeline.value=CreatePipeline(WGPUTextureFormat_RGBA8Unorm);
        if(s.timestamps) {
            WGPUQuerySetDescriptor qd=WGPU_QUERY_SET_DESCRIPTOR_INIT; qd.type=WGPUQueryType_Timestamp;qd.count=2;
            queries.value=wgpuDeviceCreateQuerySet(s.device,&qd); Check(queries.value,"create timestamp query");
            WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT;
            bd.size=256;bd.usage=WGPUBufferUsage_QueryResolve|WGPUBufferUsage_CopySrc;
            queryResolve.value=wgpuDeviceCreateBuffer(s.device,&bd);Check(queryResolve.value,"create query resolve buffer");
        }
        WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size=PixelBytes+256;bd.usage=WGPUBufferUsage_MapRead|WGPUBufferUsage_CopyDst;
        cpu.value=wgpuDeviceCreateBuffer(s.device,&bd);Check(cpu.value,"create readback");
    }
    WGPURenderPipeline CreatePipeline(WGPUTextureFormat format) const {
        WGPUColorTargetState color=WGPU_COLOR_TARGET_STATE_INIT;
        color.format=format; color.writeMask=WGPUColorWriteMask_All;
        WGPUFragmentState fragment=WGPU_FRAGMENT_STATE_INIT;
        fragment.module=shader; fragment.entryPoint=Str("fs"); fragment.targetCount=1; fragment.targets=&color;
        WGPURenderPipelineDescriptor pd=WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        pd.vertex.module=shader; pd.vertex.entryPoint=Str("vs");
        pd.primitive.topology=WGPUPrimitiveTopology_TriangleList; pd.primitive.cullMode=WGPUCullMode_None;
        pd.fragment=&fragment;
        auto result=wgpuDeviceCreateRenderPipeline(s.device,&pd); Check(result,"create pipeline");return result;
    }
    Cacao::Ref<Cacao::WGPUCommandBufferEncoder> Encode(uint32_t count,bool clearOnly=false) {
        auto cmd=std::make_shared<Cacao::WGPUCommandBufferEncoder>(s.device,Cacao::CommandBufferType::Primary);
        cmd->Begin({});
        auto native=static_cast<WGPUCommandEncoder>(cmd->GetNativeHandle());
        // An empty command buffer measurements has no synthetic render, copy or timestamp.
        if(count||clearOnly) {
            nextCanary=nextCanary%251+1;expectedCanary=nextCanary;
            WGPURenderPassColorAttachment ca=WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
            ca.view=view;ca.loadOp=WGPULoadOp_Clear;ca.storeOp=WGPUStoreOp_Store;
            ca.clearValue={clearOnly?double(expectedCanary)/255.0:0.0,0,0,1};
            WGPURenderPassDescriptor rp=WGPU_RENDER_PASS_DESCRIPTOR_INIT;
            rp.colorAttachmentCount=1;rp.colorAttachments=&ca;
            WGPUPassTimestampWrites ts=WGPU_PASS_TIMESTAMP_WRITES_INIT;
            if(s.timestamps) {ts.querySet=queries;ts.beginningOfPassWriteIndex=0;ts.endOfPassWriteIndex=1;rp.timestampWrites=&ts;}
            Owned<WGPURenderPassEncoder,wgpuRenderPassEncoderRelease> pass(wgpuCommandEncoderBeginRenderPass(native,&rp));
            Check(pass.value,"begin raster pass");
            // Offset firstInstance by whole target-sized grids. Positions are
            // unchanged, but the high 8 bits carry a distinct color canary.
            // Supported workload counts <2^24, so all instances share it.
            Check(count<(1u<<24),"workload exceeds canary encoding range");
            if(!clearOnly) {
                wgpuRenderPassEncoderSetPipeline(pass,pipeline);
                wgpuRenderPassEncoderDraw(pass,6,count,0,expectedCanary<<24);
            }
            wgpuRenderPassEncoderEnd(pass);
            WGPUTexelCopyTextureInfo src=WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;src.texture=tex;
            WGPUTexelCopyBufferInfo dst=WGPU_TEXEL_COPY_BUFFER_INFO_INIT;dst.buffer=cpu;dst.layout.bytesPerRow=RowPitch;dst.layout.rowsPerImage=H;
            WGPUExtent3D size={W,H,1};wgpuCommandEncoderCopyTextureToBuffer(native,&src,&dst,&size);
            if(s.timestamps) {
                wgpuCommandEncoderResolveQuerySet(native,queries,0,2,queryResolve,0);
                wgpuCommandEncoderCopyBufferToBuffer(native,queryResolve,0,cpu,PixelBytes,16);
            }
        }
        cmd->End();
        Check(cmd->GetFinishedCommandBuffer(),"finish command buffer");
        return cmd;
    }
    struct Result {double gpuMs{-1};uint64_t hash{};uint32_t canary{};};
    Result Verify(uint32_t count,bool clearOnly=false) {
        if(!count&&!clearOnly)return {};
        auto state=std::make_shared<MapResult>();
        WGPUBufferMapCallbackInfo cb=WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode=WGPUCallbackMode_WaitAnyOnly;cb.userdata1=Hold(state);
        cb.callback=[](WGPUMapAsyncStatus status,WGPUStringView,void* p,void*){
            auto st=Take<MapResult>(p);(*st)->status=status;
        };
        WaitFuture(s.instance,wgpuBufferMapAsync(cpu,WGPUMapMode_Read,0,PixelBytes+256,cb));
        Check(state->status==WGPUMapAsyncStatus_Success,"readback mapping failed");
        auto* p=static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(cpu,0,PixelBytes+256));
        Check(p,"mapped readback was null");
        uint64_t hash=1469598103934665603ull;
        for(uint32_t i=0;i<W*H;++i) {
            const bool filled=i<std::min(count,W*H);
            const std::array<uint8_t,4> expected=clearOnly?std::array<uint8_t,4>{static_cast<uint8_t>(expectedCanary),0,0,255}:
                filled?std::array<uint8_t,4>{static_cast<uint8_t>(expectedCanary),101,231,255}:std::array<uint8_t,4>{0,0,0,255};
            for(unsigned c=0;c<4;++c) {
                if(p[4*i+c]!=expected[c]) {
                    std::cerr<<"pixel mismatch index="<<i<<" channel="<<c<<" expected="<<unsigned(expected[c])
                             <<" actual="<<unsigned(p[4*i+c])<<"\n";
                    wgpuBufferUnmap(cpu);
                    throw std::runtime_error("rendered pixel oracle mismatch");
                }
                hash^=p[4*i+c];hash*=1099511628211ull;
            }
        }
        double gpuMs=-1;
        if(s.timestamps) {
            uint64_t values[2];std::memcpy(values,p+PixelBytes,sizeof(values));
            Check(values[1]>=values[0],"timestamp ordering");
            gpuMs=double(values[1]-values[0])/1e6;
        }
        wgpuBufferUnmap(cpu);
        return {gpuMs,hash,expectedCanary};
    }
};
struct Sample {double submitMs{},queueMs{},registerMs{-1},nativeWaitMs{-1},gpuMs{-1};unsigned polls{};uint64_t hash{};uint32_t canary{};};
Sample Run(Setup& s,Raster& raster,const Cacao::Ref<Cacao::Queue>& queue,
           const Cacao::Ref<Cacao::Synchronization>& sync,int count,Mode mode) {
    const bool clearOnly=count==-2;
    const uint32_t drawCount=clearOnly?0u:static_cast<uint32_t>(count);
    auto cmd=raster.Encode(drawCount,clearOnly);
    auto begin=Clock::now();
    if(mode==Mode::CacaoFrame) queue->Submit(cmd,sync,0);
    else queue->Submit(cmd);
    auto submitted=Clock::now();
    NativeTiming detail;
    if(mode==Mode::CacaoIdle) queue->WaitIdle();
    else if(mode==Mode::CacaoFrame) sync->WaitForFrame(0);
    else detail=RawWait(s,mode);
    auto completed=Clock::now();
    // Every raster case checks all pixels after the real GPU-completion wait. Mapping is excluded from timings.
    auto result=raster.Verify(drawCount,clearOnly);
    Check(s.health.errors.load()==0,"unexpected Dawn error");
    Sample sample={Ms(submitted-begin),Ms(completed-submitted),-1,-1,result.gpuMs,detail.polls,result.hash,result.canary};
    if(mode!=Mode::CacaoIdle&&mode!=Mode::CacaoFrame) {
        sample.registerMs=detail.registerMs;sample.nativeWaitMs=detail.waitMs;
    }
    return sample;
}
void Emit(unsigned sample,int count,Mode mode,const Sample& v) {
    std::cout<<sample<<','<<count<<','<<Name(mode)<<','<<v.submitMs<<','<<v.queueMs<<','<<v.registerMs<<','
             <<v.nativeWaitMs<<','<<v.gpuMs<<','<<v.polls<<','<<v.canary<<','<<std::hex<<v.hash<<std::dec<<'\n';
}
// Do not let the later blocking readback MapAsync hide a broken completion wait.
// This independent future was registered before the public wait, at the same
// queue position, and must already be ready when probed with a zero timeout.
struct CompletionObserver {
    CallbackState<WorkDone> state=std::make_shared<WorkDone>();
    WGPUFuture future;
    explicit CompletionObserver(Setup& s):future(WorkFuture(s.queue,state,WGPUCallbackMode_WaitAnyOnly)){}
    void Verify(Setup& s) const {
        WGPUFutureWaitInfo wi=WGPU_FUTURE_WAIT_INFO_INIT;wi.future=future;
        Check(wgpuInstanceWaitAny(s.instance,1,&wi,0)==WGPUWaitStatus_Success && wi.completed &&
              state->status.load(std::memory_order_acquire)==WGPUQueueWorkDoneStatus_Success,
              "Cacao wait returned before independent native queue completion");
    }
};
void FrameReuse(Setup& s,Raster& raster,const Cacao::Ref<Cacao::Queue>& queue,
                const Cacao::Ref<Cacao::Synchronization>& sync) {
    // Empty frame slot remains reusable; a superseding submission to a slot must
    // still cover all earlier work and simple ResetFrameFence must not discard it.
    sync->WaitForFrame(0);sync->ResetFrameFence(1);
    queue->Submit(raster.Encode(1),sync,0);
    auto empty=raster.Encode(0);queue->Submit(empty,sync,0);
    CompletionObserver frame0(s);
    sync->ResetFrameFence(0);frame0.Verify(s);
    raster.Verify(1);
    queue->Submit(raster.Encode(16384),sync,1);
    CompletionObserver frame1(s);
    sync->WaitIdle();frame1.Verify(s);
    raster.Verify(16384);
    // A batch must retain every command until it is executed with one frame completion.
    std::array<Cacao::Ref<Cacao::CommandBufferEncoder>,3> batch={raster.Encode(5),raster.Encode(0),raster.Encode(7)};
    queue->Submit(batch,sync,2);
    for(auto& encoder:batch)encoder.reset();
    CompletionObserver batchDone(s);
    sync->WaitForFrame(2);batchDone.Verify(s);raster.Verify(7);
    // Three in-flight slots deliberately use non-monotonic slot indices.
    // WaitIdle must drain actual submit order rather than assume slot 2 is last.
    queue->Submit(raster.Encode(9),sync,2); CompletionObserver f2(s);
    queue->Submit(raster.Encode(11),sync,0); CompletionObserver f0(s);
    queue->Submit(raster.Encode(13),sync,1); CompletionObserver f1(s);
    sync->WaitIdle();f2.Verify(s);f0.Verify(s);f1.Verify(s);raster.Verify(13);
    // Native interop submission must remain visible to public WaitIdle.
    auto native=raster.Encode(3);auto handle=native->GetFinishedCommandBuffer();
    wgpuQueueSubmit(s.queue,1,&handle);
    CompletionObserver nativeDone(s);
    queue->WaitIdle();nativeDone.Verify(s);raster.Verify(3);
    queue->WaitIdle();
    Check(s.health.errors.load()==0,"frame reuse or native interop generated validation error");
}
#ifdef _WIN32
struct WindowOwner {
    HWND handle=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"Cacao queue probe",WS_POPUP,
                               0,0,W,H,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    ~WindowOwner(){if(handle)DestroyWindow(handle);}
};
struct PresentSlot {
    Owned<WGPUBuffer,wgpuBufferRelease> readback;
    uint32_t canary{};
};
void VerifyPresentSlot(Setup& s,PresentSlot& slot,WGPUTextureFormat format,uint32_t count) {
    if(!slot.canary||!slot.readback.value)return;
    auto result=std::make_shared<MapResult>();
    WGPUBufferMapCallbackInfo cb=WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode=WGPUCallbackMode_WaitAnyOnly;cb.userdata1=Hold(result);
    cb.callback=[](WGPUMapAsyncStatus st,WGPUStringView,void* p,void*){
        auto keep=Take<MapResult>(p);(*keep)->status=st;
    };
    WaitFuture(s.instance,wgpuBufferMapAsync(slot.readback,WGPUMapMode_Read,0,PixelBytes,cb));
    Check(result->status==WGPUMapAsyncStatus_Success,"surface copy map failure");
    auto* p=static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(slot.readback,0,PixelBytes));
    Check(p,"surface readback null");
    for(uint32_t i=0;i<W*H;++i) {
        uint8_t r=i<count?static_cast<uint8_t>(slot.canary):0,g=i<count?101:0,b=i<count?231:0;
        if(format==WGPUTextureFormat_BGRA8Unorm)std::swap(r,b);
        if(p[4*i]!=r||p[4*i+1]!=g||p[4*i+2]!=b||p[4*i+3]!=255) {
            wgpuBufferUnmap(slot.readback);throw std::runtime_error("present image canary mismatch");
        }
    }
    wgpuBufferUnmap(slot.readback);slot.canary=0;
}
int PresentProbe(Setup& s,Raster& raster,const Cacao::Ref<Cacao::Queue>& queue) {
    WindowOwner window;
    if(!window.handle){std::cout<<"# SKIP no hidden HWND\n";return 77;}
    WGPUSurfaceSourceWindowsHWND wd=WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    wd.hinstance=GetModuleHandleW(nullptr);wd.hwnd=window.handle;
    WGPUSurfaceDescriptor sd=WGPU_SURFACE_DESCRIPTOR_INIT;sd.nextInChain=&wd.chain;
    Owned<WGPUSurface,wgpuSurfaceRelease> surface(wgpuInstanceCreateSurface(s.instance,&sd));
    if(!surface.value){std::cout<<"# SKIP no native surface\n";return 77;}
    WGPUSurfaceCapabilities caps=WGPU_SURFACE_CAPABILITIES_INIT;
    if(wgpuSurfaceGetCapabilities(surface,s.adapter,&caps)!=WGPUStatus_Success) {
        std::cout<<"# SKIP native surface capabilities unavailable\n";return 77;
    }
    if(!caps.formatCount||!caps.formats||!caps.presentModeCount||!caps.presentModes) {
        wgpuSurfaceCapabilitiesFreeMembers(caps);
        std::cout<<"# SKIP surface lacks formats or present modes\n";return 77;
    }
    auto formats=std::vector<WGPUTextureFormat>(caps.formats,caps.formats+caps.formatCount);
    auto modes=std::vector<WGPUPresentMode>(caps.presentModes,caps.presentModes+caps.presentModeCount);
    const auto has=[&](WGPUTextureFormat f){return std::find(formats.begin(),formats.end(),f)!=formats.end();};
    const bool readback=(caps.usages&WGPUTextureUsage_CopySrc)!=0;
    const bool opaque=caps.alphaModes&&caps.alphaModeCount&&
        std::find(caps.alphaModes,caps.alphaModes+caps.alphaModeCount,WGPUCompositeAlphaMode_Opaque)!=caps.alphaModes+caps.alphaModeCount;
    const auto alpha=opaque?WGPUCompositeAlphaMode_Opaque:WGPUCompositeAlphaMode_Auto;
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    WGPUTextureFormat format=has(WGPUTextureFormat_RGBA8Unorm)?WGPUTextureFormat_RGBA8Unorm:
             has(WGPUTextureFormat_BGRA8Unorm)?WGPUTextureFormat_BGRA8Unorm:WGPUTextureFormat_Undefined;
    if(format==WGPUTextureFormat_Undefined){std::cout<<"# SKIP no ordinary unorm surface format\n";return 77;}
    if(modes.empty()){std::cout<<"# SKIP no present modes\n";return 77;}
    Owned<WGPURenderPipeline,wgpuRenderPipelineRelease> pipeline(raster.CreatePipeline(format));
    std::cout<<"# hidden Win32 surface (not visible compositor latency), copy-src="<<readback<<", format="<<unsigned(format)<<"\n";
    std::cout<<"sample,present_mode,frames_in_flight,reuse_wait_ms,acquire_ms,submit_ms,present_call_ms,canary\n";
    unsigned executed=0;
    for(auto mode:{WGPUPresentMode_Immediate,WGPUPresentMode_Fifo}){
        if(std::find(modes.begin(),modes.end(),mode)==modes.end()){
            std::cout<<"# unsupported native mode="<<unsigned(mode)<<"\n";continue;
        }
        for(unsigned inFlight:{1u,2u,3u}) {
            WGPUSurfaceConfiguration config=WGPU_SURFACE_CONFIGURATION_INIT;
            config.device=s.device;config.format=format;config.width=W;config.height=H;
            config.presentMode=mode;config.alphaMode=alpha;
            if(readback)config.usage|=WGPUTextureUsage_CopySrc;
            wgpuSurfaceConfigure(surface,&config);
            auto sync=std::make_shared<Cacao::WGPUSynchronization>(s.instance,s.queue,s.device,inFlight);
            std::array<PresentSlot,3> slots;
            if(readback)for(auto& slot:slots){
                WGPUBufferDescriptor bd=WGPU_BUFFER_DESCRIPTOR_INIT;bd.usage=WGPUBufferUsage_CopyDst|WGPUBufferUsage_MapRead;bd.size=PixelBytes;
                slot.readback.value=wgpuDeviceCreateBuffer(s.device,&bd);Check(slot.readback.value,"present staging buffer");
            }
            constexpr uint32_t count=10000;
            for(unsigned frame=0;frame<33;++frame) {
                auto slotIndex=frame%inFlight;auto& slot=slots[slotIndex];
                auto start=Clock::now();sync->WaitForFrame(slotIndex);auto reused=Clock::now();
                VerifyPresentSlot(s,slot,format,count); // outside measured waits, no stale previous frame
                auto aa=Clock::now();WGPUSurfaceTexture current=WGPU_SURFACE_TEXTURE_INIT;
                wgpuSurfaceGetCurrentTexture(surface,&current);auto ab=Clock::now();
#if defined(CACAO_DAWN_PROVIDER_SKIA)
                Check((current.status==WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal||current.status==WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal)&&current.texture,"present surface acquire failed");
#else
                Check(current.status==WGPUSurfaceGetCurrentTextureStatus_Success&&current.texture,"present surface acquire failed");
#endif
                Owned<WGPUTexture,wgpuTextureRelease> image(current.texture);
                Owned<WGPUTextureView,wgpuTextureViewRelease> view(wgpuTextureCreateView(image,nullptr));
                auto cmd=std::make_shared<Cacao::WGPUCommandBufferEncoder>(s.device,Cacao::CommandBufferType::Primary);cmd->Begin({});
                auto native=static_cast<WGPUCommandEncoder>(cmd->GetNativeHandle());
                WGPURenderPassColorAttachment ca=WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;ca.view=view;ca.loadOp=WGPULoadOp_Clear;ca.storeOp=WGPUStoreOp_Store;ca.clearValue={0,0,0,1};
                WGPURenderPassDescriptor rd=WGPU_RENDER_PASS_DESCRIPTOR_INIT;rd.colorAttachmentCount=1;rd.colorAttachments=&ca;
                Owned<WGPURenderPassEncoder,wgpuRenderPassEncoderRelease> pass(wgpuCommandEncoderBeginRenderPass(native,&rd));
                slot.canary=frame%251+1;
                wgpuRenderPassEncoderSetPipeline(pass,pipeline);wgpuRenderPassEncoderDraw(pass,6,count,0,slot.canary<<24);wgpuRenderPassEncoderEnd(pass);
                if(readback){
                    WGPUTexelCopyTextureInfo src=WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;src.texture=image;
                    WGPUTexelCopyBufferInfo dst=WGPU_TEXEL_COPY_BUFFER_INFO_INIT;dst.buffer=slot.readback;dst.layout.bytesPerRow=RowPitch;dst.layout.rowsPerImage=H;
                    WGPUExtent3D extent={W,H,1};wgpuCommandEncoderCopyTextureToBuffer(native,&src,&dst,&extent);
                }
                cmd->End();auto sa=Clock::now();queue->Submit(cmd,sync,slotIndex);auto sb=Clock::now();
                wgpuSurfacePresent(surface);auto pb=Clock::now();
                Check(s.health.errors.load()==0,"present validation error");
                if(frame>=3)std::cout<<(frame-3)<<','<<unsigned(mode)<<','<<inFlight<<','<<Ms(reused-start)<<','
                    <<Ms(ab-aa)<<','<<Ms(sb-sa)<<','<<Ms(pb-sb)<<','<<slot.canary<<'\n';
            }
            sync->WaitIdle();queue->WaitIdle();
            for(auto& slot:slots)VerifyPresentSlot(s,slot,format,count);
            wgpuSurfaceUnconfigure(surface);++executed;
        }
    }
    if(!executed)return 77;
    std::cout<<"# PASS real hidden surface acquire/render/present, frame slots 1/2/3, pixel readback="<<readback<<"\n";
    return 0;
}
#endif
}
int main(int argc,char** argv) {
    try {
        bool present=argc==2&&std::string(argv[1])=="--present";
        bool drain=argc==2&&std::string(argv[1])=="--drain";
        bool lost=argc==2&&std::string(argv[1])=="--lost";
        bool correctness=argc==2&&std::string(argv[1])=="--correctness";
        bool diagnostic=argc==2&&std::string(argv[1])=="--diagnostic";
        bool shortBench=argc==2&&std::string(argv[1])=="--short";
        if(argc>2||(argc==2&&!correctness&&!diagnostic&&!shortBench&&!lost&&!drain&&!present)) throw std::invalid_argument(
            "usage: WebGPUQueueCompletionTest [--correctness|--diagnostic|--short|--lost|--drain|--present]");
        Setup setup;
        if(!setup.adapter.value) {std::cerr<<"No available WebGPU adapter\n";return 77;}
        Raster raster(setup);
        auto queue=std::make_shared<Cacao::WGPUQueueImpl>(setup.queue,setup.device,setup.instance);
        auto sync=std::make_shared<Cacao::WGPUSynchronization>(setup.instance,setup.queue,setup.device,3);
        if(present) {
#ifdef _WIN32
            return PresentProbe(setup,raster,queue);
#else
            return 77;
#endif
        }
        if(lost) {
            queue->Submit(raster.Encode(0),sync,0);
            WGPUFuture lostFuture=wgpuDeviceGetLostFuture(setup.device);
            wgpuDeviceDestroy(setup.device);
            WaitFuture(setup.instance,lostFuture);
            bool queueRejected=false,frameRejected=false;
            try {queue->WaitIdle();} catch(const std::exception& e) {queueRejected=true;std::cout<<"queue: "<<e.what()<<'\n';}
            try {sync->WaitForFrame(0);} catch(const std::exception& e) {frameRejected=true;std::cout<<"frame: "<<e.what()<<'\n';}
            std::cout<<"# lost device rejected by queue="<<queueRejected<<", frame="<<frameRejected<<'\n';
            Check(queueRejected&&frameRejected,"device loss was misreported as completion success");
            return 0;
        }
        std::cout<<std::fixed<<std::setprecision(6);
        std::cout<<"sample,instances,mode,submit_ms,queue_ms,register_ms,native_wait_ms,gpu_pass_ms,polls,canary,pixel_hash_fnv1a\n";
        if(drain) {
            // Each row covers three distinct command buffers in one queue, with
            // one final readback. Report per-command instance count in CSV.
            for(uint32_t count: {0u,10000u,1000000u}) {
                for(unsigned sample=0;sample<31;++sample) {
                    auto a=raster.Encode(count),b=raster.Encode(count),c=raster.Encode(count);
                    auto begin=Clock::now();
                    queue->Submit(a,sync,2);queue->Submit(b,sync,0);queue->Submit(c,sync,1);
                    auto submitted=Clock::now();
                    sync->WaitIdle();auto completed=Clock::now();
                    auto result=raster.Verify(count);
                    Check(setup.health.errors.load()==0,"drain validation error");
                    if(sample)std::cout<<(sample-1)<<','<<count<<",cacao_drain_three,"<<Ms(submitted-begin)<<','
                        <<Ms(completed-submitted)<<",-1,-1,-1,0,"<<result.canary<<','<<std::hex<<result.hash<<std::dec<<'\n';
                }
            }
            FrameReuse(setup,raster,queue,sync);
            std::cout<<"# PASS exact RGBA8 oracle, three recorded frames drained in native queue order\n";
            return 0;
        }
        std::vector<Mode> modes={Mode::CacaoIdle,Mode::CacaoFrame};
        if(diagnostic)modes.insert(modes.end(),{Mode::Timed,Mode::Poll250us,Mode::Poll2ms,Mode::Tick250us,Mode::TimedOnly});
        // -1 denotes an already idle queue (no new Submit), whereas zero below
        // submits a genuine empty command buffer. Do not conflate the two.
        for(unsigned i=0;i<(correctness?3u:41u);++i){
            for(auto mode:modes){
                auto begin=Clock::now();NativeTiming detail;
                if(mode==Mode::CacaoIdle)queue->WaitIdle();
                else if(mode==Mode::CacaoFrame)sync->WaitForFrame(0);
                else detail=RawWait(setup,mode);
                auto end=Clock::now();
                Sample sample={0,Ms(end-begin),-1,-1,-1,detail.polls,0,0};
                if(mode!=Mode::CacaoIdle&&mode!=Mode::CacaoFrame){sample.registerMs=detail.registerMs;sample.nativeWaitMs=detail.waitMs;}
                Emit(i,-1,mode,sample);
            }
        }
        std::vector<int> counts=correctness?std::vector<int>{-2,0,1,10000}:
            shortBench||diagnostic?std::vector<int>{-2,0,10000,1000000}:std::vector<int>{-2,0,10000,1000000,10000000};
        for(auto count:counts) {
            for(auto mode:modes)Run(setup,raster,queue,sync,count,mode); // one unreported warmup per mode
            const unsigned reps=correctness?3u:count>=10000000?11u:count>=1000000?21u:41u;
            for(unsigned sample=0;sample<reps;++sample)
                for(unsigned i=0;i<modes.size();++i) {
                    auto mode=modes[(i+sample)%modes.size()]; // rotate order to avoid systematic thermal/clock bias
                    Emit(sample,count,mode,Run(setup,raster,queue,sync,count,mode));
                }
        }
        FrameReuse(setup,raster,queue,sync);
        if(correctness) {
            // Native interoperable devices may leave the lost callback unset.
            // GetLostFuture must still work with Dawn's default event handling.
            Setup defaultCallbacks(false);
            Check(defaultCallbacks.adapter.value&&defaultCallbacks.device.value,"default-callback device creation");
            auto q=std::make_shared<Cacao::WGPUQueueImpl>(defaultCallbacks.queue,defaultCallbacks.device,defaultCallbacks.instance);
            auto cmd=std::make_shared<Cacao::WGPUCommandBufferEncoder>(defaultCallbacks.device,Cacao::CommandBufferType::Primary);
            cmd->Begin({});cmd->End();q->Submit(cmd);CompletionObserver observer(defaultCallbacks);
            q->WaitIdle();observer.Verify(defaultCallbacks);
            Check(defaultCallbacks.health.errors.load()==0,"default-callback queue generated validation error");
        }
        std::cout<<"# PASS exact RGBA8 oracle, repeated and superseded frame fences, batched commands, native queue interop\n";
        return 0;
    }catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<'\n'; return 1;
    }
}

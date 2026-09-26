#include "Impls/WebGPU/WGPUBuffer.h"
#include <cstring>
#include <stdexcept>
#include <vector>

namespace Cacao
{
    namespace
    {
        bool WaitForBufferMap(::WGPUInstance instance, ::WGPUBuffer buffer, WGPUMapMode mode, uint64_t size)
        {
            if (!instance || !buffer)
                return false;

            struct MapResult
            {
                bool done = false;
                bool ok = false;
            } result;

            WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
            callback.mode = WGPUCallbackMode_AllowProcessEvents;
            callback.userdata1 = &result;
            callback.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*)
            {
                auto* mapResult = static_cast<MapResult*>(userdata1);
                mapResult->ok = status == WGPUMapAsyncStatus_Success;
                mapResult->done = true;
            };

            WGPUFuture future = wgpuBufferMapAsync(buffer, mode, 0, static_cast<size_t>(size), callback);
            WGPUFutureWaitInfo waitInfo = WGPU_FUTURE_WAIT_INFO_INIT;
            waitInfo.future = future;
            const uint64_t timeoutNs = 10ull * 1000ull * 1000ull * 1000ull;
            WGPUWaitStatus status = wgpuInstanceWaitAny(instance, 1, &waitInfo, timeoutNs);
            return status == WGPUWaitStatus_Success && result.ok;
        }
    }

    WGPUBufferImpl::WGPUBufferImpl(::WGPUDevice device, ::WGPUInstance instance, const BufferCreateInfo& info)
        : m_wgpuDevice(device), m_instance(instance), m_createInfo(info)
    {
        const bool hostVisible = info.MemoryUsage == BufferMemoryUsage::CpuToGpu ||
                                 info.MemoryUsage == BufferMemoryUsage::CpuOnly ||
                                 info.MemoryUsage == BufferMemoryUsage::GpuToCpu;

        WGPUBufferDescriptor gpuDesc = WGPU_BUFFER_DESCRIPTOR_INIT;
        gpuDesc.size = info.Size;
        gpuDesc.usage = ToWGPUBufferUsage(info.Usage, BufferMemoryUsage::GpuOnly);
        if (hostVisible)
            gpuDesc.usage |= info.MemoryUsage == BufferMemoryUsage::GpuToCpu
                ? WGPUBufferUsage_CopySrc : WGPUBufferUsage_CopyDst;
        if (!info.Name.empty())
            gpuDesc.label = ToWGPUString(info.Name);
        m_buffer = wgpuDeviceCreateBuffer(device, &gpuDesc);
        if (!m_buffer)
            throw std::runtime_error("Failed to create WebGPU buffer");

        if (!hostVisible)
            return;

        WGPUBufferDescriptor stagingDesc = WGPU_BUFFER_DESCRIPTOR_INIT;
        stagingDesc.size = info.Size;
        stagingDesc.usage = info.MemoryUsage == BufferMemoryUsage::GpuToCpu
            ? WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst
            : WGPUBufferUsage_MapWrite | WGPUBufferUsage_CopySrc;
        stagingDesc.mappedAtCreation = info.MemoryUsage != BufferMemoryUsage::GpuToCpu;
        stagingDesc.label = ToWGPUString(info.Name.empty() ? "CacaoStaging" : info.Name + "Staging");
        m_staging = wgpuDeviceCreateBuffer(device, &stagingDesc);
        if (!m_staging)
            throw std::runtime_error("Failed to create WebGPU staging buffer");

        if (stagingDesc.mappedAtCreation)
        {
            m_mappedPtr = wgpuBufferGetMappedRange(m_staging, 0, info.Size);
            if (info.InitialData && m_mappedPtr)
                memcpy(m_mappedPtr, info.InitialData, static_cast<size_t>(info.Size));
        }
    }

    WGPUBufferImpl::~WGPUBufferImpl()
    {
        if (m_mappedPtr && m_staging)
            wgpuBufferUnmap(m_staging);
        if (m_staging)
            wgpuBufferRelease(m_staging);
        if (m_buffer)
            wgpuBufferRelease(m_buffer);
    }

    uint64_t WGPUBufferImpl::GetSize() const { return m_createInfo.Size; }
    BufferUsageFlags WGPUBufferImpl::GetUsage() const { return m_createInfo.Usage; }
    BufferMemoryUsage WGPUBufferImpl::GetMemoryUsage() const { return m_createInfo.MemoryUsage; }

    void* WGPUBufferImpl::Map()
    {
        if (m_mappedPtr)
            return m_mappedPtr;
        if (!m_staging || !m_instance)
            return nullptr;

        const bool writable = m_createInfo.MemoryUsage != BufferMemoryUsage::GpuToCpu;
        const WGPUMapMode mode = writable ? WGPUMapMode_Write : WGPUMapMode_Read;
        if (!WaitForBufferMap(m_instance, m_staging, mode, m_createInfo.Size))
            return nullptr;

        m_mappedPtr = writable
            ? wgpuBufferGetMappedRange(m_staging, 0, m_createInfo.Size)
            : const_cast<void*>(wgpuBufferGetConstMappedRange(m_staging, 0, m_createInfo.Size));
        return m_mappedPtr;
    }

    void WGPUBufferImpl::Unmap()
    {
        if (!m_mappedPtr || !m_staging)
            return;

        wgpuBufferUnmap(m_staging);
        m_mappedPtr = nullptr;
        if (m_createInfo.MemoryUsage == BufferMemoryUsage::GpuToCpu || !m_wgpuDevice || !m_buffer)
            return;

        WGPUCommandEncoderDescriptor encoderDesc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
        ::WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(m_wgpuDevice, &encoderDesc);
        wgpuCommandEncoderCopyBufferToBuffer(encoder, m_staging, 0, m_buffer, 0, m_createInfo.Size);
        WGPUCommandBufferDescriptor commandDesc = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
        ::WGPUCommandBuffer command = wgpuCommandEncoderFinish(encoder, &commandDesc);
        ::WGPUQueue queue = wgpuDeviceGetQueue(m_wgpuDevice);
        wgpuQueueSubmit(queue, 1, &command);
        wgpuQueueRelease(queue);
        wgpuCommandBufferRelease(command);
        wgpuCommandEncoderRelease(encoder);
    }

    void WGPUBufferImpl::Flush(uint64_t, uint64_t)
    {
    }

    uint64_t WGPUBufferImpl::GetDeviceAddress() const
    {
        return 0;
    }
}

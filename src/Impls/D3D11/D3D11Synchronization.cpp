#include "Impls/D3D11/D3D11Synchronization.h"
#include "Impls/D3D11/D3D11Device.h"

namespace Cacao
{
    D3D11Synchronization::D3D11Synchronization(const Ref<D3D11Device>& device, uint32_t maxFramesInFlight)
        : m_maxFramesInFlight(maxFramesInFlight), m_eventQueries(maxFramesInFlight), m_device(device)
    {
    }

    void D3D11Synchronization::WaitForFrame(uint32_t frameIndex) const
    {
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("D3D11Synchronization::WaitForFrame: frameIndex out of range");
        // An unused frame is already available. GetData is only valid after End.
        auto* query = m_eventQueries[frameIndex].Get();
        if (!query)
            return;
        auto* ctx = m_device->GetImmediateContext();
        HRESULT hr;
        while ((hr = ctx->GetData(query, nullptr, 0, 0)) == S_FALSE)
            SwitchToThread();
        CACAO_D3D11_CHECK(hr);
    }

    void D3D11Synchronization::ResetFrameFence(uint32_t frameIndex) const
    {
        // Event queries are reset implicitly
    }

    uint32_t D3D11Synchronization::AcquireNextImageIndex(const Ref<Swapchain>& swapchain, uint32_t frameIndex) const
    {
        return 0; // DX11 swapchain has single back buffer model
    }

    void D3D11Synchronization::WaitIdle() const
    {
        for (uint32_t i = 0; i < m_maxFramesInFlight; i++)
            WaitForFrame(i);
    }

    void D3D11Synchronization::SignalFrame(uint32_t frameIndex)
    {
        if (frameIndex >= m_maxFramesInFlight)
            throw std::out_of_range("D3D11Synchronization::SignalFrame: frameIndex out of range");
        auto& query = m_eventQueries[frameIndex];
        if (!query)
        {
            D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT, 0};
            CACAO_D3D11_CHECK(m_device->GetNativeDevice()->CreateQuery(&desc, &query));
        }
        m_device->GetImmediateContext()->End(query.Get());
    }
}

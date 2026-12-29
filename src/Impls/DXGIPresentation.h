#pragma once
#include <dxgi1_5.h>
#include <wrl/client.h>
#include "Surface.h"

namespace Cacao::DXGIPresentation
{
    inline bool SupportsTearing(IUnknown* factory)
    {
        Microsoft::WRL::ComPtr<IDXGIFactory5> modern;
        BOOL allowed = FALSE;
        return factory && SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&modern))) &&
            SUCCEEDED(modern->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowed, sizeof(allowed))) && allowed;
    }
    inline std::vector<PresentMode> SupportedModes(bool tearing)
    {
        if (tearing) return {PresentMode::Fifo, PresentMode::Immediate};
        return {PresentMode::Fifo};
    }
    inline PresentMode SelectMode(PresentMode requested, bool tearing)
    {
        // DXGI flip model does not implement Vulkan's no-tearing mailbox or relaxed FIFO.
        return requested == PresentMode::Immediate && tearing ? PresentMode::Immediate : PresentMode::Fifo;
    }
    inline UINT CreationFlags(bool tearing)
    {
        return tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    }
    inline UINT PresentFlags(IDXGISwapChain* chain, UINT syncInterval, UINT creationFlags)
    {
        if (syncInterval != 0 || !(creationFlags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING)) return 0;
        BOOL fullscreen = TRUE;
        return SUCCEEDED(chain->GetFullscreenState(&fullscreen, nullptr)) && !fullscreen
            ? DXGI_PRESENT_ALLOW_TEARING : 0;
    }
}

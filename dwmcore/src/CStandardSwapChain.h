#pragma once

// docs/CStandardSwapChain.md: a swap chain over an IDXGISwapChain (a windowed output).

#include "CSwapChainBase.h"

class CStandardSwapChain : public CSwapChainBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CD3DResourceManager *pManager, IDXGISwapChain *pSwapChain, UINT cBuffers,
                          CStandardSwapChain **ppSwapChain);

    // Vtable 0x7FF4E175AD0.
    HRESULT GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture) override;    // +0x40
    HRESULT PresentInternal(UINT uSyncInterval, UINT uFlags) override;                  // +0x48
    void ReleaseD3DResourcesInternal() override;                                        // +0x50
    HRESULT GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats) override;         // +0x58
    HRESULT GetLastPresentCountInternal(UINT *pCount) override;                         // +0x60

protected:
    CStandardSwapChain(IDXGISwapChain *pSwapChain, DXGI_SWAP_CHAIN_DESC &desc);
    ~CStandardSwapChain() override;

    IDXGISwapChain *Chain() const { return static_cast<IDXGISwapChain *>(m_pSwapChainObject); }
};
static_assert(sizeof(CStandardSwapChain) == 0xC0, "CStandardSwapChain layout");

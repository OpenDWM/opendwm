#pragma once

// docs/CSwapChainBase.md: the base of dwmcore's swap chains: a copy of the description and a CD3DSurface per buffer. The
// concrete classes wrap an IDXGISwapChain (CStandardSwapChain) or the private IDXGISwapChainDWM (CDWMSwapChain).

#include "CD3DResource.h"
#include "DynArray.h"
#include <dxgi.h>
#include <d3d10_1.h>

class CD3DResourceManager;
class CD3DSurface;

class CSwapChainBase : public CD3DResource
{
public:
    // Vtable 0x7FF4E175A60. +0x00 AddRef, +0x08 Release, +0x10 the deleting destructor, +0x18 IsValid, +0x20
    // RequiresDelayedRelease, +0x30 CheckD3DResidencyAndDestroy (CD3DResource's).
    void ReleaseD3DResources() override;                                                // +0x28
    virtual HRESULT Init(CD3DResourceManager *pManager);                                // +0x38
    virtual HRESULT GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture) = 0;     // +0x40
    virtual HRESULT PresentInternal(UINT uSyncInterval, UINT uFlags) = 0;               // +0x48
    virtual void ReleaseD3DResourcesInternal() = 0;                                     // +0x50
    virtual HRESULT GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats) = 0;      // +0x58
    virtual HRESULT GetLastPresentCountInternal(UINT *pCount) = 0;                      // +0x60

    // OpenDWM's, for a chain shown on no output (CDWMOffScreenSwapChain, docs/CDWMOffScreenSwapChain.md):
    // The rectangles of buffer 0 that the frame about to be presented changed (CHwDisplayRenderTarget::Present). The
    // other chains present whole buffers and ignore them.
    virtual void SetDirtyRects(const RECT *prgDirty, UINT cDirty)                       // +0x68
    {
        UNREFERENCED_PARAMETER(prgDirty);
        UNREFERENCED_PARAMETER(cDirty);
    }
    // Waits for the chain's own vertical blank. S_FALSE: the chain has none, its output's counts.
    virtual HRESULT WaitForVBlank() { return S_FALSE; }                                 // +0x70

    HRESULT Present(UINT uSyncInterval, UINT uFlags);
    HRESULT CheckPresentState();
    HRESULT GetFrameStatistics(DXGI_FRAME_STATISTICS *pStats);
    HRESULT GetLastPresentCount(UINT *pCount);
    HRESULT GetFrontBuffer(CD3DSurface **ppSurface);
    HRESULT GetBackBuffer(UINT uBuffer, CD3DSurface **ppSurface) const;

    HWND GetOutputWindow() const { return m_desc.OutputWindow; }

protected:
    explicit CSwapChainBase(DXGI_SWAP_CHAIN_DESC &desc);
    ~CSwapChainBase() override;

public:
    DXGI_SWAP_CHAIN_DESC m_desc;            // +0x50
    DynArray<CD3DSurface *> m_rgpBuffers;   // +0x98 one per BufferCount
    // The concrete class's interface. The binary's compiler put the derived class's first field in the padding of this
    // class (its SLIST_ENTRY base aligns it to 16 bytes); current MSVC does not, so it is declared here.
    IUnknown *m_pSwapChainObject;           // +0xB8
};
static_assert(offsetof(CSwapChainBase, m_desc) == 0x50, "CSwapChainBase layout");
static_assert(offsetof(CSwapChainBase, m_rgpBuffers) == 0x98, "CSwapChainBase layout");
static_assert(sizeof(CSwapChainBase) == 0xC0, "CSwapChainBase layout");

#pragma once

// docs/CDWMSwapChain.md: a swap chain over the private IDXGISwapChainDWM of Windows 7's dxgi.dll (an output owned by the
// DWM, without a window).

#include "CSwapChainBase.h"
#include "platform/IndirectPresent.h"

// Not in the SDK. The slots dwmcore calls are confirmed by CDWMSwapChain (+0x40, +0x48, +0x50, +0x70, +0x78); the
// three between them are recalled (guess).
struct IDXGISwapChainDWM : public IDXGIDeviceSubObject
{
    virtual HRESULT STDMETHODCALLTYPE Present(UINT SyncInterval, UINT Flags) = 0;       // +0x40
    virtual HRESULT STDMETHODCALLTYPE GetBuffer(UINT Buffer, REFIID riid, void **ppSurface) = 0;    // +0x48
    virtual HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC *pDesc) = 0;         // +0x50
    virtual HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT Format,
                                                    UINT Flags) = 0;                    // +0x58 (guess)
    virtual HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC *pDesc) = 0;    // +0x60 (guess)
    virtual HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput **ppOutput) = 0;  // +0x68 (guess)
    virtual HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS *pStats) = 0;    // +0x70
    virtual HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *pCount) = 0;            // +0x78
};

class CDWMSwapChain : public CSwapChainBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CD3DResourceManager *pManager, IDXGISwapChainDWM *pSwapChain, UINT cBuffers,
                          CDWMSwapChain **ppSwapChain, LUID luidAdapter, UINT uVidPnSourceId, ULONG displayUniqueness,
                          ULONG adaptersUniqueness);

    // Vtable 0x7FF4E175B40.
    HRESULT GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture) override;    // +0x40
    HRESULT PresentInternal(UINT uSyncInterval, UINT uFlags) override;                  // +0x48
    void ReleaseD3DResourcesInternal() override;                                        // +0x50
    HRESULT GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats) override;         // +0x58
    HRESULT GetLastPresentCountInternal(UINT *pCount) override;                         // +0x60
    void SetDirtyRects(const RECT *prgDirty, UINT cDirty) override;                     // +0x68 OpenDWM's

    // OpenDWM's (PORT10, platform/IndirectPresent.h): an indirect display's chain on 19041-19045 presents with the
    // frame's changed rectangles, which its driver sends on. Elsewhere nothing changes.
    void UseIndirectPresent(bool fIndirectDisplay);

protected:
    CDWMSwapChain(IDXGISwapChainDWM *pSwapChain, DXGI_SWAP_CHAIN_DESC &desc, LUID luidAdapter, UINT uVidPnSourceId,
                  ULONG displayUniqueness, ULONG adaptersUniqueness);
    ~CDWMSwapChain() override;

    IDXGISwapChainDWM *Chain() const { return static_cast<IDXGISwapChainDWM *>(m_pSwapChainObject); }

public:
    LUID m_luidAdapter;                     // +0xC0
    UINT m_uVidPnSourceId;                  // +0xC8
    ULONG m_displayUniqueness;              // +0xCC
    ULONG m_adaptersUniqueness;             // +0xD0
    BYTE m_reservedD4[0x4];                 // +0xD4 not used
    // OpenDWM's: UseIndirectPresent's interface (nullptr: Windows 7's present), and SetDirtyRects's rectangles until
    // the present that follows.
    Platform::IDXGISwapChainDWM1 *m_pIndirectPresenter;  // +0xD8
    DynArray<RECT> m_rgDirty;               // +0xE0
    bool m_fWholeFrame;                     // +0x100 no room to remember them: the next present sends the whole buffer
};
static_assert(offsetof(CDWMSwapChain, m_luidAdapter) == 0xC0, "CDWMSwapChain layout");
static_assert(offsetof(CDWMSwapChain, m_pIndirectPresenter) == 0xD8, "CDWMSwapChain layout");
static_assert(sizeof(CDWMSwapChain) == 0x110, "CDWMSwapChain layout");    // 16-byte aligned

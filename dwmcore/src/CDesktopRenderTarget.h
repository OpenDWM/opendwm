#pragma once

// docs/CDesktopRenderTarget.md: the desktop: a meta target with one CHwDisplayRenderTarget per display of the set, and the
// client's IMILRenderTargetHWND. CDesktopHWNDRenderTarget presents through a window, CDesktopFullScreenRenderTarget through
// exclusive outputs.

#include "CMetaRenderTarget.h"
#include "CMILCOMBase.h"

class CDesktopRenderTarget : public CMILCOMBase, public CMetaRenderTarget, public IMILRenderTargetHWND
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    static HRESULT Create(const GUID &guidKey, HWND hwnd, const CDisplaySet *pDisplaySet,
                          MilWindowLayerType::Enum windowLayerType, DWORD dwFlags, IMILRenderTargetHWND **ppTarget);

    // Vtables 0x7FF4E177F28 (CMILCOMBase), 0x7FF4E178640 (IMILRenderTarget), 0x7FF4E178270 (IMILRenderTargetHWND),
    // 0x7FF4E17EE50 (IRenderTargetCreator).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;      // +0x20
    virtual HRESULT EditMetaData() = 0;                             // +0x28 fills the entries' rectangles

    // The twelve shared slots (the IMILRenderTargetHWND side reaches them through adjustor thunks).
    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override { return CMetaRenderTarget::GetPixelFormat(pFormat); }
    BOOL HasPremultipliedAlpha() override { return CMetaRenderTarget::HasPremultipliedAlpha(); }
    BOOL IgnoreAlphaChannel() override { return FALSE; }
    ColorSpace GetColorSpace() override { return CMetaRenderTarget::GetColorSpace(); }
    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *phColorSpace) override
    {
        return CMetaRenderTarget::GetCustomColorSpaceInfo(phColorSpace);
    }
    void GetBounds(MilRectF *prcBounds) override;
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override
    {
        return CMetaRenderTarget::Clear(pColor, pClip);
    }
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override
    {
        return CMetaRenderTarget::Begin3D(rcBounds, fUseZBuffer, rZ);
    }
    HRESULT End3D() override { return CMetaRenderTarget::End3D(); }
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override { return CMetaRenderTarget::GetNumQueuedPresents(pcPresents); }

    // IRenderTargetCreator
    HRESULT CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                     DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                     IMILRenderTargetBitmap **ppBitmap) override;

    // IMILRenderTargetHWND
    HRESULT Present(const RECT *prc) override;
    void TryReleaseNonResidentVideoMemoryResources() override;
    void DestroyReleasedVideoMemoryResources() override;
    HRESULT Invalidate(const MilRectF *prc) override;
    HRESULT GetBitmapSharedHandle(IMILBitmap *pBitmap, LUID luidAdapter, UINT uIndex, HMONITOR hMonitor,
                                  HMONITOR *phMonitorFailed, const MilRectU &rc, bool fReuse, DXGI_FORMAT *pFormat,
                                  void **phShared) override;
    HRESULT WaitForVBlank() override;
    void AdvanceFrame(UINT uFrame) override;
    HRESULT GetLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts) override;
    HRESULT GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats) override;
    HRESULT GetNumberOfDisplays(UINT *pcDisplays) override;
    bool KeepOnlyFullValidRealizations(CBitmap *pBitmap) override;

protected:
    CDesktopRenderTarget(MetaData *pEntries, UINT cEntries, const CDisplaySet *pDisplaySet);
    ~CDesktopRenderTarget() override;

    HRESULT Init(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType, DWORD dwFlags);

public:
    HWND m_hwnd;                            // +0x48
    CMILSurfaceRect m_rcBounds;             // +0x50 the target's rectangle in desktop coordinates
    DWORD m_dwFlags;                        // +0x60 MilRTInitialization
    int m_state;                            // +0x64 c_stateDisplayLost, or the HWND target's states
    CMILSurfaceRect m_rcPosition;           // +0x68 a windowed desktop's rectangle
    bool m_fSingleDevice;                   // +0x78 all the displays are on one device
};
static_assert(offsetof(CDesktopRenderTarget, m_cEntries) == 0x20, "CDesktopRenderTarget layout");
static_assert(offsetof(CDesktopRenderTarget, m_hwnd) == 0x48, "CDesktopRenderTarget layout");
static_assert(offsetof(CDesktopRenderTarget, m_dwFlags) == 0x60, "CDesktopRenderTarget layout");
static_assert(offsetof(CDesktopRenderTarget, m_rcPosition) == 0x68, "CDesktopRenderTarget layout");
static_assert(offsetof(CDesktopRenderTarget, m_fSingleDevice) == 0x78, "CDesktopRenderTarget layout");

const int c_stateDesktopDisplayLost = 4;

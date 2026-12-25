#pragma once

// docs/CHwDisplayRenderTarget.md: the target of one display of a desktop: a swap chain's buffer, with the present logic.
// CHwHWNDRenderTarget (a window) and CHwFullScreenRenderTarget (an exclusive output) make the chain.

#include "CHwSurfaceRenderTarget.h"
#include <dxgi.h>

class CDisplay;
class CSwapChainBase;
class DesktopDuplication;

class CHwDisplayRenderTarget : public CHwSurfaceRenderTarget, public IRenderTargetHWNDInternal
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    static HRESULT Create(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType, const CDisplay *pDisplay,
                          DWORD dwFlags, CHwDisplayRenderTarget **ppTarget);

    // Vtables 0x7FF4E17A0C0 (IMILRenderTarget), 0x7FF4E1781F0 (IRenderTargetHWNDInternal). The CMILCOMBase slots are the
    // texture target's.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL HasPremultipliedAlpha() override;
    ColorSpace GetColorSpace() override;
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override;
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override;
    HRESULT End3D() override;
    HRESULT DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects) override;
    HRESULT DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                       CBrushRealizer *pBrush, IMILEffectList *pEffects) override;
    HRESULT DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                     CBrushRealizer *pStroke, CBrushRealizer *pFill) override;
    HRESULT DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext, CBrushRealizer *pFill) override;
    HRESULT BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2, CShapeBase *pShape3,
                       CShapeBase *pShape4, const CCapturedGlassColorizationParameters *pColorization) override;
    HRESULT DrawGlyphs(DrawGlyphsParameters &parameters) override;
    HRESULT DrawVideo(CContextState *pContextState, IAVSurfaceRenderer *pRenderer, IMILBitmapSource *pBitmap,
                      IMILEffectList *pEffects) override;
    HRESULT ReadTexture() override;
    bool IsValid() const override;

    // +0x120
    virtual HRESULT Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags);

    // IRenderTargetHWNDInternal (the slots for one kind of target are in the derived classes).
    void UpdatePresentProperties(DWORD transparencyFlags, BYTE constantAlpha, COLORREF colorKey) override;
    HRESULT Present(const RECT *prcSource, const POINT *pptOffset, bool fForce) override;
    HRESULT InvalidateRect(const CMILSurfaceRect *prc) override;
    void ClearInvalidatedRects() override;
    HRESULT CheckPresentationState() const override;
    HRESULT GetBitmapSharedHandleInternal(CBitmap *pBitmap, UINT uDisplay, DisplayId id,
                                          const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc, bool fReuse,
                                          DXGI_FORMAT *pFormat, void **phShared) override;
    void AdvanceFrame(UINT uFrame) override;
    HRESULT WaitForVBlank() override;
    HRESULT GetLastPresentCount(UINT *pCount) override { UNREFERENCED_PARAMETER(pCount); return MILERR_INVALIDCALL; }
    HRESULT GetPresentStatistics(DXGI_FRAME_STATISTICS *pStats) override { UNREFERENCED_PARAMETER(pStats); return MILERR_INVALIDCALL; }

    void DestroyReleasedVideoMemoryResources();
    void TryReleaseNonResidentVideoMemoryResources();
    void ReleaseResourcesForDisplayChange();
    bool KeepOnlyFullValidRealizations(CBitmap *pBitmap);

    bool IsEnabled() const { return m_fEnabled != 0; }

protected:
    CHwDisplayRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc, bool fAlpha, ColorSpace colorSpace,
                           UINT uSyncInterval, DisplayId id);
    ~CHwDisplayRenderTarget() override;

    HRESULT PresentInternal(const CMILSurfaceRect *prcSource, const CMILSurfaceRect *prcDest, const RGNDATA *pDirtyRegion,
                            UINT uFlags) const;

public:
    BOOL m_fEnabled;                        // +0x578 false once the device is lost
    CSwapChainBase *m_pSwapChain;           // +0x580
    DXGI_SWAP_CHAIN_DESC m_desc;            // +0x588
    bool m_fAlpha;                          // +0x5D0
    ColorSpace m_colorSpace;                // +0x5D4
    UINT m_uSyncInterval;                   // +0x5D8
    HRESULT m_hrLastError;                  // +0x5DC display lost or no hardware device
    HWND m_hwnd;                            // +0x5E0
    DWORD m_dwFlags;                        // +0x5E8
    // PORT10: not in the original. The duplication of a full-screen target's output (platform/Duplication.h): its
    // frames go to Desktop Duplication's clients. nullptr for a window, and on a build without one.
    DesktopDuplication *m_pDuplication;     // +0x5F0
};
static_assert(offsetof(CHwDisplayRenderTarget, m_fEnabled) == 0x578, "CHwDisplayRenderTarget layout");
static_assert(offsetof(CHwDisplayRenderTarget, m_desc) == 0x588, "CHwDisplayRenderTarget layout");
static_assert(offsetof(CHwDisplayRenderTarget, m_fAlpha) == 0x5D0, "CHwDisplayRenderTarget layout");
static_assert(offsetof(CHwDisplayRenderTarget, m_hrLastError) == 0x5DC, "CHwDisplayRenderTarget layout");
static_assert(offsetof(CHwDisplayRenderTarget, m_dwFlags) == 0x5E8, "CHwDisplayRenderTarget layout");
static_assert(offsetof(CHwDisplayRenderTarget, m_pDuplication) == 0x5F0, "CHwDisplayRenderTarget layout");

// A window on one display (docs/CHwHWNDRenderTarget.md).
class CHwHWNDRenderTarget : public CHwDisplayRenderTarget
{
public:
    CHwHWNDRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc, bool fAlpha, ColorSpace colorSpace,
                        UINT uSyncInterval, DisplayId id, MilWindowLayerType::Enum windowLayerType);

    // Vtables 0x7FF4E17A320 (IMILRenderTarget), 0x7FF4E176670 (IRenderTargetHWNDInternal).
    HRESULT Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags) override;
    HRESULT Resize(UINT uWidth, UINT uHeight) override;
    HRESULT CopyFrontToBackBuffer(UINT cRects, const RECT *prgRects) override { UNREFERENCED_PARAMETER(cRects); UNREFERENCED_PARAMETER(prgRects); return MILERR_INVALIDCALL; }
    BOOL IsPrimary() override { return FALSE; }

private:
    HRESULT UpdateFlippingChain(UINT uWidth, UINT uHeight);

public:
    MilWindowLayerType::Enum m_windowLayerType;     // +0x5F8 (the original's +0x5F0)
};
static_assert(sizeof(CHwHWNDRenderTarget) == 0x600, "CHwHWNDRenderTarget layout");

// An exclusive output (docs/CHwFullScreenRenderTarget.md).
class CHwFullScreenRenderTarget : public CHwDisplayRenderTarget
{
public:
    CHwFullScreenRenderTarget(CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC *pDesc, bool fAlpha,
                              ColorSpace colorSpace, UINT uSyncInterval, DisplayId id);

    // Vtables 0x7FF4E17A1F0 (IMILRenderTarget), 0x7FF4E1766F0 (IRenderTargetHWNDInternal).
    HRESULT Init(const GUID &guidKey, HWND hwnd, const CDisplay *pDisplay, DWORD dwFlags) override;
    HRESULT Resize(UINT uWidth, UINT uHeight) override { UNREFERENCED_PARAMETER(uWidth); UNREFERENCED_PARAMETER(uHeight); return MILERR_INVALIDCALL; }
    HRESULT CopyFrontToBackBuffer(UINT cRects, const RECT *prgRects) override;
    HRESULT GetLastPresentCount(UINT *pCount) override;
    HRESULT GetPresentStatistics(DXGI_FRAME_STATISTICS *pStats) override;
    BOOL IsPrimary() override;

public:
    bool m_fPrimary;                        // +0x5F8 (the original's +0x5F0) DISPLAY_DEVICE_PRIMARY_DEVICE
};
static_assert(sizeof(CHwFullScreenRenderTarget) == 0x600, "CHwFullScreenRenderTarget layout");

#pragma once

// docs/CDesktopHWNDRenderTarget.md: a window as a desktop target: the first display of each adapter draws, with a swap
// chain of the window's size, and the window moves over the desktop (SetPosition).

#include "CDesktopRenderTarget.h"

class CDesktopHWNDRenderTarget : public CDesktopRenderTarget
{
public:
    static void *operator new(size_t cb, size_t cDisplays);
    static void *operator new(size_t, void *pv) { return pv; }
    static void operator delete(void *pv, void *pvPlacement) { UNREFERENCED_PARAMETER(pv); UNREFERENCED_PARAMETER(pvPlacement); }
    static void operator delete(void *pv, size_t cDisplays);
    static void operator delete(void *pv);

    CDesktopHWNDRenderTarget(UINT cDisplays, const CDisplaySet *pDisplaySet, MilWindowLayerType::Enum windowLayerType);

    // Vtables 0x7FF4E177F88 (CMILCOMBase), 0x7FF4E178450 (IMILRenderTargetHWND).
    HRESULT EditMetaData() override;
    HRESULT SetPosition(const MilRectF *prc) override;
    HRESULT GetInvalidRegions(const MilRectF **pprcInvalid, UINT *pcRects) override;
    HRESULT UpdatePresentProperties(DWORD transparencyFlags, float rConstantAlpha, const D3DCOLORVALUE &colorKey) override;
    HRESULT Present(const RECT *prc) override;
    HRESULT CopyFrontToBackBuffer(UINT, const MilRectF *) override { return MILERR_INVALIDCALL; }
    HRESULT CheckPresentationState() override;
    void GetIntersectionWithDisplay(UINT uDisplay, RECT *prc) override;

protected:
    HRESULT ResizeSubRT(UINT uDisplay, UINT uWidth, UINT uHeight);

public:
    MilWindowLayerType::Enum m_windowLayerType;     // +0x80
    MilRectF *m_prgInvalidRegions;                  // +0x88 four per display, after the entries
    DWORD m_transparencyFlags;                      // +0x90
    BYTE m_constantAlpha;                           // +0x94
    COLORREF m_colorKey;                            // +0x98
    MetaData m_rgEntries[1];                        // +0xA0 then the invalid regions
};
static_assert(offsetof(CDesktopHWNDRenderTarget, m_windowLayerType) == 0x80, "CDesktopHWNDRenderTarget layout");
static_assert(offsetof(CDesktopHWNDRenderTarget, m_rgEntries) == 0xA0, "CDesktopHWNDRenderTarget layout");

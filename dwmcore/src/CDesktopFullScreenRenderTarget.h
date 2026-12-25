#pragma once

// docs/CDesktopFullScreenRenderTarget.md: the DWM's desktop: exclusive outputs, one per display, in desktop coordinates.

#include "CDesktopRenderTarget.h"

class CSlaveHWndRenderTarget;

// {1159B73B-A295-4C76-BB56-C18E282AE007} (name (guess)): what the composition asks of a full-screen desktop.
extern const IID IID_IDesktopFullScreenInternal;

struct IDesktopFullScreenInternal : public IUnknown
{
    virtual HRESULT CheckPresentationState(CSlaveHWndRenderTarget *pTarget) = 0;        // +0x18
    virtual void ReleaseResourcesForDisplayChange() = 0;                                // +0x20
    virtual HRESULT InvalidateOccludedRTs(CSlaveHWndRenderTarget *pTarget) = 0;         // +0x28
};

class CDesktopFullScreenRenderTarget : public CDesktopRenderTarget, public IDesktopFullScreenInternal
{
public:
    static void *operator new(size_t cb, size_t cDisplays);
    static void *operator new(size_t, void *pv) { return pv; }
    static void operator delete(void *pv, void *pvPlacement) { UNREFERENCED_PARAMETER(pv); UNREFERENCED_PARAMETER(pvPlacement); }
    static void operator delete(void *pv, size_t cDisplays);
    static void operator delete(void *pv);

    CDesktopFullScreenRenderTarget(UINT cDisplays, const CDisplaySet *pDisplaySet);

    // Vtables 0x7FF4E177F58 (CMILCOMBase), 0x7FF4E178360 (IMILRenderTargetHWND), 0x7FF4E1781C0 (the last interface).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;
    HRESULT EditMetaData() override;
    HRESULT SetPosition(const MilRectF *) override { return MILERR_INVALIDCALL; }
    HRESULT GetInvalidRegions(const MilRectF **, UINT *) override { return MILERR_INVALIDCALL; }
    HRESULT UpdatePresentProperties(DWORD, float, const D3DCOLORVALUE &) override { return MILERR_INVALIDCALL; }
    HRESULT CopyFrontToBackBuffer(UINT cRects, const MilRectF *prgRects) override;
    HRESULT CheckPresentationState() override;
    void GetIntersectionWithDisplay(UINT uDisplay, RECT *prc) override;

    // IDesktopFullScreenInternal
    HRESULT CheckPresentationState(CSlaveHWndRenderTarget *pTarget) override;
    void ReleaseResourcesForDisplayChange() override;
    HRESULT InvalidateOccludedRTs(CSlaveHWndRenderTarget *pTarget) override;

private:
    HRESULT CheckPresentationStateInternal(CSlaveHWndRenderTarget *pTarget);

public:
    MetaData m_rgEntries[1];                // +0x88
};
static_assert(offsetof(CDesktopFullScreenRenderTarget, m_rgEntries) == 0x88, "CDesktopFullScreenRenderTarget layout");

#pragma once

#include "DynArrayImpl.h"
#include "CWindowIconic.h"

class CBitmapSource;
class CWindowData;

// docs/CIconicBitmapRegistry.md: the iconic thumbnail and live-preview bitmaps applications supply. It asks for
// them (WM_DWMSENDICONICTHUMBNAIL / WM_DWMSENDICONICLIVEPREVIEWBITMAP, 10 s timeout), keeps at most m_cMaxBitmaps,
// and tells each CWindowIconic what to show.
class CIconicBitmapRegistry
{
public:
    CIconicBitmapRegistry();
    virtual ~CIconicBitmapRegistry();

    HRESULT Init();
    HRESULT ProcessTick();
    void OnLivePreviewDismissed();
    void IconicRepresentationDestroyed(CWindowData *pWindowData);
    void WindowDestroyed(CWindowData *pWindowData);
    HRESULT WindowCanHaveIconicBitmapChanged(CWindowData *pWindowData);
    HRESULT RegisterIconicRepresentation(CWindowIconic *pIconic, IconicRepresentationType *pType);
    HRESULT BitmapReceived(CWindowData *pWindowData, DWORD dwProcessId, UINT cx, UINT cy, void *pvBits,
                           unsigned __int64 cbBits, DWORD flags);
    HRESULT LivePreviewBitmapReceived(CWindowData *pWindowData, DWORD dwProcessId, UINT cx, UINT cy,
                                      const POINT *pptOffset, const void *pvBits, unsigned __int64 cbBits,
                                      DWORD flags);
    HRESULT InvalidateBitmaps(CWindowData *pWindowData, DWORD dwProcessId);
    void SetImmersiveNotifyWindow(HWND hwnd);       // PORT10

    static void __cdecl operator delete(void *pv);

private:
    // A pending request (16 bytes), in expiry order.
    struct Request
    {
        double expiry;              // global time
        CWindowData *pWindowData;   // c_pLivePreview for the live-preview bitmap
    };

    void ClearBitmap(CWindowData *pWindowData);
    HRESULT RequestBitmap(CWindowData *pWindowData, bool fRequest);
    UINT FindWindowDataIndex(CWindowData *pWindowData);
    bool CanAcceptBitmap(CWindowData *pWindowData);
    bool IsImmersiveIconic(CWindowData *pWindowData) const;     // PORT10
    void RegisterBitmapInUse(CWindowData *pWindowData, bool fInUse);
    void RegisterBitmapPending(CWindowData *pWindowData, bool fPending);
    void AcceptBitmap(CWindowData *pWindowData, CBitmapSource *pBitmap);

public:
    // The key of the live-preview bitmap in the request queue and in ClearBitmap / RequestBitmap.
    static CWindowData *const c_pLivePreview;

    UINT m_cMaxBitmaps;                 // +0x08 8, more with more RAM
    DynArray<CWindowData *> m_idleBitmaps;  // +0x10 windows whose bitmap is not shown, oldest first (evicted first)
    DynArray<Request> m_requests;       // +0x30
    UINT m_cInUse;                      // +0x50 bitmaps an iconic representation shows
    UINT m_cPending;                    // +0x54 requested, no bitmap yet
    bool m_fLivePreviewBitmap;          // +0x58 the live-preview iconic has a bitmap
    bool m_fLivePreviewRequested;       // +0x59
    bool m_fLivePreviewExpired;         // +0x5A the live-preview request timed out
    CWindowIconic *m_pLivePreviewIconic;    // +0x60 referenced
    POINT m_ptLivePreviewOffset;        // +0x68 where the app put its live-preview bitmap (client coordinates)
    HWND m_hwndImmersiveNotify;         // +0x70 PORT10: the shell's window asked for immersive logos (10240: +0x50)
};
static_assert(offsetof(CIconicBitmapRegistry, m_cMaxBitmaps) == 0x08, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_requests) == 0x30, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_cInUse) == 0x50, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_fLivePreviewBitmap) == 0x58, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_pLivePreviewIconic) == 0x60, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_ptLivePreviewOffset) == 0x68, "CIconicBitmapRegistry layout");
static_assert(offsetof(CIconicBitmapRegistry, m_hwndImmersiveNotify) == 0x70, "CIconicBitmapRegistry layout");
static_assert(sizeof(CIconicBitmapRegistry) == 0x78, "CIconicBitmapRegistry layout");

// PORT10: dwmredir's OS-dependent calls (docs/win10-plan.md, Phase 3). See Os.h.

#include <string.h>

#include "Globals.h"
#include "dwmredir.h"
#include "platform/Os.h"
#include "platform/Platform.h"

namespace
{
const size_t c_cbWin7Info = 12;
const size_t c_cbSharedInfo = 8;    // the flags and the NC rendering policy; Windows 7's Flip3D policy follows
const size_t c_cbInfo10240 = 40;

// Where a build's composition info says a window is cloaked (its flags: by its application, by the shell) and has its
// ACCENT_POLICY (16 bytes). Read on the builds they were read from only: Windows 7's flag word has other bits there (its
// session tapes), and another build's has not been looked at.
struct InfoLayout
{
    DWORD minBuild;
    DWORD maxBuild;
    DWORD dwCloakFlags;
    size_t cbAccentOffset;
};

const InfoLayout c_rgLayouts[] =
{
    { 10240, 10240, 0xC00, 8 },     // win32kfull 0x1C021EE80 (Os.h)
    { 19041, 19045, 0xC00, 8 },     // 19041 win32kfull 0x1C0032EAC (docs/win10-19041-plan.md §7 Q7)
};

typedef BOOL(WINAPI *PFN_GetDirtyRgnWin10)(HLSURF, unsigned __int64, HRGN *, HRGN *, HRGN *, HRGN *, POINTL *, int *,
                                           int *);
}

BOOL Os::GetWindowCompositionInfoWin7(HWND hwnd, void *pInfo, bool *pfCloaked, ACCENT_POLICY *pAccent)
{
    if (Platform::IsWin7())
        return GetWindowCompositionInfo(hwnd, pInfo);
    BYTE rgb[c_cbInfo10240];
    memcpy(rgb, pInfo, c_cbWin7Info);
    memset(rgb + c_cbWin7Info, 0, sizeof(rgb) - c_cbWin7Info);
    BOOL fOk = GetWindowCompositionInfo(hwnd, rgb);
    if (fOk)
    {
        // Until 2026-12-09 all 12 bytes came back, so a window with an accent when the DWM learned of it had its accent
        // state as Flip3D policy (the taskbar: 2, exclude above).
        memcpy(pInfo, rgb, c_cbSharedInfo);
        memset(static_cast<BYTE *>(pInfo) + c_cbSharedInfo, 0, c_cbWin7Info - c_cbSharedInfo);     // FLIP3D_POLICY_DEFAULT
        const DWORD build = Platform::GetOsBuild();
        for (const InfoLayout &layout : c_rgLayouts)
        {
            if (build < layout.minBuild || build > layout.maxBuild)
                continue;
            *pfCloaked = (*reinterpret_cast<const DWORD *>(rgb) & layout.dwCloakFlags) != 0;
            memcpy(pAccent, rgb + layout.cbAccentOffset, sizeof(*pAccent));
        }
    }
    return fOk;
}

BOOL Os::HLSurfGetDirtyRgn(HLSURF hSurface, unsigned __int64 token, HRGN *phrgnDirty, HRGN *phrgnVisible, int *pfFlag)
{
    if (Platform::IsWin7())
        return DwmHLSurfGetDirtyRgn(hSurface, token, phrgnDirty, phrgnVisible, pfFlag);
    PFN_GetDirtyRgnWin10 pfn = PLATFORM_CALL(DwmHLSurfGetDirtyRgnWin10, PFN_GetDirtyRgnWin10);
    if (!pfn)
    {
        Platform::SetMissingError();
        return FALSE;
    }
    return pfn(hSurface, token, phrgnDirty, phrgnVisible, nullptr, nullptr, nullptr, pfFlag, nullptr);
}

BOOL Os::ReadWindowRect(HWND hwnd, bool fClient, RECT *prc, UINT *pDpi)
{
    typedef HANDLE(WINAPI *PFN_SetThreadContext)(HANDLE context);
    typedef HANDLE(WINAPI *PFN_GetWindowContext)(HWND hwnd);
    typedef UINT(WINAPI *PFN_GetDpiForWindow)(HWND hwnd);
    PFN_SetThreadContext pfnSet = PLATFORM_CALL(SetThreadDpiAwarenessContext, PFN_SetThreadContext);
    PFN_GetWindowContext pfnGet = PLATFORM_CALL(GetWindowDpiAwarenessContext, PFN_GetWindowContext);
    PFN_GetDpiForWindow pfnDpi = PLATFORM_CALL(GetDpiForWindow, PFN_GetDpiForWindow);
    HANDLE context = pfnSet && pfnGet && pfnDpi ? pfnGet(hwnd) : nullptr;
    HANDLE previous = context ? pfnSet(context) : nullptr;
    *pDpi = previous ? pfnDpi(hwnd) : 0;

    BOOL fOk = TRUE;
    if (fClient)
    {
        GetClientRect(hwnd, prc);
        MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT *>(prc), 2);
    }
    else
    {
        fOk = GetWindowRect(hwnd, prc);
    }
    if (previous)
        pfnSet(previous);
    return fOk;
}

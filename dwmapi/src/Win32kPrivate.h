#pragma once

// docs/dwmapi.md section 6: the private user32 and gdi32 entry points (src/import/user32private.def, gdi32private.def).
// No SDK header declares them; the prototypes are win32k's NtUser*/NtGdi* side and user32's symbols. Each layer adds
// the ones it calls.

#include <windows.h>

// WINDOWCOMPOSITIONATTRIB values that DWMWA_To_WCS produces (docs/dwmapi.md section 8).
enum WINDOWCOMPOSITIONATTRIB : DWORD
{
    WCA_UNDEFINED = 0,
    WCA_NCRENDERING_ENABLED = 1,
    WCA_NCRENDERING_POLICY = 2,
    WCA_TRANSITIONS_FORCEDISABLED = 3,
    WCA_ALLOW_NCPAINT = 4,
    WCA_CAPTION_BUTTON_BOUNDS = 5,
    WCA_NONCLIENT_RTL_LAYOUT = 6,
    WCA_FORCE_ICONIC_REPRESENTATION = 7,
    WCA_FLIP3D_POLICY = 8,
    WCA_EXTENDED_FRAME_BOUNDS = 9,
    WCA_HAS_ICONIC_BITMAP = 10,
    WCA_THEME_ATTRIBUTES = 11,              // DWMWA 0x10000 (private)
    WCA_NCRENDERING_EXILED = 12,            // DWMWA 0x10001 (private; name guess)
    WCA_NCADORNMENTINFO = 13,               // DWMWA 0x10002 (private; name guess)
    WCA_EXCLUDED_FROM_LIVEPREVIEW = 14,     // DWMWA_EXCLUDED_FROM_PEEK
    WCA_VIDEO_OVERLAY_ACTIVE = 15,
    WCA_FORCE_ACTIVEWINDOW_APPEARANCE = 16,
    WCA_DISALLOW_PEEK = 17,                 // DWMWA_DISALLOW_PEEK
};

// What Get/SetWindowCompositionAttribute take (user32, win32k's NtUser{Get,Set}WindowCompositionAttribute).
struct WINDOWCOMPOSITIONATTRIBDATA
{
    WINDOWCOMPOSITIONATTRIB Attrib;     // +0x00
    PVOID pvData;                       // +0x08
    DWORD cbData;                       // +0x10
};
static_assert(sizeof(WINDOWCOMPOSITIONATTRIBDATA) == 0x18, "WINDOWCOMPOSITIONATTRIBDATA layout");

extern "C" {
// user32
BOOL WINAPI IsThreadDesktopComposited();
BOOL WINAPI GetWindowCompositionAttribute(HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA *pData);
BOOL WINAPI SetWindowCompositionAttribute(HWND hwnd, WINDOWCOMPOSITIONATTRIBDATA *pData);
BOOL WINAPI IsTopLevelWindow(HWND hwnd);
// gdi32: the display uniqueness value (DwmGetTransportAttributes' generation).
DWORD WINAPI GdiEntry13();

// Layer 7: Windows 7 only (none of these exists on Windows 10).
// user32 DwmGetDxSharedSurface: the window's DX redirection surface, through NtUserHwndQueryRedirectionInfo. Each
// out-pointer may be null.
BOOL WINAPI DwmGetDxSharedSurface(HWND hwnd, ULONGLONG *phSurface, ULONGLONG *pluidAdapter, DWORD *pdwFormat,
                                  DWORD *pdwFlags, ULONGLONG *pullUpdateId);
// user32 #1554: NtUserHwndSetRedirectionInfo(hwnd, 4, the rectangle or an empty one). The result is ignored. PORT10:
// defined by the import shim (src/platform/Imports.cpp), because 19041 has no such hint and another function at #1554.
BOOL WINAPI DwmHintDxUpdate(HWND hwnd, const RECT *prcDirty);
// user32 SfmDxBindSwapChain (NtUserSfmDxBindSwapChain): reads the 0x30-byte head of the binding and its cPairs pairs;
// writes the swap chain's handle on success.
BOOL WINAPI SfmDxBindSwapChain(HWND hwnd, const void *pBinding, ULONGLONG *phSwapChain);
// user32 SfmDxReleaseSwapChain (NtUserSfmDxReleaseSwapChain, which reads the handle through its first argument).
BOOL WINAPI SfmDxReleaseSwapChain(ULONGLONG *phSwapChain, void *pvReserved);
// gdi32 #1005: the id of the current composition, which names DwmComposedEvent_%x.
UINT WINAPI DwmQueryCompositionId();
}

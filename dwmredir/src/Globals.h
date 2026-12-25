#pragma once

// docs/Globals.md sections 6 and 7: the registry readers and the small free helpers that need no window.

#include <windows.h>
#include <dxgiformat.h>

#include "dwmredir.h"

extern HINSTANCE g_hInstance;   // 0x7FF7199C0A8

bool RegGetDword(HKEY const hKey, const WCHAR *const pszValue, DWORD *pData);
bool RegGetHKLMDword(const WCHAR *const pszSubKey, const WCHAR *const pszValue, DWORD *pData);
LONG DwmRegGetDword(HKEY hKey, const WCHAR *pszSubKey, const WCHAR *pszValue, DWORD *pData);
LONG DwmRegGetPreferenceDword(const WCHAR *pszValue, DWORD *pData);

HRESULT HrgnToRgnData(HRGN hrgn, RGNDATA **ppData);
BOOL HasAlphaChannel(DXGI_FORMAT format);

bool IsNCRenderingEnabled(HWND const hwnd);

// user32's private entry points.
extern "C"
{
    BOOL WINAPI GetWindowCompositionInfo(HWND hwnd, void *pInfo);
    BOOL WINAPI GetWindowCompositionAttribute(HWND hwnd, void *pData);
    int WINAPI GetWindowRgnEx(HWND hwnd, HRGN hrgn, UINT uFlags);
    BOOL WINAPI IsWindowInDestroy(HWND hwnd);
    HWND WINAPI GhostWindowFromHungWindow(HWND hwnd);
    BOOL WINAPI DwmGetDxRgn(HWND hwnd, UINT uFlags, HRGN *phrgn);
    // gdi32's, by ordinal.
    BOOL WINAPI DwmHLSurfGetDirtyRgn(HLSURF hSurface, unsigned __int64 token, HRGN *phrgnDirty, HRGN *phrgnVisible, int *pfUnused);
    BOOL WINAPI DwmHLsurfSetPresentFlags(HLSURF hSurface, UINT flags);
}

#pragma once

// Fakes for user32's private exports udwm imports (src/import/user32private.def), which the host's user32.dll
// lacks. The window-region and input-transform calls are runtime bindings (src/platform/Bindings.inl): a test binds
// SetWindowRgnEx or UpdateWindowTransform into its slot.

#include <windows.h>

struct FakeUser32
{
    static void Reset();
    static BOOL WINAPI SetWindowRgnEx(HWND hwnd, HRGN hrgn, BOOL fRedraw);
    static BOOL WINAPI UpdateWindowTransform(HWND hwnd, const void *pMatrix, BOOL fRoot);

    static UINT s_cSetWindowRgn;
    static HWND s_hwndRegion;
    static bool s_fRegionNull;
    static RECT s_rcRegion;             // the region's bounding box
    static UINT s_cUpdateTransform;
    static float s_rgTransform[16];
    static RECT s_rcMinimize;           // what GetWindowMinimizeRect returns (empty: no taskbar button)
};

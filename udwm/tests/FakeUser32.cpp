#include "FakeUser32.h"
#include <string.h>

UINT FakeUser32::s_cSetWindowRgn;
HWND FakeUser32::s_hwndRegion;
bool FakeUser32::s_fRegionNull;
RECT FakeUser32::s_rcRegion;
UINT FakeUser32::s_cUpdateTransform;
float FakeUser32::s_rgTransform[16];
RECT FakeUser32::s_rcMinimize;

void FakeUser32::Reset()
{
    s_cSetWindowRgn = 0;
    s_hwndRegion = nullptr;
    s_fRegionNull = false;
    memset(&s_rcRegion, 0, sizeof(s_rcRegion));
    s_cUpdateTransform = 0;
    memset(s_rgTransform, 0, sizeof(s_rgTransform));
    memset(&s_rcMinimize, 0, sizeof(s_rcMinimize));
}

// SetWindowRgnEx: records the call and takes the region, as user32 does on success.
BOOL WINAPI FakeUser32::SetWindowRgnEx(HWND hwnd, HRGN hrgn, BOOL)
{
    s_cSetWindowRgn++;
    s_hwndRegion = hwnd;
    s_fRegionNull = hrgn == nullptr;
    memset(&s_rcRegion, 0, sizeof(s_rcRegion));
    if (hrgn)
    {
        GetRgnBox(hrgn, &s_rcRegion);
        DeleteObject(hrgn);
    }
    return TRUE;
}

// UpdateWindowTransform: records the matrix (16 floats).
BOOL WINAPI FakeUser32::UpdateWindowTransform(HWND, const void *pMatrix, BOOL)
{
    s_cUpdateTransform++;
    memcpy(s_rgTransform, pMatrix, sizeof(s_rgTransform));
    return TRUE;
}

extern "C" {

// PaintMonitor: leaves the bitmap black.
BOOL WINAPI PaintMonitor(HMONITOR, HDC, const RECT *)
{
    return TRUE;
}

// GetWindowMinimizeRect: the configured taskbar button.
BOOL WINAPI GetWindowMinimizeRect(HWND, RECT *prc)
{
    *prc = FakeUser32::s_rcMinimize;
    return !IsRectEmpty(prc);
}

// GetWindowRgnEx: no window has a region.
int WINAPI GetWindowRgnEx(HWND, HRGN, UINT)
{
    return ERROR;
}

}

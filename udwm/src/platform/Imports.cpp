// PORT10: import shims (docs/win10-19041-plan.md, P1). They define symbols of the original's imports that later builds
// lack or no longer use, so callers link against them here instead of src/import/user32private.def's library.
//
// user32 UpdateWindowTransform tells win32k how the DWM scales a window, so that win32k maps its input (Windows 7 sends
// one for the windows it scales for DPI virtualization). 19041's user32 and win32k have no such call, and 19041's udwm
// sets no input transform at all: the DWM still scales such windows, but the kernel maps their input itself (win32kfull
// UpdateTopLevelWindowDPITransform 0x1C00C7510; docs/dpi-plan.md §2.2). On the builds without the binding
// there is nothing to tell, and the window is done with it as after a call.
//
// user32 SetWindowRgnEx sets tagWND::hrgnNewFrame on Windows 7 through 15062 (CTopLevelWindow::UpdateWindowRegion).
// From build 15063 on we use win32kbase's native MIT hit-test callback instead (platform/MitHitTest.cpp); 19041
// removed hrgnNewFrame so SetWindowRgnEx(..., TRUE) would fall through to xxxSetWindowRgn and corrupt hrgnClip.

#include <windows.h>

#include "platform/Platform.h"

namespace
{
typedef BOOL(WINAPI *PFN_UpdateWindowTransform)(HWND hwnd, const void *pMatrix, BOOL fRoot);
typedef BOOL(WINAPI *PFN_SetWindowRgnEx)(HWND hwnd, HRGN hrgn, BOOL fRedraw);
}

extern "C" BOOL WINAPI UpdateWindowTransform(HWND hwnd, const void *pMatrix, BOOL fRoot)
{
    if (!Platform::IsBindingForBuild(Platform::Bind_UpdateWindowTransform))
        return TRUE;
    PFN_UpdateWindowTransform pfn = PLATFORM_CALL(UpdateWindowTransform, PFN_UpdateWindowTransform);
    if (!pfn)
    {
        Platform::SetMissingError();
        return FALSE;
    }
    return pfn(hwnd, pMatrix, fRoot);
}

extern "C" BOOL WINAPI SetWindowRgnEx(HWND hwnd, HRGN hrgn, BOOL fRedraw)
{
    if (!Platform::IsBindingForBuild(Platform::Bind_SetWindowRgnEx))
        return FALSE;
    PFN_SetWindowRgnEx pfn = PLATFORM_CALL(SetWindowRgnEx, PFN_SetWindowRgnEx);
    if (!pfn)
    {
        Platform::SetMissingError();
        return FALSE;
    }
    return pfn(hwnd, hrgn, fRedraw);
}

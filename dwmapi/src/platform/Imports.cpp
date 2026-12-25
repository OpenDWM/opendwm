// PORT10: the import shim (docs/win10-plan.md, Phase 2). It defines the symbols of the
// original's imports that a later build lacks (src/Win32kPrivate.h), so the functions call them unchanged and the
// linker takes them from here instead of from src/import's libraries.
//
// On Windows 7 each one calls the original's function, bound at runtime (Bindings.inl). On 10240 the DX redirection
// of swap chains is off, as in dwmcore: no swap chain binds (FALSE, ERROR_NOT_SUPPORTED, which
// DwmpDxBindSwapChain returns as HRESULT_FROM_WIN32), so none is released. Listed in docs/win10-plan.md section 6.
// The DX update hint (user32 #1554) is sent on Windows 7 and 10240; 19041's user32 has another function at #1554 and
// no hint at all (docs/win10-19041-plan.md §7 Q7), so there it is not sent, which its callers ignore.

#include "Win32kPrivate.h"
#include "platform/Platform.h"

namespace
{
typedef BOOL(WINAPI *PFN_SfmDxBindSwapChain)(HWND, const void *, ULONGLONG *);
typedef BOOL(WINAPI *PFN_SfmDxReleaseSwapChain)(ULONGLONG *, void *);
typedef BOOL(WINAPI *PFN_DwmHintDxUpdate)(HWND, const RECT *);

BOOL MissingBool()
{
    Platform::SetMissingError();
    return FALSE;
}

BOOL NotRedirected()
{
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}
}

extern "C" {

BOOL WINAPI SfmDxBindSwapChain(HWND hwnd, const void *pBinding, ULONGLONG *phSwapChain)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxBindSwapChain pfn = PLATFORM_CALL(SfmDxBindSwapChain, PFN_SfmDxBindSwapChain);
        return pfn ? pfn(hwnd, pBinding, phSwapChain) : MissingBool();
    }
    return NotRedirected();
}

BOOL WINAPI SfmDxReleaseSwapChain(ULONGLONG *phSwapChain, void *pvReserved)
{
    if (Platform::IsWin7())
    {
        PFN_SfmDxReleaseSwapChain pfn = PLATFORM_CALL(SfmDxReleaseSwapChain, PFN_SfmDxReleaseSwapChain);
        return pfn ? pfn(phSwapChain, pvReserved) : MissingBool();
    }
    return NotRedirected();
}

BOOL WINAPI DwmHintDxUpdate(HWND hwnd, const RECT *prcDirty)
{
    if (Platform::IsBindingForBuild(Platform::Bind_DwmHintDxUpdate))
    {
        PFN_DwmHintDxUpdate pfn = PLATFORM_CALL(DwmHintDxUpdate, PFN_DwmHintDxUpdate);
        return pfn ? pfn(hwnd, prcDirty) : MissingBool();
    }
    return NotRedirected();
}
}

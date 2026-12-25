// Each build's remote display facts (Remote.h).

#include "platform/Remote.h"

#include "platform/Platform.h"

#include <string.h>

namespace
{
typedef HDC(WINAPI *PFN_CreateDCExW)(LPCWSTR pszDriver, LPCWSTR pszDevice, LPCWSTR pszPort, const DEVMODEW *pdm,
                                     DWORD dwFlags);
typedef BOOL(WINAPI *PFN_DwmCreatedBitmapRemotingOutput)();

// The builds whose RDPUDD and gdi32 were audited for the escapes and the two gdi32 functions (Bindings.inl's ranges).
// 19041's rdsdwmdr sends 10240's payloads and opens its DC as 10240's does (../../docs/rdp-plan.md step 7).
struct BuildRange
{
    DWORD minBuild;
    DWORD maxBuild;
};
const BuildRange c_rgFrameEscapes[] = {
    {Platform::c_build10240, Platform::c_build10240},
    {Platform::c_build19041, Platform::c_build19045},
};
}

bool Platform::HasFrameEscapes()
{
    DWORD build = GetOsBuild();
    for (const BuildRange &range : c_rgFrameEscapes)
    {
        if (build >= range.minBuild && build <= range.maxBuild)
            return true;
    }
    return false;
}

HDC Platform::CreateRemoteDisplayDC(PCWSTR pszDevice)
{
    if (HasFrameEscapes())
    {
        PFN_CreateDCExW pfn = PLATFORM_CALL(CreateDCExW, PFN_CreateDCExW);
        if (!pfn)
        {
            SetMissingError();
            return nullptr;
        }
        return pfn(L"DISPLAY", pszDevice, nullptr, nullptr, 1);
    }
    // Windows 7 (../docs/rdp-plan.md step 6): CreateDCW on a display device is the desktop window's DC (gdi32's
    // bCreateDCW sets bDisplay for any \\.\DISPLAY name; win32k's hdcOpenDCW then answers a direct DC with
    // UserGetMonitorDC: GetDCEx of the desktop window), and the DWM redirects that window, so drawing there is composed
    // and never reaches the display driver. An information context of the device takes hdcOpenDCW's other branch, a
    // direct DC on the device itself (GreCreateDisplayDC(hdev, DCTYPE_DIRECT, 0) whatever the type asked for), which
    // is what 10240's CreateDCExW flag asks for; blits into it reach RDPDD and the client while the session is composed
    // (VM, 2026-11-28).
    if (IsWin7())
        return CreateICW(pszDevice, pszDevice, nullptr, nullptr);
    return CreateDCW(pszDevice, pszDevice, nullptr, nullptr);
}

bool Platform::ShowsComposedDesktop()
{
    if (!IsWin7())
        return true;
    // A user's process cannot open the secure desktop: that is "another desktop" too.
    HDESK hdeskInput = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!hdeskInput)
        return false;
    WCHAR szInput[64];
    WCHAR szOwn[64];
    DWORD cb;
    bool fSame = GetUserObjectInformationW(hdeskInput, UOI_NAME, szInput, sizeof(szInput), &cb) &&
                 GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, szOwn, sizeof(szOwn),
                                           &cb) &&
                 _wcsicmp(szInput, szOwn) == 0;
    CloseDesktop(hdeskInput);
    return fSame;
}

void Platform::NotifyRemotingOutputCreated()
{
    if (!HasFrameEscapes())
        return;
    if (PFN_DwmCreatedBitmapRemotingOutput pfn =
            PLATFORM_CALL(DwmCreatedBitmapRemotingOutput, PFN_DwmCreatedBitmapRemotingOutput))
        pfn();
}

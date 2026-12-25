// The remote display driver of each build (RemoteDisplay.h).

#include "platform/RemoteDisplay.h"

#include "platform/Platform.h"

#include <string.h>

namespace
{
struct RemoteDriver
{
    DWORD minBuild;
    DWORD maxBuild;
    PCWSTR pszDeviceString;
};

// From step 1 of ../../docs/rdp-plan.md: EnumDisplayDevicesW in a remote session of each build. Windows 7 lists
// "RDPDD Chained DD" in every session as a mirror device too (\\.\DISPLAYV1, never attached); only the attached,
// non-mirror one is the session's display, which callers check. 19041-19045 give a session RDPUDD only when the policy
// fEnableWddmDriver is 0; by default they give it the WDDM remote display ("Microsoft Remote Display Adapter",
// RdpIdd), which is not ours to compose for (rdp-plan.md D6, step 7).
const RemoteDriver c_rgDrivers[] = {
    {Platform::c_buildWin7Rtm, Platform::c_buildWin7Sp1, L"RDPDD Chained DD"},
    {Platform::c_build10240, Platform::c_build10240, L"RDPUDD Chained DD"},
    {Platform::c_build19041, Platform::c_build19045, L"RDPUDD Chained DD"},
};
}

bool Platform::IsRemoteDisplayDriver(PCWSTR pszDeviceString)
{
    DWORD build = GetOsBuild();
    for (const RemoteDriver &driver : c_rgDrivers)
    {
        if (build >= driver.minBuild && build <= driver.maxBuild && wcscmp(pszDeviceString, driver.pszDeviceString) == 0)
            return true;
    }
    return false;
}

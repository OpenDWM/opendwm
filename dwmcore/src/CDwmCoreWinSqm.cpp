// docs/CDwmCoreWinSqm.md.

#include "CDwmCoreWinSqm.h"
#include "CDisplayRegKey.h"
#include "NtDll.h"
#include <strsafe.h>

// The datapoint and its one string entry (the SQM session is the process's default one).
static const DWORD c_datapointDisplayDriver = 0xD07;

struct SqmStreamEntry
{
    DWORD type;             // 2: a string
    const WCHAR *pszValue;
};

// 0x7FF4E1545C0 CDwmCoreWinSqm::RecordDisplayDriverName
// The active, not mirroring, displays: the adapter's name followed by its driver version.
void CDwmCoreWinSqm::RecordDisplayDriverName()
{
    static const WCHAR c_szMachine[] = L"\\Registry\\Machine\\";
    const size_t cchMachine = ARRAYSIZE(c_szMachine) - 1;

    DISPLAY_DEVICEW device = {};
    device.cb = sizeof(device);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, EDD_GET_DEVICE_INTERFACE_NAME); i++)
    {
        if ((device.StateFlags & DISPLAY_DEVICE_ACTIVE) && !(device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER))
        {
            WCHAR szName[260];
            WCHAR szKey[260];
            WCHAR szVersion[260];
            StringCchCopyW(szName, ARRAYSIZE(szName), device.DeviceString);
            StringCchCopyW(szKey, ARRAYSIZE(szKey), device.DeviceKey);
            memmove(szKey, szKey + cchMachine, (wcslen(szKey + cchMachine) + 1) * sizeof(WCHAR));

            CDisplayRegKey key(szKey);
            if (key.ReadString(L"DriverVersion", sizeof(szVersion), szVersion) &&
                FAILED(StringCchCatW(szName, ARRAYSIZE(szName), szVersion)))
            {
                continue;
            }
            SqmStreamEntry entry = {2, szName[0] ? szName : L"(null)"};
            WinSqmAddToStream(nullptr, c_datapointDisplayDriver, 1, &entry);
        }
        device.cb = sizeof(device);
    }
}

static bool s_fOptedIn;         // 0x7FF4E195354
static bool s_fOptedInKnown;    // 0x7FF4E195355

// 0x7FF4E16C440 WinSqmIsOptedIn_CachedInDwm
bool WinSqmIsOptedIn_CachedInDwm()
{
    if (!s_fOptedInKnown)
    {
        BOOL fOptedIn = WinSqmIsOptedIn();
        s_fOptedInKnown = true;
        s_fOptedIn = fOptedIn != FALSE;
    }
    return s_fOptedIn;
}

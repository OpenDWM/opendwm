#pragma once

// The structures dwm.exe passes to the exports. Copied from ../dwm/src/CRedirectionInfo.h, as far as this module reads them.

#include <windows.h>

struct HMIL_CONNECTION__;
struct HMIL_CONNECTIONMANAGER__;
struct MIL_CHANNEL__;

struct StartupInfo
{
    DWORD dwPreferences;                    // +0x00
    DWORD dwPolicies;                       // +0x04
    int dpiX;                               // +0x08
    int dpiY;                               // +0x0C
    BYTE bReserved10;                       // +0x10 0 (Windows 7: fRemoting, the TS transport; ../docs/rdp-plan.md D8)
    DWORD dwTransport;                      // +0x14
};
static_assert(sizeof(StartupInfo) == 0x18, "the part of StartupInfo read here");

// DwmInitializeTransport fills in the two handles. dwm.exe's has more after these.
struct CompositionInfo
{
    HMIL_CONNECTIONMANAGER__ *hConnectionManager;   // +0x00
    HMIL_CONNECTION__ *hConnection;                 // +0x08
    MIL_CHANNEL__ *pChannel;                        // +0x10
    HANDLE hSessionEvent;                           // +0x18 the partition manager's event
};

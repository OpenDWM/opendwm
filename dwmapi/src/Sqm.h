#pragma once

// docs/Globals.md section 6: SQM.

#include <windows.h>

// What WinSqmAddToStream takes.
struct SQM_STREAM_ENTRY
{
    DWORD dwType;               // 1 number, 2 string
    union
    {
        const WCHAR *pszValue;
        DWORD dwValue;
    };
};
static_assert(sizeof(SQM_STREAM_ENTRY) == 0x10, "SQM_STREAM_ENTRY layout");

extern "C" BOOL NTAPI WinSqmIsOptedIn();
extern "C" void NTAPI WinSqmAddToStream(void *hSession, DWORD dwDataPointId, DWORD cEntries,
                                        const SQM_STREAM_ENTRY *pEntries);

bool WinSqmIsOptedIn_CachedInDwm();
void SQMAppDisablingComposition(UINT uCompositionAction);

// Why DwmpDxGetWindowSharedSurface asked the DWM instead of sharing locally (values from the code, names guess).
enum VistaBltReason
{
    VistaBltSharedOnly = 0,         // flag 8 without 0x10
    VistaBltNotRequested = 1,       // neither flag
    VistaBltBothFlags = 2,          // 0x10 and 8
    VistaBltFormat = 3,             // a format the DWM cannot share (2, 10, 11, 24)
    VistaBltNoSurface = 4,          // DwmGetDxSharedSurface failed
    VistaBltNotShareable = 5,       // win32k marks the surface not shareable
    VistaBltOtherAdapter = 6,       // the surface is on another adapter
    VistaBltSameAdapter = 7,        // none of the above (presents to the window are queued)
};

extern bool g_rgfVistaBltReported[8];       // 0x7FF70F711D8, under CDwmHwndData::s_cs

void SqmVistaBlt(VistaBltReason reason);

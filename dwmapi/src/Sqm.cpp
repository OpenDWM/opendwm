// docs/Globals.md section 6: SQM.

#include "Sqm.h"

#include <string.h>
#include <wchar.h>

#include "CDwmHwndData.h"
#include "Instrumentation.h"

bool g_rgfVistaBltReported[8];

namespace
{
    bool s_fSqmOptedIn;         // 0x7FF70F711E6
    bool s_fSqmOptInCached;     // 0x7FF70F711E7
}

// 0x7FF70F6A310 WinSqmIsOptedIn_CachedInDwm
// ntdll's WinSqmIsOptedIn, asked once per process.
bool WinSqmIsOptedIn_CachedInDwm()
{
    if (s_fSqmOptInCached)
        return s_fSqmOptedIn;

    BOOL fOptedIn = WinSqmIsOptedIn();
    s_fSqmOptInCached = true;
    s_fSqmOptedIn = fOptedIn != FALSE;
    return s_fSqmOptedIn;
}

// 0x7FF70F67410 SQMAppDisablingComposition
// From DwmEnableComposition: data point 3336 (action 0, composition off) or 3337 (action 2), nothing for other actions.
// Three strings: the executable's file name (at most 63 characters: a longer one is a strsafe truncation, captured at
// line 0xE5, and nothing is sent), then two that are always empty and go out as "(null)".
void SQMAppDisablingComposition(UINT uCompositionAction)
{
    WCHAR szPath[MAX_PATH] = {};
    WCHAR szName[64] = {};
    WCHAR szSecond[64] = {};
    WCHAR szThird[64] = {};

    if (!GetModuleHandleW(nullptr) || !GetModuleFileNameW(nullptr, szPath, MAX_PATH))
        return;

    const WCHAR *pszName = wcsrchr(szPath, L'\\');
    pszName = pszName ? pszName + 1 : szPath;

    // StringCchCopyW(szName, 64, pszName), inlined in the original.
    WCHAR *pchDest = szName;
    const WCHAR *pchSrc = pszName;
    while (pchDest < szName + ARRAYSIZE(szName) - 1 && *pchSrc)
        *pchDest++ = *pchSrc++;
    *pchDest = 0;
    if (*pchSrc)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), 0xE5);
        return;
    }

    SQM_STREAM_ENTRY rgEntries[3] = {};
    rgEntries[0].dwType = 2;
    rgEntries[0].pszValue = szName[0] ? szName : L"(null)";
    rgEntries[1].dwType = 2;
    rgEntries[1].pszValue = szSecond[0] ? szSecond : L"(null)";
    rgEntries[2].dwType = 2;
    rgEntries[2].pszValue = szThird[0] ? szThird : L"(null)";

    DWORD dwDataPointId;
    if (uCompositionAction == 2)
        dwDataPointId = 3337;
    else if (uCompositionAction == 0)
        dwDataPointId = 3336;
    else
        return;
    WinSqmAddToStream(nullptr, dwDataPointId, ARRAYSIZE(rgEntries), rgEntries);
}

// 0x7FF70F67740 SqmVistaBlt
// From DwmpDxGetWindowSharedSurface, once per reason per process (under CDwmHwndData::s_cs; the reason is marked even
// when nothing could be sent): data point 12878 with the executable's file name, "(null)" and the reason. The name is
// empty when GetModuleFileNameW truncated the path (the last error is read even after a success), and a name of 64
// characters or more is truncated to 63, captured (line 0x7F), and sent.
void SqmVistaBlt(VistaBltReason reason)
{
    // The flag through a pointer: an indexed write would make /GS add a range check, which msvcrt.dll cannot report.
    bool *pfReported = g_rgfVistaBltReported + reason;
    EnterCriticalSection(CDwmHwndData::s_cs);
    if (!*pfReported)
    {
        WCHAR szPath[MAX_PATH];
        memset(szPath, 0, sizeof(szPath));
        if (GetModuleFileNameW(nullptr, szPath, MAX_PATH))
        {
            WCHAR szName[64];
            memset(szName, 0, sizeof(szName));
            const WCHAR *pszName = L"";
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER)
            {
                const WCHAR *pszSlash = wcsrchr(szPath, L'\\');
                pszName = pszSlash ? pszSlash + 1 : szPath;
            }

            // StringCchCopyW(szName, 64, pszName), inlined in the original.
            WCHAR *pchDest = szName;
            const WCHAR *pchSrc = pszName;
            while (pchDest < szName + ARRAYSIZE(szName) - 1 && *pchSrc)
                *pchDest++ = *pchSrc++;
            *pchDest = 0;
            if (*pchSrc)
                DoStackCapture(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER), 0x7F);

            SQM_STREAM_ENTRY rgEntries[3] = {};
            rgEntries[0].dwType = 2;
            rgEntries[0].pszValue = szName[0] ? szName : L"(null)";
            rgEntries[1].dwType = 2;
            rgEntries[1].pszValue = L"(null)";
            rgEntries[2].dwType = 1;
            rgEntries[2].dwValue = (DWORD)reason;
            WinSqmAddToStream(nullptr, 12878, ARRAYSIZE(rgEntries), rgEntries);
        }
    }
    *pfReported = true;
    LeaveCriticalSection(CDwmHwndData::s_cs);
}

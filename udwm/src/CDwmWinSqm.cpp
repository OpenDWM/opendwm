#include "CDwmWinSqm.h"
#include "CDesktopManager.h"
#include "CWindowData.h"

#include <strsafe.h>

// 0x7FF72FE9140 g_DwmWinSqmInstance
// 0x7FF72FBA3FC _dynamic_initializer_for__g_DwmWinSqmInstance__ (zeroes the rings; static storage already is)
CDwmWinSqm g_DwmWinSqmInstance;

// 0x7FF72FAB018 CDwmWinSqm::TestCounter
bool CDwmWinSqm::TestCounter()
{
    if (++m_cEvents == 50)
    {
        m_cEvents = 0;
        return true;
    }
    return false;
}

// 0x7FF72FAB038 CDwmWinSqm::AdjustTimeScaledCount
// Integrates the window and minimized counts over time. The products are 32-bit, as in the original.
void CDwmWinSqm::AdjustTimeScaledCount()
{
    DWORD dwNow = GetTickCount();
    DWORD dwPrev;
    if (m_dwLastRecordTick)
    {
        dwPrev = m_dwLastSampleTick;
    }
    else
    {
        m_dwLastRecordTick = dwNow;
        dwPrev = dwNow;
    }
    DWORD dt = GetTickCountDifference(dwNow, dwPrev);
    m_dwLastSampleTick = dwNow;
    m_accMinimized += (double)(DWORD)(dt * m_cMinimized);
    m_accWindows += (double)(DWORD)(dt * m_cWindows);
}

// 0x7FF72FAB0C8 CDwmWinSqm::GetTickCountDifference
DWORD CDwmWinSqm::GetTickCountDifference(DWORD dwNow, DWORD dwPrev)
{
    // BUG FIX (udwm.md §16.9): the original returns dwNow - dwPrev - 1 when the tick count wrapped; the modular
    // difference is right in both cases.
    return dwNow - dwPrev;
}

// 0x7FF72FB1420 CDwmWinSqm::IsTopLevelAppWindow
bool CDwmWinSqm::IsTopLevelAppWindow(CWindowData *pWindowData)
{
    if (!pWindowData->m_hwnd || pWindowData->m_hwnd == GetDesktopWindow())
        return false;
    bool fAppWindow = (pWindowData->m_dwExStyle & WS_EX_APPWINDOW) != 0;
    if (!fAppWindow && (pWindowData->m_dwExStyle & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)))
        return false;
    if (!pWindowData->m_pTopLevel || !pWindowData->m_hSprite || !(pWindowData->m_dwStyle & WS_VISIBLE))
        return false;
    return fAppWindow || !pWindowData->m_pOwner;
}

// Part of 0x7FF72FB2320 CDwmWinSqm::WindowCreated (inlined twice): adds a name not yet in the ring and records it.
void CDwmWinSqm::InsertAppName(AppNameRing *pRing, WCHAR *pszName, DWORD dwDatapointId)
{
    DWORD cNames = pRing->fWrapped ? 10 : pRing->iNext;
    for (DWORD i = 0; i < cNames; i++)
    {
        if (!lstrcmpW(pRing->names[i], pszName))
            return;
    }
    StringCchCopyW(pRing->names[pRing->iNext], ARRAYSIZE(pRing->names[0]), pszName);
    if (pRing->iNext >= 9)
    {
        pRing->iNext = 0;
        pRing->fWrapped = 1;
    }
    else
    {
        pRing->iNext++;
    }
    RecordAppName(pszName, dwDatapointId);
}

// 0x7FF72FB2320 CDwmWinSqm::WindowCreated
void CDwmWinSqm::WindowCreated(CWindowData *pWindowData)
{
    WCHAR szName[64] = {};
    WCHAR szExe[261] = {};
    AdjustTimeScaledCount();
    m_cWindows++;
    if (pWindowData->m_dwStyle & WS_MINIMIZE)
        m_cMinimized++;
    if (SUCCEEDED(GetAppName(pWindowData, szName, ARRAYSIZE(szName), szExe, ARRAYSIZE(szExe))))
    {
        CDesktopManager *pDM = CDesktopManager::s_pDesktopManagerInstance;
        if (pWindowData->m_flags0 & WD0_DPIAWARE)
        {
            InsertAppName(&m_appsDpiAware, szName, 3338);
        }
        else if ((pDM->m_dpiX > 120 || pDM->m_dpiY > 120) && (pDM->m_startupFlags0 & DWM_PREF_USE_DPI_SCALING)
                 && (pDM->m_dpiScaleX != 1.0 || pDM->m_dpiScaleY != 1.0))
        {
            InsertAppName(&m_appsDpiScaled, szName, 3346);
            WinSqmIncrementDWORD(nullptr, 3347, 1);
        }
    }
    if (TestCounter())
        RecordMinimizedWndRatio();
}

// 0x7FF72FB24E0 CDwmWinSqm::GetAppName
// The executable's file name, truncated to cchName - 1 characters (ERROR_INSUFFICIENT_BUFFER).
HRESULT CDwmWinSqm::GetAppName(CWindowData *pWindowData, WCHAR *pszName, size_t cchName, WCHAR *pszExe,
                               size_t cchExe)
{
    HRESULT hr = E_FAIL;
    DWORD dwProcessId = 0;
    GetWindowThreadProcessId(pWindowData->m_hwnd, &dwProcessId);
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwProcessId);
    if (!hProcess)
        return hr;
    DWORD cch = (DWORD)cchExe - 1;
    if (QueryFullProcessImageNameW(hProcess, 0, pszExe, &cch))
    {
        if (cch < cchExe)
            pszExe[cch] = 0;
        WCHAR *pszSlash = wcsrchr(pszExe, L'\\');
        if (pszSlash && (size_t)(pszSlash - pszExe) < cchExe - 2)
        {
            hr = StringCchCopyW(pszName, cchName, pszSlash + 1);    // STRSAFE_E_INSUFFICIENT_BUFFER = 0x8007007A
        }
    }
    CloseHandle(hProcess);
    return hr;
}

// 0x7FF72FB3E30 CDwmWinSqm::RecordAppName
// Entries 1 and 2 are always "(null)": the original never fills their buffers.
void CDwmWinSqm::RecordAppName(WCHAR *pszName, DWORD dwDatapointId)
{
    static const WCHAR c_szNull[] = L"(null)";
    SQM_STREAM_ENTRY entries[3] = {};
    entries[0].dwType = 2;
    entries[0].pszValue = (pszName && *pszName) ? pszName : c_szNull;
    entries[1].dwType = 2;
    entries[1].pszValue = c_szNull;
    entries[2].dwType = 2;
    entries[2].pszValue = c_szNull;
    WinSqmAddToStream(nullptr, dwDatapointId, 3, entries);
}

// 0x7FF72FBBCEC CDwmWinSqm::WindowDestroyed
void CDwmWinSqm::WindowDestroyed(CWindowData *pWindowData)
{
    AdjustTimeScaledCount();
    m_cWindows--;
    if (pWindowData->m_dwStyle & WS_MINIMIZE)
        m_cMinimized--;
    if (TestCounter())
        RecordMinimizedWndRatio();
}

// 0x7FF72FBF688 CDwmWinSqm::WindowMinimized
void CDwmWinSqm::WindowMinimized()
{
    AdjustTimeScaledCount();
    m_cMinimized++;
    if (TestCounter())
        RecordMinimizedWndRatio();
}

// 0x7FF72FBF784 CDwmWinSqm::MinimizedWindowRestored
void CDwmWinSqm::MinimizedWindowRestored()
{
    AdjustTimeScaledCount();
    m_cMinimized--;
    if (TestCounter())
        RecordMinimizedWndRatio();
}

// 0x7FF72FC4110 CDwmWinSqm::RecordMinimizedWndRatio
// Stream 3332: the time-averaged minimized and total window counts since the last record, rounded.
void CDwmWinSqm::RecordMinimizedWndRatio()
{
    DWORD dwNow = GetTickCount();
    DWORD dt = GetTickCountDifference(dwNow, m_dwLastRecordTick);
    if (dt)
    {
        SQM_STREAM_ENTRY entries[2] = {};
        entries[0].dwType = 1;
        entries[0].dwValue = (DWORD)(INT64)((float)(m_accMinimized / (double)dt) + 0.5f);
        entries[1].dwType = 1;
        entries[1].dwValue = (DWORD)(INT64)((float)(m_accWindows / (double)dt) + 0.5f);
        WinSqmAddToStream(nullptr, 3332, 2, entries);
    }
    m_dwLastRecordTick = dwNow;
    m_accMinimized = 0.0;
    m_accWindows = 0.0;
}

// 0x7FF72FDC954 CDwmWinSqm::Flip3dInvoked
void CDwmWinSqm::Flip3dInvoked()
{
    WinSqmIncrementDWORD(nullptr, 5642, 1);
}

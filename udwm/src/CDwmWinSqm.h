#pragma once

#include "udwm.h"

class CWindowData;

// ntdll's WinSqm stream entry: type 1 = DWORD, 2 = string.
struct SQM_STREAM_ENTRY
{
    DWORD dwType;
    union
    {
        DWORD dwValue;
        LPCWSTR pszValue;
    };
};
static_assert(sizeof(SQM_STREAM_ENTRY) == 0x10, "SQM_STREAM_ENTRY layout");

extern "C" void NTAPI WinSqmAddToStream(HANDLE hSession, DWORD dwDatapointId, DWORD cEntries,
                                        SQM_STREAM_ENTRY *pEntries);
extern "C" void NTAPI WinSqmIncrementDWORD(HANDLE hSession, DWORD dwDatapointId, DWORD dwIncrement);

// docs/CDwmWinSqm.md: Windows SQM (customer experience) telemetry. A singleton (g_DwmWinSqmInstance); the
// callers check WinSqmIsOptedIn_CachedInDwm first.
class CDwmWinSqm
{
public:
    bool IsTopLevelAppWindow(CWindowData *pWindowData);
    void WindowCreated(CWindowData *pWindowData);
    void WindowDestroyed(CWindowData *pWindowData);
    void WindowMinimized();
    void MinimizedWindowRestored();
    HRESULT GetAppName(CWindowData *pWindowData, WCHAR *pszName, size_t cchName, WCHAR *pszExe, size_t cchExe);
    void RecordAppName(WCHAR *pszName, DWORD dwDatapointId);
    void RecordMinimizedWndRatio();
    void Flip3dInvoked();

    // Rings of the last 10 distinct application names (63 characters each).
    struct AppNameRing
    {
        WCHAR names[10][64];
        BYTE fWrapped;
        DWORD iNext;
    };

private:
    bool TestCounter();
    void AdjustTimeScaledCount();
    DWORD GetTickCountDifference(DWORD dwNow, DWORD dwPrev);
    void InsertAppName(AppNameRing *pRing, WCHAR *pszName, DWORD dwDatapointId);

public:
    AppNameRing m_appsDpiAware;                 // +0x000 DPI-aware windows (WD0_DPIAWARE, event 3338)
    AppNameRing m_appsDpiScaled;                // +0x508 DPI-scaled windows above 120 DPI (event 3346)
    DWORD m_cMinimized;                         // +0xA10
    DWORD m_cWindows;                           // +0xA14
    DWORD m_cEvents;                            // +0xA18 a ratio record every 50 events
    DWORD m_dwLastRecordTick;                   // +0xA1C 0 = no sample yet
    DWORD m_dwLastSampleTick;                   // +0xA20
    double m_accMinimized;                      // +0xA28 sum of dt * m_cMinimized since the last record
    double m_accWindows;                        // +0xA30 sum of dt * m_cWindows
};
static_assert(offsetof(CDwmWinSqm, m_appsDpiScaled) == 0x508, "CDwmWinSqm layout");
static_assert(offsetof(CDwmWinSqm, m_cMinimized) == 0xA10, "CDwmWinSqm layout");
static_assert(offsetof(CDwmWinSqm, m_cWindows) == 0xA14, "CDwmWinSqm layout");
static_assert(offsetof(CDwmWinSqm, m_dwLastSampleTick) == 0xA20, "CDwmWinSqm layout");
static_assert(offsetof(CDwmWinSqm, m_accMinimized) == 0xA28, "CDwmWinSqm layout");
static_assert(sizeof(CDwmWinSqm) == 0xA38, "CDwmWinSqm layout");

// 0x7FF72FE9140 g_DwmWinSqmInstance
extern CDwmWinSqm g_DwmWinSqmInstance;

// WinSqmIsOptedIn_CachedInDwm is in Settings.cpp (Globals.h).

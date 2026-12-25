#pragma once

// docs/CDwmAppHost.md: the process, all static.

#include <stddef.h>

#include "CDisabledCompositionNotification.h"
#include "CDisabledCompositionUI.h"
#include "CDisqualifiedNotification.h"
#include "CGhostMgr.h"
#include "CMutexHandle.h"
#include "CPortClient.h"
#include "CSessionPort.h"
#include "CShutdownCompositionUI.h"
#include "CSysmemLimitChoicesUI.h"
#include "CSysmemLimitNotification.h"
#include "CThreadHandle.h"
#include "CWmiEdidInfo.h"
#include "DynArrayImpl.h"

// dwmcore's message, ../dwmcore/src/milcore.h. Only the classes dwm.exe reads are named. Packed to 4: 60 bytes, the size
// VerifyDisplayModesViaMIL passes to MilComposition_PeekNextMessage.
#pragma pack(push, 4)
struct MIL_MESSAGE
{
    int type;                           // +0x00
    UINT uReserved;                     // +0x04
    union
    {
        HRESULT hr;                     // +0x08 type 6, type 0xE
        UINT uSysMemPercent;            // +0x08 type 0xC, MilMsgSysMemUsageData starts here
        struct
        {
            UINT fRequested;            // +0x08
            ULONG ulTier;               // +0x0C
            DWORD dwTierCaps;           // +0x10 0: OnTriggeredInfoNotification reevaluates
            DWORD dwHardwareTier;       // +0x14 0: no tier
            UINT uMajorVersion;         // +0x18
            DWORD dwReserved;           // +0x1C
            UINT cxMaxTexture;          // +0x20
            UINT cyMaxTexture;          // +0x24
            BOOL fRemoteCapable;        // +0x28
            BOOL fConsoleCapable;       // +0x2C
            UINT cBitsPerPixel;         // +0x30
            DWORD rgdwAssessment[2];    // +0x34 GraphicsCapabilities::rgdwTier
        } tier;
        BYTE rgbData[52];
    };
};
#pragma pack(pop)
static_assert(sizeof(MIL_MESSAGE) == 0x3C, "MIL_MESSAGE layout");
static_assert(offsetof(MIL_MESSAGE, tier.dwTierCaps) == 0x10, "MIL_MESSAGE layout");
static_assert(offsetof(MIL_MESSAGE, tier.cBitsPerPixel) == 0x30, "MIL_MESSAGE layout");
static_assert(offsetof(MIL_MESSAGE, tier.rgdwAssessment) == 0x34, "MIL_MESSAGE layout");

// A critical section for the life of the process: 0x100004CFC and 0x100013DEC are its initializer and destructor.
class CDwmCS : public CRITICAL_SECTION
{
public:
    CDwmCS() { InitializeCriticalSection(this); }
    ~CDwmCS() { DeleteCriticalSection(this); }
};

// One value of ReadRegistrySettings' tables: the flag it sets in the mask, and the value when no key has it.
struct DwordRegistrySetting
{
    const WCHAR *pszValue;      // +0x00
    DWORD dwFlag;               // +0x08
    DWORD dwDefault;            // +0x0C
};
static_assert(sizeof(DwordRegistrySetting) == 0x10, "DwordRegistrySetting layout");

class CDwmAppHost
{
public:
    enum POWERSAVESTATE
    {
        PowerSaveMinimum = 0,
        PowerSaveTypical = 1,
        PowerSaveMaximum = 2,
    };

    static const LONG MILINSTRUMENTATIONHRESULTLIST[2];     // 0x1000153A8

    static CDwmCS s_csRun;                                  // 0x10001B3A0
    static CSessionPort s_SessionPort;                      // 0x10001A300
    static CPortClient s_ServicePort;                       // 0x10001B4B0
    static SESSION_INIT s_SessionInit;                      // 0x10001B498
    static CMutexHandle s_hMutexWait;                       // 0x10001A238
    static DynArrayUntracked<HANDLE> s_rgWaitHandles;       // 0x10001A2A0
    static HINSTANCE s_hInstance;                           // 0x10001A1F0
    static HWND s_hWndNotify;                               // 0x10001A208
    static HANDLE s_hPowerAcDcNotify;                       // 0x10001A1F8
    static HANDLE s_hPowerPersonalityNotify;                // 0x10001A200
    static DWORD s_dwLpcThreadId;                           // 0x10001A168
    static DWORD s_dwMsgThreadId;                           // 0x10001A16C
    static UINT s_protocolType;                             // 0x10001A164
    static DWORD s_dwPolicies;                              // 0x10001B3F8
    static DWORD s_dwPreferences;                           // 0x10001B3FC
    static DWORD s_compositionAssessmentResult;             // 0x10001A170
    static DWORD s_dwLastEventID;                           // 0x10001A174
    static DWORD s_dwCompositionDisabledDueToSysmemLimit;   // 0x10001B404
    static POWERSAVESTATE s_PowerSaveState;                 // 0x10001B464
    static ULONGLONG s_ullMostRecentExceededNotification;   // 0x10001B698
    static bool s_fLockingAllocations;                      // 0x10001A148
    static bool s_fCapabilityOverriddenByPolicy;            // 0x10001A149
    static bool s_fIsCompositedTheme;                       // 0x10001A14A
    static bool s_fInRemoteSession;                         // 0x10001A14B
    static bool s_fCapabilityOverriddenByDwmHost;           // 0x10001A14C
    static bool s_fRenderThreadFailure;                     // 0x10001A14D
    static bool s_fProcessingModeChange;                    // 0x10001A14E written here, read by CWmiEdidInfo::RecordEdidInfo
    static bool s_fCompositionOnlyStateEnsured;             // 0x10001A14F (guess: name)
    static bool s_fCompositionEnabledByPolicy;              // 0x10001A1DC
    static bool s_fCompositionDisabledDueToPoorPerformance; // 0x10001B400
    static bool s_fIsStarterEdition;                        // 0x10001B408
    static bool s_fAssessmentRecommendsOpaqueBlend;         // 0x10001B409
    static bool s_fPowerStateRecommendsOpaqueBlend;         // 0x10001B420
    static bool s_fOnBatteryPower;                          // 0x10001B490
    static bool s_fIgnoreCompositionTimeExceeded;           // 0x10001B6A0
    static bool s_fDeliberateTermination;                   // 0x10001B6A1 read by WinMain, written by nothing
    static CSysmemLimitChoicesUI s_sysmemLimitChoicesUI;    // 0x10001A250
    static CShutdownCompositionUI s_resourceBasedShutdownUI;        // 0x10001A270
    static CDisabledCompositionUI s_disabledCompositionUI;  // 0x10001A580
    static CDisqualifiedNotification s_disqualifiedNotification;    // 0x10001B520
    static CDisabledCompositionNotification s_disabledCompositionNotification;  // 0x10001B658
    static CSysmemLimitNotification s_sysmemLimitNotification;      // 0x10001B660

    // Process
    static HRESULT Initialize(HINSTANCE hInstance);
    static HRESULT InitializeWindow();
    static HRESULT InitializeSessionPort();
    static HRESULT Run();
    static HRESULT WaitForAndProcessEvent();
    static void Cleanup();
    static void OnClose();
    __declspec(noreturn) static void BeginExit();
    __declspec(noreturn) static void Exit(UINT uExitCode);
    __declspec(noreturn) static void FatalError(HRESULT hr, bool fUnexpected);
    static LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS *pExceptionPointers);
    static HRESULT AddWaitHandle(CSynchronizableHandle &handle);
    static void RemoveAndCloseWaitHandle(CSynchronizableHandle &handle);

    // Eligibility
    static HRESULT ProcessModeChange();
    static void ReadRegistrySettings(const WCHAR *pszSubKey, const DwordRegistrySetting *pSettings, UINT cSettings,
                                     bool fCurrentUserFirst, DWORD *pdwFlags);
    static void RereadRegistrySettings();                   // PORT10: not in the original
    static HRESULT EnsureCompositionOnlyState();
    static bool VerifyGraphicsCapabilities(MIL_CHANNEL__ *pChannel, GraphicsCapabilities *pCapabilities);
    static bool VerifyDisplayModesViaGDI(GraphicsCapabilities *pCapabilities);
    static bool VerifyDisplayModesViaMIL(MIL_CHANNEL__ *pChannel, GraphicsCapabilities *pCapabilities);
    static bool VerifyGraphicsAssesment(GraphicsCapabilities *pCapabilities, bool fRemote);
    static bool DoAssessment(UINT cDisplays, UINT cyDisplay, UINT cxDisplay, UINT cTotalPixels, UINT uTier0, UINT uTier1,
                             bool *pfWithTransparency);
    static bool IsRemotingEnabled();
    static bool VerifyRemotingPolicy();
    static void SQMMirrorDriverName(WCHAR *pszName);
    static bool IsCompositionCapable();
    static bool IsCompositionActive();
    static bool IsCompositionBackOnSchedule();
    static void Restart();

    // Events
    static LRESULT CALLBACK NotifyWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    static void OnSettingChange(WPARAM wParam, LPARAM lParam);
    static HRESULT OnTriggeredInfoNotification(const MIL_MESSAGE *pMessage);
    static LRESULT OnPowerBroadcast(WPARAM wParam, LPARAM lParam);
    static void OnRegisterPowerNotification();
    static void OnThemeChanged();
    static HRESULT OnDisplayChange(bool fKernel);
    static void OnSysColorChange();
    static void OnEndSession(WPARAM wParam, LPARAM lParam);
    static HRESULT HandleSysmemUsageNotification(const UINT *pData);
    static HRESULT ProcessPotentialOpacityChange(DWORD dwChanges);
    static HRESULT ProcessModalUIThreadResult(DWORD dwResult);
    static HRESULT ProcessSysmemLimitUIChoice(DWORD dwResult);
    static HRESULT DisableDueToSysmemLimit(bool fFromUser);
    static HRESULT ReplyToSessionPortMsg(PORT_MESSAGE *pMsg);

    // Reporting
    static void ReportEventAsync(WORD wType, DWORD dwEventId, DWORD *pdwData);
    static void OnReportEvent(WPARAM wParam, LPARAM lParam, bool fHasData);
    __declspec(noinline) static void ReportEventW(WORD wType, DWORD dwEventId, const WCHAR *pszString1, const WCHAR *pszString2);
    static void ReportEventWithDword(WORD wType, DWORD dwEventId, DWORD dwData);

    // UI, posted to the main thread
    static void NotifySettingsChangeDisabledAsync();
    static void NotifyAppDisabledCompositionAsync(DWORD dwProcessId, int fShowNotification);
    static void RemoveDisabledNotificationAsync();

    // The tests stand in for these under NotifyWndProc, so they must stay calls.
    __declspec(noinline) static void OnTaskbarNotify(WPARAM wParam, LPARAM lParam);
    __declspec(noinline) static void OnNotifyAppDisabledComposition(WPARAM wParam, LPARAM lParam);
    __declspec(noinline) static void OnRemoveDisabledNotification();
    __declspec(noinline) static void OnNotifySettingsChangeDisabled();
};

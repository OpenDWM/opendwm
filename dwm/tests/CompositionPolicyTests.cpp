// CDwmAppHost's composition policy against the original, the values that decide whether the desktop is
// composed: eligibility as a truth table, the registry settings, display modes, graphics assessment and capabilities, remoting
// and the system memory thresholds. The statics are set by address on one side and by name on the other, and everything around
// the class is one set of fakes: the imports, CSessionPort and CPortClient, and the UI, ghost and WMI classes.

#include <windows.h>
#include <evntprov.h>
#include <stdio.h>
#include <string.h>
#include <uxtheme.h>
#include <initializer_list>

#include "CDwmAppHost.h"
#include "Etw.h"
#include "FakeDwm.h"
#include "Fakes.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "OrigDwm.h"
#include "Test.h"

using Fakes::Scoped;

namespace
{
    const HWND c_hWnd = (HWND)0x5001;
    const HINSTANCE c_hInstance = (HINSTANCE)0x5002;
    const HKEY c_hKeyMachine = (HKEY)0x10, c_hKeyUser = (HKEY)0x20;
    const HANDLE c_hEvent0 = (HANDLE)0x301, c_hEvent1 = (HANDLE)0x302, c_hMutex = (HANDLE)0x200;
    MIL_CHANNEL__ *const c_pChannel = (MIL_CHANNEL__ *)0x333;

    // ---- one side --------------------------------------------------------------------------------------------------

    struct Side
    {
        // Statics
        UINT *puProtocol;
        DWORD *pdwPolicies, *pdwPreferences, *pdwAssessment, *pdwLastEvent, *pdwSysmem;
        int *pPowerSave;
        ULONGLONG *pullExceeded;
        bool *pfLocking, *pfOverriddenByPolicy, *pfComposited, *pfRemote, *pfOverriddenByHost, *pfRenderFailure, *pfProcessingMode;
        bool *pfEnsured, *pfEnabledByPolicy, *pfPoorPerformance, *pfStarter, *pfAssessmentOpaque, *pfPowerOpaque, *pfBattery, *pfIgnore;
        bool *pfSqmCached, *pfSqmOptedIn;
        HWND *phWnd, *phParent;
        HINSTANCE *phInstance, *phParentInstance;
        HANDLE *phPowerAcDc, *phPowerPersonality, *phMutex;
        DWORD *pdwMsgThread;
        DynArrayUntracked<HANDLE> *prgHandles;
        CTaskDialog *pShutdownUI, *pSysmemUI, *pDisabledUI;
        SESSION_INIT *pSessionInit;
        void *pSessionPort;
        void *pcsRun;
        MCGEN_TRACE_CONTEXT *pUdwmContext, *pDwmContext;
        REGHANDLE *phUdwm, *phDwm, *phTrigger;

        // Functions
        HRESULT (*pfnModeChange)();
        void (*pfnReadRegistry)(const WCHAR *, const DwordRegistrySetting *, UINT, bool, DWORD *);
        bool (*pfnVerify)(MIL_CHANNEL__ *, GraphicsCapabilities *);
        bool (*pfnGdi)(GraphicsCapabilities *);
        bool (*pfnMil)(MIL_CHANNEL__ *, GraphicsCapabilities *);
        bool (*pfnAssessment)(GraphicsCapabilities *, bool);
        bool (*pfnRemoting)();
        bool (*pfnRemotingPolicy)();
        bool (*pfnCapable)();
        void (*pfnRestart)();
        LRESULT (CALLBACK *pfnWndProc)(HWND, UINT, WPARAM, LPARAM);
        HRESULT (*pfnTriggered)(const MIL_MESSAGE *);
        LRESULT (*pfnPower)(WPARAM, LPARAM);
        void (*pfnRegisterPower)();
        void (*pfnTheme)();
        HRESULT (*pfnDisplay)(bool);
        void (*pfnReportAsync)(WORD, DWORD, DWORD *);
        void (*pfnReportDword)(WORD, DWORD, DWORD);
        HRESULT (*pfnModalResult)(DWORD);
        HRESULT (*pfnSysmemChoice)(DWORD);
        HRESULT (*pfnInitialize)(HINSTANCE);
        HRESULT (*pfnRun)();
        HRESULT (*pfnWait)();
        HRESULT (*pfnAddHandle)(CSynchronizableHandle &);
        void (*pfnRemoveHandle)(CSynchronizableHandle &);
        void (*pfnCleanup)();
        void (*pfnClose)();
        void (*pfnBeginExit)();
        void (*pfnFatal)(HRESULT, bool);
        LONG (WINAPI *pfnUnhandled)(EXCEPTION_POINTERS *);
        bool (*pfnBackOnSchedule)();
        void (*pfnReallocHandles)(DynArrayUntracked<HANDLE> *);
    };

    // Moves the list to a block of the process heap, which is what both sides' WPF heap wraps.
    void ReallocHandles(DynArrayUntracked<HANDLE> *prg)
    {
        void *pv = HeapAlloc(GetProcessHeap(), 0, prg->m_cCapacity * sizeof(HANDLE));
        memcpy(pv, prg->m_pData, prg->m_cCount * sizeof(HANDLE));
        prg->m_pData = pv;
    }

    template <typename T>
    T *Orig(ULONGLONG ea)
    {
        return static_cast<T *>(OrigDwm::Address(ea));
    }

    Side MakeOrig()
    {
        Side s = {};
        s.puProtocol = Orig<UINT>(0x10001A164);
        s.pdwPolicies = Orig<DWORD>(0x10001B3F8);
        s.pdwPreferences = Orig<DWORD>(0x10001B3FC);
        s.pdwAssessment = Orig<DWORD>(0x10001A170);
        s.pdwLastEvent = Orig<DWORD>(0x10001A174);
        s.pdwSysmem = Orig<DWORD>(0x10001B404);
        s.pPowerSave = Orig<int>(0x10001B464);
        s.pullExceeded = Orig<ULONGLONG>(0x10001B698);
        s.pfLocking = Orig<bool>(0x10001A148);
        s.pfOverriddenByPolicy = Orig<bool>(0x10001A149);
        s.pfComposited = Orig<bool>(0x10001A14A);
        s.pfRemote = Orig<bool>(0x10001A14B);
        s.pfOverriddenByHost = Orig<bool>(0x10001A14C);
        s.pfRenderFailure = Orig<bool>(0x10001A14D);
        s.pfProcessingMode = Orig<bool>(0x10001A14E);
        s.pfEnsured = Orig<bool>(0x10001A14F);
        s.pfEnabledByPolicy = Orig<bool>(0x10001A1DC);
        s.pfPoorPerformance = Orig<bool>(0x10001B400);
        s.pfStarter = Orig<bool>(0x10001B408);
        s.pfAssessmentOpaque = Orig<bool>(0x10001B409);
        s.pfPowerOpaque = Orig<bool>(0x10001B420);
        s.pfBattery = Orig<bool>(0x10001B490);
        s.pfIgnore = Orig<bool>(0x10001B6A0);
        s.pfSqmCached = Orig<bool>(0x10001A151);
        s.pfSqmOptedIn = Orig<bool>(0x10001A150);
        s.phWnd = Orig<HWND>(0x10001A208);
        s.phParent = Orig<HWND>(0x10001A220);
        s.phInstance = Orig<HINSTANCE>(0x10001A1F0);
        s.phParentInstance = Orig<HINSTANCE>(0x10001A218);
        s.phPowerAcDc = Orig<HANDLE>(0x10001A1F8);
        s.phPowerPersonality = Orig<HANDLE>(0x10001A200);
        s.phMutex = Orig<HANDLE>(0x10001A238);
        s.pdwMsgThread = Orig<DWORD>(0x10001A16C);
        s.prgHandles = Orig<DynArrayUntracked<HANDLE>>(0x10001A2A0);
        s.pShutdownUI = Orig<CTaskDialog>(0x10001A270);
        s.pSysmemUI = Orig<CTaskDialog>(0x10001A250);
        s.pDisabledUI = Orig<CTaskDialog>(0x10001A580);
        s.pSessionInit = Orig<SESSION_INIT>(0x10001B498);
        s.pSessionPort = Orig<void>(0x10001A300);
        s.pcsRun = Orig<void>(0x10001B3A0);
        s.pUdwmContext = Orig<MCGEN_TRACE_CONTEXT>(0x10001B358);
        s.pDwmContext = Orig<MCGEN_TRACE_CONTEXT>(0x10001B3C8);
        s.phUdwm = Orig<REGHANDLE>(0x10001B410);
        s.phDwm = Orig<REGHANDLE>(0x10001B508);
        s.phTrigger = Orig<REGHANDLE>(0x10001B428);

        s.pfnModeChange = OrigDwm::Function<decltype(s.pfnModeChange)>(0x10000289C);
        s.pfnReadRegistry = OrigDwm::Function<decltype(s.pfnReadRegistry)>(0x100002758);
        s.pfnVerify = OrigDwm::Function<decltype(s.pfnVerify)>(0x100002BE0);
        s.pfnGdi = OrigDwm::Function<decltype(s.pfnGdi)>(0x100002CA0);
        s.pfnMil = OrigDwm::Function<decltype(s.pfnMil)>(0x100003438);
        s.pfnAssessment = OrigDwm::Function<decltype(s.pfnAssessment)>(0x100003320);
        s.pfnRemoting = OrigDwm::Function<decltype(s.pfnRemoting)>(0x10000DEC0);
        s.pfnRemotingPolicy = OrigDwm::Function<decltype(s.pfnRemotingPolicy)>(0x10000E080);
        s.pfnCapable = OrigDwm::Function<decltype(s.pfnCapable)>(0x1000068F0);
        s.pfnRestart = OrigDwm::Function<decltype(s.pfnRestart)>(0x10000E5B0);
        s.pfnWndProc = OrigDwm::Function<decltype(s.pfnWndProc)>(0x100001B40);
        s.pfnTriggered = OrigDwm::Function<decltype(s.pfnTriggered)>(0x100001DAC);
        s.pfnPower = OrigDwm::Function<decltype(s.pfnPower)>(0x100001E78);
        s.pfnRegisterPower = OrigDwm::Function<decltype(s.pfnRegisterPower)>(0x1000058F0);
        s.pfnTheme = OrigDwm::Function<decltype(s.pfnTheme)>(0x10000597C);
        s.pfnDisplay = OrigDwm::Function<decltype(s.pfnDisplay)>(0x100006750);
        s.pfnReportAsync = OrigDwm::Function<decltype(s.pfnReportAsync)>(0x100007C90);
        s.pfnReportDword = OrigDwm::Function<decltype(s.pfnReportDword)>(0x10000E534);
        s.pfnModalResult = OrigDwm::Function<decltype(s.pfnModalResult)>(0x10000E308);
        s.pfnSysmemChoice = OrigDwm::Function<decltype(s.pfnSysmemChoice)>(0x10000E370);
        s.pfnInitialize = OrigDwm::Function<decltype(s.pfnInitialize)>(0x100005024);
        s.pfnRun = OrigDwm::Function<decltype(s.pfnRun)>(0x1000019B0);
        s.pfnWait = OrigDwm::Function<decltype(s.pfnWait)>(0x100001A28);
        s.pfnAddHandle = OrigDwm::Function<decltype(s.pfnAddHandle)>(0x10000E5E4);
        s.pfnRemoveHandle = OrigDwm::Function<decltype(s.pfnRemoveHandle)>(0x10000E674);
        s.pfnCleanup = OrigDwm::Function<decltype(s.pfnCleanup)>(0x10000E7BC);
        s.pfnClose = OrigDwm::Function<decltype(s.pfnClose)>(0x10000E960);
        s.pfnBeginExit = OrigDwm::Function<decltype(s.pfnBeginExit)>(0x10000E9E0);
        s.pfnFatal = OrigDwm::Function<decltype(s.pfnFatal)>(0x10000EA40);
        s.pfnUnhandled = OrigDwm::Function<decltype(s.pfnUnhandled)>(0x10000E450);
        s.pfnBackOnSchedule = OrigDwm::Function<decltype(s.pfnBackOnSchedule)>(0x10000E428);
        s.pfnReallocHandles = ReallocHandles;
        return s;
    }

    Side MakeOurs()
    {
        using H = CDwmAppHost;
        Side s = {};
        s.puProtocol = &H::s_protocolType;
        s.pdwPolicies = &H::s_dwPolicies;
        s.pdwPreferences = &H::s_dwPreferences;
        s.pdwAssessment = &H::s_compositionAssessmentResult;
        s.pdwLastEvent = &H::s_dwLastEventID;
        s.pdwSysmem = &H::s_dwCompositionDisabledDueToSysmemLimit;
        s.pPowerSave = reinterpret_cast<int *>(&H::s_PowerSaveState);
        s.pullExceeded = &H::s_ullMostRecentExceededNotification;
        s.pfLocking = &H::s_fLockingAllocations;
        s.pfOverriddenByPolicy = &H::s_fCapabilityOverriddenByPolicy;
        s.pfComposited = &H::s_fIsCompositedTheme;
        s.pfRemote = &H::s_fInRemoteSession;
        s.pfOverriddenByHost = &H::s_fCapabilityOverriddenByDwmHost;
        s.pfRenderFailure = &H::s_fRenderThreadFailure;
        s.pfProcessingMode = &H::s_fProcessingModeChange;
        s.pfEnsured = &H::s_fCompositionOnlyStateEnsured;
        s.pfEnabledByPolicy = &H::s_fCompositionEnabledByPolicy;
        s.pfPoorPerformance = &H::s_fCompositionDisabledDueToPoorPerformance;
        s.pfStarter = &H::s_fIsStarterEdition;
        s.pfAssessmentOpaque = &H::s_fAssessmentRecommendsOpaqueBlend;
        s.pfPowerOpaque = &H::s_fPowerStateRecommendsOpaqueBlend;
        s.pfBattery = &H::s_fOnBatteryPower;
        s.pfIgnore = &H::s_fIgnoreCompositionTimeExceeded;
        s.pfSqmCached = &g_fSqmOptInCached;
        s.pfSqmOptedIn = &g_fSqmOptedIn;
        s.phWnd = &H::s_hWndNotify;
        s.phParent = &CSystrayNotification::s_hwndParent;
        s.phInstance = &H::s_hInstance;
        s.phParentInstance = &CSystrayNotification::s_hInstance;
        s.phPowerAcDc = &H::s_hPowerAcDcNotify;
        s.phPowerPersonality = &H::s_hPowerPersonalityNotify;
        s.phMutex = reinterpret_cast<HANDLE *>(&H::s_hMutexWait);
        s.pdwMsgThread = &H::s_dwMsgThreadId;
        s.prgHandles = &H::s_rgWaitHandles;
        s.pShutdownUI = &H::s_resourceBasedShutdownUI;
        s.pSysmemUI = &H::s_sysmemLimitChoicesUI;
        s.pDisabledUI = &H::s_disabledCompositionUI;
        s.pSessionInit = &H::s_SessionInit;
        s.pSessionPort = &H::s_SessionPort;
        s.pcsRun = &H::s_csRun;
        s.pUdwmContext = &Microsoft_Windows_Dwm_Udwm_Provider_Context;
        s.pDwmContext = &Microsoft_Windows_Dwm_Dwm_Provider_Context;
        s.phUdwm = &Microsoft_Windows_Dwm_UdwmHandle;
        s.phDwm = &Microsoft_Windows_Dwm_DwmHandle;
        s.phTrigger = &Microsoft_Windows_Feedback_Service_TriggerProviderHandle;

        s.pfnModeChange = H::ProcessModeChange;
        s.pfnReadRegistry = H::ReadRegistrySettings;
        s.pfnVerify = H::VerifyGraphicsCapabilities;
        s.pfnGdi = H::VerifyDisplayModesViaGDI;
        s.pfnMil = H::VerifyDisplayModesViaMIL;
        s.pfnAssessment = H::VerifyGraphicsAssesment;
        s.pfnRemoting = H::IsRemotingEnabled;
        s.pfnRemotingPolicy = H::VerifyRemotingPolicy;
        s.pfnCapable = H::IsCompositionCapable;
        s.pfnRestart = H::Restart;
        s.pfnWndProc = H::NotifyWndProc;
        s.pfnTriggered = H::OnTriggeredInfoNotification;
        s.pfnPower = H::OnPowerBroadcast;
        s.pfnRegisterPower = H::OnRegisterPowerNotification;
        s.pfnTheme = H::OnThemeChanged;
        s.pfnDisplay = H::OnDisplayChange;
        s.pfnReportAsync = H::ReportEventAsync;
        s.pfnReportDword = H::ReportEventWithDword;
        s.pfnModalResult = H::ProcessModalUIThreadResult;
        s.pfnSysmemChoice = H::ProcessSysmemLimitUIChoice;
        s.pfnInitialize = H::Initialize;
        s.pfnRun = H::Run;
        s.pfnWait = H::WaitForAndProcessEvent;
        s.pfnAddHandle = H::AddWaitHandle;
        s.pfnRemoveHandle = H::RemoveAndCloseWaitHandle;
        s.pfnCleanup = H::Cleanup;
        s.pfnClose = H::OnClose;
        s.pfnBeginExit = H::BeginExit;
        s.pfnFatal = H::FatalError;
        s.pfnUnhandled = H::OnUnhandledException;
        s.pfnBackOnSchedule = H::IsCompositionBackOnSchedule;
        s.pfnReallocHandles = ReallocHandles;
        return s;
    }

    Side s_orig, s_ours;
    bool s_fFailed;

    // ---- fault injection -----------------------------------------------------------------------------------------------

    int s_iCall, s_iFail = -1;
    DWORD s_dwLastError;
    void *s_pcsRun;

    bool ShouldFail()
    {
        return s_iFail >= 0 && s_iCall++ == s_iFail;
    }

    bool Counted()
    {
        if (s_iFail < 0)
            ++s_iCall;
        return ShouldFail();
    }

    HRESULT Result(const char *pszName)
    {
        bool fFail = Counted();
        Fakes::Add("%s%s", pszName, fFail ? " (fails)" : "");
        return fFail ? E_FAIL : S_OK;
    }

    BOOL BoolResult(const char *pszName)
    {
        bool fFail = Counted();
        Fakes::Add("%s%s", pszName, fFail ? " (fails)" : "");
        if (fFail)
            s_dwLastError = ERROR_ACCESS_DENIED;
        return !fFail;
    }

    // ---- the script --------------------------------------------------------------------------------------------------

    struct RegistryValue
    {
        HKEY hKey;
        const WCHAR *pszName;
        DWORD dwType;
        DWORD dwData;
    };

    struct Display
    {
        DWORD dwStateFlags;
        DWORD dwFields;
        DWORD cBits;
        DWORD dwFrequency;
        DWORD cx, cy;
    };

    const RegistryValue *s_rgRegistry;
    int s_cRegistry;
    bool s_fOpenMachineFails, s_fOpenUserFails, s_fThemeOpens, s_fStarterMetric, s_fSqmOptIn;
    HRESULT s_hrVersion, s_hrSwitch;
    const Display *s_rgDisplays;
    int s_cDisplays;
    MIL_MESSAGE s_message;
    DWORD s_dwWaitResult;
    int s_fGotMessage, s_iMilFail;
    HRESULT s_hrUsage;
    DWORD s_dwPolicy;
    HRESULT s_rghrAssessment[2];
    DWORD s_rgdwScore[2];
    int s_iAssessment;
    bool s_fCompositionActive;
    bool s_fCompositionCapable;

    struct WinstaProperty
    {
        BOOLEAN fResult;
        WORD wType;
        DWORD dwValue;
    } s_rgProperties[4];
    int s_iProperty;
    BOOLEAN s_fQueryResult;
    DWORD s_dwQueryValue;

    // ---- imports -----------------------------------------------------------------------------------------------------

    void WINAPI FakeSetLastError(DWORD dw) { s_dwLastError = dw; }
    DWORD WINAPI FakeGetLastError() { return s_dwLastError; }
    void WINAPI FakeEnter(CRITICAL_SECTION *p) { Fakes::Add("EnterCriticalSection %d", p == s_pcsRun); }
    void WINAPI FakeLeave(CRITICAL_SECTION *p) { Fakes::Add("LeaveCriticalSection %d", p == s_pcsRun); }

    LSTATUS WINAPI FakeRegOpen(HKEY hKey, const WCHAR *pszSubKey, DWORD dwOptions, REGSAM sam, HKEY *phKey)
    {
        const bool fMachine = hKey == HKEY_LOCAL_MACHINE;
        Fakes::Add("RegOpenKeyExW %s %ls %u 0x%X", fMachine ? "HKLM" : "HKCU", pszSubKey, dwOptions, sam);
        if (fMachine ? s_fOpenMachineFails : s_fOpenUserFails)
            return ERROR_FILE_NOT_FOUND;
        *phKey = fMachine ? c_hKeyMachine : c_hKeyUser;
        return ERROR_SUCCESS;
    }

    LSTATUS WINAPI FakeRegQuery(HKEY hKey, const WCHAR *pszValue, DWORD *pdwReserved, DWORD *pdwType, BYTE *pbData, DWORD *pcbData)
    {
        Fakes::Add("RegQueryValueExW %p %ls %p cb=%u", hKey, pszValue, pdwReserved, *pcbData);
        for (int i = 0; i < s_cRegistry; ++i)
        {
            if (s_rgRegistry[i].hKey == hKey && wcscmp(s_rgRegistry[i].pszName, pszValue) == 0)
            {
                *pdwType = s_rgRegistry[i].dwType;
                memcpy(pbData, &s_rgRegistry[i].dwData, sizeof(DWORD));
                return ERROR_SUCCESS;
            }
        }
        return ERROR_FILE_NOT_FOUND;
    }

    LSTATUS WINAPI FakeRegClose(HKEY hKey)
    {
        Fakes::Add("RegCloseKey %p", hKey);
        return ERROR_SUCCESS;
    }

    int WINAPI FakeGetSystemMetrics(int i)
    {
        Fakes::Add("GetSystemMetrics %d", i);
        return i == SM_STARTER ? s_fStarterMetric : 1000 + i;
    }

    BOOL WINAPI FakePostMessage(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        Fakes::Add("PostMessageW %p 0x%X 0x%IX 0x%IX", hWnd, uMsg, wParam, lParam);
        return TRUE;
    }

    LRESULT WINAPI FakeDefWindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        Fakes::Add("DefWindowProcW %p 0x%X 0x%IX 0x%IX", hWnd, uMsg, wParam, lParam);
        return 0x1234;
    }

    HRESULT WINAPI FakeVersionCheck(UINT u)
    {
        Fakes::Add("DwmVersionCheck 0x%X", u);
        return s_hrVersion;
    }

    HRESULT WINAPI FakeLockMemory(bool f)
    {
        Fakes::Add("DwmRedirectionManagerLockMemoryAllocations %d", f);
        return Result("result");
    }

    BOOL WINAPI FakeEnumDevices(LPCWSTR pszDevice, DWORD i, DISPLAY_DEVICEW *p, DWORD dwFlags)
    {
        Fakes::Add("EnumDisplayDevicesW %p %u cb=%u 0x%X", pszDevice, i, p->cb, dwFlags);
        if ((int)i >= s_cDisplays)
            return FALSE;
        swprintf_s(p->DeviceName, L"\\\\.\\DISPLAY%u", i);
        swprintf_s(p->DeviceString, L"Adapter %u", i);
        p->StateFlags = s_rgDisplays[i].dwStateFlags;
        return TRUE;
    }

    BOOL WINAPI FakeEnumSettings(LPCWSTR pszDevice, DWORD iMode, DEVMODEW *p)
    {
        Fakes::Add("EnumDisplaySettingsW %ls %d size=%u", pszDevice, iMode, p->dmSize);
        const Display &display = s_rgDisplays[pszDevice[11] - L'0'];
        p->dmFields = display.dwFields;
        p->dmBitsPerPel = display.cBits;
        p->dmDisplayFrequency = display.dwFrequency;
        p->dmPelsWidth = display.cx;
        p->dmPelsHeight = display.cy;
        p->dmLogPixels = 96;
        return TRUE;
    }

    ULONG WINAPI FakeSqmOptedIn()
    {
        Fakes::Add("WinSqmIsOptedIn");
        return s_fSqmOptIn;
    }

    void WINAPI FakeSqmAdd(void *h, DWORD dwId, DWORD c, const SQM_STREAM_ENTRY *p)
    {
        Fakes::Add("WinSqmAddToStream %p 0x%X %u %u %ls", h, dwId, c, p->dwType, p->pszValue);
    }

    HRESULT WINAPI FakeSendCommand(void *pv, UINT cb, MIL_CHANNEL__ *p)
    {
        Fakes::Add("MilResource_SendCommand %u,%u cb=%u %p", static_cast<DWORD *>(pv)[0], static_cast<DWORD *>(pv)[1], cb, p);
        return s_iMilFail == 0 ? E_FAIL : S_OK;
    }

    HRESULT WINAPI FakeCommit(MIL_CHANNEL__ *p)
    {
        Fakes::Add("MilChannel_CommitChannel %p", p);
        return s_iMilFail == 1 ? E_FAIL : S_OK;
    }

    HRESULT WINAPI FakeWaitMessage(MIL_CHANNEL__ *p, DWORD c, void *const *ph, int f, DWORD dw, DWORD *pdw)
    {
        Fakes::Add("MilComposition_WaitForNextMessage %p %u %p %d %u %u", p, c, ph, f, dw, *pdw);
        *pdw = s_dwWaitResult;
        return s_iMilFail == 2 ? E_FAIL : S_OK;
    }

    HRESULT WINAPI FakePeekMessage(MIL_CHANNEL__ *p, MIL_MESSAGE *pMessage, unsigned __int64 cb, int *pf)
    {
        Fakes::Add("MilComposition_PeekNextMessage %p cb=%I64u", p, cb);
        memcpy(pMessage, &s_message, sizeof(s_message));
        *pf = s_fGotMessage;
        return s_iMilFail == 3 ? E_FAIL : S_OK;
    }

    HRESULT WINAPI FakeAssessmentUsage(HWND h, DWORD *pdw)
    {
        Fakes::Add("DwmpGetAssessmentUsage %p %u", h, *pdw);
        *pdw = s_dwPolicy;
        return s_hrUsage;
    }

    HRESULT WINAPI FakeAssessment(const DWM_ASSESSMENT_INPUT *p, DWORD *pdw)
    {
        Fakes::Add("DwmpGetAssessment %u %u %u %u %u %u %u %u %u %u old=%u", p->cbSize, p->dwVersion, p->fWithTransparency, p->cDisplays, p->cTotalPixels,
                   p->cBytesPerPixel, p->cxDisplay, p->cyDisplay, p->uTier0, p->uTier1, *pdw);
        int i = s_iAssessment++;
        *pdw = s_rgdwScore[i];
        return s_rghrAssessment[i];
    }

    BOOLEAN WINAPI FakeGetProperty(ULONG u, const GUID *p, void **pp)
    {
        Fakes::Add("WinStationGetConnectionProperty %d %08X", u, p->Data1);
        const WinstaProperty &property = s_rgProperties[s_iProperty++];
        static ULONGLONG s_rgullValue[2];
        s_rgullValue[0] = property.wType;
        s_rgullValue[1] = property.dwValue;
        *pp = s_rgullValue;
        return property.fResult;
    }

    BOOLEAN WINAPI FakeFreeProperty(void *)
    {
        Fakes::Add("WinStationFreePropertyValue");
        return TRUE;
    }

    BOOLEAN WINAPI FakeQueryInformation(HANDLE h, ULONG u, int i, void *pv, ULONG cb, ULONG *)
    {
        Fakes::Add("WinStationQueryInformationW %p %d %d cb=%u", h, u, i, cb);
        *static_cast<DWORD *>(pv) = s_dwQueryValue;
        return s_fQueryResult;
    }

    HTHEME WINAPI FakeOpenTheme(HWND h, LPCWSTR psz)
    {
        Fakes::Add("OpenThemeData %p %ls", h, psz);
        return s_fThemeOpens ? (HTHEME)0x77 : nullptr;
    }

    HRESULT WINAPI FakeCloseTheme(HTHEME h)
    {
        Fakes::Add("CloseThemeData %p", h);
        return S_OK;
    }

    HANDLE WINAPI FakeRegisterEventSource(LPCWSTR pszServer, LPCWSTR pszSource)
    {
        Fakes::Add("RegisterEventSourceW %p %ls", pszServer, pszSource);
        return BoolResult("result") ? (HANDLE)0x66 : nullptr;
    }

    BOOL WINAPI FakeReportEvent(HANDLE h, WORD wType, WORD wCategory, DWORD dwId, PSID pSid, WORD cStrings, DWORD cbData, LPCWSTR *ppsz, void *pv)
    {
        Fakes::Add("ReportEventW %p %u %u 0x%X %p %u %u %ls %p", h, wType, wCategory, dwId, pSid, cStrings, cbData, cStrings ? ppsz[0] : L"-", pv);
        return TRUE;
    }

    BOOL WINAPI FakeDeregisterEventSource(HANDLE h)
    {
        Fakes::Add("DeregisterEventSource %p", h);
        return TRUE;
    }

    void WINAPI FakeExitProcess(UINT u)
    {
        Fakes::Add("ExitProcess 0x%X", u);
        RaiseException(FakeDwm::c_dwExitException, 0, 0, nullptr);
    }

    ULONG NTAPI FakeEtwUnregister(REGHANDLE h)
    {
        Fakes::Add("EtwEventUnregister %llX", h);
        return 0;
    }

    ULONG NTAPI FakeEtwRegister(LPCGUID pGuid, PENABLECALLBACK, PVOID, PREGHANDLE phHandle)
    {
        Fakes::Add("EtwEventRegister %08X", pGuid->Data1);
        *phHandle = 0xE000 | (pGuid->Data1 & 0xFF);
        return 0;
    }

    ULONG WINAPI FakeEtwWrite(REGHANDLE hProvider, PCEVENT_DESCRIPTOR p, ULONG c, PEVENT_DATA_DESCRIPTOR pData)
    {
        char sz[128] = "";
        for (ULONG i = 0, cch = 0; i < c && cch < 100; ++i)
            cch += sprintf_s(sz + cch, sizeof(sz) - cch, " %X", *reinterpret_cast<const DWORD *>(pData[i].Ptr));
        Fakes::Add("EtwEventWrite %llX id=%u count=%u%s", hProvider, p->Id, c, sz);
        return 0;
    }

    BOOLEAN NTAPI FakeEtwEnabled(REGHANDLE h, PCEVENT_DESCRIPTOR p)
    {
        Fakes::Add("EtwEventEnabled %llX %u", h, p->Id);
        return TRUE;
    }

    HDC WINAPI FakeGetDC(HWND h) { Fakes::Add("GetDC %p", h); return (HDC)0x44; }
    int WINAPI FakeReleaseDC(HWND hWnd, HDC h) { Fakes::Add("ReleaseDC %p %p", hWnd, h); return 1; }
    int WINAPI FakeGetDeviceCaps(HDC h, int i) { Fakes::Add("GetDeviceCaps %p %d", h, i); return 32; }
    ULONGLONG WINAPI FakeTick() { Fakes::Add("GetTickCount64"); return 100000; }

    HPOWERNOTIFY WINAPI FakeRegisterPower(HANDLE h, LPCGUID p, DWORD dw)
    {
        Fakes::Add("RegisterPowerSettingNotification %p %08X %u", h, p->Data1, dw);
        return BoolResult("result") ? (HPOWERNOTIFY)(ULONG_PTR)(p->Data1 & 0xFFF0) : nullptr;
    }

    BOOL WINAPI FakeUnregisterPower(HPOWERNOTIFY h) { Fakes::Add("UnregisterPowerSettingNotification %p", h); return TRUE; }
    BOOL WINAPI FakeDestroyWindow(HWND h) { Fakes::Add("DestroyWindow %p", h); return TRUE; }
    void WINAPI FakePostQuit(int i) { Fakes::Add("PostQuitMessage %d", i); }

    // The message loop: a list of messages to hand out, then what the wait says.
    const UINT *s_prgMessages;
    int s_cMessages;
    const DWORD *s_prgWaits;
    int s_cWaits;

    BOOL WINAPI FakePeek(MSG *p, HWND h, UINT a, UINT b, UINT uRemove)
    {
        Fakes::Add("PeekMessageW %p %u %u %u", h, a, b, uRemove);
        if (s_cMessages <= 0 || *s_prgMessages == 0)
        {
            if (s_cMessages > 0)
            {
                ++s_prgMessages;
                --s_cMessages;
            }
            return FALSE;
        }
        p->message = *s_prgMessages++;
        --s_cMessages;
        return TRUE;
    }

    BOOL WINAPI FakeTranslate(const MSG *p) { Fakes::Add("TranslateMessage 0x%X", p->message); return TRUE; }
    LRESULT WINAPI FakeDispatch(const MSG *p) { Fakes::Add("DispatchMessageW 0x%X", p->message); return 0; }

    DWORD WINAPI FakeMsgWait(DWORD c, const HANDLE *ph, DWORD dw, DWORD dwMask, DWORD dwFlags)
    {
        Fakes::Add("MsgWaitForMultipleObjectsEx %u %p,%p %u 0x%X 0x%X", c, ph[0], ph[1], dw, dwMask, dwFlags);
        return s_cWaits-- > 0 ? *s_prgWaits++ : c;
    }

    DWORD WINAPI FakeWaitSingle(HANDLE h, DWORD dw) { Fakes::Add("WaitForSingleObject %p %u", h, dw); return WAIT_OBJECT_0; }

    DWORD WINAPI FakeSignalAndWait(HANDLE h1, HANDLE h2, DWORD dw, BOOL f)
    {
        Fakes::Add("SignalObjectAndWait %p %p %u %d", h1, h2, dw, f);
        return WAIT_OBJECT_0;
    }

    BOOL WINAPI FakeReleaseMutex(HANDLE h) { Fakes::Add("ReleaseMutex %p", h); return TRUE; }
    BOOL WINAPI FakeCloseHandle(HANDLE h) { Fakes::Add("CloseHandle %p", h); return TRUE; }

    BOOL WINAPI FakeImmDisable(DWORD dw) { Fakes::Add("ImmDisableIME 0x%X", dw); return BoolResult("result"); }
    HRESULT WINAPI FakeWerSetFlags(DWORD dw) { Fakes::Add("WerSetFlags %u", dw); return Result("result"); }
    BOOL WINAPI FakeHeapSetInformation(HANDLE h, HEAP_INFORMATION_CLASS c, void *pv, SIZE_T cb) { Fakes::Add("HeapSetInformation %p %d %p %Iu", h, c, pv, cb); return BoolResult("result"); }
    LPTOP_LEVEL_EXCEPTION_FILTER WINAPI FakeSetFilter(LPTOP_LEVEL_EXCEPTION_FILTER) { Fakes::Add("SetUnhandledExceptionFilter"); return nullptr; }
    BOOL WINAPI FakeShutdownParameters(DWORD a, DWORD b) { Fakes::Add("SetProcessShutdownParameters %u %u", a, b); return BoolResult("result"); }

    int s_cEvents;

    HANDLE WINAPI FakeCreateEvent(SECURITY_ATTRIBUTES *p, BOOL fManual, BOOL fInitial, LPCWSTR psz)
    {
        Fakes::Add("CreateEventW %p %d %d %p", p, fManual, fInitial, psz);
        return BoolResult("result") ? (s_cEvents++ ? c_hEvent1 : c_hEvent0) : nullptr;
    }

    HANDLE WINAPI FakeCreateMutex(SECURITY_ATTRIBUTES *p, BOOL fOwner, LPCWSTR psz)
    {
        Fakes::Add("CreateMutexW %p %d %p", p, fOwner, psz);
        return BoolResult("result") ? c_hMutex : nullptr;
    }

    ATOM WINAPI FakeRegisterClass(const WNDCLASSEXW *p)
    {
        Fakes::Add("RegisterClassExW %u 0x%X %d %d %p %ls", p->cbSize, p->style, p->cbClsExtra, p->cbWndExtra, p->hInstance, p->lpszClassName);
        return BoolResult("result") ? 0x99 : 0;
    }

    HWND WINAPI FakeCreateWindow(DWORD dwEx, LPCWSTR pszClass, LPCWSTR pszName, DWORD dwStyle, int x, int y, int cx, int cy, HWND hParent, HMENU hMenu, HINSTANCE h, void *pv)
    {
        Fakes::Add("CreateWindowExW 0x%X %ls %ls 0x%X %d %d %d %d %p %p %p %p", dwEx, pszClass, pszName, dwStyle, x, y, cx, cy, hParent, hMenu, h, pv);
        return BoolResult("result") ? c_hWnd : nullptr;
    }

    HRESULT FakeCheckQuota(DWORD a, HRESULT b, HRESULT c)
    {
        Fakes::Add("CheckGUIHandleQuota %u 0x%X 0x%X", a, b, c);
        return c;
    }

    // ---- CSessionPort, CPortClient -------------------------------------------------------------------------------------

    HRESULT PortSwitch(void *, int input, bool fAsync)
    {
        Fakes::Add("SwitchRedirectionState %d %d", input, fAsync);
        return s_hrSwitch;
    }

    HRESULT PortSettings(void *, DWORD dw)
    {
        Fakes::Add("NotifySettingsChange 0x%X", dw);
        return Result("result");
    }

    HRESULT PortPolicy(void *) { return Result("NotifyPolicyChange"); }
    void PortInvalidate(void *) { Fakes::Add("InvalidateGraphicsCapabilities"); }
    bool PortCapable(void *) { Fakes::Add("Port::IsCompositionCapable"); return s_fCompositionCapable; }
    bool PortActive(void *) { Fakes::Add("Port::IsCompositionActive"); return s_fCompositionActive; }

    HRESULT PortInitialize(void *, HWND, WCHAR *pszName, DWORD)
    {
        wcscpy_s(pszName, 59, L"Port");
        return Result("InitializePort");
    }

    HRESULT PortSetInfo(void *, const SESSION_INIT &) { return Result("SetSessionInitInfo"); }
    HRESULT PortTerminate(void *) { return Result("TerminatePort"); }

    HRESULT ClientConnect(void *, const WCHAR *pszPort, const WCHAR *pszInfo)
    {
        Fakes::Add("ConnectWithName %ls %p", pszPort, pszInfo);
        return Result("result");
    }

    HRESULT ClientSend(void *, ULONG u, const void *pv, SHORT cb, void *pvReply, SHORT cbReply, LONG *phr)
    {
        Fakes::Add("SendComplexSyncRequest %u %ls %d %d %d", u, static_cast<const WCHAR *>(pv), cb, cbReply, *phr);
        *phr = Counted() ? E_ACCESSDENIED : S_OK;
        memset(pvReply, 0x11, cbReply);
        return Result("result");
    }

    // ---- what the layers above do -------------------------------------------------------------------------------------

    int s_iDialogActive;     // bit 0 shutdown, 1 sysmem, 2 disabled
    DWORD s_dwDialogExit;
    bool s_fExitCodeFails, s_fActivateFails;

    const char *DialogName(void *pv)
    {
        return pv == s_orig.pShutdownUI || pv == s_ours.pShutdownUI ? "shutdown" : pv == s_orig.pSysmemUI || pv == s_ours.pSysmemUI ? "sysmem" : "disabled";
    }

    int DialogBit(void *pv)
    {
        return pv == s_orig.pShutdownUI || pv == s_ours.pShutdownUI ? 1 : pv == s_orig.pSysmemUI || pv == s_ours.pSysmemUI ? 2 : 4;
    }

    void UiDeactivate(CTaskDialog *p) { Fakes::Add("Deactivate %s", DialogName(p)); }

    bool UiIsActive(CTaskDialog *p)
    {
        Fakes::Add("IsActive %s", DialogName(p));
        return (s_iDialogActive & DialogBit(p)) != 0;
    }

    HRESULT UiActivate(CTaskDialog *p, HINSTANCE h)
    {
        Fakes::Add("Activate %s %p", DialogName(p), h);
        return s_fActivateFails ? E_FAIL : S_OK;
    }

    HRESULT UiExitCode(CTaskDialog *p, DWORD *pdw)
    {
        Fakes::Add("GetExitCode %s", DialogName(p));
        *pdw = s_dwDialogExit;
        return s_fExitCodeFails ? E_FAIL : S_OK;
    }

    void UiCleanup(CTaskDialog *p) { Fakes::Add("Cleanup %s", DialogName(p)); }
    void UiMemoryLimit(void *, int action) { Fakes::Add("ShowMemoryLimitNotification %d", action); }
    void UiMemoryLimitOurs(int action) { Fakes::Add("ShowMemoryLimitNotification %d", action); }
    void UiTaskbar(WPARAM w, LPARAM l) { Fakes::Add("OnTaskbarNotify %Iu %Id", w, l); }
    void UiAppDisabled(WPARAM w, LPARAM l) { Fakes::Add("OnNotifyAppDisabledComposition %Iu %Id", w, l); }
    void UiRemoveDisabled() { Fakes::Add("OnRemoveDisabledNotification"); }
    void UiSettingsDisabled() { Fakes::Add("OnNotifySettingsChangeDisabled"); }

    HRESULT UiEdid(WCHAR *psz, DWORD cx, DWORD cy, DWORD dpi)
    {
        Fakes::Add("RecordEdidInfo %ls %u %u %u", psz, cx, cy, dpi);
        return S_OK;
    }

    HRESULT OrigEdid(void *, WCHAR *psz, DWORD cx, DWORD cy, DWORD dpi) { return UiEdid(psz, cx, cy, dpi); }

    void CheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line)
    {
        char sz[64] = "";
        for (UINT i = 0, cch = 0; i < cList && cch < 50; ++i)
            cch += sprintf_s(sz + cch, sizeof(sz) - cch, " %08X", rgList[i]);
        Fakes::Add("CheckHR %u [%s] hr=0x%08X line=0x%X", flags, sz, hr, line);
    }

    void FakeUnexpected(LONG hr, const WCHAR *psz) { Fakes::Add("MilUnexpectedError 0x%X %ls", hr, psz); }

    template <typename T>
    void *Address(T pfn)
    {
        void *pv;
        memcpy(&pv, &pfn, sizeof(pv));
        return pv;
    }

    // ---- the fixture -------------------------------------------------------------------------------------------------

    struct HostFixture
    {
        FakeDwm::RealHost real;
        FakeDwm::UiFakes uiSaved = FakeDwm::g_ui;
        FakeDwm::HostFakes hostSaved = FakeDwm::g_host;

        Scoped setError{"KERNEL32.dll", "SetLastError", (void *)&FakeSetLastError};
        Scoped getError{"KERNEL32.dll", "GetLastError", (void *)&FakeGetLastError};
        Scoped enter{"KERNEL32.dll", "EnterCriticalSection", (void *)&FakeEnter};
        Scoped leave{"KERNEL32.dll", "LeaveCriticalSection", (void *)&FakeLeave};
        Scoped regOpen{"ADVAPI32.dll", "RegOpenKeyExW", (void *)&FakeRegOpen};
        Scoped regQuery{"ADVAPI32.dll", "RegQueryValueExW", (void *)&FakeRegQuery};
        Scoped regClose{"ADVAPI32.dll", "RegCloseKey", (void *)&FakeRegClose};
        Scoped metrics{"USER32.dll", "GetSystemMetrics", (void *)&FakeGetSystemMetrics};
        Scoped post{"USER32.dll", "PostMessageW", (void *)&FakePostMessage};
        Scoped defProc{"USER32.dll", "DefWindowProcW", (void *)&FakeDefWindowProc};
        Scoped version{"dwmredir.dll", "DwmVersionCheck", (void *)&FakeVersionCheck};
        Scoped lock{"dwmredir.dll", "DwmRedirectionManagerLockMemoryAllocations", (void *)&FakeLockMemory};
        Scoped devices{"USER32.dll", "EnumDisplayDevicesW", (void *)&FakeEnumDevices};
        Scoped settings{"USER32.dll", "EnumDisplaySettingsW", (void *)&FakeEnumSettings};
        Scoped sqmOpted{"ntdll.dll", "WinSqmIsOptedIn", (void *)&FakeSqmOptedIn};
        Scoped sqmAdd{"ntdll.dll", "WinSqmAddToStream", (void *)&FakeSqmAdd};
        Scoped send{"dwmcore.dll", "MilResource_SendCommand", (void *)&FakeSendCommand};
        Scoped commit{"dwmcore.dll", "MilChannel_CommitChannel", (void *)&FakeCommit};
        Scoped waitMessage{"dwmcore.dll", "MilComposition_WaitForNextMessage", (void *)&FakeWaitMessage};
        Scoped peekMessage{"dwmcore.dll", "MilComposition_PeekNextMessage", (void *)&FakePeekMessage};
        Scoped usage{"dwmapi.dll", "#119", (void *)&FakeAssessmentUsage};
        Scoped assessment{"dwmapi.dll", "#118", (void *)&FakeAssessment};
        Scoped getProperty{"WINSTA.dll", "WinStationGetConnectionProperty", (void *)&FakeGetProperty};
        Scoped freeProperty{"WINSTA.dll", "WinStationFreePropertyValue", (void *)&FakeFreeProperty};
        Scoped query{"WINSTA.dll", "WinStationQueryInformationW", (void *)&FakeQueryInformation};
        Scoped openTheme{"UxTheme.dll", "OpenThemeData", (void *)&FakeOpenTheme};
        Scoped closeTheme{"UxTheme.dll", "CloseThemeData", (void *)&FakeCloseTheme};
        Scoped registerSource{"ADVAPI32.dll", "RegisterEventSourceW", (void *)&FakeRegisterEventSource};
        Scoped reportEvent{"ADVAPI32.dll", "ReportEventW", (void *)&FakeReportEvent};
        Scoped deregister{"ADVAPI32.dll", "DeregisterEventSource", (void *)&FakeDeregisterEventSource};
        Scoped exitProcess{"KERNEL32.dll", "ExitProcess", (void *)&FakeExitProcess};
        Scoped etwRegister{"ntdll.dll", "EtwEventRegister", (void *)&FakeEtwRegister};
        Scoped etwUnregister{"ntdll.dll", "EtwEventUnregister", (void *)&FakeEtwUnregister};
        Scoped etwWrite{"ntdll.dll", "EtwEventWrite", (void *)&FakeEtwWrite};
        Scoped etwEnabled{"ntdll.dll", "EtwEventEnabled", (void *)&FakeEtwEnabled};
        Scoped getDC{"USER32.dll", "GetDC", (void *)&FakeGetDC};
        Scoped releaseDC{"USER32.dll", "ReleaseDC", (void *)&FakeReleaseDC};
        Scoped deviceCaps{"GDI32.dll", "GetDeviceCaps", (void *)&FakeGetDeviceCaps};
        Scoped tick{"KERNEL32.dll", "GetTickCount64", (void *)&FakeTick};
        Scoped registerPower{"USER32.dll", "RegisterPowerSettingNotification", (void *)&FakeRegisterPower};
        Scoped unregisterPower{"USER32.dll", "UnregisterPowerSettingNotification", (void *)&FakeUnregisterPower};
        Scoped destroyWindow{"USER32.dll", "DestroyWindow", (void *)&FakeDestroyWindow};
        Scoped postQuit{"USER32.dll", "PostQuitMessage", (void *)&FakePostQuit};
        Scoped peek{"USER32.dll", "PeekMessageW", (void *)&FakePeek};
        Scoped translate{"USER32.dll", "TranslateMessage", (void *)&FakeTranslate};
        Scoped dispatch{"USER32.dll", "DispatchMessageW", (void *)&FakeDispatch};
        Scoped msgWait{"USER32.dll", "MsgWaitForMultipleObjectsEx", (void *)&FakeMsgWait};
        Scoped waitSingle{"KERNEL32.dll", "WaitForSingleObject", (void *)&FakeWaitSingle};
        Scoped signalAndWait{"KERNEL32.dll", "SignalObjectAndWait", (void *)&FakeSignalAndWait};
        Scoped releaseMutex{"KERNEL32.dll", "ReleaseMutex", (void *)&FakeReleaseMutex};
        Scoped closeHandle{"KERNEL32.dll", "CloseHandle", (void *)&FakeCloseHandle};
        Scoped immDisable{"IMM32.dll", "ImmDisableIME", (void *)&FakeImmDisable};
        Scoped werSetFlags{"KERNEL32.dll", "WerSetFlags", (void *)&FakeWerSetFlags};
        Scoped heapSet{"KERNEL32.dll", "HeapSetInformation", (void *)&FakeHeapSetInformation};
        Scoped setFilter{"KERNEL32.dll", "SetUnhandledExceptionFilter", (void *)&FakeSetFilter};
        Scoped shutdownParameters{"KERNEL32.dll", "SetProcessShutdownParameters", (void *)&FakeShutdownParameters};
        Scoped createEvent{"KERNEL32.dll", "CreateEventW", (void *)&FakeCreateEvent};
        Scoped createMutex{"KERNEL32.dll", "CreateMutexW", (void *)&FakeCreateMutex};
        Scoped registerClass{"USER32.dll", "RegisterClassExW", (void *)&FakeRegisterClass};
        Scoped createWindow{"USER32.dll", "CreateWindowExW", (void *)&FakeCreateWindow};

        struct Detour
        {
            ULONGLONG ea;
            void *pOurs;
            void *pfn;
            BYTE rgbOrig[OrigDwm::c_cbDetour];
            BYTE rgbOurs[OrigDwm::c_cbDetour];
        } rgDetours[17] = {
            {0x100001E9C, (void *)&MilInstrumentationCheckHR, (void *)&CheckHR, {}, {}},
            {0x100010060, (void *)&MilUnexpectedError, (void *)&FakeUnexpected, {}, {}},
            {0x100002A14, Address(&CSessionPort::SwitchRedirectionState), (void *)&PortSwitch, {}, {}},
            {0x100002088, Address(&CSessionPort::NotifySettingsChange), (void *)&PortSettings, {}, {}},
            {0x1000059E0, Address(&CSessionPort::NotifyPolicyChange), (void *)&PortPolicy, {}, {}},
            {0x1000067F0, Address(&CSessionPort::InvalidateGraphicsCapabilities), (void *)&PortInvalidate, {}, {}},
            {0x100006930, Address(&CSessionPort::IsCompositionCapable), (void *)&PortCapable, {}, {}},
            {0x10000F1F4, Address(&CSessionPort::IsCompositionActive), (void *)&PortActive, {}, {}},
            {0x100005290, Address(&CSessionPort::InitializePort), (void *)&PortInitialize, {}, {}},
            {0x100005654, Address(&CSessionPort::SetSessionInitInfo), (void *)&PortSetInfo, {}, {}},
            {0x10000F18C, Address(&CSessionPort::TerminatePort), (void *)&PortTerminate, {}, {}},
            {0x1000044A8, Address(&CPortClient::ConnectWithName), (void *)&ClientConnect, {}, {}},
            {0x1000044D0, Address(&CPortClient::SendComplexSyncRequest), (void *)&ClientSend, {}, {}},
            {0x100003A94, Address(&CTaskDialog::Deactivate), (void *)&UiDeactivate, {}, {}},
            {0x100003AC0, nullptr, (void *)&UiIsActive, {}, {}},
            {0x10000F6EC, nullptr, (void *)&UiActivate, {}, {}},
            {0x10000F760, nullptr, (void *)&UiExitCode, {}, {}},
        };

        struct OrigDetour
        {
            ULONGLONG ea;
            void *pfn;
            BYTE rgbSaved[OrigDwm::c_cbDetour];
        } rgOrigOnly[7] = {
            {0x10000F7E0, (void *)&UiCleanup, {}},
            {0x10000F2E0, (void *)&UiMemoryLimit, {}},
            {0x10000EAB0, (void *)&UiTaskbar, {}},
            {0x10000EC2C, (void *)&UiAppDisabled, {}},
            {0x10000EE94, (void *)&UiRemoveDisabled, {}},
            {0x10000EED0, (void *)&UiSettingsDisabled, {}},
            {0x100002EB8, (void *)&OrigEdid, {}},
        };
        BYTE rgbQuota[OrigDwm::c_cbDetour], rgbQuotaOwn[OrigDwm::c_cbDetour];

        MCGEN_TRACE_CONTEXT contextSaved[4];
        REGHANDLE handleSaved[6];
        BYTE rgbHandles[2][sizeof(DynArrayImpl<0>)];

        HostFixture()
        {
            s_orig = MakeOrig();
            s_ours = MakeOurs();
            OrigDwm::Function<HRESULT(__fastcall *)()>(0x10000435C)();    // AvCreateProcessHeap

            for (Detour &detour : rgDetours)
            {
                OrigDwm::SetDetour(detour.ea, detour.pfn, detour.rgbOrig);
                if (detour.pOurs)
                    OrigDwm::SetDetourAt(detour.pOurs, detour.pfn, detour.rgbOurs);
            }
            for (OrigDetour &detour : rgOrigOnly)
                OrigDwm::SetDetour(detour.ea, detour.pfn, detour.rgbSaved);
            OrigDwm::SetDetour(0x10000FE04, (void *)&FakeCheckQuota, rgbQuota);
            OrigDwm::SetDetourAt((void *)&CheckGUIHandleQuota, (void *)&FakeCheckQuota, rgbQuotaOwn);

            FakeDwm::g_ui = {UiIsActive, UiActivate, UiExitCode, UiCleanup, UiMemoryLimitOurs, UiTaskbar, UiAppDisabled, UiRemoveDisabled, UiSettingsDisabled, UiEdid};

            contextSaved[0] = *s_orig.pUdwmContext;
            contextSaved[1] = *s_orig.pDwmContext;
            contextSaved[2] = *s_ours.pUdwmContext;
            contextSaved[3] = *s_ours.pDwmContext;
            handleSaved[0] = *s_orig.phUdwm;
            handleSaved[1] = *s_orig.phDwm;
            handleSaved[2] = *s_orig.phTrigger;
            handleSaved[3] = *s_ours.phUdwm;
            handleSaved[4] = *s_ours.phDwm;
            handleSaved[5] = *s_ours.phTrigger;
            memcpy(rgbHandles[0], s_orig.prgHandles, sizeof(rgbHandles[0]));
            memcpy(rgbHandles[1], s_ours.prgHandles, sizeof(rgbHandles[1]));
            s_fFailed = false;
        }

        ~HostFixture()
        {
            *s_orig.pUdwmContext = contextSaved[0];
            *s_orig.pDwmContext = contextSaved[1];
            *s_ours.pUdwmContext = contextSaved[2];
            *s_ours.pDwmContext = contextSaved[3];
            *s_orig.phUdwm = handleSaved[0];
            *s_orig.phDwm = handleSaved[1];
            *s_orig.phTrigger = handleSaved[2];
            *s_ours.phUdwm = handleSaved[3];
            *s_ours.phDwm = handleSaved[4];
            *s_ours.phTrigger = handleSaved[5];
            memcpy(s_orig.prgHandles, rgbHandles[0], sizeof(rgbHandles[0]));
            memcpy(s_ours.prgHandles, rgbHandles[1], sizeof(rgbHandles[1]));

            OrigDwm::RemoveDetourAt((void *)&CheckGUIHandleQuota, rgbQuotaOwn);
            OrigDwm::RemoveDetour(0x10000FE04, rgbQuota);
            for (OrigDetour &detour : rgOrigOnly)
                OrigDwm::RemoveDetour(detour.ea, detour.rgbSaved);
            for (Detour &detour : rgDetours)
            {
                OrigDwm::RemoveDetour(detour.ea, detour.rgbOrig);
                if (detour.pOurs)
                    OrigDwm::RemoveDetourAt(detour.pOurs, detour.rgbOurs);
            }
            FakeDwm::g_ui = uiSaved;
            FakeDwm::g_host = hostSaved;
        }
    };

    // Sets every static to the same value on both sides, and the fakes to their defaults.
    struct HostState
    {
        UINT uProtocol;
        DWORD dwPreferences, dwPolicies, dwSysmem, dwLastEvent;
        int powerSave;
        bool fLocking, fComposited, fRemote, fOverriddenByHost, fRenderFailure, fEnsured, fPoorPerformance;
        bool fOverriddenByPolicy, fBattery, fIgnore, fPowerOpaque, fEtw;
    };

    void EnableEtw(const Side &side, bool f)
    {
        *side.phUdwm = 0xA1;
        *side.phDwm = 0xA2;
        *side.phTrigger = 0xA3;
        memset(side.pUdwmContext, 0, sizeof(MCGEN_TRACE_CONTEXT));
        memset(side.pDwmContext, 0, sizeof(MCGEN_TRACE_CONTEXT));
        if (f)
        {
            side.pUdwmContext->IsEnabled = side.pDwmContext->IsEnabled = 1;
            side.pUdwmContext->Level = side.pDwmContext->Level = 5;
            side.pUdwmContext->MatchAnyKeyword = side.pDwmContext->MatchAnyKeyword = 0x8000000000000001;
        }
    }

    void Prepare(const Side &side, const HostState &state)
    {
        s_pcsRun = side.pcsRun;
        s_dwLastError = 0;
        s_iCall = 0;
        s_iAssessment = 0;
        s_iProperty = 0;
        s_cEvents = 0;

        *side.puProtocol = state.uProtocol;
        *side.pdwPreferences = state.dwPreferences;
        *side.pdwPolicies = state.dwPolicies;
        *side.pdwSysmem = state.dwSysmem;
        *side.pdwLastEvent = state.dwLastEvent;
        *side.pdwAssessment = 7;
        *side.pPowerSave = state.powerSave;
        *side.pullExceeded = 0;
        *side.pfLocking = state.fLocking;
        *side.pfOverriddenByPolicy = state.fOverriddenByPolicy;
        *side.pfComposited = state.fComposited;
        *side.pfRemote = state.fRemote;
        *side.pfOverriddenByHost = state.fOverriddenByHost;
        *side.pfRenderFailure = state.fRenderFailure;
        *side.pfProcessingMode = false;
        *side.pfEnsured = state.fEnsured;
        *side.pfEnabledByPolicy = false;
        *side.pfPoorPerformance = state.fPoorPerformance;
        *side.pfStarter = false;
        *side.pfAssessmentOpaque = false;
        *side.pfPowerOpaque = state.fPowerOpaque;
        *side.pfBattery = state.fBattery;
        *side.pfIgnore = state.fIgnore;
        *side.pfSqmCached = false;
        *side.pfSqmOptedIn = false;
        *side.phWnd = c_hWnd;
        *side.phParent = nullptr;
        *side.phInstance = c_hInstance;
        *side.phParentInstance = nullptr;
        *side.phPowerAcDc = nullptr;
        *side.phPowerPersonality = nullptr;
        *side.phMutex = c_hMutex;

        // A fixed list, so that no test depends on what an earlier one left in the array or on whose heap it came from.
        static HANDLE s_rgBuffers[2][16];
        side.prgHandles->m_pData = s_rgBuffers[&side == &s_orig];
        side.prgHandles->m_cCapacity = ARRAYSIZE(s_rgBuffers[0]);
        side.prgHandles->m_cCount = 0;

        memset(side.pSessionInit, 0, sizeof(SESSION_INIT));
        side.pShutdownUI->m_hThread.Detach();
        side.pSysmemUI->m_hThread.Detach();
        side.pDisabledUI->m_hThread.Detach();

        EnableEtw(side, state.fEtw);
    }

    void AddState(const Side &side, const char *pszResult, LONGLONG llResult)
    {
        Fakes::Add("= %s=0x%llX prefs=%X policies=%X assessment=%u last=%X sysmem=%X power=%d exceeded=%llu", pszResult, llResult, *side.pdwPreferences,
                   *side.pdwPolicies, *side.pdwAssessment, *side.pdwLastEvent, *side.pdwSysmem, *side.pPowerSave, *side.pullExceeded);
        Fakes::Add("  locking=%d byPolicy=%d composited=%d remote=%d byHost=%d render=%d mode=%d ensured=%d enabled=%d poor=%d starter=%d opaque=%d,%d battery=%d ignore=%d",
                   *side.pfLocking, *side.pfOverriddenByPolicy, *side.pfComposited, *side.pfRemote, *side.pfOverriddenByHost, *side.pfRenderFailure,
                   *side.pfProcessingMode, *side.pfEnsured, *side.pfEnabledByPolicy, *side.pfPoorPerformance, *side.pfStarter, *side.pfAssessmentOpaque,
                   *side.pfPowerOpaque, *side.pfBattery, *side.pfIgnore);
        Fakes::Add("  hwnd=%p parent=%p instance=%p,%p power=%p,%p protocol=%X", *side.phWnd, *side.phParent, *side.phInstance, *side.phParentInstance,
                   *side.phPowerAcDc, *side.phPowerPersonality, *side.puProtocol);
    }

    void AddCapabilities(const GraphicsCapabilities &c)
    {
        Fakes::Add("  caps modes=%d opaque=%d %u,%u %u,%u %u %u %X,%X verified=%d reason=0x%X", c.fDisplayModesOk, c.fAssessmentRecommendsOpaque, c.cxLargestDisplay,
                   c.cyLargestDisplay, c.cxMaxTexture, c.cyMaxTexture, c.cDisplays, c.cTotalPixels, c.rgdwTier[0], c.rgdwTier[1], c.fVerified, c.dwReason);
    }

    template <typename TAct>
    void Compare(const char *pszTest, const HostState &state, TAct act)
    {
        auto Run = [&](const Side &side) {
            Prepare(side, state);
            act(side);
        };
        if (!Fakes::CompareTraces(pszTest, [&] { Run(s_orig); }, [&] { Run(s_ours); }))
            s_fFailed = true;
    }

    // With no fault, then with the fault at each position until a run no longer reaches it.
    template <typename TAct>
    void CompareEveryFault(const char *pszTest, const HostState &state, TAct act)
    {
        for (int iFail = -1; !s_fFailed; ++iFail)
        {
            int cCalls = 0;
            auto Run = [&](const Side &side, int *pcCalls) {
                Prepare(side, state);
                s_iFail = iFail;
                act(side);
                s_iFail = -1;
                if (pcCalls)
                    *pcCalls = s_iCall;
            };
            if (!Fakes::CompareTraces(pszTest, [&] { Run(s_orig, &cCalls); }, [&] { Run(s_ours, nullptr); }))
            {
                printf("  fail=%d\n", iFail);
                s_fFailed = true;
            }
            if (iFail >= cCalls)
                break;
        }
    }

    const HostState c_stateDefault = {0, 3, 0, 0, 0, 0, false, true, false, false, false, true, false, false, false, false, false, true};
}

// Everything ProcessModeChange reads: the first exit criterion of layer 5 on Windows 7's host side.
TEST(Diff_ProcessModeChangeTruthTable)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    static const RegistryValue c_rgNoComposition[] = {{c_hKeyUser, L"Composition", REG_DWORD, 0}};
    static const RegistryValue c_rgDisallowed[] = {{c_hKeyMachine, L"DisallowComposition", REG_DWORD, 1}};
    static const RegistryValue c_rgBoth[] = {{c_hKeyUser, L"Composition", REG_DWORD, 0}, {c_hKeyMachine, L"DisallowComposition", REG_DWORD, 1}};

    int cRuns = 0;
    for (UINT uProtocol : {0u, 1u, 0xFFFFu})
    for (int iRegistry = 0; iRegistry < 4; ++iRegistry)
    for (int iFlags = 0; iFlags < 1 << 8; ++iFlags)
    for (DWORD dwSysmem : {0ul, 0x4000233Ful, 0x40002340ul})
    for (HRESULT hrSwitch : {S_OK, E_FAIL})
    {
        if (s_fFailed)
            break;
        s_rgRegistry = iRegistry == 1 ? c_rgNoComposition : iRegistry == 2 ? c_rgDisallowed : c_rgBoth;
        s_cRegistry = iRegistry == 0 ? 0 : iRegistry == 3 ? 2 : 1;
        s_fStarterMetric = (iFlags & 1) != 0;
        s_hrVersion = (iFlags & 2) ? E_FAIL : S_OK;
        s_hrSwitch = hrSwitch;

        HostState state = c_stateDefault;
        state.uProtocol = uProtocol;
        state.dwSysmem = dwSysmem;
        state.fComposited = (iFlags & 4) != 0;
        state.fRemote = (iFlags & 8) != 0;
        state.fOverriddenByHost = (iFlags & 16) != 0;
        state.fRenderFailure = (iFlags & 32) != 0;
        state.fPoorPerformance = (iFlags & 64) != 0;
        state.fEnsured = (iFlags & 128) != 0;

        Compare("ProcessModeChange", state, [](const Side &side) {
            HRESULT hr = side.pfnModeChange();
            AddState(side, "hr", hr);
        });
        ++cRuns;
    }
    s_hrVersion = s_hrSwitch = S_OK;
    s_cRegistry = 0;
    CHECK(!s_fFailed);
    CHECK(cRuns == 3 * 4 * 256 * 3 * 2);
}

TEST(Diff_ReadRegistrySettings)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    // Each value of each table in every position: only one key, both with different values, the wrong type, no key at all.
    static const WCHAR *const c_rgNames[] = {L"Composition", L"UseDPIScaling", L"AnimationsShiftKey", L"DisableDynamicShutdownUI", L"DisableLockingMemory",
                                             L"DisallowAnimations", L"DisallowColorizationColorChanges", L"DisallowComposition", L"DisallowFlip3D",
                                             L"DefaultColorizationColorState"};
    for (const WCHAR *pszName : c_rgNames)
    {
        for (int iCase = 0; iCase < 16 && !s_fFailed; ++iCase)
        {
            for (int iOpen = 0; iOpen < 4; ++iOpen)
            {
                RegistryValue rg[2] = {{c_hKeyMachine, pszName, (iCase & 4) ? (DWORD)REG_SZ : (DWORD)REG_DWORD, (DWORD)(iCase & 1)},
                                       {c_hKeyUser, pszName, (iCase & 8) ? (DWORD)REG_SZ : (DWORD)REG_DWORD, (DWORD)((iCase >> 1) & 1)}};
                s_rgRegistry = rg;
                s_cRegistry = 2;
                s_fOpenMachineFails = (iOpen & 1) != 0;
                s_fOpenUserFails = (iOpen & 2) != 0;
                for (DWORD dwStart : {0ul, 0xFFFFFFFFul})
                {
                    HostState state = c_stateDefault;
                    state.dwPreferences = state.dwPolicies = dwStart;
                    s_hrSwitch = E_FAIL;
                    Compare("ReadRegistrySettings", state, [](const Side &side) {
                        side.pfnModeChange();
                        AddState(side, "hr", 0);
                    });
                }
            }
        }
    }
    s_rgRegistry = nullptr;
    s_cRegistry = 0;
    s_fOpenMachineFails = s_fOpenUserFails = false;
    s_hrSwitch = S_OK;
    CHECK(!s_fFailed);
}

TEST(Diff_VerifyDisplayModesViaGDI)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    const DWORD c_dwAttached = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP, c_dwWddm = 0x800000, c_dwPrimary = DISPLAY_DEVICE_PRIMARY_DEVICE;
    const DWORD c_dwFields = 0x5C0000;
    const Display rgCases[] = {
        {c_dwAttached | c_dwWddm | c_dwPrimary, c_dwFields, 32, 60, 1920, 1080},
        {c_dwAttached | c_dwWddm, c_dwFields, 32, 60, 2560, 1440},
        {c_dwWddm, c_dwFields, 16, 0, 1, 1},                                    // not attached: skipped
        {c_dwAttached | c_dwWddm | 0x2000000, c_dwFields, 32, 60, 800, 600},
        {c_dwAttached | c_dwWddm | DISPLAY_DEVICE_MIRRORING_DRIVER, c_dwFields, 32, 60, 800, 600},
        {c_dwAttached | c_dwWddm, 0x180000, 32, 60, 800, 600},
        {c_dwAttached | c_dwWddm, 0x400000, 32, 60, 800, 600},
        {c_dwAttached | c_dwWddm, c_dwFields, 16, 60, 800, 600},
        {c_dwAttached, c_dwFields, 32, 60, 800, 600},                           // StateFlags without 0x800000
        {c_dwAttached | c_dwWddm, c_dwFields, 32, 10, 800, 600},                // <= 10 Hz
        {c_dwAttached | c_dwWddm, c_dwFields, 32, 11, 800, 600},
        {c_dwAttached | c_dwWddm | c_dwPrimary, c_dwFields, 32, 60, 1024, 768},
    };
    const int c_cCases = ARRAYSIZE(rgCases);

    for (UINT uProtocol : {0u, 1u, 0xFFFFu})
    for (int fSqm = 0; fSqm < 2; ++fSqm)
    for (int fEtw = 0; fEtw < 2; ++fEtw)
    for (int cDisplays = 0; cDisplays <= 3; ++cDisplays)
    for (int i = 0; i < (cDisplays ? c_cCases : 1) && !s_fFailed; ++i)
    for (int j = 0; j < (cDisplays > 1 ? c_cCases : 1); ++j)
    for (int k = 0; k < (cDisplays > 2 ? 3 : 1); ++k)
    {
        Display rg[3] = {rgCases[i], rgCases[j], rgCases[k]};
        // A session with no display attached passes now (../docs/rdp-plan.md I4; VerifyGraphicsCapabilities_NoDisplay,
        // NoDisplay_GdiCheck): only sessions with one are compared.
        bool fAttached = false;
        for (int iDisplay = 0; iDisplay < cDisplays; ++iDisplay)
            fAttached = fAttached || (rg[iDisplay].dwStateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0;
        if (!fAttached)
            continue;
        s_rgDisplays = rg;
        s_cDisplays = cDisplays;
        s_fSqmOptIn = fSqm != 0;

        HostState state = c_stateDefault;
        state.uProtocol = uProtocol;
        state.fEtw = fEtw != 0;
        Compare("VerifyDisplayModesViaGDI", state, [](const Side &side) {
            GraphicsCapabilities capabilities;
            memset(&capabilities, 0x5A, sizeof(capabilities));
            bool f = side.pfnGdi(&capabilities);
            AddCapabilities(capabilities);
            AddState(side, "result", f);
        });
    }
    s_fSqmOptIn = false;
    CHECK(!s_fFailed);
}

TEST(Diff_VerifyDisplayModesViaMIL)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    for (int iMilFail = -1; iMilFail < 4; ++iMilFail)
    for (DWORD dwWait : {0ul, 1ul})
    for (int fGot = 0; fGot < 2; ++fGot)
    for (int type : {4, 6, 5})
    for (DWORD dwTier : {0ul, 1ul})
    for (UINT uMajor : {1u, 2u, 3u})
    for (UINT cBits : {32u, 16u})
    for (int iCaps = 0; iCaps < 4; ++iCaps)
    for (UINT cxTexture : {1919u, 1920u, 4096u})
    for (UINT cyTexture : {1079u, 1080u, 4096u})
    for (int fRemote = 0; fRemote < 2 && !s_fFailed; ++fRemote)
    {
        s_iMilFail = iMilFail;
        s_dwWaitResult = dwWait;
        s_fGotMessage = fGot;
        memset(&s_message, 0xEE, sizeof(s_message));
        s_message.type = type;
        s_message.tier.dwHardwareTier = dwTier;
        s_message.tier.uMajorVersion = uMajor;
        s_message.tier.cBitsPerPixel = cBits;
        s_message.tier.fRemoteCapable = iCaps & 1;
        s_message.tier.fConsoleCapable = iCaps >> 1;
        s_message.tier.cxMaxTexture = cxTexture;
        s_message.tier.cyMaxTexture = cyTexture;
        s_message.tier.rgdwAssessment[0] = 0x1111;
        s_message.tier.rgdwAssessment[1] = 0x2222;

        HostState state = c_stateDefault;
        state.fRemote = fRemote != 0;
        Compare("VerifyDisplayModesViaMIL", state, [](const Side &side) {
            GraphicsCapabilities capabilities;
            memset(&capabilities, 0, sizeof(capabilities));
            capabilities.cxLargestDisplay = 1920;
            capabilities.cyLargestDisplay = 1080;
            capabilities.dwReason = 0x12345;
            bool f = side.pfnMil(c_pChannel, &capabilities);
            AddCapabilities(capabilities);
            AddState(side, "result", f);
        });
    }
    s_iMilFail = -1;
    CHECK(!s_fFailed);
}

TEST(Diff_VerifyGraphicsAssesment)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    for (HRESULT hrUsage : {S_OK, E_FAIL})
    for (DWORD dwPolicy : {0ul, 1ul, 2ul, 3ul})
    for (int iFirst = 0; iFirst < 3; ++iFirst)
    for (int iSecond = 0; iSecond < 3; ++iSecond)
    for (int fRemote = 0; fRemote < 2 && !s_fFailed; ++fRemote)
    {
        s_hrUsage = hrUsage;
        s_dwPolicy = dwPolicy;
        s_rghrAssessment[0] = iFirst == 2 ? E_FAIL : S_OK;
        s_rgdwScore[0] = iFirst == 1 ? 5 : 0;
        s_rghrAssessment[1] = iSecond == 2 ? E_FAIL : S_OK;
        s_rgdwScore[1] = iSecond == 1 ? 3 : 0;

        Compare("VerifyGraphicsAssesment", c_stateDefault, [&](const Side &side) {
            GraphicsCapabilities capabilities;
            memset(&capabilities, 0x5A, sizeof(capabilities));
            capabilities.fDisplayModesOk = false;
            capabilities.cDisplays = 2;
            capabilities.cTotalPixels = 3000000;
            capabilities.cxLargestDisplay = 1920;
            capabilities.cyLargestDisplay = 1080;
            capabilities.rgdwTier[0] = 0x1111;
            capabilities.rgdwTier[1] = 0x2222;
            bool f = side.pfnAssessment(&capabilities, fRemote != 0);
            AddCapabilities(capabilities);
            AddState(side, "result", f);
        });
    }
    s_hrUsage = S_OK;
    s_dwPolicy = 0;
    CHECK(!s_fFailed);
}

TEST(Diff_VerifyGraphicsCapabilities)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    const Display goodDisplay = {DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | 0x800000, 0x5C0000, 32, 60, 1920, 1080};
    const Display badDisplay = {DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | 0x800000, 0x5C0000, 16, 60, 1920, 1080};

    for (int fGoodDisplay = 0; fGoodDisplay < 2; ++fGoodDisplay)
    for (UINT uProtocol : {0u, 1u, 0xFFFFu})
    for (int iProperties = 0; iProperties < 16; ++iProperties)
    for (int fQuery = 0; fQuery < 2; ++fQuery)
    for (DWORD dwQueryValue : {0ul, 1ul})
    for (DWORD dwTier : {0ul, 1ul})
    for (DWORD dwPolicy : {0ul, 1ul, 2ul})
    for (DWORD dwScore : {0ul, 5ul})
    for (int fEtw = 0; fEtw < 2 && !s_fFailed; ++fEtw)
    {
        s_rgDisplays = fGoodDisplay ? &goodDisplay : &badDisplay;
        s_cDisplays = 1;
        for (int i = 0; i < 4; ++i)
            s_rgProperties[i] = {1, 1, (DWORD)((iProperties >> i) & 1)};
        s_fQueryResult = fQuery != 0;
        s_dwQueryValue = dwQueryValue;
        s_iMilFail = -1;
        s_dwWaitResult = 0;
        s_fGotMessage = 1;
        memset(&s_message, 0, sizeof(s_message));
        s_message.type = 4;
        s_message.tier.dwHardwareTier = dwTier;
        s_message.tier.uMajorVersion = 2;
        s_message.tier.cBitsPerPixel = 32;
        s_message.tier.fRemoteCapable = s_message.tier.fConsoleCapable = TRUE;
        s_message.tier.cxMaxTexture = s_message.tier.cyMaxTexture = 8192;
        s_dwPolicy = dwPolicy;
        s_rghrAssessment[0] = s_rghrAssessment[1] = S_OK;
        s_rgdwScore[0] = s_rgdwScore[1] = dwScore;

        HostState state = c_stateDefault;
        state.uProtocol = uProtocol;
        state.fRemote = uProtocol == 1;
        state.fEtw = fEtw != 0;
        if (uProtocol == 1 && !(iProperties & 1))
        {
            // ../docs/rdp-plan.md D7: a remote session without the WPF channel is judged as Windows 7 judged one with it.
            GraphicsCapabilities ours, orig;
            memset(&ours, 0x5A, sizeof(ours));
            memset(&orig, 0x5A, sizeof(orig));
            Fakes::Reset();
            Prepare(s_ours, state);
            bool fOurs = s_ours.pfnVerify(c_pChannel, &ours);
            s_rgProperties[0].dwValue = 1;
            Fakes::Reset();
            Prepare(s_orig, state);
            bool fOrig = s_orig.pfnVerify(c_pChannel, &orig);
            CHECK_EQ(fOurs, fOrig);
            CHECK(memcmp(&ours, &orig, sizeof(ours)) == 0);
            continue;
        }
        Compare("VerifyGraphicsCapabilities", state, [](const Side &side) {
            GraphicsCapabilities capabilities;
            memset(&capabilities, 0x5A, sizeof(capabilities));
            bool f = side.pfnVerify(c_pChannel, &capabilities);
            AddCapabilities(capabilities);
            AddState(side, "result", f);
        });
    }
    s_dwPolicy = 0;
    CHECK(!s_fFailed);
}

// OpenDWM (../docs/rdp-plan.md I4): a console session with no display attached composes. dwmcore is not asked for a
// tier (it has none without a display) and nothing is assessed; no event is reported. Windows 7 refused it (0x4000232A).
TEST(VerifyGraphicsCapabilities_NoDisplay)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    const Display unattached = {0x800000, 0x5C0000, 32, 60, 1280, 800};
    for (int cDisplays = 0; cDisplays < 2; ++cDisplays)
    for (DWORD dwPolicy : {0ul, 1ul})
    {
        s_rgDisplays = &unattached;
        s_cDisplays = cDisplays;
        s_dwPolicy = dwPolicy;
        s_iMilFail = -1;
        Fakes::Reset();
        Prepare(s_ours, c_stateDefault);
        GraphicsCapabilities capabilities;
        memset(&capabilities, 0x5A, sizeof(capabilities));
        bool fVerified = s_ours.pfnVerify(c_pChannel, &capabilities);
        CHECK(fVerified);
        CHECK(capabilities.fVerified);
        CHECK_EQ(capabilities.dwReason, 0ul);
        CHECK(capabilities.fDisplayModesOk);
        CHECK_EQ(capabilities.cDisplays, 0u);
        CHECK_EQ(capabilities.cTotalPixels, 0u);
        CHECK(strstr(Fakes::Text(), "MilResource_SendCommand") == nullptr);
        CHECK(strstr(Fakes::Text(), "ReportEvent") == nullptr);
    }
    s_dwPolicy = 0;
}

TEST(Diff_Remoting)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    static const WinstaProperty c_rgOptions[] = {{0, 1, 1}, {1, 0, 1}, {1, 1, 0}, {1, 1, 1}, {2, 1, 1}};
    for (const WinstaProperty &a : c_rgOptions)
    for (const WinstaProperty &b : c_rgOptions)
    for (const WinstaProperty &c : c_rgOptions)
    for (const WinstaProperty &d : c_rgOptions)
    for (int fEtw = 0; fEtw < 2 && !s_fFailed; ++fEtw)
    {
        s_rgProperties[0] = a;
        s_rgProperties[1] = b;
        s_rgProperties[2] = c;
        s_rgProperties[3] = d;
        HostState state = c_stateDefault;
        state.fEtw = fEtw != 0;
        // ../docs/rdp-plan.md D7: the WPF channel (the first property) no longer decides. With it on, both trace alike;
        // with it off, ours answers as the original does with it on (the trace differs only in the event's fWpf).
        if (a.fResult == 1 && a.wType == 1 && a.dwValue)
        {
            Compare("IsRemotingEnabled", state, [](const Side &side) { AddState(side, "result", side.pfnRemoting()); });
        }
        else
        {
            Fakes::Reset();
            Prepare(s_ours, state);
            bool fOurs = s_ours.pfnRemoting();
            s_rgProperties[0] = {1, 1, 1};
            Fakes::Reset();
            Prepare(s_orig, state);
            bool fOrig = s_orig.pfnRemoting();
            CHECK_EQ(fOurs, fOrig);
        }
    }

    for (int fResult = 0; fResult < 2; ++fResult)
    for (DWORD dwValue : {0ul, 1ul, 0x100ul})
    {
        s_fQueryResult = fResult != 0;
        s_dwQueryValue = dwValue;
        Compare("VerifyRemotingPolicy", c_stateDefault, [](const Side &side) { AddState(side, "result", side.pfnRemotingPolicy()); });
    }
    CHECK(!s_fFailed);
}

TEST(Diff_SysmemThresholds)
{
    if (!OrigDwm::Load())
        return;
    HostFixture fixture;

    for (UINT uPercent = 0; uPercent <= 60; ++uPercent)
    for (int fLocking = 0; fLocking < 2; ++fLocking)
    for (DWORD dwPreferences : {3ul, 0x43ul})
    {
        memset(&s_message, 0, sizeof(s_message));
        s_message.type = 0xC;
        s_message.uSysMemPercent = uPercent;
        HostState state = c_stateDefault;
        state.fLocking = fLocking != 0;
        state.dwPreferences = dwPreferences;
        CompareEveryFault("HandleSysmemUsageNotification", state, [](const Side &side) {
            HRESULT hr = side.pfnTriggered(&s_message);
            AddState(side, "hr", hr);
        });
    }
    CHECK(!s_fFailed);
}

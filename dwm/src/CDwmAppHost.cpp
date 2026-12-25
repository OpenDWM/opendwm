#include "CDwmAppHost.h"

#include <imm.h>
#include <string.h>
#include <uxtheme.h>
#include <wchar.h>

#include "CEventHandle.h"
#include "CEventLogHandle.h"
#include "CProcessHandle.h"
#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "platform/ThemeSource.h"
#include <intrin.h>

#include "platform/CompositionRetry.h"
#include "platform/DisplayBroker.h"
#include "platform/Hosted.h"
#include "platform/Platform.h"
#include "platform/RemoteDisplay.h"
#include "platform/StartupGate.h"
#include "platform/Takeover.h"
#include "platform/UserKeys.h"

extern "C" HRESULT WINAPI WerSetFlags(DWORD dwFlags);

namespace
{
    const DWORD c_dwWinStationCurrentSession = 0xFFFFFFFF;
    const UINT c_uProtocolHibernating = 0xFFFF;
    const DWORD c_dwWakeMask = 0x4FF;   // QS_ALLINPUT before the SDK added QS_TOUCH and QS_POINTER

    const UINT c_uMsgTaskbarNotify = WM_USER;
    const UINT c_uMsgRegisterPowerNotification = WM_USER + 1;
    const UINT c_uMsgAppDisabledComposition = WM_USER + 2;
    const UINT c_uMsgRemoveDisabledNotification = WM_USER + 3;
    const UINT c_uMsgSettingsChangeDisabled = WM_USER + 4;
    const UINT c_uMsgReportEvent = WM_USER + 5;
    const UINT c_uMsgReportEventWithDword = WM_USER + 6;

    // 0x100014A40
    const DwordRegistrySetting c_rgPreferences[] = {
        {L"Composition", 0x01, 1},
        {L"UseDPIScaling", 0x02, 1},
        {L"AnimationsShiftKey", 0x04, 0},
        {L"DisableDynamicShutdownUI", 0x20, 0},
        {L"DisableLockingMemory", 0x40, 0},
    };

    // 0x100014B60
    const DwordRegistrySetting c_rgPolicies[] = {
        {L"DisallowAnimations", 0x01, 0},
        {L"DisallowColorizationColorChanges", 0x02, 0},
        {L"DisallowComposition", 0x04, 0},
        {L"DisallowFlip3D", 0x08, 0},
        {L"DefaultColorizationColorState", 0x10, 0},
    };

    const WCHAR c_szPolicyKey[] = L"Software\\Policies\\Microsoft\\Windows\\DWM";

    // In the original this is two function statics, one each in Initialize and InitializeSessionPort, set on first use.
    const LONG c_rgInitializeList[] = {(LONG)0x80070224};
    const LONG c_rgMilList[] = {(LONG)0x88980406};

    const GUID c_guidPowerSchemePersonality = {0x245D8541, 0x3943, 0x4422, {0xB0, 0x25, 0x13, 0xA7, 0x84, 0xF6, 0x79, 0xB7}};
    const GUID c_guidAcDcPowerSource = {0x5D3E9A59, 0xE9D5, 0x4B00, {0xA6, 0xBD, 0xFF, 0x34, 0xFF, 0x51, 0x65, 0x48}};
    const GUID c_guidMaxPowerSavings = {0xA1841308, 0x3541, 0x4FAB, {0xBC, 0x81, 0xF7, 0x15, 0x56, 0xF2, 0x0B, 0x4A}};
    const GUID c_guidTypicalPowerSavings = {0x381B4222, 0xF694, 0x41F0, {0x96, 0x85, 0xFF, 0x5B, 0xB2, 0x60, 0xDF, 0x2E}};
    const GUID c_guidMinPowerSavings = {0x8C5E7FDA, 0xE8BF, 0x4A96, {0x9A, 0x85, 0xA6, 0xE2, 0x3A, 0x8C, 0x63, 0x5C}};

    const GUID c_guidWpfEnable = {0xF4A5CA1D, 0x73C7, 0x4198, {0x81, 0xE9, 0x29, 0x83, 0x8C, 0x77, 0xC9, 0xFF}};
    const GUID c_guidRemoteAppsEnable = {0x4071886A, 0x50E9, 0x4275, {0xB4, 0x46, 0x68, 0x1B, 0x91, 0x7E, 0xF7, 0x02}};
    const GUID c_guidClientAllowsDwm = {0xF7C70251, 0xCA85, 0x4763, {0x98, 0x29, 0x7D, 0x5D, 0x35, 0xA4, 0x01, 0x7B}};
    const GUID c_guidClientAllowsThemes = {0x6116BB48, 0xBFD9, 0x426F, {0xA1, 0x7F, 0x8B, 0x78, 0xD0, 0x35, 0x6D, 0x8A}};

    // The original compares the two quadwords inline.
    bool SameGuid(const GUID &guid, const void *pv)
    {
        const ULONGLONG *pA = reinterpret_cast<const ULONGLONG *>(&guid);
        const ULONGLONG *pB = static_cast<const ULONGLONG *>(pv);
        return pA[0] == pB[0] && pA[1] == pB[1];
    }

    // The inlined guard at each TraceGraphicsCapabilities and RemotingCaps.
    void TraceCapabilities(ULONG uStage, bool fPassed)
    {
        if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, TraceGraphicsCapabilities))
            Template_qq(Microsoft_Windows_Dwm_DwmHandle, &TraceGraphicsCapabilities, uStage, fPassed);
    }

    bool IsConsoleProtocol()
    {
        return CDwmAppHost::s_protocolType == c_uProtocolHibernating || CDwmAppHost::s_protocolType == 0;
    }

    // What the winsta property query fills in. Only these two fields are read.
    struct WINSTA_PROPERTY
    {
        WORD wType;     // +0x00 1: a dword
        WORD rgwReserved[3];
        DWORD dwValue;  // +0x08
    };
    static_assert(offsetof(WINSTA_PROPERTY, dwValue) == 8, "WINSTA_PROPERTY layout");

    // One of IsRemotingEnabled's four identical blocks.
    bool GetSessionProperty(const GUID &guid)
    {
        WINSTA_PROPERTY *pProperty = nullptr;
        bool fValue = false;
        if (WinStationGetConnectionProperty(c_dwWinStationCurrentSession, &guid, reinterpret_cast<void **>(&pProperty)) == 1 &&
            pProperty->wType == 1)
        {
            fValue = pProperty->dwValue != 0;
        }
        if (pProperty)
            WinStationFreePropertyValue(pProperty);
        return fValue;
    }

    // The inlined loop of Cleanup: takes the handle out of the list, without the mutex, and leaves it open.
    void RemoveFromWaitList(HANDLE h)
    {
        DynArrayUntracked<HANDLE> &rgHandles = CDwmAppHost::s_rgWaitHandles;
        UINT i = 0;
        for (; i < rgHandles.GetCount(); ++i)
        {
            if (h == rgHandles[i])
                break;
        }
        if (i < rgHandles.GetCount())
        {
            for (; i < rgHandles.GetCount() - 1; ++i)
                rgHandles[i] = rgHandles[i + 1];
            --rgHandles.m_cCount;
        }
    }
}

#define CHECK_HOST_HR(hr, line) \
    MilInstrumentationCheckHR(5, MILINSTRUMENTATIONHRESULTLIST, ARRAYSIZE(MILINSTRUMENTATIONHRESULTLIST), hr, line)

const LONG CDwmAppHost::MILINSTRUMENTATIONHRESULTLIST[2] = {(LONG)0xD0000022, (LONG)0xD0000034};

// 0x100005A48, 0x1000049A8: the dynamic initializers of the two ports.
CDwmCS CDwmAppHost::s_csRun;
CSessionPort CDwmAppHost::s_SessionPort;
CPortClient CDwmAppHost::s_ServicePort(0, nullptr);
SESSION_INIT CDwmAppHost::s_SessionInit;
CMutexHandle CDwmAppHost::s_hMutexWait;
DynArrayUntracked<HANDLE> CDwmAppHost::s_rgWaitHandles;
HINSTANCE CDwmAppHost::s_hInstance;
HWND CDwmAppHost::s_hWndNotify;
HANDLE CDwmAppHost::s_hPowerAcDcNotify;
HANDLE CDwmAppHost::s_hPowerPersonalityNotify;
DWORD CDwmAppHost::s_dwLpcThreadId;
DWORD CDwmAppHost::s_dwMsgThreadId;
UINT CDwmAppHost::s_protocolType;
DWORD CDwmAppHost::s_dwPolicies;
DWORD CDwmAppHost::s_dwPreferences;
DWORD CDwmAppHost::s_compositionAssessmentResult;
DWORD CDwmAppHost::s_dwLastEventID;
DWORD CDwmAppHost::s_dwCompositionDisabledDueToSysmemLimit;
CDwmAppHost::POWERSAVESTATE CDwmAppHost::s_PowerSaveState;
ULONGLONG CDwmAppHost::s_ullMostRecentExceededNotification;
bool CDwmAppHost::s_fLockingAllocations;
bool CDwmAppHost::s_fCapabilityOverriddenByPolicy;
bool CDwmAppHost::s_fIsCompositedTheme;
bool CDwmAppHost::s_fInRemoteSession;
bool CDwmAppHost::s_fCapabilityOverriddenByDwmHost;
bool CDwmAppHost::s_fRenderThreadFailure;
bool CDwmAppHost::s_fProcessingModeChange;
bool CDwmAppHost::s_fCompositionOnlyStateEnsured;
bool CDwmAppHost::s_fCompositionEnabledByPolicy;
bool CDwmAppHost::s_fCompositionDisabledDueToPoorPerformance;
bool CDwmAppHost::s_fIsStarterEdition;
bool CDwmAppHost::s_fAssessmentRecommendsOpaqueBlend;
bool CDwmAppHost::s_fPowerStateRecommendsOpaqueBlend;
bool CDwmAppHost::s_fOnBatteryPower;
bool CDwmAppHost::s_fIgnoreCompositionTimeExceeded;
bool CDwmAppHost::s_fDeliberateTermination;
CSysmemLimitChoicesUI CDwmAppHost::s_sysmemLimitChoicesUI;
CShutdownCompositionUI CDwmAppHost::s_resourceBasedShutdownUI;
CDisabledCompositionUI CDwmAppHost::s_disabledCompositionUI;
CDisqualifiedNotification CDwmAppHost::s_disqualifiedNotification;
CDisabledCompositionNotification CDwmAppHost::s_disabledCompositionNotification;
CSysmemLimitNotification CDwmAppHost::s_sysmemLimitNotification;
bool g_fSqmOptInCached;
bool g_fSqmOptedIn;

// ---- process --------------------------------------------------------------------------------------------------------

// 0x100005024 CDwmAppHost::Initialize
HRESULT CDwmAppHost::Initialize(HINSTANCE hInstance)
{
    HRESULT hr = S_OK;
    UINT uLine;
    bool fWin32 = false;
    CEventHandle hEvent;

    s_hInstance = hInstance;

    SetLastError(0);
    if (!ImmDisableIME(0xFFFFFFFF))
    {
        fWin32 = true;
        uLine = 91;
    }
    else if (FAILED(hr = WerSetFlags(8)))
    {
        uLine = 94;
    }
    else
    {
        SetLastError(0);
        if (!HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0))
        {
            fWin32 = true;
            uLine = 97;
        }
        else
        {
            McGenEventRegister(&Microsoft_Windows_Dwm_Udwm_Provider, McGenControlCallbackV2,
                               &Microsoft_Windows_Dwm_Udwm_Provider_Context, &Microsoft_Windows_Dwm_UdwmHandle);
            McGenEventRegister(&WERSVC_TRIGGER_PROVIDER_GUID, McGenControlCallbackV2, &WERSVC_TRIGGER_PROVIDER_GUID_Context,
                               &Microsoft_Windows_Feedback_Service_TriggerProviderHandle);
            SetUnhandledExceptionFilter(OnUnhandledException);

            SetLastError(0);
            if (!SetProcessShutdownParameters(2, 1))
            {
                fWin32 = true;
                uLine = 108;
            }
            else
            {
                HANDLE h;
                if (FAILED(hr = s_rgWaitHandles.Grow(sizeof(HANDLE), 1, FALSE)))
                    uLine = 111;
                else if (FAILED(hr = hEvent.Create(FALSE, FALSE, nullptr)))
                    uLine = 114;
                else if (h = hEvent.Detach(), FAILED(hr = s_rgWaitHandles.Add(h)))
                    uLine = 115;
                else if (FAILED(hr = hEvent.Create(FALSE, FALSE, nullptr)))
                    uLine = 118;
                else if (h = hEvent.Detach(), FAILED(hr = s_rgWaitHandles.Add(h)))
                    uLine = 119;
                else if (FAILED(hr = s_hMutexWait.Create(FALSE, nullptr)))
                    uLine = 122;
                else
                {
                    s_dwMsgThreadId = GetCurrentThreadId();
                    if (FAILED(hr = InitializeWindow()))
                        uLine = 127;
                    else if (FAILED(hr = InitializeSessionPort()))
                        uLine = 130;
                    else
                        return hr;
                }
            }
        }
    }

    if (fWin32)
        hr = HrFromLastError();
    MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hr, uLine);
    return hr;
}

// 0x100003FC8 CDwmAppHost::InitializeWindow
HRESULT CDwmAppHost::InitializeWindow()
{
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = NotifyWndProc;
    wc.hInstance = s_hInstance;
    wc.lpszClassName = L"Dwm";

    SetLastError(0);
    if (!RegisterClassExW(&wc))
    {
        HRESULT hr = HrFromLastError();
        CHECK_HOST_HR(hr, 159);
        return hr;
    }

    SetLastError(0);
    s_hWndNotify = CreateWindowExW(0, L"Dwm", L"DWM Notification Window", WS_POPUP | WS_MINIMIZE, 0, 0, 0, 0, nullptr, nullptr,
                                   s_hInstance, nullptr);
    if (!s_hWndNotify)
    {
        HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        if (hr >= 0)
            hr = CheckGUIHandleQuota(1, E_OUTOFMEMORY, MILERR_WIN32ERROR);
        CHECK_HOST_HR(hr, 173);
        return hr;
    }

    CSystrayNotification::s_hwndParent = s_hWndNotify;
    CSystrayNotification::s_hInstance = s_hInstance;
    return S_OK;
}

// 0x10000550C CDwmAppHost::InitializeSessionPort
HRESULT CDwmAppHost::InitializeSessionPort()
{
    LONG hrReply = E_FAIL;
    WCHAR szPortName[59];
    memset(szPortName, 0, sizeof(szPortName));

    HRESULT hr = s_SessionPort.InitializePort(s_hWndNotify, szPortName, ARRAYSIZE(szPortName));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hr, 654);
        return hr;
    }

    // PORT10: 10240 has no uxsms (dwminit in winlogon launches the DWM and watches it), and a hosted process has no
    // parent service at all (docs/win10-plan.md, Phase 3). There is no SESSION_INIT to ask for: s_SessionInit stays
    // zero, which no sender's pid matches, so in hosted mode BeginExit's check never fires. The takeover's DWM ends on
    // winlogon's exit request instead, and when OpenDWM is no longer the chosen DWM (CSessionPort::WatchChoice).
    if (Takeover::IsTakeover())
        s_SessionPort.WatchChoice();
    if (!Platform::IsWin7() || Hosted::IsHosted())
        return S_OK;

    hr = s_ServicePort.ConnectWithName(L"\\UxSmsApiPort", nullptr);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hr, 667);
        return hr;
    }

    hr = s_ServicePort.SendComplexSyncRequest(1, szPortName, sizeof(szPortName), &s_SessionInit, sizeof(s_SessionInit), &hrReply);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hr, 677);
        return hr;
    }

    if (FAILED(hrReply))
    {
        MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hrReply, 0x2AC);
        return hrReply;
    }

    hr = s_SessionPort.SetSessionInitInfo(s_SessionInit);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgInitializeList, ARRAYSIZE(c_rgInitializeList), hr, 686);
    return hr;
}

// 0x1000019B0 CDwmAppHost::Run
HRESULT CDwmAppHost::Run()
{
    HRESULT hr = S_OK;

    OnThemeChanged();
    s_SessionPort.NotifySettingsChange(11);
    // PORT10: on Windows 10 the loop makes this process input-idle, which is when winlogon goes on to LogonUI: not
    // before OnThemeChanged's first ProcessModeChange has composed, or decided not to (platform/StartupGate.h).
    StartupGate::WaitForFirstModeDecision();

    for (;;)
    {
        MSG msg;
        memset(&msg, 0, sizeof(msg));
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (msg.message == WM_QUIT)
        {
            if (s_hWndNotify)
                OnClose();
            return hr;
        }

        hr = WaitForAndProcessEvent();
        if (FAILED(hr))
        {
            CHECK_HOST_HR(hr, 0x3F4);
            return hr;
        }
    }
}

// 0x100001A28 CDwmAppHost::WaitForAndProcessEvent
HRESULT CDwmAppHost::WaitForAndProcessEvent()
{
    HRESULT hr = S_OK;
    DWORD dwExitCode;
    CMutexHandle hMutex(s_hMutexWait.Get());
    hMutex.Wait(INFINITE);

    DWORD cHandles = s_rgWaitHandles.GetCount();
    DWORD dwResult = MsgWaitForMultipleObjectsEx(cHandles, s_rgWaitHandles.GetData(), INFINITE, c_dwWakeMask, MWMO_INPUTAVAILABLE);
    if (dwResult == WAIT_FAILED)
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 877);
    }
    else if (dwResult != WAIT_OBJECT_0 && dwResult != WAIT_OBJECT_0 + cHandles)
    {
        if (dwResult >= cHandles)
            FatalError(E_UNEXPECTED, true);

        HANDLE h = s_rgWaitHandles[dwResult];
        if (h == s_resourceBasedShutdownUI.m_hThread.Get())
        {
            hr = s_resourceBasedShutdownUI.GetExitCode(&dwExitCode);
            if (FAILED(hr))
            {
                CHECK_HOST_HR(hr, 895);
            }
            else
            {
                RemoveAndCloseWaitHandle(s_resourceBasedShutdownUI.m_hThread);
                hr = ProcessModalUIThreadResult(dwExitCode);
                if (FAILED(hr))
                    CHECK_HOST_HR(hr, 897);
            }
        }
        else if (h == s_sysmemLimitChoicesUI.m_hThread.Get())
        {
            hr = s_sysmemLimitChoicesUI.GetExitCode(&dwExitCode);
            if (FAILED(hr))
            {
                CHECK_HOST_HR(hr, 901);
            }
            else
            {
                RemoveAndCloseWaitHandle(s_sysmemLimitChoicesUI.m_hThread);
                hr = ProcessSysmemLimitUIChoice(dwExitCode);
                if (FAILED(hr))
                    CHECK_HOST_HR(hr, 903);
            }
        }
    }

    if (hMutex.IsValid())
    {
        hMutex.Release();
        hMutex.Detach();
    }
    return hr;
}

// 0x10000E5E4 CDwmAppHost::AddWaitHandle
// The first event wakes the main thread, which lets go of the mutex.
HRESULT CDwmAppHost::AddWaitHandle(CSynchronizableHandle &handle)
{
    HANDLE hWake = s_rgWaitHandles[0];
    CMutexHandle hMutex(s_hMutexWait.Get());
    if (hWake)
        hMutex.SignalAndWait(hWake, INFINITE);
    else
        hMutex.Wait(INFINITE);

    HANDLE h = handle.Get();
    HRESULT hr = s_rgWaitHandles.Add(h);

    if (hMutex.IsValid())
    {
        hMutex.Release();
        hMutex.Detach();
    }
    return hr;
}

// 0x10000E674 CDwmAppHost::RemoveAndCloseWaitHandle
void CDwmAppHost::RemoveAndCloseWaitHandle(CSynchronizableHandle &handle)
{
    HANDLE hWake = s_rgWaitHandles[0];
    CMutexHandle hMutex(s_hMutexWait.Get());
    if (hWake)
        hMutex.SignalAndWait(hWake, INFINITE);
    else
        hMutex.Wait(INFINITE);

    RemoveFromWaitList(handle.Get());
    handle.Close();

    if (hMutex.IsValid())
    {
        hMutex.Release();
        hMutex.Detach();
    }
}

// 0x10000E7BC CDwmAppHost::Cleanup
// s_sysmemLimitChoicesUI is left alone, as in the original.
void CDwmAppHost::Cleanup()
{
    if (s_resourceBasedShutdownUI.IsActive())
        RemoveFromWaitList(s_resourceBasedShutdownUI.m_hThread.Get());
    s_resourceBasedShutdownUI.CTaskDialog::Cleanup();

    if (s_disabledCompositionUI.IsActive())
        RemoveFromWaitList(s_disabledCompositionUI.m_hThread.Get());
    s_disabledCompositionUI.CTaskDialog::Cleanup();

    for (UINT i = 0; i < s_rgWaitHandles.GetCount(); ++i)
    {
        CSynchronizableHandle h(s_rgWaitHandles[i]);
        h.Close();
    }
    s_rgWaitHandles.m_cCount = 0;
    s_rgWaitHandles.ShrinkToSize(sizeof(HANDLE));

    McGenEventUnregister(&Microsoft_Windows_Feedback_Service_TriggerProviderHandle);
    McGenEventUnregister(&Microsoft_Windows_Dwm_UdwmHandle);
    s_SessionPort.TerminatePort();
}

// 0x10000E960 CDwmAppHost::OnClose
void CDwmAppHost::OnClose()
{
    EnterCriticalSection(&s_csRun);
    if (s_hWndNotify)
    {
        s_SessionPort.SwitchRedirectionState(RedirectionStateSwitchInput::Shutdown, true);
        UnregisterPowerSettingNotification(s_hPowerAcDcNotify);
        UnregisterPowerSettingNotification(s_hPowerPersonalityNotify);
        HWND hWnd = s_hWndNotify;
        s_hWndNotify = nullptr;
        DestroyWindow(hWnd);
        PostQuitMessage(0);
    }
    LeaveCriticalSection(&s_csRun);
}

// 0x10000E9E0 CDwmAppHost::BeginExit
void CDwmAppHost::BeginExit()
{
    Exit(0xC00002FE);
}

// 0x10000EA00 CDwmAppHost::Exit
void CDwmAppHost::Exit(UINT uExitCode)
{
    // PORT10: hosted mode and a logged takeover record why the process ended (docs/win10-plan.md, Phase 4).
    Hosted::Log(L"exit 0x%08X caller %p", uExitCode, _ReturnAddress());
    // PORT10: the session's display broker ends before the next DWM starts its own (platform/DisplayBroker.h).
    Platform::StopDisplayBroker();
    ReportEventWithDword(EVENTLOG_INFORMATION_TYPE, 0x40002331, uExitCode);
    McGenEventUnregister(&Microsoft_Windows_Dwm_DwmHandle);
    ExitProcess(uExitCode);
}

// 0x10000EA40 CDwmAppHost::FatalError
void CDwmAppHost::FatalError(HRESULT hr, bool fUnexpected)
{
    if (fUnexpected)
        MilUnexpectedError(hr, L"CDwmAppHost::FatalError");
    ReportEventWithDword(EVENTLOG_ERROR_TYPE, 0xC000233C, hr);
    Exit(hr);
}

// 0x10000E450 CDwmAppHost::OnUnhandledException
LONG WINAPI CDwmAppHost::OnUnhandledException(EXCEPTION_POINTERS *pExceptionPointers)
{
    const EXCEPTION_RECORD *pRecord = pExceptionPointers->ExceptionRecord;
    if (pRecord->ExceptionCode == 0x8898009F && pRecord->NumberParameters != 0)
    {
        HRESULT hr = (HRESULT)pRecord->ExceptionInformation[0];
        if (IsOOM(hr))
            FatalError(hr, true);
    }
    MilUnexpectedError(E_UNEXPECTED, L"CDwmAppHost::OnUnhandledException");
    return EXCEPTION_CONTINUE_SEARCH;
}

// ---- eligibility ----------------------------------------------------------------------------------------------------

// 0x10000289C CDwmAppHost::ProcessModeChange
HRESULT CDwmAppHost::ProcessModeChange()
{
    HRESULT hr;
    DWORD dwEvent = 0;
    bool fEnabled = false;

    EnterCriticalSection(&s_csRun);
    bool fRemote = !IsConsoleProtocol();

    ReadRegistrySettings(c_szDwmRegistryKey, c_rgPreferences, ARRAYSIZE(c_rgPreferences), true, &s_dwPreferences);
    ReadRegistrySettings(c_szPolicyKey, c_rgPolicies, ARRAYSIZE(c_rgPolicies), false, &s_dwPolicies);
    s_fCapabilityOverriddenByPolicy = (s_dwPolicies & 4) != 0;

    if ((s_dwPolicies & 4) != 0 || s_fCapabilityOverriddenByDwmHost)
        dwEvent = 0x40002334;
    else if (s_fCompositionDisabledDueToPoorPerformance)
        dwEvent = 0x4000233A;
    else if (s_dwCompositionDisabledDueToSysmemLimit)
        dwEvent = s_dwCompositionDisabledDueToSysmemLimit;
    else if (!s_fIsCompositedTheme)
        dwEvent = 0x4000232B;
    else if ((s_dwPreferences & 1) == 0)
        dwEvent = 0x4000233B;
    else if (s_protocolType != c_uProtocolHibernating)
    {
        if (s_fRenderThreadFailure)
        {
            dwEvent = 0x4000232A;
        }
        else
        {
            if (GetSystemMetrics(SM_STARTER))
            {
                s_fIsStarterEdition = true;
            }
            else
            {
                hr = EnsureCompositionOnlyState();
                if (FAILED(hr))
                {
                    CHECK_HOST_HR(hr, 0x22E);
                    LeaveCriticalSection(&s_csRun);
                    StartupGate::ModeDecided();     // PORT10: Run waits for the first decision (StartupGate.h)
                    return hr;
                }
            }
            fEnabled = true;
        }
    }

    if (dwEvent)
        ReportEventAsync(EVENTLOG_INFORMATION_TYPE, dwEvent, nullptr);

    s_fCompositionEnabledByPolicy = fEnabled;
    bool fRemoteChanged = s_fInRemoteSession != fRemote;
    s_fInRemoteSession = fRemote;

    hr = s_SessionPort.SwitchRedirectionState(static_cast<RedirectionStateSwitchInput::Enum>(fRemoteChanged), false);
    if (FAILED(hr))
        CHECK_HOST_HR(hr, 0x24D);
    else
        s_fCapabilityOverriddenByDwmHost = false;

    LeaveCriticalSection(&s_csRun);
    StartupGate::ModeDecided();     // PORT10: Run waits for the first decision (StartupGate.h)
    return hr;
}

// 0x100002758 CDwmAppHost::ReadRegistrySettings
// The original has cSettings built in as 5, and takes each value from the first key that has it as a dword.
void CDwmAppHost::ReadRegistrySettings(const WCHAR *pszSubKey, const DwordRegistrySetting *pSettings, UINT cSettings,
                                       bool fCurrentUserFirst, DWORD *pdwFlags)
{
    DWORD dwFlags = *pdwFlags;
    HKEY hKeyMachine = nullptr;
    RegOpenKeyExW(HKEY_LOCAL_MACHINE, pszSubKey, 0, KEY_QUERY_VALUE, &hKeyMachine);
    HKEY hKeyUser = nullptr;
    // PORT10: the user's key (platform/UserKeys.h). The user's value comes first for preferences and last for
    // policies, which is how the two calls differ.
    UserKeys::Open(!fCurrentUserFirst, pszSubKey, KEY_QUERY_VALUE, &hKeyUser);

    HKEY rghKeys[2] = {hKeyMachine, hKeyUser};
    if (fCurrentUserFirst)
    {
        rghKeys[0] = hKeyUser;
        rghKeys[1] = hKeyMachine;
    }

    for (UINT i = 0; i < cSettings; ++i)
    {
        DWORD dwData = 0;
        bool fFound = false;
        for (UINT iKey = 0; iKey < ARRAYSIZE(rghKeys) && !fFound; ++iKey)
        {
            DWORD dwType;
            DWORD cbData = sizeof(dwData);
            fFound = rghKeys[iKey] &&
                     RegQueryValueExW(rghKeys[iKey], pSettings[i].pszValue, nullptr, &dwType, (BYTE *)&dwData, &cbData) == ERROR_SUCCESS &&
                     dwType == REG_DWORD;
        }

        if (fFound ? dwData : pSettings[i].dwDefault)
            dwFlags |= pSettings[i].dwFlag;
        else
            dwFlags &= ~pSettings[i].dwFlag;
    }

    *pdwFlags = dwFlags;
    if (hKeyUser)
        RegCloseKey(hKeyUser);
    if (hKeyMachine)
        RegCloseKey(hKeyMachine);
}

// PORT10: not in the original (10240 dwm.exe CSettingsManager::PropagateUserLogon 0x140002A20 re-reads its bits the same
// way). From Windows 10 on, the user's settings keys arrive after ProcessModeChange has read the preferences and
// policies (docs/win10-plan.md section 6). The receive shim calls this when they change, so that the bits read at run
// time, and those the next StartupInfo carries, are the user's. Whether to compose stays ProcessModeChange's decision.
void CDwmAppHost::RereadRegistrySettings()
{
    EnterCriticalSection(&s_csRun);
    ReadRegistrySettings(c_szDwmRegistryKey, c_rgPreferences, ARRAYSIZE(c_rgPreferences), true, &s_dwPreferences);
    ReadRegistrySettings(c_szPolicyKey, c_rgPolicies, ARRAYSIZE(c_rgPolicies), false, &s_dwPolicies);
    LeaveCriticalSection(&s_csRun);
}

// 0x100002D48 CDwmAppHost::EnsureCompositionOnlyState
// Once: the version check, and the power registration, which has to happen on the window's thread.
HRESULT CDwmAppHost::EnsureCompositionOnlyState()
{
    HRESULT hr = S_OK;
    if (!s_fCompositionOnlyStateEnsured)
    {
        hr = DwmVersionCheck(0x1EB79ED4);
        if (FAILED(hr))
        {
            CHECK_HOST_HR(hr, 0x3BE);
        }
        else
        {
            PostMessageW(s_hWndNotify, c_uMsgRegisterPowerNotification, 0, 0);
            s_fCompositionOnlyStateEnsured = true;
        }
    }
    return hr;
}

// 0x100002BE0 CDwmAppHost::VerifyGraphicsCapabilities
bool CDwmAppHost::VerifyGraphicsCapabilities(MIL_CHANNEL__ *pChannel, GraphicsCapabilities *pCapabilities)
{
    bool fVerified = false;
    bool fAssessed = false;
    pCapabilities->dwReason = 0x4000232A;

    if (VerifyDisplayModesViaGDI(pCapabilities))
    {
        // OpenDWM (docs/rdp-plan.md D7): a Windows 7 remote session composes when its client and the server's policy
        // allow it. Windows 10 builds have no remote rules: 10240's win32k sends no protocol change, so a remote session
        // stays on the console protocol and composes whenever the general switches allow it.
        if (IsConsoleProtocol() || (IsRemotingEnabled() && VerifyRemotingPolicy()))
        {
            if (pCapabilities->cDisplays == 0)
            {
                // OpenDWM (docs/rdp-plan.md I4): without a display there is no tier to ask dwmcore for (it answers
                // none) and nothing to assess. Composition starts; the display's arrival checks again
                // (CRedirectionState::HandlePolicyOrModeChange).
                pCapabilities->dwReason = 0;
                pCapabilities->fDisplayModesOk = true;
                pCapabilities->fAssessmentRecommendsOpaque = false;
                pCapabilities->cxMaxTexture = 0;
                pCapabilities->cyMaxTexture = 0;
                fVerified = true;
                fAssessed = true;
            }
            else if (VerifyDisplayModesViaMIL(pChannel, pCapabilities))
            {
                pCapabilities->dwReason = 0;
                fVerified = VerifyGraphicsAssesment(pCapabilities, !IsConsoleProtocol());
                fAssessed = true;
            }
        }
        else
        {
            pCapabilities->dwReason = 0x40002337;
        }
    }

    if (!fAssessed)
        pCapabilities->fDisplayModesOk = false;
    if (!fVerified)
        ReportEventAsync(EVENTLOG_INFORMATION_TYPE, pCapabilities->dwReason, nullptr);

    pCapabilities->fVerified = fVerified;
    TraceCapabilities(5, fVerified);
    return fVerified;
}

// 0x100002CA0 CDwmAppHost::VerifyDisplayModesViaGDI
bool CDwmAppHost::VerifyDisplayModesViaGDI(GraphicsCapabilities *pCapabilities)
{
    bool fOk = false;
    UINT cAttached = 0;
    UINT cDisplays = 0;
    UINT cTotalPixels = 0;
    UINT cLargestPixels = 0;
    DWORD cxLargest = 0;
    DWORD cyLargest = 0;
    DISPLAY_DEVICEW device;
    memset(device.DeviceName, 0, sizeof(device) - offsetof(DISPLAY_DEVICEW, DeviceName));

    pCapabilities->fDisplayModesOk = false;

    for (DWORD iDevice = 0;; ++iDevice)
    {
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, iDevice, &device, 2))
            break;
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) == 0)
            continue;
        ++cAttached;

        fOk = (device.StateFlags & 0x2000000) == 0;
        if (!fOk)
        {
            pCapabilities->dwReason = 0x4000232A;
            break;
        }

        fOk = (device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) == 0;
        if (!fOk)
        {
            if (WinSqmIsOptedIn_CachedInDwm())
                SQMMirrorDriverName(device.DeviceString);
            pCapabilities->dwReason = 0x40002333;
            break;
        }

        DEVMODEW mode;
        memset(&mode, 0, sizeof(mode));
        mode.dmSize = sizeof(mode);
        EnumDisplaySettingsW(device.DeviceName, ENUM_CURRENT_SETTINGS, &mode);

        fOk = (mode.dmFields & 0x5C0000) == 0x5C0000;
        if (!fOk)
        {
            pCapabilities->dwReason = 0x40002336;
            break;
        }

        if (WinSqmIsOptedIn_CachedInDwm() && (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0)
        {
            CWmiEdidInfo edidInfo;
            edidInfo.RecordEdidInfo(device.DeviceName, mode.dmPelsWidth, mode.dmPelsHeight, mode.dmLogPixels);
        }

        ++cDisplays;
        UINT cPixels = mode.dmPelsHeight * mode.dmPelsWidth;
        cTotalPixels += cPixels;
        if (cPixels > cLargestPixels)
        {
            cyLargest = mode.dmPelsHeight;
            cxLargest = mode.dmPelsWidth;
            cLargestPixels = cPixels;
        }

        fOk = mode.dmBitsPerPel == 32;
        if (!fOk)
        {
            pCapabilities->dwReason = 0x4000232C;
            break;
        }

        // OpenDWM (docs/rdp-plan.md step 4): the session's remote display (platform/RemoteDisplay.h), which dwmcore
        // composes off screen for rdsdwmdr, is no WDDM device and passes without the flag. Windows 7 refused every
        // display without it on the console protocol, and 10240's remote sessions are on it: its win32k sends no
        // protocol change (Windows 7's 0x40000032).
        if (IsConsoleProtocol() && !Platform::IsRemoteDisplayDriver(device.DeviceString))
        {
            fOk = (device.StateFlags & 0x800000) != 0;
            if (!fOk)
            {
                pCapabilities->dwReason = 0x4000232F;
                break;
            }
        }

        fOk = mode.dmDisplayFrequency > 10;
        if (!fOk)
        {
            pCapabilities->dwReason = 0x4000232E;
            break;
        }
    }

    // OpenDWM (docs/rdp-plan.md Q7, I4): a session with no display attached passes. Windows 7 waited here for one
    // (reason 0x4000232A, event 9002), but RdpIdd's monitor arrives only once the session's DWM has started, as
    // Windows 10's dwm.exe does at once, with no display check. Composition starts without a display.
    if (cAttached == 0)
        fOk = true;

    pCapabilities->cxLargestDisplay = cxLargest;
    pCapabilities->cyLargestDisplay = cyLargest;
    pCapabilities->cDisplays = cDisplays;
    pCapabilities->cTotalPixels = cTotalPixels;
    TraceCapabilities(1, fOk);
    return fOk;
}

// 0x100003438 CDwmAppHost::VerifyDisplayModesViaMIL
bool CDwmAppHost::VerifyDisplayModesViaMIL(MIL_CHANNEL__ *pChannel, GraphicsCapabilities *pCapabilities)
{
    EnterCriticalSection(&s_csRun);

    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    bool fOk = false;
    bool fFailed = false;

    // The tier request, command 9.
    DWORD rgdwCommand[2] = {9, 1};
    HRESULT hr = MilResource_SendCommand(rgdwCommand, sizeof(rgdwCommand), pChannel);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), hr, 0xA4);
    }
    else if (FAILED(hr = MilChannel_CommitChannel(pChannel)))
    {
        MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), hr, 0xA5);
    }
    else
    {
        int fGotMessage = 0;
        DWORD dwWaitResult = 0xFFFFFFFF;
        UINT uLine = 0;
        hr = MilComposition_WaitForNextMessage(pChannel, 0, nullptr, FALSE, INFINITE, &dwWaitResult);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), hr, 0xB7);
        }
        else if (dwWaitResult != 0)
        {
            uLine = 198;
        }
        else if (FAILED(hr = MilComposition_PeekNextMessage(pChannel, &message, sizeof(message), &fGotMessage)))
        {
            MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), hr, 0xC0);
        }
        else if (dwWaitResult != 0 || !fGotMessage)
        {
            uLine = 198;
        }
        else if (message.type == 6)
        {
            MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), 0x88980406, 0xCA);
            fFailed = true;
        }
        else if (message.type != 4)
        {
            uLine = 207;
        }
        else if (message.tier.dwHardwareTier == 0)
        {
            pCapabilities->dwReason = 0x4000232F;
        }
        else if (message.tier.uMajorVersion < 2)
        {
            pCapabilities->dwReason = 0x40002330;
        }
        else if (message.tier.cBitsPerPixel != 32)
        {
            ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x4000232C, reinterpret_cast<DWORD *>(&message.tier.cBitsPerPixel));
            pCapabilities->dwReason = 0x4000232A;
        }
        else if (s_fInRemoteSession ? !message.tier.fRemoteCapable : !message.tier.fConsoleCapable)
        {
            pCapabilities->dwReason = 0x4000232D;
        }
        else if (pCapabilities->cxLargestDisplay > message.tier.cxMaxTexture ||
                 pCapabilities->cyLargestDisplay > message.tier.cyMaxTexture)
        {
            pCapabilities->dwReason = 0x40002344;
        }
        else
        {
            pCapabilities->cxMaxTexture = message.tier.cxMaxTexture;
            pCapabilities->cyMaxTexture = message.tier.cyMaxTexture;
            pCapabilities->rgdwTier[0] = message.tier.rgdwAssessment[0];
            pCapabilities->rgdwTier[1] = message.tier.rgdwAssessment[1];
            fOk = true;
        }

        if (uLine)
        {
            MilInstrumentationCheckHR(5, c_rgMilList, ARRAYSIZE(c_rgMilList), E_UNEXPECTED, uLine);
            fFailed = true;
        }
    }

    if (FAILED(hr) || fFailed)
        pCapabilities->dwReason = 0x4000232A;

    TraceCapabilities(3, fOk);
    LeaveCriticalSection(&s_csRun);
    return fOk;
}

// 0x100003320 CDwmAppHost::VerifyGraphicsAssesment
bool CDwmAppHost::VerifyGraphicsAssesment(GraphicsCapabilities *pCapabilities, bool fRemote)
{
    bool fResult = false;
    DWORD dwPolicy = 0;
    pCapabilities->dwReason = 0x4000232A;

    if (SUCCEEDED(DwmpGetAssessmentUsage(nullptr, &dwPolicy)))
    {
        bool fWithTransparency = false;
        bool fPassed = DoAssessment(pCapabilities->cDisplays, pCapabilities->cyLargestDisplay, pCapabilities->cxLargestDisplay,
                                    pCapabilities->cTotalPixels, pCapabilities->rgdwTier[0], pCapabilities->rgdwTier[1],
                                    &fWithTransparency);
        s_compositionAssessmentResult = fPassed ? fWithTransparency + 1 : 0;

        pCapabilities->fDisplayModesOk = true;
        pCapabilities->fAssessmentRecommendsOpaque = false;

        switch (dwPolicy)
        {
        case 0:     // automatic
            if (fRemote)
            {
                pCapabilities->dwReason = 0;
                fResult = true;
            }
            else if (fPassed)
            {
                pCapabilities->dwReason = 0;
                pCapabilities->fAssessmentRecommendsOpaque = !fWithTransparency;
                fResult = true;
            }
            else
            {
                pCapabilities->dwReason = 0x40002338;
            }
            break;

        case 1:     // forbid
            pCapabilities->dwReason = 0x40002339;
            break;

        case 2:     // force
            pCapabilities->dwReason = 0;
            fResult = true;
            break;
        }
    }

    TraceCapabilities(4, fResult);
    return fResult;
}

// 0x10000362C CDwmAppHost::DoAssessment
// With transparency first. The score of the call that passed decides.
bool CDwmAppHost::DoAssessment(UINT cDisplays, UINT cyDisplay, UINT cxDisplay, UINT cTotalPixels, UINT uTier0, UINT uTier1,
                               bool *pfWithTransparency)
{
    DWM_ASSESSMENT_INPUT input;
    input.cbSize = sizeof(input);
    input.dwVersion = 0;
    input.fWithTransparency = TRUE;
    input.cDisplays = cDisplays;
    input.cTotalPixels = cTotalPixels;
    input.cBytesPerPixel = 4;
    input.cxDisplay = cxDisplay;
    input.cyDisplay = cyDisplay;
    input.uTier0 = uTier0;
    input.uTier1 = uTier1;

    DWORD dwScore = 0;
    *pfWithTransparency = false;

    if (DwmpGetAssessment(&input, &dwScore) < 0 || dwScore == 0)
    {
        input.fWithTransparency = FALSE;
        HRESULT hr = DwmpGetAssessment(&input, &dwScore);
        if (hr < 0)
            dwScore = 0;
        if (dwScore == 0)
            return false;
    }

    *pfWithTransparency = input.fWithTransparency != 0;
    return true;
}

// 0x10000DEC0 CDwmAppHost::IsRemotingEnabled
// Whether the client lets a Windows 7 remote session compose (docs/rdp-plan.md D7): it allows desktop composition and
// themes, and the session is not RemoteApp. Windows 7 also required the WPF channel, which only says whether the client
// can draw Windows 7's remoted scene; a remote session is composed here now (D4, D8), so it is still read and traced
// but no longer decides.
bool CDwmAppHost::IsRemotingEnabled()
{
    bool fWpf = GetSessionProperty(c_guidWpfEnable);
    bool fRemoteApps = GetSessionProperty(c_guidRemoteAppsEnable);
    bool fClientDwm = GetSessionProperty(c_guidClientAllowsDwm);
    bool fClientThemes = GetSessionProperty(c_guidClientAllowsThemes);

    bool fEnabled = !fRemoteApps && fClientDwm && fClientThemes;

    if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, RemotingCaps))
        Template_qqqqq(Microsoft_Windows_Dwm_DwmHandle, &RemotingCaps, fEnabled, fWpf, fRemoteApps, fClientDwm, fClientThemes);
    return fEnabled;
}

// 0x10000E080 CDwmAppHost::VerifyRemotingPolicy
bool CDwmAppHost::VerifyRemotingPolicy()
{
    bool fAllowed = false;
    DWORD dwValue = 0;
    ULONG cbReturned;
    if (WinStationQueryInformationW(nullptr, c_dwWinStationCurrentSession, 0x26, &dwValue, sizeof(dwValue), &cbReturned))
        fAllowed = dwValue != 0;
    TraceCapabilities(2, fAllowed);
    return fAllowed;
}

// 0x10000E128 CDwmAppHost::SQMMirrorDriverName
void CDwmAppHost::SQMMirrorDriverName(WCHAR *pszName)
{
    WCHAR szName[64];
    StringCchCopyW(szName, ARRAYSIZE(szName), pszName);

    SQM_STREAM_ENTRY entry;
    entry.dwType = 2;
    entry.pszValue = szName[0] ? szName : L"(null)";
    WinSqmAddToStream(nullptr, 0xD14, 1, &entry);
}

// 0x1000068F0 CDwmAppHost::IsCompositionCapable
bool CDwmAppHost::IsCompositionCapable()
{
    if (s_fCapabilityOverriddenByPolicy)
        return false;
    return s_SessionPort.IsCompositionCapable();
}

// 0x10000E414 CDwmAppHost::IsCompositionActive
bool CDwmAppHost::IsCompositionActive()
{
    return s_SessionPort.IsCompositionActive();
}

// 0x10000E428 CDwmAppHost::IsCompositionBackOnSchedule
bool CDwmAppHost::IsCompositionBackOnSchedule()
{
    return GetTickCount64() - s_ullMostRecentExceededNotification > 75000;
}

// 0x10000E5B0 CDwmAppHost::Restart
void CDwmAppHost::Restart()
{
    s_fCompositionDisabledDueToPoorPerformance = false;
    s_dwCompositionDisabledDueToSysmemLimit = 0;
    s_fRenderThreadFailure = false;
    s_SessionPort.InvalidateGraphicsCapabilities();
    ProcessModeChange();
}

// ---- events ---------------------------------------------------------------------------------------------------------

// 0x100001B40 CDwmAppHost::NotifyWndProc
LRESULT CALLBACK CDwmAppHost::NotifyWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
    case WM_HOTKEY:
        return 0;

    case WM_DESTROY:
    case WM_CLOSE:
        OnClose();
        return 0;

    case WM_SYSCOLORCHANGE:
        OnSysColorChange();
        return 0;

    case WM_ENDSESSION:
        OnEndSession(wParam, lParam);
        return 0;

    case WM_SETTINGCHANGE:
        OnSettingChange(wParam, lParam);
        return 0;

    case WM_POWERBROADCAST:
        return OnPowerBroadcast(wParam, lParam);

    case WM_THEMECHANGED:
        OnThemeChanged();
        return 0;

    case c_uMsgTaskbarNotify:
        OnTaskbarNotify(wParam, lParam);
        return 0;

    case c_uMsgRegisterPowerNotification:
        OnRegisterPowerNotification();
        return 0;

    case c_uMsgAppDisabledComposition:
        OnNotifyAppDisabledComposition(wParam, lParam);
        return 0;

    case c_uMsgRemoveDisabledNotification:
        OnRemoveDisabledNotification();
        return 0;

    case c_uMsgSettingsChangeDisabled:
        OnNotifySettingsChangeDisabled();
        return 0;

    case c_uMsgReportEvent:
        OnReportEvent(wParam, 0, false);
        return 0;

    case c_uMsgReportEventWithDword:
        OnReportEvent(wParam, lParam, true);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

// 0x100001CD4 CDwmAppHost::OnSettingChange
void CDwmAppHost::OnSettingChange(WPARAM wParam, LPARAM lParam)
{
    const WCHAR *pszSection = reinterpret_cast<const WCHAR *>(lParam);
    if (!pszSection)
        return;
    if (wParam == SPI_SETBORDER || wParam == SPI_SETNONCLIENTMETRICS ||
        (wParam == SPI_SETWORKAREA && _wcsicmp(pszSection, L"devices") == 0))
    {
        s_SessionPort.NotifySettingsChange(3);
    }
}

// 0x100001DAC CDwmAppHost::OnTriggeredInfoNotification
HRESULT CDwmAppHost::OnTriggeredInfoNotification(const MIL_MESSAGE *pMessage)
{
    HRESULT hr = S_OK;
    EnterCriticalSection(&s_csRun);

    switch (pMessage->type)
    {
    case 4:
        if (s_fInRemoteSession || pMessage->tier.dwTierCaps == 0)
        {
            s_SessionPort.InvalidateGraphicsCapabilities();
            hr = ProcessModeChange();
            if (FAILED(hr))
                CHECK_HOST_HR(hr, 271);
        }
        break;

    case 6:
        FatalError(pMessage->hr, false);

    case 7:
        // PORT10: Windows 7 only. Later builds have no Basic theme to offer, so a slow composition stays on.
        if (Platform::IsWin7() && !s_fIgnoreCompositionTimeExceeded && (s_dwPreferences & 0x20) == 0 &&
            !s_fCompositionDisabledDueToPoorPerformance)
        {
            s_ullMostRecentExceededNotification = GetTickCount64();
            if (!s_resourceBasedShutdownUI.IsActive())
            {
                hr = s_resourceBasedShutdownUI.Activate(s_hInstance);
                if (FAILED(hr))
                {
                    CHECK_HOST_HR(hr, 233);
                }
                else
                {
                    hr = AddWaitHandle(s_resourceBasedShutdownUI.m_hThread);
                    if (FAILED(hr))
                        CHECK_HOST_HR(hr, 237);
                }
            }
        }
        break;

    case 0xC:
        hr = HandleSysmemUsageNotification(&pMessage->uSysMemPercent);
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 243);
        break;

    case 0xE:
        // PORT10: logged, as it can turn composition off (docs/rdp-plan.md §8.8, 2026-12-22).
        Hosted::Log(L"render status 0x%08X", pMessage->hr);
        s_fRenderThreadFailure = pMessage->hr < 0;
        hr = ProcessModeChange();
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 301);
        // PORT10: on Windows 10 composition is tried again later (platform/CompositionRetry.h).
        if (s_fRenderThreadFailure)
            CompositionRetry::RenderThreadFailed();
        break;

    case 0xF:
        s_fCapabilityOverriddenByDwmHost = true;
        hr = ProcessModeChange();
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 311);
        break;
    }

    LeaveCriticalSection(&s_csRun);
    return hr;
}

// 0x100001E78 CDwmAppHost::OnPowerBroadcast
LRESULT CDwmAppHost::OnPowerBroadcast(WPARAM wParam, LPARAM lParam)
{
    if (wParam != PBT_POWERSETTINGCHANGE)
        return TRUE;

    const POWERBROADCAST_SETTING *pSetting = reinterpret_cast<const POWERBROADCAST_SETTING *>(lParam);
    if (SameGuid(c_guidPowerSchemePersonality, &pSetting->PowerSetting) && pSetting->DataLength == sizeof(GUID))
    {
        POWERSAVESTATE state;
        if (SameGuid(c_guidMaxPowerSavings, pSetting->Data))
            state = PowerSaveMaximum;
        else if (SameGuid(c_guidTypicalPowerSavings, pSetting->Data))
            state = PowerSaveTypical;
        else if (SameGuid(c_guidMinPowerSavings, pSetting->Data))
            state = PowerSaveMinimum;
        else
            return TRUE;

        if (state == s_PowerSaveState)
            return TRUE;
        s_PowerSaveState = state;
    }
    else if (SameGuid(c_guidAcDcPowerSource, &pSetting->PowerSetting) && pSetting->DataLength == sizeof(DWORD))
    {
        bool fOnBattery = *reinterpret_cast<const DWORD *>(pSetting->Data) != 0;
        if (fOnBattery == s_fOnBatteryPower)
            return TRUE;
        s_fOnBatteryPower = fOnBattery;
    }
    else
    {
        return TRUE;
    }

    bool fOpaque = s_fOnBatteryPower && s_PowerSaveState == PowerSaveMaximum;
    if (fOpaque != s_fPowerStateRecommendsOpaqueBlend)
    {
        s_fPowerStateRecommendsOpaqueBlend = fOpaque;
        ProcessPotentialOpacityChange(fOpaque ? 0x40 : 0);
    }
    return TRUE;
}

// 0x1000058F0 CDwmAppHost::OnRegisterPowerNotification
void CDwmAppHost::OnRegisterPowerNotification()
{
    if (!s_hPowerAcDcNotify)
    {
        SetLastError(0);
        s_hPowerAcDcNotify = RegisterPowerSettingNotification(s_hWndNotify, &c_guidAcDcPowerSource, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (!s_hPowerAcDcNotify)
            CHECK_HOST_HR(HrFromLastError(), 0x223);
    }
    if (!s_hPowerPersonalityNotify)
    {
        SetLastError(0);
        s_hPowerPersonalityNotify = RegisterPowerSettingNotification(s_hWndNotify, &c_guidPowerSchemePersonality, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (!s_hPowerPersonalityNotify)
            CHECK_HOST_HR(HrFromLastError(), 0x22B);
    }
}

// 0x10000597C CDwmAppHost::OnThemeChanged
void CDwmAppHost::OnThemeChanged()
{
    bool fWasComposited = s_fIsCompositedTheme;
    // PORT10: with the File theme backend, the system's theme is not ours. While our file loaded and is unchanged,
    // a WM_THEMECHANGED changes nothing, so udwm is not told to reload. Always true with the System backend.
    if (fWasComposited && !ThemeSource::IsThemeChangeOurs())
        return;
    s_fIsCompositedTheme = false;
    // PORT10: the theme source; its System backend is the original OpenThemeData(nullptr, L"DWMWindow") and
    // CloseThemeData. With the File backend, "composited theme" means: the file loaded and has DWMWindow.
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    if (hTheme)
    {
        s_fIsCompositedTheme = true;
        ThemeSource::CloseTheme(hTheme);
    }

    if (fWasComposited && s_fIsCompositedTheme)
    {
        HRESULT hr = s_SessionPort.NotifySettingsChange(4);
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 0x2DB);
    }
    else
    {
        HRESULT hr = s_SessionPort.NotifyPolicyChange();
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 0x2DF);
    }
}

// 0x100006750 CDwmAppHost::OnDisplayChange
HRESULT CDwmAppHost::OnDisplayChange(bool)
{
    s_fProcessingModeChange = true;
    EnterCriticalSection(&s_csRun);
    s_fRenderThreadFailure = false;
    LeaveCriticalSection(&s_csRun);
    CompositionRetry::DisplayChanged();     // PORT10: platform/CompositionRetry.h

    if (EtwEventEnabled(Microsoft_Windows_Dwm_UdwmHandle, &UdwmProcessModeChange_Info))
    {
        HDC hdc = GetDC(nullptr);
        int cBitsPerPixel = GetDeviceCaps(hdc, BITSPIXEL);
        ReleaseDC(nullptr, hdc);
        if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmProcessModeChange_Info))
        {
            int cy = GetSystemMetrics(SM_CYSCREEN);
            int cx = GetSystemMetrics(SM_CXSCREEN);
            Template_qqq(Microsoft_Windows_Dwm_UdwmHandle, &UdwmProcessModeChange_Info, cx, cy, cBitsPerPixel);
        }
    }

    s_SessionPort.InvalidateGraphicsCapabilities();
    HRESULT hr = s_SessionPort.NotifySettingsChange(0x81);
    if (FAILED(hr))
    {
        CHECK_HOST_HR(hr, 0x19C);
        return hr;
    }

    hr = ProcessModeChange();
    if (FAILED(hr))
        CHECK_HOST_HR(hr, 0x19E);
    else
        s_fProcessingModeChange = false;
    return hr;
}

// 0x100006810 CDwmAppHost::OnSysColorChange
void CDwmAppHost::OnSysColorChange()
{
    s_SessionPort.NotifySettingsChange(8);
}

// 0x10000EA80 CDwmAppHost::OnEndSession
void CDwmAppHost::OnEndSession(WPARAM wParam, LPARAM lParam)
{
    if (wParam == 1 || lParam != 0)
        ReportEventWithDword(EVENTLOG_INFORMATION_TYPE, 0x40002331, 0x40010004);
}

// 0x10000A668 CDwmAppHost::HandleSysmemUsageNotification
// pData is the percentage of physical memory that the DWM uses.
HRESULT CDwmAppHost::HandleSysmemUsageNotification(const UINT *pData)
{
    UINT uPercent = *pData;
    int action = 0;

    if (uPercent > 30)
    {
        HRESULT hr = DisableDueToSysmemLimit(false);
        if (FAILED(hr))
        {
            CHECK_HOST_HR(hr, 0x17F);
            return hr;
        }
    }
    else if (s_fLockingAllocations)
    {
        if (uPercent <= 25)
            return S_OK;
        s_fLockingAllocations = false;
        DwmRedirectionManagerLockMemoryAllocations(false);
        action = 1;
        ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x40002341, nullptr);
    }
    else
    {
        if ((float)uPercent < 22.5f && (s_dwPreferences & 0x40) == 0)
        {
            s_fLockingAllocations = true;
            DwmRedirectionManagerLockMemoryAllocations(true);
            s_sysmemLimitChoicesUI.Deactivate();
            ReportEventAsync(EVENTLOG_INFORMATION_TYPE, 0x40002342, nullptr);
        }
        return S_OK;
    }

    s_sysmemLimitChoicesUI.Deactivate();
    s_sysmemLimitNotification.ShowMemoryLimitNotification(static_cast<CSysmemLimitNotification::Action>(action));
    return S_OK;
}

// 0x10000E4A0 CDwmAppHost::ProcessPotentialOpacityChange
HRESULT CDwmAppHost::ProcessPotentialOpacityChange(DWORD dwChanges)
{
    HRESULT hr = S_OK;
    EnterCriticalSection(&s_csRun);
    if (IsCompositionActive())
    {
        hr = s_SessionPort.NotifySettingsChange(dwChanges | 0x10);
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 0x26E);
    }
    LeaveCriticalSection(&s_csRun);
    return hr;
}

// 0x10000E308 CDwmAppHost::ProcessModalUIThreadResult
HRESULT CDwmAppHost::ProcessModalUIThreadResult(DWORD dwResult)
{
    HRESULT hr = S_OK;
    if (dwResult == 1202)
    {
        s_fCompositionDisabledDueToPoorPerformance = true;
        hr = s_SessionPort.NotifyPolicyChange();
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 0x61);
    }
    else if (dwResult == 1204)
    {
        s_fIgnoreCompositionTimeExceeded = true;
    }
    return hr;
}

// 0x10000E370 CDwmAppHost::ProcessSysmemLimitUIChoice
HRESULT CDwmAppHost::ProcessSysmemLimitUIChoice(DWORD dwResult)
{
    HRESULT hr = S_OK;
    if (dwResult == 1430)
    {
        hr = DisableDueToSysmemLimit(true);
        if (FAILED(hr))
            CHECK_HOST_HR(hr, 0x80);
    }
    return hr;
}

// 0x10000E3BC CDwmAppHost::DisableDueToSysmemLimit
HRESULT CDwmAppHost::DisableDueToSysmemLimit(bool fFromUser)
{
    s_dwCompositionDisabledDueToSysmemLimit = fFromUser ? 0x4000233F : 0x40002340;
    HRESULT hr = s_SessionPort.NotifyPolicyChange();
    if (FAILED(hr))
        CHECK_HOST_HR(hr, 0x9D);
    return hr;
}

// 0x10000E51C CDwmAppHost::ReplyToSessionPortMsg
HRESULT CDwmAppHost::ReplyToSessionPortMsg(PORT_MESSAGE *pMsg)
{
    return s_SessionPort.ReplyToSyncMsg(pMsg, false);
}

// ---- reporting ------------------------------------------------------------------------------------------------------

// 0x100007C90 CDwmAppHost::ReportEventAsync
// The original has wType built in as 4, which is all its callers pass. The message's high word keeps only the low word of
// the id: OnReportEvent puts 0x40000000 back.
void CDwmAppHost::ReportEventAsync(WORD wType, DWORD dwEventId, DWORD *pdwData)
{
    DWORD dwData = pdwData ? *pdwData : 0;
    PostMessageW(s_hWndNotify, pdwData ? c_uMsgReportEventWithDword : c_uMsgReportEvent, (int)MAKELONG(wType, LOWORD(dwEventId)), dwData);
}

// 0x100007CE0 CDwmAppHost::OnReportEvent
void CDwmAppHost::OnReportEvent(WPARAM wParam, LPARAM lParam, bool fHasData)
{
    DWORD dwEventId = HIWORD(wParam) | 0x40000000;
    if (fHasData)
        ReportEventWithDword(LOWORD(wParam), dwEventId, (DWORD)lParam);
    else
        ReportEventW(LOWORD(wParam), dwEventId, nullptr, nullptr);
}

// 0x100007D14 CDwmAppHost::ReportEventW
// A repeat of the last event is dropped. pszString2 is not used.
void CDwmAppHost::ReportEventW(WORD wType, DWORD dwEventId, const WCHAR *pszString1, const WCHAR *)
{
    if (dwEventId == s_dwLastEventID)
        return;

    const WCHAR *rgpszStrings[1] = {pszString1};
    CEventLogHandle hEventLog;
    if (SUCCEEDED(hEventLog.RegisterSource(L"Desktop Window Manager")))
    {
        hEventLog.Report(wType, dwEventId, pszString1 ? 1 : 0, rgpszStrings);
        s_dwLastEventID = dwEventId;
    }
}

// 0x10000E534 CDwmAppHost::ReportEventWithDword
void CDwmAppHost::ReportEventWithDword(WORD wType, DWORD dwEventId, DWORD dwData)
{
    WCHAR szData[11] = {};
    StringCchPrintfW(szData, ARRAYSIZE(szData), L"0x%x", dwData);
    ReportEventW(wType, dwEventId, szData, nullptr);
}

// 0x10000EEB0 CDwmAppHost::NotifySettingsChangeDisabledAsync
void CDwmAppHost::NotifySettingsChangeDisabledAsync()
{
    PostMessageW(s_hWndNotify, c_uMsgSettingsChangeDisabled, 0, 0);
}

// 0x10000EC0C CDwmAppHost::NotifyAppDisabledCompositionAsync
void CDwmAppHost::NotifyAppDisabledCompositionAsync(DWORD dwProcessId, int fShowNotification)
{
    PostMessageW(s_hWndNotify, c_uMsgAppDisabledComposition, fShowNotification, dwProcessId);
}

// 0x10000EE74 CDwmAppHost::RemoveDisabledNotificationAsync
void CDwmAppHost::RemoveDisabledNotificationAsync()
{
    PostMessageW(s_hWndNotify, c_uMsgRemoveDisabledNotification, 0, 0);
}

// 0x10000328C WinSqmIsOptedIn_CachedInDwm
bool WinSqmIsOptedIn_CachedInDwm()
{
    if (!g_fSqmOptInCached)
    {
        g_fSqmOptedIn = WinSqmIsOptedIn() != 0;
        g_fSqmOptInCached = true;
    }
    return g_fSqmOptedIn;
}

// 0x10000EAB0 CDwmAppHost::OnTaskbarNotify
void CDwmAppHost::OnTaskbarNotify(WPARAM wParam, LPARAM lParam)
{
    const UINT uId = static_cast<UINT>(wParam);
    const UINT uMessage = static_cast<UINT>(lParam);
    HRESULT hr;
    if (s_sysmemLimitNotification.OwnsIconId(uId))
    {
        if (!s_sysmemLimitChoicesUI.IsActive() && s_sysmemLimitNotification.ProcessNotificationAction(uId, uMessage))
        {
            hr = s_sysmemLimitChoicesUI.Activate(s_hInstance);
            if (FAILED(hr))
            {
                CHECK_HOST_HR(hr, 0x2F9);
            }
            else
            {
                hr = AddWaitHandle(s_sysmemLimitChoicesUI.m_hThread);
                if (FAILED(hr))
                    CHECK_HOST_HR(hr, 0x2FD);
            }
        }
    }
    else if (s_disabledCompositionNotification.OwnsIconId(uId))
    {
        if (s_disabledCompositionNotification.Clicked(uMessage))
        {
            hr = s_disabledCompositionUI.Activate(s_hInstance);
            if (FAILED(hr))
            {
                CHECK_HOST_HR(hr, 0x307);
                return;
            }
        }
        else if (!s_disabledCompositionNotification.TimedOut(uMessage))
        {
            return;
        }
        s_disabledCompositionNotification.Remove();
    }
    else if (s_disqualifiedNotification.OwnsIconId(uId))
    {
        if (s_disqualifiedNotification.Clicked(uMessage))
            InvokeHelpTopic(c_szWhySomeVisualLink, c_szWhySomeVisualTopic);
        else if (!s_disqualifiedNotification.TimedOut(uMessage))
            return;
        s_disqualifiedNotification.Remove();
    }
}

// 0x10000EC2C CDwmAppHost::OnNotifyAppDisabledComposition
void CDwmAppHost::OnNotifyAppDisabledComposition(WPARAM wParam, LPARAM lParam)
{
    const DWORD dwProcessId = static_cast<DWORD>(lParam);
    bool fHasProgram = false;
    bool fHasPublisher = false;
    WCHAR szProgram[260] = L"";
    WCHAR szPublisher[128] = L"";
    WCHAR szImage[260] = L"";
    DWORD cchImage = ARRAYSIZE(szImage);

    CProcessHandle hProcess;
    if (SUCCEEDED(hProcess.Open(dwProcessId, PROCESS_QUERY_LIMITED_INFORMATION)) &&
        QueryFullProcessImageNameW(hProcess.Get(), 0, szImage, &cchImage))
    {
        SIGNATURE_INFO info = {};
        info.cbSize = sizeof(info);
        info.pszProgram = szProgram;
        info.cchProgram = ARRAYSIZE(szProgram);
        info.pszPublisher = szPublisher;
        info.cchPublisher = ARRAYSIZE(szPublisher);
        if (SUCCEEDED(SHGetSignatureInfo(szImage, 0x1007, &info)))
        {
            fHasProgram = (info.dwFlags & 1) != 0;
            fHasPublisher = (info.dwFlags & 2) != 0;
        }
    }

    WCHAR szProcessId[11] = L"";
    StringCchPrintfW(szProcessId, ARRAYSIZE(szProcessId), L"%d", dwProcessId);
    ReportEventW(EVENTLOG_INFORMATION_TYPE, 0x40002332, fHasProgram ? szProgram : szProcessId, nullptr);
    if (wParam)
    {
        s_disabledCompositionUI.SetInfo(s_hInstance, CDisabledCompositionUI::ReasonApplication, fHasProgram ? szProgram : nullptr,
                                        fHasPublisher ? szPublisher : nullptr, szProcessId);
        s_disabledCompositionNotification.Show();
    }
}

// 0x10000EE94 CDwmAppHost::OnRemoveDisabledNotification
void CDwmAppHost::OnRemoveDisabledNotification()
{
    s_disabledCompositionNotification.Remove();
}

// 0x10000EED0 CDwmAppHost::OnNotifySettingsChangeDisabled
void CDwmAppHost::OnNotifySettingsChangeDisabled()
{
    s_disabledCompositionUI.SetInfo(s_hInstance, CDisabledCompositionUI::ReasonMirrorDriver, nullptr, nullptr, nullptr);
    s_disabledCompositionNotification.Show();
}

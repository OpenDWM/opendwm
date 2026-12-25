#include "FakeDwm.h"
#include "platform/Platform.h"

#include <stdio.h>
#include <string.h>

#include "CDwmAppHost.h"
#include "Fakes.h"
#include "Globals.h"
#include "OrigDwm.h"

namespace
{
    HRESULT DefaultProcessCommand(IPortMessage *pMessage, const PORT_CONTEXT *)
    {
        Fakes::Add("State::ProcessCommand 0x%X", reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMessage->GetPortMessage())->uCommand);
        return S_OK;
    }

    HRESULT DefaultClientDisconnect(DWORD dwProcessId)
    {
        Fakes::Add("State::ProcessClientDisconnect %u", dwProcessId);
        return S_OK;
    }

    HRESULT DefaultProcessInput(int input)
    {
        Fakes::Add("State::ProcessInput %d", input);
        return S_OK;
    }

    void DefaultGhost(PORT_MESSAGE *, BOOL fSync)
    {
        Fakes::Add("HandleGhostMsg %d", fSync);
    }

    void DefaultExit(const char *pszHow, UINT uCode)
    {
        Fakes::Add("%s 0x%X", pszHow, uCode);
        RaiseException(FakeDwm::c_dwExitException, 0, 0, nullptr);
    }

    BOOL WINAPI DefaultRegisterSessionPort(HANDLE, HANDLE)
    {
        return TRUE;
    }

    BOOL WINAPI DefaultUnregisterSessionPort()
    {
        return TRUE;
    }

    BOOL WINAPI DefaultCheckDesktopByThreadId(DWORD)
    {
        return TRUE;
    }

    // What dwmredir does with no redirection objects to wait for.
    HRESULT WINAPI DefaultWaitForMultipleObjects(DWORD, HANDLE *phHandles, DWORD *pdwIndex)
    {
        WaitForSingleObject(phHandles[0], INFINITE);
        *pdwIndex = 0;
        return S_OK;
    }

    HRESULT WINAPI SucceedHr()
    {
        return S_OK;
    }

    BOOL WINAPI SucceedBool()
    {
        return TRUE;
    }

    bool DefaultIsCompositionCapable() { Fakes::Add("Host::IsCompositionCapable"); return true; }
    void DefaultRestart() { Fakes::Add("Host::Restart"); }
    HRESULT DefaultProcessModeChange() { Fakes::Add("Host::ProcessModeChange"); return S_OK; }
    HRESULT DefaultOnDisplayChange(bool f) { Fakes::Add("Host::OnDisplayChange %d", f); return S_OK; }
    HRESULT DefaultOnTriggered(const MIL_MESSAGE *p) { Fakes::Add("Host::OnTriggered %d 0x%X", p->type, p->hr); return S_OK; }
    HRESULT DefaultOpacity(DWORD dw) { Fakes::Add("Host::ProcessPotentialOpacityChange 0x%X", dw); return S_OK; }
    void DefaultReportEvent(WORD w, DWORD dw, DWORD *pdw) { Fakes::Add("Host::ReportEventAsync %u 0x%X %p", w, dw, pdw); }
    void DefaultSettingsDisabled() { Fakes::Add("Host::NotifySettingsChangeDisabledAsync"); }
    void DefaultAppDisabled(DWORD dw, int f) { Fakes::Add("Host::NotifyAppDisabledCompositionAsync %u %d", dw, f); }
    void DefaultRemoveDisabled() { Fakes::Add("Host::RemoveDisabledNotificationAsync"); }
    bool DefaultRemoting() { Fakes::Add("Host::IsRemotingEnabled"); return true; }
    bool DefaultVerify(MIL_CHANNEL__ *, GraphicsCapabilities *) { Fakes::Add("Host::VerifyGraphicsCapabilities"); return true; }
    void DefaultDeactivate() { Fakes::Add("CTaskDialog::Deactivate"); }
    void DefaultShow(bool f) { Fakes::Add("CDisqualifiedNotification::Show %d", f); }

    bool DefaultIsActive(CTaskDialog *) { Fakes::Add("CTaskDialog::IsActive"); return false; }
    HRESULT DefaultActivate(CTaskDialog *, HINSTANCE) { Fakes::Add("CTaskDialog::Activate"); return S_OK; }
    HRESULT DefaultGetExitCode(CTaskDialog *, DWORD *pdw) { Fakes::Add("CTaskDialog::GetExitCode"); *pdw = 0; return S_OK; }
    void DefaultCleanup(CTaskDialog *) { Fakes::Add("CTaskDialog::Cleanup"); }
    void DefaultShowMemoryLimit(int action) { Fakes::Add("ShowMemoryLimitNotification %d", action); }
    void DefaultTaskbarNotify(WPARAM w, LPARAM l) { Fakes::Add("Host::OnTaskbarNotify %Iu %Id", w, l); }
    void DefaultAppDisabledUi(WPARAM w, LPARAM l) { Fakes::Add("Host::OnNotifyAppDisabledComposition %Iu %Id", w, l); }
    void DefaultRemoveDisabledUi() { Fakes::Add("Host::OnRemoveDisabledNotification"); }
    void DefaultSettingsDisabledUi() { Fakes::Add("Host::OnNotifySettingsChangeDisabled"); }
    HRESULT DefaultRecordEdid(WCHAR *psz, DWORD cx, DWORD cy, DWORD dpi) { Fakes::Add("RecordEdidInfo %ls %u %u %u", psz, cx, cy, dpi); return S_OK; }

    // The entry points that only Windows 7 has. By default they succeed with nothing to record; a test replaces them.
    struct LocalImport
    {
        const char *pszName;
        void *pfn;
    } s_rgLocalImports[] = {
        {"DwmInitializeTransport", (void *)&SucceedHr},
        {"DwmShutdownTransport", (void *)&SucceedHr},
        {"DwmRedirectionManagerDispatchMessage", (void *)&SucceedHr},
        {"DwmRedirectionManagerFailMessage", (void *)&SucceedHr},
        {"DwmRedirectionManagerEnableMMCSS", (void *)&SucceedHr},
        {"DwmRedirectionManagerPlayingVideo", (void *)&SucceedHr},
        {"DwmRedirectionManagerLockMemoryAllocations", (void *)&SucceedHr},
        {"DwmRedirectionManagerShouldRemainOnHibernate", (void *)&SucceedHr},
        {"DwmRedirectionManagerShutdown", (void *)&SucceedHr},
        {"MilConnection_CreateChannel", (void *)&SucceedHr},
        {"MilConnection_DestroyChannel", (void *)&SucceedHr},
        {"MilConnection_HandleSfmEventOnPartition", (void *)&SucceedHr},
        {"MilConnection_ClearSfmEventOnPartition", (void *)&SucceedHr},
        {"MilChannel_GetMarshalType", (void *)&SucceedHr},
        {"MilCompositionEngine_UpdateSchedulerSettings", (void *)&SucceedHr},
        {"DwmStartRedirection", (void *)&SucceedBool},
        {"DwmStopRedirection", (void *)&SucceedBool},
        {"MilResource_SendCommand", (void *)&SucceedHr},
        {"MilChannel_CommitChannel", (void *)&SucceedHr},
        {"MilComposition_WaitForNextMessage", (void *)&SucceedHr},
        {"MilComposition_PeekNextMessage", (void *)&SucceedHr},
        {"DwmVersionCheck", (void *)&SucceedHr},
        {"DwmpGetAssessment", (void *)&SucceedHr},
        {"DwmpGetAssessmentUsage", (void *)&SucceedHr},
        {"WinStationGetConnectionProperty", (void *)&SucceedBool},
        {"WinStationFreePropertyValue", (void *)&SucceedBool},
        {"WinStationQueryInformationW", (void *)&SucceedBool},
        {"OpenThreadDesktop", (void *)&SucceedBool},
        {"RegisterGhostWindow", (void *)&SucceedBool},
        {"RegisterFrostWindow", (void *)&SucceedBool},
        {"GhostWindowFromHungWindow", (void *)&SucceedBool},
        {"HungWindowFromGhostWindow", (void *)&SucceedBool},
        {"RegisterErrorReportingDialog", (void *)&SucceedBool},
        {"InternalGetWindowIcon", (void *)&SucceedBool},
        {"DwmpRegisterThumbnail", (void *)&SucceedHr},
        {"EndTask", (void *)&SucceedBool},
    };

    void *s_pfnRegisterSessionPort = (void *)&DefaultRegisterSessionPort;
    void *s_pfnUnregisterSessionPort = (void *)&DefaultUnregisterSessionPort;
    void *s_pfnCheckDesktopByThreadId = (void *)&DefaultCheckDesktopByThreadId;
    void *s_pfnWaitForMultipleObjects = (void *)&DefaultWaitForMultipleObjects;
}

FakeDwm::PFN_PROCESS_COMMAND FakeDwm::g_pfnProcessCommand = DefaultProcessCommand;
FakeDwm::PFN_CLIENT_DISCONNECT FakeDwm::g_pfnClientDisconnect = DefaultClientDisconnect;
FakeDwm::PFN_PROCESS_INPUT FakeDwm::g_pfnProcessInput = DefaultProcessInput;
FakeDwm::PFN_GHOST FakeDwm::g_pfnGhost = DefaultGhost;
FakeDwm::PFN_EXIT FakeDwm::g_pfnExit = DefaultExit;
FakeDwm::HostFakes FakeDwm::g_host = {
    DefaultIsCompositionCapable, DefaultRestart, DefaultProcessModeChange, DefaultOnDisplayChange, DefaultOnTriggered,
    DefaultOpacity, DefaultReportEvent, DefaultSettingsDisabled, DefaultAppDisabled, DefaultRemoveDisabled,
    DefaultRemoting, DefaultVerify, DefaultDeactivate, DefaultShow,
};

FakeDwm::UiFakes FakeDwm::g_ui = {
    DefaultIsActive, DefaultActivate, DefaultGetExitCode, DefaultCleanup, DefaultShowMemoryLimit, DefaultTaskbarNotify,
    DefaultAppDisabledUi, DefaultRemoveDisabledUi, DefaultSettingsDisabledUi, DefaultRecordEdid,
};

void **Fakes::LocalImportSlot(const char *pszName)
{
    if (strcmp(pszName, "RegisterSessionPort") == 0)
        return &s_pfnRegisterSessionPort;
    if (strcmp(pszName, "UnregisterSessionPort") == 0)
        return &s_pfnUnregisterSessionPort;
    if (strcmp(pszName, "CheckDesktopByThreadId") == 0)
        return &s_pfnCheckDesktopByThreadId;
    if (strcmp(pszName, "DwmRedirectionManagerWaitForMultipleObjects") == 0)
        return &s_pfnWaitForMultipleObjects;
    if (strcmp(pszName, "#118") == 0)
        pszName = "DwmpGetAssessment";
    else if (strcmp(pszName, "#119") == 0)
        pszName = "DwmpGetAssessmentUsage";
    else if (strcmp(pszName, "#124") == 0)
        pszName = "DwmpRegisterThumbnail";
    for (LocalImport &import : s_rgLocalImports)
    {
        if (strcmp(pszName, import.pszName) == 0)
            return &import.pfn;
    }
    return nullptr;
}

// PORT10: the platform layer's import shim (src/platform/Imports.cpp) defines the imports that 10240 lacks, so the
// fakes of those are named FakeImport_<import> and bound into the platform layer's slots instead (BindPlatformFakes):
// the Windows 7 path of the shim then calls them, as the original calls its imports.

extern "C" {
BOOL WINAPI FakeImport_RegisterSessionPort(HANDLE hPort, HANDLE hEvent)
{
    return reinterpret_cast<BOOL(WINAPI *)(HANDLE, HANDLE)>(s_pfnRegisterSessionPort)(hPort, hEvent);
}

BOOL WINAPI UnregisterSessionPort()
{
    return reinterpret_cast<BOOL(WINAPI *)()>(s_pfnUnregisterSessionPort)();
}

BOOL WINAPI FakeImport_CheckDesktopByThreadId(DWORD dwThreadId)
{
    return reinterpret_cast<BOOL(WINAPI *)(DWORD)>(s_pfnCheckDesktopByThreadId)(dwThreadId);
}

HRESULT WINAPI DwmRedirectionManagerWaitForMultipleObjects(DWORD cHandles, HANDLE *phHandles, DWORD *pdwIndex)
{
    return reinterpret_cast<HRESULT(WINAPI *)(DWORD, HANDLE *, DWORD *)>(s_pfnWaitForMultipleObjects)(cHandles, phHandles,
                                                                                                     pdwIndex);
}

// OpenDWM's own dwmredir exports (src/platform/UserKeys.h), which the original does not import. dwmredir holds no key
// here; UserKeys::SetSourceForTests stands in for a handed-over one.
BOOL DwmRedirectionManagerOpenUserKey(BOOL, HKEY *phKey)
{
    *phKey = nullptr;
    return FALSE;
}

void DwmRedirectionManagerSetUserKeys(HKEY, HKEY)
{
}
}

// The dwmredir, dwmcore and user32 entry points dwm_core imports, through the table above.
#define LOCAL_IMPORT(i, ret, name, params, args)                                            \
    extern "C" ret WINAPI name params                                                       \
    {                                                                                       \
        return reinterpret_cast<ret(WINAPI *) params>(s_rgLocalImports[i].pfn) args;        \
    }
// The imports the platform layer's shim defines (FakeImport_<import>, above).
#define LOCAL_IMPORT_SHIMMED(i, ret, name, params, args) LOCAL_IMPORT(i, ret, FakeImport_##name, params, args)

LOCAL_IMPORT(0, HRESULT, DwmInitializeTransport, (const StartupInfo *p, CompositionInfo *pInfo), (p, pInfo))
LOCAL_IMPORT(1, HRESULT, DwmShutdownTransport, (CompositionInfo *pInfo), (pInfo))
LOCAL_IMPORT(2, HRESULT, DwmRedirectionManagerDispatchMessage, (IPortMessage *p, const REMOTE_PORT_VIEW *pView), (p, pView))
LOCAL_IMPORT(3, HRESULT, DwmRedirectionManagerFailMessage, (IPortMessage *p, HRESULT hr), (p, hr))
LOCAL_IMPORT(4, HRESULT, DwmRedirectionManagerEnableMMCSS, (bool f), (f))
LOCAL_IMPORT(5, HRESULT, DwmRedirectionManagerPlayingVideo, (bool f), (f))
LOCAL_IMPORT(6, HRESULT, DwmRedirectionManagerLockMemoryAllocations, (bool f), (f))
LOCAL_IMPORT(7, HRESULT, DwmRedirectionManagerShouldRemainOnHibernate, (bool *pf), (pf))
LOCAL_IMPORT(8, HRESULT, DwmRedirectionManagerShutdown, (), ())
LOCAL_IMPORT(9, HRESULT, MilConnection_CreateChannel, (HMIL_CONNECTION__ *h, MIL_CHANNEL__ *p, MIL_CHANNEL__ **pp), (h, p, pp))
LOCAL_IMPORT(10, HRESULT, MilConnection_DestroyChannel, (MIL_CHANNEL__ *p), (p))
LOCAL_IMPORT(11, HRESULT, MilConnection_HandleSfmEventOnPartition, (HMIL_CONNECTION__ *h, MIL_CHANNEL__ *p), (h, p))
LOCAL_IMPORT(12, HRESULT, MilConnection_ClearSfmEventOnPartition, (HMIL_CONNECTION__ *h, MIL_CHANNEL__ *p), (h, p))
LOCAL_IMPORT(13, HRESULT, MilChannel_GetMarshalType, (MIL_CHANNEL__ *p, int *pn), (p, pn))
LOCAL_IMPORT(14, HRESULT, MilCompositionEngine_UpdateSchedulerSettings, (int n, int nType), (n, nType))
LOCAL_IMPORT_SHIMMED(15, BOOL, DwmStartRedirection, (BOOL f), (f))
LOCAL_IMPORT_SHIMMED(16, BOOL, DwmStopRedirection, (), ())
LOCAL_IMPORT(17, HRESULT, MilResource_SendCommand, (void *pv, UINT cb, MIL_CHANNEL__ *p), (pv, cb, p))
LOCAL_IMPORT(18, HRESULT, MilChannel_CommitChannel, (MIL_CHANNEL__ *p), (p))
LOCAL_IMPORT(19, HRESULT, MilComposition_WaitForNextMessage, (MIL_CHANNEL__ *p, DWORD c, void *const *ph, int f, DWORD dw, DWORD *pdw), (p, c, ph, f, dw, pdw))
LOCAL_IMPORT(20, HRESULT, MilComposition_PeekNextMessage, (MIL_CHANNEL__ *p, MIL_MESSAGE *pm, unsigned __int64 cb, int *pf), (p, pm, cb, pf))
LOCAL_IMPORT(21, HRESULT, DwmVersionCheck, (UINT u), (u))
LOCAL_IMPORT_SHIMMED(22, HRESULT, DwmpGetAssessment, (const DWM_ASSESSMENT_INPUT *p, DWORD *pdw), (p, pdw))
LOCAL_IMPORT_SHIMMED(23, HRESULT, DwmpGetAssessmentUsage, (HWND h, DWORD *pdw), (h, pdw))
LOCAL_IMPORT(24, BOOLEAN, WinStationGetConnectionProperty, (ULONG u, const GUID *p, void **pp), (u, p, pp))
LOCAL_IMPORT(25, BOOLEAN, WinStationFreePropertyValue, (void *p), (p))
LOCAL_IMPORT(26, BOOLEAN, WinStationQueryInformationW, (HANDLE h, ULONG u, int i, void *pv, ULONG cb, ULONG *pcb), (h, u, i, pv, cb, pcb))
LOCAL_IMPORT(27, HDESK, OpenThreadDesktop, (DWORD dw, DWORD dwFlags, BOOL f, ACCESS_MASK am), (dw, dwFlags, f, am))
LOCAL_IMPORT(28, BOOL, RegisterGhostWindow, (HWND a, HWND b), (a, b))
LOCAL_IMPORT(29, BOOL, RegisterFrostWindow, (HWND a, HWND b), (a, b))
LOCAL_IMPORT(30, HWND, GhostWindowFromHungWindow, (HWND h), (h))
LOCAL_IMPORT(31, HWND, HungWindowFromGhostWindow, (HWND h), (h))
LOCAL_IMPORT(32, BOOL, RegisterErrorReportingDialog, (HWND h, DWORD dw), (h, dw))
LOCAL_IMPORT(33, HICON, InternalGetWindowIcon, (HWND h, UINT u), (h, u))
LOCAL_IMPORT(34, HRESULT, DwmpRegisterThumbnail, (HWND a, HWND b, BOOL f, int n, HTHUMBNAIL *p), (a, b, f, n, p))
LOCAL_IMPORT(35, BOOL, EndTask, (HWND h, BOOL a, BOOL b), (h, a, b))

namespace
{
    HRESULT DetourProcessCommand(CRedirectionState *, CPortMessage *pMessage, const PORT_CONTEXT *pContext)
    {
        return FakeDwm::g_pfnProcessCommand(pMessage, pContext);
    }

    HRESULT DetourClientDisconnect(CRedirectionState *, DWORD dwProcessId)
    {
        return FakeDwm::g_pfnClientDisconnect(dwProcessId);
    }

    HRESULT DetourProcessInput(CRedirectionState *, int input)
    {
        return FakeDwm::g_pfnProcessInput(input);
    }

    bool DetourIsCompositionCapable(CRedirectionState *)
    {
        Fakes::Add("State::IsCompositionCapable");
        return true;
    }

    // CDwmAppHost, real from layer 5 on. The tests of the layers below keep their behaviours through these.
    bool DetourHostCapable() { return FakeDwm::g_host.pfnIsCompositionCapable(); }
    void DetourHostRestart() { FakeDwm::g_host.pfnRestart(); }
    HRESULT DetourHostModeChange() { return FakeDwm::g_host.pfnProcessModeChange(); }
    HRESULT DetourHostDisplayChange(bool f) { return FakeDwm::g_host.pfnOnDisplayChange(f); }
    HRESULT DetourHostTriggered(const MIL_MESSAGE *p) { return FakeDwm::g_host.pfnOnTriggeredInfoNotification(p); }
    HRESULT DetourHostOpacity(DWORD dw) { return FakeDwm::g_host.pfnProcessPotentialOpacityChange(dw); }
    void DetourHostReport(WORD w, DWORD dw, DWORD *pdw) { FakeDwm::g_host.pfnReportEventAsync(w, dw, pdw); }
    void DetourHostSettingsDisabled() { FakeDwm::g_host.pfnNotifySettingsChangeDisabledAsync(); }
    void DetourHostAppDisabled(DWORD dw, int f) { FakeDwm::g_host.pfnNotifyAppDisabledCompositionAsync(dw, f); }
    void DetourHostRemoveDisabled() { FakeDwm::g_host.pfnRemoveDisabledNotificationAsync(); }
    bool DetourHostRemoting() { return FakeDwm::g_host.pfnIsRemotingEnabled(); }
    bool DetourHostVerify(MIL_CHANNEL__ *p, GraphicsCapabilities *pCaps) { return FakeDwm::g_host.pfnVerifyGraphicsCapabilities(p, pCaps); }
    void DetourHostExit(UINT u) { FakeDwm::g_pfnExit("Exit", u); }
    void DetourHostBeginExit() { FakeDwm::g_pfnExit("BeginExit", 0xC00002FE); }
    void DetourHostFatalError(HRESULT hr, bool) { FakeDwm::g_pfnExit("FatalError", hr); }

    // The UI and ghost classes, real from layers 6 and 7 on, likewise.
    void DetourDeactivate(CTaskDialog *) { FakeDwm::g_host.pfnDeactivate(); }
    bool DetourIsActive(CTaskDialog *p) { return FakeDwm::g_ui.pfnIsActive(p); }
    HRESULT DetourActivate(CTaskDialog *p, HINSTANCE h) { return FakeDwm::g_ui.pfnActivate(p, h); }
    HRESULT DetourGetExitCode(CTaskDialog *p, DWORD *pdw) { return FakeDwm::g_ui.pfnGetExitCode(p, pdw); }
    void DetourCleanup(CTaskDialog *p) { FakeDwm::g_ui.pfnCleanup(p); }
    void DetourShow(CDisqualifiedNotification *, bool f) { FakeDwm::g_host.pfnShow(f); }
    void DetourShowMemoryLimit(CSysmemLimitNotification *, int action) { FakeDwm::g_ui.pfnShowMemoryLimit(action); }
    void DetourTaskbarNotify(WPARAM w, LPARAM l) { FakeDwm::g_ui.pfnTaskbarNotify(w, l); }
    void DetourAppDisabled(WPARAM w, LPARAM l) { FakeDwm::g_ui.pfnAppDisabled(w, l); }
    void DetourRemoveDisabled() { FakeDwm::g_ui.pfnRemoveDisabled(); }
    void DetourSettingsDisabled() { FakeDwm::g_ui.pfnSettingsDisabled(); }
    void DetourGhostMsg(PORT_MESSAGE *p, BOOL f) { FakeDwm::g_pfnGhost(p, f); }
    HRESULT DetourGhostInitialize() { Fakes::Add("CGhostMgr::Initialize"); return S_OK; }
    void DetourGhostShutdown() { Fakes::Add("CGhostMgr::SetInShutdown"); }
    HRESULT DetourGhostCleanup() { Fakes::Add("CGhostMgr::Cleanup"); return S_OK; }
    HRESULT DetourRecordEdid(CWmiEdidInfo *, WCHAR *psz, DWORD cx, DWORD cy, DWORD dpi) { return FakeDwm::g_ui.pfnRecordEdid(psz, cx, cy, dpi); }

    template <typename T>
    void *MemberAddress(T pfn)
    {
        void *pv;
        memcpy(&pv, &pfn, sizeof(pv));
        return pv;
    }

    struct StateDetour
    {
        void *pTarget;
        void *pfn;
        BYTE rgbSaved[OrigDwm::c_cbDetour];
    } s_rgStateDetours[4], s_rgHostDetours[15], s_rgUiDetours[16];
    bool s_fStateDetoursOn, s_fHostDetoursOn, s_fUiDetoursOn;
}

void FakeDwm::InstallStateDetours()
{
    if (s_fStateDetoursOn)
        return;
    s_rgStateDetours[0] = {MemberAddress(&CRedirectionState::ProcessCommand), (void *)&DetourProcessCommand, {}};
    s_rgStateDetours[1] = {MemberAddress(&CRedirectionState::ProcessClientDisconnect), (void *)&DetourClientDisconnect, {}};
    s_rgStateDetours[2] = {MemberAddress(&CRedirectionState::ProcessInput), (void *)&DetourProcessInput, {}};
    s_rgStateDetours[3] = {MemberAddress(&CRedirectionState::IsCompositionCapable), (void *)&DetourIsCompositionCapable, {}};
    for (StateDetour &detour : s_rgStateDetours)
        OrigDwm::SetDetourAt(detour.pTarget, detour.pfn, detour.rgbSaved);
    s_fStateDetoursOn = true;
}

void FakeDwm::InstallHostDetours()
{
    if (s_fHostDetoursOn)
        return;
    void *rgTargets[][2] = {
        {(void *)&CDwmAppHost::IsCompositionCapable, (void *)&DetourHostCapable},
        {(void *)&CDwmAppHost::Restart, (void *)&DetourHostRestart},
        {(void *)&CDwmAppHost::ProcessModeChange, (void *)&DetourHostModeChange},
        {(void *)&CDwmAppHost::OnDisplayChange, (void *)&DetourHostDisplayChange},
        {(void *)&CDwmAppHost::OnTriggeredInfoNotification, (void *)&DetourHostTriggered},
        {(void *)&CDwmAppHost::ProcessPotentialOpacityChange, (void *)&DetourHostOpacity},
        {(void *)&CDwmAppHost::ReportEventAsync, (void *)&DetourHostReport},
        {(void *)&CDwmAppHost::NotifySettingsChangeDisabledAsync, (void *)&DetourHostSettingsDisabled},
        {(void *)&CDwmAppHost::NotifyAppDisabledCompositionAsync, (void *)&DetourHostAppDisabled},
        {(void *)&CDwmAppHost::RemoveDisabledNotificationAsync, (void *)&DetourHostRemoveDisabled},
        {(void *)&CDwmAppHost::IsRemotingEnabled, (void *)&DetourHostRemoting},
        {(void *)&CDwmAppHost::VerifyGraphicsCapabilities, (void *)&DetourHostVerify},
        {(void *)&CDwmAppHost::Exit, (void *)&DetourHostExit},
        {(void *)&CDwmAppHost::BeginExit, (void *)&DetourHostBeginExit},
        {(void *)&CDwmAppHost::FatalError, (void *)&DetourHostFatalError},
    };
    int i = 0;
    for (auto &target : rgTargets)
    {
        s_rgHostDetours[i] = {target[0], target[1], {}};
        OrigDwm::SetDetourAt(target[0], target[1], s_rgHostDetours[i].rgbSaved);
        ++i;
    }
    s_fHostDetoursOn = true;
}

void FakeDwm::InstallUiDetours()
{
    if (s_fUiDetoursOn)
        return;
    void *rgTargets[][2] = {
        {MemberAddress(&CTaskDialog::Deactivate), (void *)&DetourDeactivate},
        {MemberAddress(&CTaskDialog::IsActive), (void *)&DetourIsActive},
        {MemberAddress(&CTaskDialog::Activate), (void *)&DetourActivate},
        {MemberAddress(&CTaskDialog::GetExitCode), (void *)&DetourGetExitCode},
        {(*reinterpret_cast<void ***>(&CDwmAppHost::s_disabledCompositionUI))[0], (void *)&DetourCleanup},
        {MemberAddress(&CDisqualifiedNotification::Show), (void *)&DetourShow},
        {MemberAddress(&CSysmemLimitNotification::ShowMemoryLimitNotification), (void *)&DetourShowMemoryLimit},
        {(void *)&CDwmAppHost::OnTaskbarNotify, (void *)&DetourTaskbarNotify},
        {(void *)&CDwmAppHost::OnNotifyAppDisabledComposition, (void *)&DetourAppDisabled},
        {(void *)&CDwmAppHost::OnRemoveDisabledNotification, (void *)&DetourRemoveDisabled},
        {(void *)&CDwmAppHost::OnNotifySettingsChangeDisabled, (void *)&DetourSettingsDisabled},
        {(void *)&HandleGhostMsg, (void *)&DetourGhostMsg},
        {(void *)&CGhostMgr::Initialize, (void *)&DetourGhostInitialize},
        {(void *)&CGhostMgr::SetInShutdown, (void *)&DetourGhostShutdown},
        {(void *)&CGhostMgr::Cleanup, (void *)&DetourGhostCleanup},
        {MemberAddress(&CWmiEdidInfo::RecordEdidInfo), (void *)&DetourRecordEdid},
    };
    int i = 0;
    for (auto &target : rgTargets)
    {
        s_rgUiDetours[i] = {target[0], target[1], {}};
        OrigDwm::SetDetourAt(target[0], target[1], s_rgUiDetours[i].rgbSaved);
        ++i;
    }
    s_fUiDetoursOn = true;
}

void FakeDwm::RemoveUiDetours()
{
    if (!s_fUiDetoursOn)
        return;
    for (StateDetour &detour : s_rgUiDetours)
        OrigDwm::RemoveDetourAt(detour.pTarget, detour.rgbSaved);
    s_fUiDetoursOn = false;
}

void FakeDwm::RemoveHostDetours()
{
    if (!s_fHostDetoursOn)
        return;
    for (StateDetour &detour : s_rgHostDetours)
        OrigDwm::RemoveDetourAt(detour.pTarget, detour.rgbSaved);
    s_fHostDetoursOn = false;
}

void FakeDwm::RemoveStateDetours()
{
    if (!s_fStateDetoursOn)
        return;
    for (StateDetour &detour : s_rgStateDetours)
        OrigDwm::RemoveDetourAt(detour.pTarget, detour.rgbSaved);
    s_fStateDetoursOn = false;
}

void FakeDwm::BindPlatformFakes()
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    struct
    {
        const char *pszName;
        void *pfn;
    } rgFakes[] = {
        {"RegisterSessionPort", (void *)&FakeImport_RegisterSessionPort},
        {"CheckDesktopByThreadId", (void *)&FakeImport_CheckDesktopByThreadId},
        {"DwmStartRedirection", (void *)&FakeImport_DwmStartRedirection},
        {"DwmStopRedirection", (void *)&FakeImport_DwmStopRedirection},
        {"DwmpGetAssessment", (void *)&FakeImport_DwmpGetAssessment},
        {"DwmpGetAssessmentUsage", (void *)&FakeImport_DwmpGetAssessmentUsage},
    };
    for (auto &fake : rgFakes)
    {
        if (void **ppSlot = Platform::SlotForTests(fake.pszName))
            *ppSlot = fake.pfn;
        else
            printf("  no platform binding %s\n", fake.pszName);
    }
}

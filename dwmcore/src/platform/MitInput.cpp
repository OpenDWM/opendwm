// PORT10: the Master Input Thread (MitInput.h; docs/win10-19041-plan.md §8.5). win32k's MIT system calls and callbacks
// are verified against 19041's win32kbase and user32 (shared/dll/win10_19041), the system input service against
// 19041's ISM.dll and dwmcore; CoreMessaging's slots are in CoreMessaging.h.

#include "platform/MitInput.h"

#include <string.h>
#include <unknwn.h>
#include <winsvc.h>

#include "platform/CoreMessaging.h"
#include "platform/DragRegions.h"
#include "platform/InteractionInput.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
using namespace CoreMessaging;

// win32u.dll's MIT system calls and the callbacks they take (19041 user32, win32kbase).
typedef INT(WINAPI *PFN_MitDeviceCallback)(void *pNotification);
typedef BOOL(WINAPI *PFN_NtMITSetInputCallbacks)(PFN_MitDeviceCallback pfnDeviceCallback);
typedef BOOL(WINAPI *PFN_NtMITActivateInputProcessing)(PFN_MilInputHitTest pfnHitTestCallback, HANDLE *phIocp);
typedef LONG(WINAPI *PFN_NtMITDispatchCompletion)(UINT purpose, UINT index);
typedef BOOL(WINAPI *PFN_NtMITDeactivateInputProcessing)(void);
typedef HANDLE(WINAPI *PFN_NtMITGetCursorUpdateHandle)(void);

// The DWM's side of the service's hit test: 19041 dwmcore's CInputProxy (vtable 0x18027B460), one method.
struct MitInputProxy;
struct MitInputProxyVtbl
{
    bool(STDMETHODCALLTYPE *HitTestRequest)(MitInputProxy *, BYTE *pCallback);  // tagDITCALLBACKSTRUCT *
};
struct MitInputProxy
{
    const MitInputProxyVtbl *lpVtbl;
};

// 19041-19045: the CoreMessaging session the system input service (ISM.dll) runs in, as 19041's CGlobalMit::Run
// (0x1800AD780) creates it.
typedef HRESULT(WINAPI *PFN_CoreUICreateEx)(int flags, IMessageSession19041 **ppSession);
typedef HRESULT(WINAPI *PFN_CreateSystemInputHost)(MitInputProxy *pProxy, IUnknown **ppHost, bool fReserved);
typedef BOOL(WINAPI *PFN_ManipulationThreadCallback)(BYTE *pMessage, void *pvCtx);    // _MIT_INPUT_INTEROP_MESSAGE *
typedef BOOL(WINAPI *PFN_RegisterManipulationThread)(PFN_ManipulationThreadCallback pfn, void *pvCtx);
typedef BOOL(WINAPI *PFN_SetManipulationInputTarget)(UINT frameId, void *pTarget, UINT cPointers, UINT *pPointerIds);

const DWORD c_pointerFlagWheel = 0x00080000;    // POINTER_FLAG_WHEEL
const DWORD c_pointerFlagHWheel = 0x00100000;   // POINTER_FLAG_HWHEEL

// The caller of MilInput_Start (udwm). The input thread calls its functions under s_clientLock (shared), so that
// MilInput_Stop, which clears them under it (exclusive), returns only once no call is running.
SRWLOCK s_clientLock = SRWLOCK_INIT;
PFN_MilInputHitTest s_pfnHitTest = nullptr;
PFN_MilInputTopWindow s_pfnTopWindow = nullptr;
PFN_MilInputActive s_pfnActive = nullptr;
volatile LONG s_fActive = 0;    // input processing is active

// 15063's thread. s_lifecycleLock orders MilInput_Stop with MitInputThreadProc publishing and clearing s_hIocp, so that
// Stop never misses the thread's wakeup and never posts to a closed port.
SRWLOCK s_lifecycleLock = SRWLOCK_INIT;
HANDLE s_hThread = nullptr;
HANDLE s_hStopEvent = nullptr;
HANDLE s_hIocp = nullptr;
bool s_fStopRequested = false;

// 19041-19045: the thread that hosts the system input service; it runs until the process ends.
HANDLE s_hSystemInputThread = nullptr;
PFN_NtMITDispatchCompletion s_pfnDispatchCompletion = nullptr;
PFN_SetManipulationInputTarget s_pfnSetManipulationInputTarget = nullptr;

// win32k's cursor-update event (NtMITGetCursorUpdateHandle).
SRWLOCK s_cursorLock = SRWLOCK_INIT;
HANDLE s_hCursorUpdate = nullptr;

MitInput::PFN_QueryRegistrarState s_pfnQueryRegistrarForTests = nullptr;
void *s_pvQueryRegistrarForTests = nullptr;

// The hover pointer sources at pt hear it (DragRegions.h). With s_clientLock.
void Hover(POINT pt)
{
    if (s_pfnTopWindow)
        DragRegions::HitTestHover(s_pfnTopWindow(pt, DragRegions::IsShownAt), pt);
}

// Verified in 19041 user32!__xxxClientCallDitThread (0x180026F00).
BOOL WINAPI HitTestCallback(const void *pRequest, void *pResult)
{
    AcquireSRWLockShared(&s_clientLock);
    BOOL fHit = s_pfnHitTest ? s_pfnHitTest(pRequest, pResult) : FALSE;
    // The request (udwm's platform/MitHitTest.h): its point at +0x14, its attributes at +0x80. 19041's hit test moves the
    // hover points too, unless 0x20 is set (CHitTestContext::EvaluateHitTestAttributesAndInputType 0x18004ED64).
    const BYTE *pb = static_cast<const BYTE *>(pRequest);
    if (!(*reinterpret_cast<const DWORD *>(pb + 0x80) & 0x20))
        Hover(*reinterpret_cast<const POINT *>(pb + 0x14));
    ReleaseSRWLockShared(&s_clientLock);
    return fHit;
}

// The thread is ready for win32k's input: the caller hears it (and a caller attached later, from MilInput_Start).
void NotifyActive()
{
    InterlockedExchange(&s_fActive, 1);
    AcquireSRWLockShared(&s_clientLock);
    if (s_pfnActive)
        s_pfnActive();
    ReleaseSRWLockShared(&s_clientLock);
}

void PublishCursorUpdate(HANDLE hCursorUpdate)
{
    AcquireSRWLockExclusive(&s_cursorLock);
    s_hCursorUpdate = hCursorUpdate;
    ReleaseSRWLockExclusive(&s_cursorLock);
}

HANDLE TakeCursorUpdateHandle()
{
    PFN_NtMITGetCursorUpdateHandle pfnGetCursorUpdate =
        PLATFORM_CALL(NtMITGetCursorUpdateHandle, PFN_NtMITGetCursorUpdateHandle);
    if (!pfnGetCursorUpdate)
        return nullptr;
    HANDLE h = pfnGetCursorUpdate();
    return (h && h != INVALID_HANDLE_VALUE) ? h : nullptr;
}

// Verified in 19041 user32!__xxxClientCallDevCallbackSimple (0x180088750): returning 0 is a valid no-op.
INT WINAPI DeviceCallback(void *pNotification)
{
    (void)pNotification;
    return 0;
}

// Verified in 19041 win32kbase!UserSetMITInputCallbacks (0x1C00A5084) -> InputExtensibilityCallout::CreateCoreMsgPort
// (0x1C00A514C) -> CoreMsgCreatePort (0x1C00A5218) -> CoreMessagingK::RegistrarClient::Connect (0x1C00A5624):
// the kernel connects to \BaseNamedObjects\CoreMessagingRegistrar and calls KeBugCheck(0x164) (WIN32K_CRITICAL_FAILURE)
// if CreateCoreMsgPort fails. Genuine dwmcore!CGlobalMit::Run (0x1800AD780) avoids this by calling CoreUICreateEx
// first, whose CoreMessaging!RemoteRegistrarClient::WaitForServiceStartup (0x18008D2A4) starts CoreMessagingRegistrar
// and waits for SERVICE_RUNNING (RegistrarService::Initialize 0x18005667C creates the ALPC port before reporting
// SERVICE_RUNNING).
struct ScmRegistrarContext
{
    SC_HANDLE hScm;
    SC_HANDLE hSvc;
    bool fStartAttempted;
};

MitInput::RegistrarWaitState QueryScmRegistrarState(void *pvCtx)
{
    ScmRegistrarContext *p = static_cast<ScmRegistrarContext *>(pvCtx);
    if (!p->hScm)
    {
        p->hScm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
        if (!p->hScm)
            return MitInput::RegistrarNotReady;
    }

    if (!p->hSvc)
    {
        p->hSvc = OpenServiceW(p->hScm, L"CoreMessagingRegistrar", SERVICE_QUERY_STATUS | SERVICE_START);
        if (!p->hSvc && GetLastError() == ERROR_ACCESS_DENIED)
            p->hSvc = OpenServiceW(p->hScm, L"CoreMessagingRegistrar", SERVICE_QUERY_STATUS);
        if (!p->hSvc)
        {
            return (GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST) ? MitInput::RegistrarUnavailable
                                                                    : MitInput::RegistrarNotReady;
        }
    }

    SERVICE_STATUS ss = {};
    if (!QueryServiceStatus(p->hSvc, &ss))
        return MitInput::RegistrarNotReady;

    if (ss.dwCurrentState == SERVICE_RUNNING)
        return MitInput::RegistrarRunning;

    if (ss.dwCurrentState == SERVICE_STOPPED && !p->fStartAttempted)
    {
        p->fStartAttempted = true;
        if (!StartServiceW(p->hSvc, 0, nullptr))
        {
            DWORD err = GetLastError();
            if (err == ERROR_SERVICE_DISABLED)
                return MitInput::RegistrarUnavailable;
            if (err == ERROR_SERVICE_DATABASE_LOCKED || err == ERROR_SERVICE_DEPENDENCY_FAIL)
                p->fStartAttempted = false;
        }
    }

    return MitInput::RegistrarNotReady;
}

bool WaitForRegistrarLoop(MitInput::PFN_QueryRegistrarState pfnQuery, void *pvCtx, HANDLE hStopEvent, DWORD dwPollMs)
{
    for (;;)
    {
        if (hStopEvent && WaitForSingleObject(hStopEvent, 0) == WAIT_OBJECT_0)
            return false;

        MitInput::RegistrarWaitState state = pfnQuery(pvCtx);
        if (state == MitInput::RegistrarRunning)
            return true;
        if (state == MitInput::RegistrarUnavailable)
            return false;

        if (hStopEvent)
        {
            if (WaitForSingleObject(hStopEvent, dwPollMs) == WAIT_OBJECT_0)
                return false;
        }
        else
        {
            Sleep(dwPollMs);
        }
    }
}

bool WaitForCoreMessagingRegistrar(HANDLE hStopEvent)
{
    if (s_pfnQueryRegistrarForTests)
        return WaitForRegistrarLoop(s_pfnQueryRegistrarForTests, s_pvQueryRegistrarForTests, hStopEvent, 1);
    ScmRegistrarContext ctx = {};
    bool fReady = WaitForRegistrarLoop(QueryScmRegistrarState, &ctx, hStopEvent, 50);
    if (ctx.hSvc)
        CloseServiceHandle(ctx.hSvc);
    if (ctx.hScm)
        CloseServiceHandle(ctx.hScm);
    return fReady;
}

// The MIT of 15063's design: NtMITSetInputCallbacks, then the port's completions dispatched until MilInput_Stop.
DWORD WINAPI MitInputThreadProc(void *pvParam)
{
    (void)pvParam;

    PFN_NtMITSetInputCallbacks pfnSetCallbacks = PLATFORM_CALL(NtMITSetInputCallbacks, PFN_NtMITSetInputCallbacks);
    PFN_NtMITActivateInputProcessing pfnActivate =
        PLATFORM_CALL(NtMITActivateInputProcessing, PFN_NtMITActivateInputProcessing);
    PFN_NtMITDispatchCompletion pfnDispatch = PLATFORM_CALL(NtMITDispatchCompletion, PFN_NtMITDispatchCompletion);
    PFN_NtMITDeactivateInputProcessing pfnDeactivate =
        PLATFORM_CALL(NtMITDeactivateInputProcessing, PFN_NtMITDeactivateInputProcessing);

    // Wait for CoreMessagingRegistrar to reach SERVICE_RUNNING before calling NtMITSetInputCallbacks so early-boot
    // DWM startup does not hit win32kbase!UserSetMITInputCallbacks's KeBugCheck(0x164).
    if (!WaitForCoreMessagingRegistrar(s_hStopEvent))
        return 0;

    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    // Declares this thread as the MIT input thread and registers the device callback. Fails with
    // ERROR_ACCESS_DENIED if the process is not win32kbase's session DWM (g_pepDwm), e.g. in host tests.
    if (!pfnSetCallbacks(DeviceCallback))
        return 0;

    // CMouseSensor's cursor-update event (verified in 19041 win32kbase NtMITGetCursorUpdateHandle 0x1C0090B30: on the
    // MIT thread, after SetInputCallbacks and before ActivateInputProcessing).
    HANDLE hCursorUpdate = TakeCursorUpdateHandle();

    HANDLE hIocp = nullptr;
    if (!pfnActivate(HitTestCallback, &hIocp) || !hIocp)
    {
        if (hCursorUpdate)
            CloseHandle(hCursorUpdate);
        return 0;
    }

    if (hCursorUpdate)
        PublishCursorUpdate(hCursorUpdate);

    AcquireSRWLockExclusive(&s_lifecycleLock);
    bool fStopNow = s_fStopRequested;
    if (!fStopNow)
        s_hIocp = hIocp;
    ReleaseSRWLockExclusive(&s_lifecycleLock);

    if (!fStopNow)
    {
        PlatformLog::Write(L"mitinput: input thread %u active", GetCurrentThreadId());
        NotifyActive();

        // Verified in 19041 win32kbase!IOCPDispatcher::SetupIOCPForDispatcherHandle (0x1C001F2B4) and
        // AssociateKernelIocpWcp (0x1C001F340): ZwAssociateWaitCompletionPacket puts index in KeyContext (ulKey)
        // and purpose (1 = Sensor, 2 = Thread) in ApcContext (lpOverlapped). purpose == 0 is our shutdown sentinel.
        for (;;)
        {
            DWORD dwBytes = 0;
            ULONG_PTR ulKey = 0;
            LPOVERLAPPED lpOverlapped = nullptr;
            if (!GetQueuedCompletionStatus(hIocp, &dwBytes, &ulKey, &lpOverlapped, INFINITE))
            {
                if (!lpOverlapped)
                    break;
                continue;
            }

            UINT purpose = static_cast<UINT>(reinterpret_cast<ULONG_PTR>(lpOverlapped));
            UINT index = static_cast<UINT>(ulKey);
            if (purpose == 0)
                break;

            pfnDispatch(purpose, index);
        }
    }

    pfnDeactivate();
    InterlockedExchange(&s_fActive, 0);
    AcquireSRWLockExclusive(&s_lifecycleLock);
    s_hIocp = nullptr;
    ReleaseSRWLockExclusive(&s_lifecycleLock);
    if (hCursorUpdate)
    {
        PublishCursorUpdate(nullptr);
        CloseHandle(hCursorUpdate);
    }
    CloseHandle(hIocp);
    return 0;
}

// 0x18004E400 (19041 dwmcore) CInputProxy::HitTestRequest
// The service asks the DWM for a hit test of its visuals from its own hit test, which OpenDWM does not forward
// (SystemInputThreadProc). Should it ask, the answer is 19041 dwmcore's when it has no input manager
// (CInputManager::s_HitTestRequest 0x18004E420): no visual hit, the fields below cleared.
bool STDMETHODCALLTYPE InputProxyHitTestRequest(MitInputProxy *pThis, BYTE *pCallback)
{
    (void)pThis;
    *reinterpret_cast<UINT64 *>(pCallback + 0x10) = 0;     // window
    *reinterpret_cast<UINT64 *>(pCallback + 0x18) = 0;     // input sink
    *reinterpret_cast<DWORD *>(pCallback + 0x28) = 0;
    *reinterpret_cast<DWORD *>(pCallback + 0x6C) = 0;
    *reinterpret_cast<DWORD *>(pCallback + 0x70) &= ~1u;
    return true;
}

const MitInputProxyVtbl s_inputProxyVtbl = {InputProxyHitTestRequest};
MitInputProxy s_inputProxy = {&s_inputProxyVtbl};

void SetContactTarget(const InteractionInput::PointerInfo &info, HANDLE hTarget)
{
    UINT pointerId = info.pointerId;
    s_pfnSetManipulationInputTarget(info.frameId, hTarget, 1, &pointerId);
}

// 0x18001C2B0 (19041 dwmcore) CManipulationManager::ManipulationThreadCallback
// The kernel's interop messages reach the service on the MIT thread, and it hands each to the DWM's manipulation
// callback (ISM's Win32kInterop::ProcessInteropCallback 0x1800B5FD8), unchecked: 19041's DWM always registers one
// (CGlobalManipulationManager::ManipulationThreadMain 0x1800B4A20, through the service's RegisterManipulationThread).
// OpenDWM has no DirectManipulation of its own, so its answers are 19041 dwmcore's with nothing to manipulate:
// - 1, hover (_HOVER_INPUT_INFO at +8), at most 30 times a second, for a captured mouse or finger, which win32k does not
//   hit-test (win32kbase CSpatialProcessor::CheckAndSendPointerPositionEffectsUpdate 0x1C00B06C8): dwmcore hit-tests its
//   visuals' interactions for hover (CInputManager::s_HoverHittestRequest 0x18001C338) and reports whether that worked.
//   TRUE.
// - 0, a frame for the manipulation thread (tagMANIPULATION_INPUT_INFO at +8): dwmcore's path when it cannot queue the
//   frame (ProcessManipulationThreadCallbackInput 0x1802260AC): the frame's pointers have no manipulation target, so
//   they go on to the application; wheel frames (POINTER_FLAG_WHEEL | POINTER_FLAG_HWHEEL) are left alone. TRUE.
//   What the hit test gave an interaction tracker's visual (MilInput_HitTestInteraction) goes to it (InteractionInput.h).
BOOL WINAPI ManipulationThreadCallback(BYTE *pMessage, void *pvCtx)
{
    (void)pvCtx;
    if (!pMessage)
        return FALSE;
    DWORD type = *reinterpret_cast<const DWORD *>(pMessage);
    if (type == 1)
    {
        // The point at +4 of it.
        AcquireSRWLockShared(&s_clientLock);
        Hover(*reinterpret_cast<const POINT *>(pMessage + 12));
        ReleaseSRWLockShared(&s_clientLock);
        return TRUE;
    }
    if (type != 0)
        return FALSE;

    // tagMANIPULATION_INPUT_INFO: the pointer count at +0x2C, then one 240-byte record per pointer from +0x38, each
    // starting with its POINTER_INFO (pointerId +4, frameId +8, pointerFlags +0xC), the interaction the hit test named at
    // +0xC0.
    const BYTE *pInfo = pMessage + 8;
    UINT cPointers = *reinterpret_cast<const UINT *>(pInfo + 0x2C);
    UINT frameId = *reinterpret_cast<const UINT *>(pInfo + 0x40);
    UINT pointerFlags = *reinterpret_cast<const UINT *>(pInfo + 0x44);
    const BYTE *pRecord = pInfo + 0x38;
    if (pointerFlags & (c_pointerFlagWheel | c_pointerFlagHWheel))
    {
        if (cPointers)
        {
            InteractionInput::ProcessWheel(*reinterpret_cast<const InteractionInput::PointerInfo *>(pRecord),
                                           *reinterpret_cast<const UINT *>(pRecord + 0xC0));
        }
        return TRUE;
    }

    UINT rgPointerIds[256];     // 19041 dwmcore's CManipulationManager::s_rgPointerIds: MAX_TOUCH_COUNT
    if (cPointers > ARRAYSIZE(rgPointerIds))
        cPointers = ARRAYSIZE(rgPointerIds);
    UINT cOthers = 0;
    for (UINT i = 0; i < cPointers; ++i, pRecord += 240)
    {
        const auto &info = *reinterpret_cast<const InteractionInput::PointerInfo *>(pRecord);
        if (!InteractionInput::ProcessContact(info, *reinterpret_cast<const UINT *>(pRecord + 0xC0), SetContactTarget))
            rgPointerIds[cOthers++] = info.pointerId;
    }
    if (cOthers || !cPointers)
        s_pfnSetManipulationInputTarget(frameId, nullptr, cOthers, rgPointerIds);
    return TRUE;
}

// 0x1800D3B20 (19041 dwmcore) CGlobalMit::CompletionHandler
// CoreMessaging calls it with the completion's ApcContext and KeyContext (WaitController$R, CompletionRecord), which
// win32k's MIT packets fill with the purpose and the index (MitInputThreadProc).
HRESULT STDMETHODCALLTYPE OnMitCompletion(void *pvCtx, ULONG_PTR apcContext, ULONG_PTR keyContext)
{
    (void)pvCtx;
    s_pfnDispatchCompletion(static_cast<UINT>(apcContext), static_cast<UINT>(keyContext));
    return S_OK;
}

// 0x1800AD780 (19041 dwmcore) CGlobalMit::Run
// 19041's DWM runs the system input service, ISM.dll, on its MIT thread. The service publishes
// System\Input\InputFocusEndpoint, which ctfmon's input host waits for, retrying every 100 ms for ever; until it
// exists, every window that closes waits in TSF's teardown for a CoreMessaging connection ctfmon never accepts
// (docs/win10-19041-plan.md §8.2). CGlobalMit::Run's order: a CoreMessaging session (CoreUICreateEx), the service
// (CreateSystemInputHost, which calls NtMITSetInputCallbacks itself), the cursor-update handle,
// NtMITActivateInputProcessing, the port's completions dispatched by the session's loop, then the loop.
// Differences, deliberate:
// - The thread never ends. ISM.dll allows one service per process (OneCoreUAPInputHost::Create 0x180020FC0 fails fast
//   on a second: ISMTestMode::s_instance stays), and one dwm.exe starts desktop managers again
//   (CRedirectionState::RestartTransportAndRedirection). So the service outlives them; the process's end ends it.
// - Hit tests go to udwm's (HitTestCallback: the extended frame's ring, else win32k's own). 19041's go to the service
//   (OneCoreUAPInputHost::HitTest 0x180012420), which routes through the DWM's hit test of its visuals (CInputProxy),
//   a hit test OpenDWM does not have.
DWORD WINAPI SystemInputThreadProc(void *pvParam)
{
    (void)pvParam;

    PFN_NtMITActivateInputProcessing pfnActivate =
        PLATFORM_CALL(NtMITActivateInputProcessing, PFN_NtMITActivateInputProcessing);
    PFN_CoreUICreateEx pfnCreateSession = PLATFORM_CALL(CoreUICreateEx, PFN_CoreUICreateEx);
    PFN_CreateSystemInputHost pfnCreateHost = PLATFORM_CALL(CreateSystemInputHost, PFN_CreateSystemInputHost);
    PFN_RegisterManipulationThread pfnRegisterManipulation =
        PLATFORM_CALL(RegisterManipulationThread, PFN_RegisterManipulationThread);
    s_pfnSetManipulationInputTarget = PLATFORM_CALL(SetManipulationInputTarget, PFN_SetManipulationInputTarget);
    s_pfnDispatchCompletion = PLATFORM_CALL(NtMITDispatchCompletion, PFN_NtMITDispatchCompletion);

    // As MitInputThreadProc: the service's NtMITSetInputCallbacks needs CoreMessagingRegistrar running at boot.
    if (!WaitForCoreMessagingRegistrar(nullptr))
        return 0;

    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);

    // The session, the service and (once input processing is active) the port stay for the process.
    IMessageSession19041 *pSession = nullptr;
    HRESULT hr = pfnCreateSession(1, &pSession);
    if (FAILED(hr) || !pSession)
    {
        PlatformLog::Write(L"mitinput: no session (0x%08X)", (UINT)hr);
        return 0;
    }
    IUnknown *pHost = nullptr;
    hr = pfnCreateHost(&s_inputProxy, &pHost, false);
    if (FAILED(hr) || !pHost)
    {
        PlatformLog::Write(L"mitinput: no system input host (0x%08X)", (UINT)hr);
        return 0;
    }

    // Before input processing starts, so no interop message finds the service without it (ManipulationThreadCallback).
    // The service stores the callback, then registers this thread as the manipulation thread with win32k.
    pfnRegisterManipulation(ManipulationThreadCallback, nullptr);

    HANDLE hCursorUpdate = TakeCursorUpdateHandle();

    HANDLE hIocp = nullptr;
    if (!pfnActivate(HitTestCallback, &hIocp) || !hIocp)
    {
        PlatformLog::Write(L"mitinput: input processing not activated (%u)", GetLastError());
        if (hCursorUpdate)
            CloseHandle(hCursorUpdate);
        return 0;
    }

    IMessageLoopExtensions *pLoop = nullptr;
    hr = pSession->lpVtbl->GetMessageLoopExtensions(pSession, &pLoop);
    if (SUCCEEDED(hr) && pLoop)
    {
        IMessageLoopExtensions19041 *pLoop19041 = reinterpret_cast<IMessageLoopExtensions19041 *>(pLoop);
        hr = pLoop19041->lpVtbl->RegisterThreadCompletionHandler(pLoop19041, hIocp, OnMitCompletion, nullptr);
        pLoop19041->lpVtbl->Release(pLoop19041);
    }
    if (FAILED(hr) || !pLoop)
    {
        PlatformLog::Write(L"mitinput: no completion handler (0x%08X)", (UINT)hr);
        PFN_NtMITDeactivateInputProcessing pfnDeactivate =
            PLATFORM_CALL(NtMITDeactivateInputProcessing, PFN_NtMITDeactivateInputProcessing);
        pfnDeactivate();
        if (hCursorUpdate)
            CloseHandle(hCursorUpdate);
        return 0;
    }

    if (hCursorUpdate)
        PublishCursorUpdate(hCursorUpdate);

    PlatformLog::Write(L"mitinput: system input thread %u active", GetCurrentThreadId());
    NotifyActive();

    for (;;)
        pSession->lpVtbl->Run(pSession);
}

// Whether this process runs as the Window Manager's account (DWM-n, S-1-5-90-0-n), as the session DWM does. The
// system input service fails fast where MitInputThreadProc gives up quietly: it ignores NtMITSetInputCallbacks's
// ERROR_ACCESS_DENIED outside the session DWM (a host test's startup) and goes on to what needs the MIT.
bool IsWindowManagerAccount()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
        return false;
    union
    {
        TOKEN_USER user;
        BYTE rgb[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
    } info;
    DWORD cb = 0;
    bool fWindowManager = false;
    if (GetTokenInformation(hToken, TokenUser, &info, sizeof(info), &cb))
    {
        PSID pSid = info.user.User.Sid;
        SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
        fWindowManager = memcmp(GetSidIdentifierAuthority(pSid), &ntAuthority, sizeof(ntAuthority)) == 0 &&
                         *GetSidSubAuthorityCount(pSid) >= 1 &&
                         *GetSidSubAuthority(pSid, 0) == SECURITY_WINDOW_MANAGER_BASE_RID;
    }
    CloseHandle(hToken);
    return fWindowManager;
}

// 19041-19045, the session DWM: the system input thread, for the process.
bool StartSystemInputThread()
{
    HANDLE hThread = CreateThread(nullptr, 0, SystemInputThreadProc, nullptr, 0, nullptr);
    if (!hThread)
        return false;
    s_hSystemInputThread = hThread;
    return true;
}

// Asynchronous startup (matching 19041 dwmcore!CMit::Start 0x1800B4DF0): DWM startup does not wait while
// MitInputThreadProc waits for CoreMessagingRegistrar during early boot.
bool StartMitThread()
{
    HANDLE hStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!hStopEvent)
        return false;
    s_hStopEvent = hStopEvent;
    AcquireSRWLockExclusive(&s_lifecycleLock);
    s_fStopRequested = false;
    s_hIocp = nullptr;
    ReleaseSRWLockExclusive(&s_lifecycleLock);

    s_hThread = CreateThread(nullptr, 0, MitInputThreadProc, nullptr, 0, nullptr);
    if (s_hThread)
        return true;
    CloseHandle(s_hStopEvent);
    s_hStopEvent = nullptr;
    return false;
}

void Detach()
{
    AcquireSRWLockExclusive(&s_clientLock);
    s_pfnHitTest = nullptr;
    s_pfnTopWindow = nullptr;
    s_pfnActive = nullptr;
    ReleaseSRWLockExclusive(&s_clientLock);
}
} // namespace

BOOL MilInput_Start(PFN_MilInputHitTest pfnHitTest, PFN_MilInputTopWindow pfnTopWindow, PFN_MilInputActive pfnActive)
{
    if (!pfnHitTest || Platform::GetOsBuild() < Platform::c_build15063)
        return FALSE;
    if (!Platform::Resolve(Platform::Bind_NtMITSetInputCallbacks) ||
        !Platform::Resolve(Platform::Bind_NtMITActivateInputProcessing) ||
        !Platform::Resolve(Platform::Bind_NtMITDispatchCompletion) ||
        !Platform::Resolve(Platform::Bind_NtMITDeactivateInputProcessing))
    {
        return FALSE;
    }

    AcquireSRWLockExclusive(&s_clientLock);
    bool fAttached = s_pfnHitTest != nullptr;
    if (!fAttached)
    {
        s_pfnHitTest = pfnHitTest;
        s_pfnTopWindow = pfnTopWindow;
        s_pfnActive = pfnActive;
    }
    ReleaseSRWLockExclusive(&s_clientLock);
    if (fAttached)
        return FALSE;

    // A desktop manager after the first in this process: the system input thread runs on. Already active, it says so
    // here; becoming active, it says so itself (NotifyActive reads the functions set above).
    if (s_hSystemInputThread)
    {
        if (s_fActive && pfnActive)
            pfnActive();
        return TRUE;
    }

    bool fStarted;
    if (Platform::Resolve(Platform::Bind_CoreUICreateEx) && Platform::Resolve(Platform::Bind_CreateSystemInputHost) &&
        Platform::Resolve(Platform::Bind_RegisterManipulationThread) &&
        Platform::Resolve(Platform::Bind_SetManipulationInputTarget) && IsWindowManagerAccount())
    {
        fStarted = StartSystemInputThread();
    }
    else
    {
        fStarted = StartMitThread();
    }
    if (!fStarted)
    {
        PlatformLog::Write(L"mitinput: no thread (%u)", GetLastError());
        Detach();
        return FALSE;
    }
    return TRUE;
}

void MilInput_Stop()
{
    Detach();
    if (!s_hThread)
        return;

    AcquireSRWLockExclusive(&s_lifecycleLock);
    s_fStopRequested = true;
    if (s_hIocp)
        PostQueuedCompletionStatus(s_hIocp, 0, 0, nullptr);
    ReleaseSRWLockExclusive(&s_lifecycleLock);
    SetEvent(s_hStopEvent);

    WaitForSingleObject(s_hThread, INFINITE);
    CloseHandle(s_hThread);
    s_hThread = nullptr;
    CloseHandle(s_hStopEvent);
    s_hStopEvent = nullptr;
}

void MilInput_RequestCursorUpdate()
{
    AcquireSRWLockShared(&s_cursorLock);
    if (s_hCursorUpdate)
        SetEvent(s_hCursorUpdate);
    ReleaseSRWLockShared(&s_cursorLock);
}

bool MitInput::WaitForRegistrarForTests(PFN_QueryRegistrarState pfnQuery, void *pvCtx, HANDLE hStopEvent,
                                        DWORD dwPollMs)
{
    return WaitForRegistrarLoop(pfnQuery, pvCtx, hStopEvent, dwPollMs);
}

void MitInput::SetRegistrarQueryForTests(PFN_QueryRegistrarState pfnQuery, void *pvCtx)
{
    s_pfnQueryRegistrarForTests = pfnQuery;
    s_pvQueryRegistrarForTests = pvCtx;
}

// PORT10: the import shim (docs/win10-plan.md, Phase 2). It defines the symbols of the
// original's imports that 10240 lacks or gives another meaning, so the classes call them unchanged and the linker
// takes them from here instead of from src/import's libraries; they never reach the import table.
//
// On Windows 7 each one calls the original's function, bound at runtime (Bindings.inl). On 10240 each one calls its
// replacement, or is rebuilt from 10240's primitives, or fails with a documented code. Every 10240 behaviour here is
// listed in docs/win10-plan.md section 6.

#include <string.h>

#include "CDwmAppHost.h"
#include "CPortClient.h"
#include "DwmImports.h"
#include "LpcTypes.h"
#include "platform/Hosted.h"
#include "platform/MessageView.h"
#include "platform/Platform.h"
#include "platform/Takeover.h"
#include "platform/Translate.h"

namespace
{
typedef BOOL(WINAPI *PFN_BoolVoid)();
typedef BOOL(WINAPI *PFN_DwmStartRedirection)(BOOL fStart);
typedef BOOL(WINAPI *PFN_RegisterSessionPort)(HANDLE hPort, HANDLE hEvent);
typedef BOOL(WINAPI *PFN_RegisterSessionPort10240)(HANDLE hPort);
typedef BOOL(WINAPI *PFN_CheckDesktopByThreadId)(DWORD dwThreadId);
typedef HANDLE(WINAPI *PFN_OpenThread)(DWORD dwDesiredAccess, BOOL fInherit, DWORD dwThreadId);
typedef DWORD(WINAPI *PFN_GetProcessIdOfThread)(HANDLE hThread);
typedef BOOL(WINAPI *PFN_CheckProcessSession)(DWORD dwProcessId);
typedef HRESULT(WINAPI *PFN_SHGetSignatureInfo)(const WCHAR *pszFile, DWORD dwFlags, SIGNATURE_INFO *pInfo);
typedef HRESULT(WINAPI *PFN_DwmpGetAssessment)(const DWM_ASSESSMENT_INPUT *pInput, DWORD *pdwScore);
typedef HRESULT(WINAPI *PFN_DwmpGetAssessmentUsage)(HWND hWnd, DWORD *pdwPolicy);
typedef BOOL(WINAPI *PFN_GetDesktopID)(DWORD dwKind, ULONGLONG *pidDesktop);
typedef NTSTATUS(NTAPI *PFN_NtDCompositionCommitSynchronizationObject)(HANDLE hSyncObject);
typedef BOOL(NTAPI *PFN_NtUserConfirmResizeCommit)(HWND hwnd);

BOOL MissingBool()
{
    Platform::SetMissingError();
    return FALSE;
}

HRESULT MissingHr()
{
    Platform::SetMissingError();
    return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
}

typedef NTSTATUS(NTAPI *PFN_NtReplyWaitReceivePort)(HANDLE, void **, PORT_MESSAGE *, PORT_MESSAGE *);
typedef NTSTATUS(NTAPI *PFN_NtReplyPort)(HANDLE, PORT_MESSAGE *);
typedef NTSTATUS(NTAPI *PFN_NtAlpcSendWaitReceivePort)(HANDLE, ULONG, PORT_MESSAGE *, void *, PORT_MESSAGE *, SIZE_T *,
                                                       void *, LARGE_INTEGER *);

// The receive's ALPC message attributes (MessageView.h): ALPC_MESSAGE_ATTRIBUTES, then each attribute asked for, in
// the order of their flags, highest first. A serviced 19041 dwmredir asks for these two (its CPortMessage, +0x28).
const ULONG c_alpcAttributeView = 0x40000000;       // ALPC_MESSAGE_VIEW_ATTRIBUTE
const ULONG c_alpcAttributeContext = 0x20000000;    // ALPC_MESSAGE_CONTEXT_ATTRIBUTE
struct ALPC_RECEIVE_ATTRIBUTES
{
    ULONG AllocatedAttributes;  // +0x00
    ULONG ValidAttributes;      // +0x04
    ULONG ViewFlags;            // +0x08 ALPC_DATA_VIEW_ATTR
    HANDLE ViewSection;         // +0x10
    void *ViewBase;             // +0x18 mapped in this process
    SIZE_T ViewSize;            // +0x20
    void *PortContext;          // +0x28 ALPC_CONTEXT_ATTR: the PORT_CONTEXT of CPortBase::PortCompleteConnect
    void *MessageContext;       // +0x30
    ULONG Sequence;             // +0x38
    ULONG MessageId;            // +0x3C
    ULONG CallbackId;           // +0x40
};
static_assert(offsetof(ALPC_RECEIVE_ATTRIBUTES, ViewBase) == 0x18, "ALPC_DATA_VIEW_ATTR layout");
static_assert(offsetof(ALPC_RECEIVE_ATTRIBUTES, PortContext) == 0x28, "ALPC_CONTEXT_ATTR layout");
static_assert(sizeof(ALPC_RECEIVE_ATTRIBUTES) == 0x48, "ALPC receive attributes");

// The view the last message received brought, and that message (MessageView::Of). One thread receives: CPortBase's.
const PORT_MESSAGE *s_pViewMessage;
REMOTE_PORT_VIEW s_viewOfMessage;

// What the receive shim returns for a message it dropped or answered itself: a failure, so CPortBase waits again
// (PortThreadInternal: a failed receive is retried) instead of the shim blocking in a second receive while the other
// wait handles go unserved. Not an NTSTATUS the kernel returns here.
const NTSTATUS c_statusTranslatorConsumed = (NTSTATUS)0xE0DA0001;

// PROTOCOL: the OpenDWM protocol major whose language is Windows 7's (docs/protocol.md).
const USHORT c_wProtocolMajorWin7 = 1;

// The 10240 ids of rewritten sync requests, by MessageId, until their reply (Translate::Outbound).
struct PendingSync
{
    ULONG uMessageId;
    Translate::SyncState sync;
};
const int c_cPending = 64;
PendingSync s_rgPending[c_cPending];
volatile LONG s_lockPending;    // a spin lock: the original imports no SRW or other lock this file could add

void LockPending()
{
    while (InterlockedCompareExchange(&s_lockPending, 1, 0))
        YieldProcessor();
}

void UnlockPending()
{
    InterlockedExchange(&s_lockPending, 0);
}

void RememberSync(ULONG uMessageId, const Translate::SyncState &sync)
{
    LockPending();
    PendingSync *pSlot = nullptr;
    for (PendingSync &pending : s_rgPending)
    {
        if (pending.sync.idOriginal && pending.uMessageId == uMessageId)
        {
            pSlot = &pending;   // the message's own, from a request whose reply was lost
            break;
        }
        if (!pending.sync.idOriginal && !pSlot)
            pSlot = &pending;
    }
    if (!pSlot)
        pSlot = &s_rgPending[uMessageId % c_cPending];     // full (replies lost): reuse a slot
    pSlot->uMessageId = uMessageId;
    pSlot->sync = sync;
    UnlockPending();
}

bool TakeSync(ULONG uMessageId, Translate::SyncState *pSync)
{
    bool fFound = false;
    LockPending();
    for (int i = 0; i < c_cPending; ++i)
    {
        if (s_rgPending[i].sync.idOriginal && s_rgPending[i].uMessageId == uMessageId)
        {
            *pSync = s_rgPending[i].sync;
            s_rgPending[i].sync.idOriginal = 0;
            fFound = true;
            break;
        }
    }
    UnlockPending();
    return fFound;
}

// What the translator remembers between messages (the desktops). The port thread's; a redirection start asks it to
// begin again, because the kernel then announces every desktop again and the stack below has forgotten which is shown.
Translate::State s_translateState;
volatile LONG s_fTranslateStateStale;
bool s_fNoDesktopID;

UINT SystemDpi()
{
    HDC hdc = GetDC(nullptr);
    const int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 0;
    if (hdc)
        ReleaseDC(nullptr, hdc);
    return dpi > 0 ? dpi : 0;
}

// PORT10: live HSPRITE -> HWND map (owned by the port thread), so 19041's UpdateSprite resize sync handle can call
// NtUserConfirmResizeCommit(hwnd) (win32kfull GreConfirmWindowResizeCommit 0x1C026B8E0) after committing the object.
struct SpriteWindow
{
    ULONGLONG hsprite;
    ULONGLONG hwnd;
};
SpriteWindow *s_pSprites;
UINT s_cSprites;
UINT s_capSprites;

void ClearSprites()
{
    s_cSprites = 0;
}

void RememberSprite(ULONGLONG hsprite, ULONGLONG hwnd)
{
    if (!hsprite)
        return;
    for (UINT i = 0; i < s_cSprites; ++i)
    {
        if (s_pSprites[i].hsprite == hsprite)
        {
            s_pSprites[i].hwnd = hwnd;
            return;
        }
    }
    if (s_cSprites == s_capSprites)
    {
        UINT capNew = s_capSprites ? s_capSprites * 2 : 64;
        HANDLE hHeap = GetProcessHeap();
        SpriteWindow *pNew = static_cast<SpriteWindow *>(
            s_pSprites ? HeapReAlloc(hHeap, 0, s_pSprites, capNew * sizeof(SpriteWindow))
                       : HeapAlloc(hHeap, 0, capNew * sizeof(SpriteWindow)));
        if (!pNew)
            return;
        s_pSprites = pNew;
        s_capSprites = capNew;
    }
    s_pSprites[s_cSprites].hsprite = hsprite;
    s_pSprites[s_cSprites].hwnd = hwnd;
    ++s_cSprites;
}

void ForgetSprite(ULONGLONG hsprite)
{
    for (UINT i = 0; i < s_cSprites; ++i)
    {
        if (s_pSprites[i].hsprite == hsprite)
        {
            s_pSprites[i] = s_pSprites[--s_cSprites];
            return;
        }
    }
}

ULONGLONG LookupSpriteWindow(ULONGLONG hsprite)
{
    for (UINT i = 0; i < s_cSprites; ++i)
    {
        if (s_pSprites[i].hsprite == hsprite)
            return s_pSprites[i].hwnd;
    }
    return 0;
}

// Later builds compose every desktop at once, and a desktop switch says which one to show (Translate.h). There is no
// switch when the DWM starts, so the first one is asked for here, once the kernel has announced the input desktop's
// window: OpenDWM's desktop switch, as a datagram from this process to its own port (it arrives after the message
// being handled). Until then the stack shows every desktop's windows, as before.
void AnnounceShownDesktop(HANDLE hPort)
{
    if (s_translateState.idShown || s_fNoDesktopID)
        return;
    PFN_GetDesktopID pfnGetDesktopID = PLATFORM_CALL(GetDesktopID, PFN_GetDesktopID);
    ULONGLONG idDesktop = 0;
    if (!pfnGetDesktopID || !pfnGetDesktopID(1, &idDesktop))
    {
        s_fNoDesktopID = true;      // not this build, or not the session's DWM
        return;
    }
    ULONGLONG hwnd = Translate::DesktopWindow(s_translateState, idDesktop);
    if (!hwnd)
        return;                     // not announced yet
    s_translateState.idShown = idDesktop;

    struct
    {
        UINT uType;
        UINT uFlags;
        ULONGLONG hwndDesktop;
    } command = {Translate::c_idDesktopSwitch, 0, hwnd};
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithPort(hPort);
    if (SUCCEEDED(hr))
        hr = client.SendComplexAsyncRequest(Translate::c_idDesktopSwitch, &command, sizeof(command));
    Hosted::Log(L"desktop shown at start: id %I64X window %I64X (hr %08X)", idDesktop, hwnd, hr);
}

// Windows 7's stack knows one shell window, the shown desktop's (Translate.h). When the shown desktop changes or
// becomes known, the translator has the kernel's message for that desktop's shell window written, and it goes to this
// process's own port as an inject datagram (Hosted.h), which the receive shim turns into the kernel datagram: it
// arrives after the message being handled (the switch itself) and in order with the kernel's own shell-window
// messages; one that those have overtaken is not dispatched (Translate::Injected), and the next is sent then.
void TellShownShellWindow(HANDLE hPort, const Translate::Table *pTable)
{
    BYTE rgbData[Translate::c_cbMaxMessage];
    USHORT cb = 0;
    if (!Translate::ShellWindowStale(pTable, &s_translateState, rgbData, &cb))
        return;
    CPortClient client(0, nullptr);
    HRESULT hr = client.ConnectWithPort(hPort);
    if (SUCCEEDED(hr))
        hr = client.SendComplexAsyncRequest(Hosted::c_idInject, rgbData, (SHORT)cb);
    Hosted::Log(L"shell window of the shown desktop: %I64X (hr %08X)", *reinterpret_cast<ULONGLONG *>(rgbData + 4), hr);
}

// The user's settings keys (platform/UserKeys.h; docs/win10-plan.md section 6). dwminit, in winlogon, duplicates them
// into the process it started and sends their handle values (10240 dwminit DwmpNotifyUserLogon 0x180002E70). That
// process is this one when winlogon is our parent. When a debugger is the IFEO value (vm_takeover.ps1 -Debug: cdb
// starts this process) it is the debugger, our parent, whose parent is winlogon: the keys are then taken out of it.
// A message from any other process is not believed: its numbers would be handles of ours, to be closed later, and one
// that closes the keys would take the user's settings away.
// dwmredir keeps the keys, for every module (DwmRedirectionManagerSetUserKeys/OpenUserKey). dwm.exe then reads its
// preference and policy bits again; udwm reads the ones it uses on the settings change the message becomes
// (CDesktopManager::RereadUserSettings). The theme is a user's setting too (platform/ThemeSource.h): the notification
// window checks it as after a theme change, which reloads it only if this user's is another.

void SetUserKeys(HKEY hkeyPreferences, HKEY hkeyPolicies)
{
    DwmRedirectionManagerSetUserKeys(hkeyPreferences, hkeyPolicies);
    CDwmAppHost::RereadRegistrySettings();
    PostMessageW(CDwmAppHost::s_hWndNotify, WM_THEMECHANGED, 0, 0);
    Hosted::Log(L"user keys: %p %p, preferences %X policies %X", hkeyPreferences, hkeyPolicies,
                CDwmAppHost::s_dwPreferences, CDwmAppHost::s_dwPolicies);
}

// Whether dwSender started this process, itself or through a debugger. *phDebugger is then the debugger's process, for the
// caller to close, else null.
bool IsStartedBy(DWORD dwSender, HANDLE *phDebugger)
{
    *phDebugger = nullptr;
    const DWORD dwParent = Takeover::ParentOf(GetCurrentProcess());
    if (!dwSender || !dwParent)
        return false;
    if (dwSender == dwParent)
        return true;
    HANDLE hParent = OpenProcess(PROCESS_DUP_HANDLE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwParent);
    if (!hParent)
        return false;
    if (Takeover::ParentOf(hParent) != dwSender)
    {
        CloseHandle(hParent);
        return false;
    }
    *phDebugger = hParent;
    return true;
}

// The keys dwSender handed over, or 0 for both: it closes them.
void TakeUserKeys(DWORD dwSender, ULONGLONG hkeyPreferences, ULONGLONG hkeyPolicies)
{
    HANDLE hDebugger;
    if (!IsStartedBy(dwSender, &hDebugger))
    {
        Hosted::Log(L"user keys from process %u refused", dwSender);
        return;
    }
    HANDLE rgh[2] = {reinterpret_cast<HANDLE>(hkeyPreferences), reinterpret_cast<HANDLE>(hkeyPolicies)};
    if (hDebugger)
    {
        for (HANDLE &h : rgh)
        {
            HANDLE hOurs = nullptr;
            if (h)
                DuplicateHandle(hDebugger, h, GetCurrentProcess(), &hOurs, 0, FALSE, DUPLICATE_SAME_ACCESS | DUPLICATE_CLOSE_SOURCE);
            h = hOurs;
        }
        CloseHandle(hDebugger);
    }
    SetUserKeys(static_cast<HKEY>(rgh[0]), static_cast<HKEY>(rgh[1]));
}

// 10240: the connection request being handled, remembered by the receive shim (LPC_CONNECTION_REQUEST), so that the
// admission check, which Windows 7's caller makes by thread id, can name the client's process. CPortBase handles one
// message at a time on the port thread, so the last request is the one being checked.
volatile DWORD s_dwConnectThreadId;
volatile DWORD s_dwConnectProcessId;

// 10240: win32k's NtUserCheckDesktopByThreadId (Windows 7 win32k 0xFFFFF97FFF0E339C) is TRUE when the caller is the
// DWM, the thread is in the DWM's session, and the thread's desktop is the calling thread's; otherwise FALSE with
// ERROR_ACCESS_DENIED. 10240 has no such call. Its DWM admits a client with user32 CheckProcessSession(pid) instead
// (10240 dwmredir CSessionPort::ProcessConnect 0x180002F10; win32kbase NtUserCheckProcessSession 0x1C001CF70: the
// caller must be the DWM and the process in its session, else ERROR_ACCESS_DENIED). That is the rule used here: the
// session, not the desktop, as on 10240. The process comes from the connection request (above), or else from the
// thread. (A first rebuild compared the threads' desktop names: on the VM every client failed it, because DWM-n may
// not open other users' threads.)
BOOL CheckDesktopByThreadId10240(DWORD dwThreadId)
{
    PFN_CheckProcessSession pfnCheckProcessSession = PLATFORM_CALL(CheckProcessSession, PFN_CheckProcessSession);
    if (!pfnCheckProcessSession)
        return MissingBool();

    DWORD dwProcessId = 0;
    if (dwThreadId && dwThreadId == s_dwConnectThreadId)
    {
        dwProcessId = s_dwConnectProcessId;
    }
    else
    {
        PFN_OpenThread pfnOpenThread = PLATFORM_CALL(OpenThread, PFN_OpenThread);
        PFN_GetProcessIdOfThread pfnGetProcessIdOfThread = PLATFORM_CALL(GetProcessIdOfThread, PFN_GetProcessIdOfThread);
        HANDLE hThread = pfnOpenThread && pfnGetProcessIdOfThread
                             ? pfnOpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, dwThreadId)
                             : nullptr;
        if (hThread)
        {
            dwProcessId = pfnGetProcessIdOfThread(hThread);
            CloseHandle(hThread);
        }
    }
    if (dwProcessId && pfnCheckProcessSession(dwProcessId))
        return TRUE;
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

// The receive of later builds (MessageView.h): NtReplyWaitReceivePort's, with the ALPC view the message brought, kept
// for its dispatch, and the port context taken from the context attribute. The legacy call cannot ask for either.
NTSTATUS ReceiveWithView(HANDLE hPort, void **ppvPortContext, PORT_MESSAGE *pReceive)
{
    s_pViewMessage = nullptr;
    PFN_NtAlpcSendWaitReceivePort pfn = PLATFORM_CALL(NtAlpcSendWaitReceivePort, PFN_NtAlpcSendWaitReceivePort);
    if (!pfn)
        return (NTSTATUS)0xC000007A;    // STATUS_PROCEDURE_NOT_FOUND
    ALPC_RECEIVE_ATTRIBUTES attributes;
    memset(&attributes, 0, sizeof(attributes));
    attributes.AllocatedAttributes = c_alpcAttributeView | c_alpcAttributeContext;
    SIZE_T cbReceive = c_cbMaxMessage;  // CPortMessage's buffer
    NTSTATUS status = pfn(hPort, 0, nullptr, nullptr, pReceive, &cbReceive, &attributes, nullptr);
    if (status < 0)
        return status;
    if (ppvPortContext)
        *ppvPortContext = attributes.ValidAttributes & c_alpcAttributeContext ? attributes.PortContext : nullptr;
    if ((attributes.ValidAttributes & c_alpcAttributeView) && attributes.ViewBase)
    {
        s_viewOfMessage.Length = sizeof(REMOTE_PORT_VIEW);
        s_viewOfMessage.ViewSize = attributes.ViewSize;
        s_viewOfMessage.ViewBase = attributes.ViewBase;
        s_pViewMessage = pReceive;
        static LONG s_cViewsLogged;
        if (InterlockedIncrement(&s_cViewsLogged) <= 50)
            Hosted::Log(L"id %08X: its view %p (%Iu bytes)",
                        pReceive->DataLength >= 4 ? *reinterpret_cast<UINT *>(reinterpret_cast<BYTE *>(pReceive) + 0x28) : 0,
                        attributes.ViewBase, attributes.ViewSize);
    }
    return status;
}
}

const REMOTE_PORT_VIEW *MessageView::Of(const PORT_MESSAGE *pMessage, const REMOTE_PORT_VIEW *pConnectionView)
{
    return pMessage && pMessage == s_pViewMessage ? &s_viewOfMessage : pConnectionView;
}

extern "C" {

// ntdll NtReplyWaitReceivePort: the K1 seam (docs/win10-plan.md, Phase 3). CPortBase::PortThreadInternal receives every
// port message here. Windows 7: the original call. Hosted mode: this process's inject datagrams become the observer's
// kernel messages (Hosted.cpp). Later builds: each message goes through the translator (Translate.h) with the running
// build's table, which rewrites it into its Win7 form, or drops it, or answers it itself; dropped and answered ones are
// not returned (see c_statusTranslatorConsumed). CPortBase never passes a reply here (it replies with NtReplyPort).
// Later builds receive with the message's ALPC view (ReceiveWithView, MessageView.h); hosted mode, whose messages are
// this process's own, as before.
NTSTATUS NTAPI NtReplyWaitReceivePort(HANDLE hPort, void **ppvPortContext, PORT_MESSAGE *pReply, PORT_MESSAGE *pReceive)
{
    PFN_NtReplyWaitReceivePort pfn = PLATFORM_CALL(NtReplyWaitReceivePort, PFN_NtReplyWaitReceivePort);
    PFN_NtReplyPort pfnReply = PLATFORM_CALL(NtReplyPort, PFN_NtReplyPort);
    if (!pfn || !pfnReply)
        return (NTSTATUS)0xC000007A;    // STATUS_PROCEDURE_NOT_FOUND
    if (Platform::IsWin7() && !Hosted::IsHosted())
        return pfn(hPort, ppvPortContext, pReply, pReceive);

    NTSTATUS status = Hosted::IsHosted() || pReply || !pReceive ? pfn(hPort, ppvPortContext, pReply, pReceive)
                                                                 : ReceiveWithView(hPort, ppvPortContext, pReceive);
    if (status < 0 || !pReceive)
        return status;
    BYTE *pMsg = reinterpret_cast<BYTE *>(pReceive);
    if (Hosted::IsHosted())
    {
        // The genuine DWM owns win32k's stream: what arrives here is this process's own (Win7 form) and the observer's.
        Hosted::OnReceive(hPort, pMsg);
        static LONG s_cLogged;
        if (InterlockedIncrement(&s_cLogged) <= 200)
            Hosted::Log(L"recv type %04X len %u id %08X", pReceive->Type, pReceive->DataLength,
                        pReceive->DataLength >= 4 ? *reinterpret_cast<UINT *>(pMsg + 0x28) : 0);
        return status;
    }
    if (Platform::IsWin7())
        return status;

    // This process's own inject datagram (TellShownShellWindow): the kernel message it carries, already Windows 7's.
    if (Hosted::Unwrap(pMsg))
    {
        const Translate::Table *pTableInjected = Translate::TableForBuild(Platform::GetOsBuild());
        Translate::Action actionInjected = Translate::Injected(pTableInjected, pMsg, &s_translateState);
        TellShownShellWindow(hPort, pTableInjected);
        return actionInjected == Translate::ActionDrop ? c_statusTranslatorConsumed : status;
    }

    // PROTOCOL: a client of our dwmapi on protocol 1.x speaks Windows 7's language already (docs/protocol.md), so its
    // messages reach the stack as they are. The context is the connection's PORT_CONTEXT (CPortBase::PortCompleteConnect);
    // the kernel's messages and connection requests have none.
    const PORT_CONTEXT *pContext = ppvPortContext ? static_cast<const PORT_CONTEXT *>(*ppvPortContext) : nullptr;
    if (pContext && pContext->wProtocolMajor == c_wProtocolMajorWin7)
    {
        static LONG s_cProtocolLogged;
        if (InterlockedIncrement(&s_cProtocolLogged) <= 200)
            Hosted::Log(L"recv type %04X len %u pid %u id %08X -> OpenDWM %u.%u", pReceive->Type, pReceive->DataLength,
                        (UINT)(ULONG_PTR)pReceive->ClientId.UniqueProcess,
                        pReceive->DataLength >= 4 ? *reinterpret_cast<UINT *>(pMsg + 0x28) : 0, pContext->wProtocolMajor,
                        pContext->wProtocolMinor);
        return status;
    }

    if ((pReceive->Type & 0xFF) == LPC_CONNECTION_REQUEST)
    {
        s_dwConnectProcessId = (DWORD)(ULONG_PTR)pReceive->ClientId.UniqueProcess;
        s_dwConnectThreadId = (DWORD)(ULONG_PTR)pReceive->ClientId.UniqueThread;
    }
    BYTE rgbReply[Translate::c_cbMaxMessage];
    Translate::SyncState sync;
    UINT idIn = pReceive->DataLength >= 4 ? *reinterpret_cast<UINT *>(pMsg + 0x28) : 0;
    if (InterlockedExchange(&s_fTranslateStateStale, 0))
    {
        memset(&s_translateState, 0, sizeof(s_translateState));
        s_translateState.dpiSystem = SystemDpi();
        ClearSprites();
    }
    const Translate::Table *pTable = Translate::TableForBuild(Platform::GetOsBuild());
    ULONGLONG hkeyPreferences = 0, hkeyPolicies = 0;
    if (Translate::UserKeysOf(pTable, pMsg, GetCurrentProcessId(), &hkeyPreferences, &hkeyPolicies) !=
        Translate::UserKeysUnchanged)
    {
        TakeUserKeys((DWORD)(ULONG_PTR)pReceive->ClientId.UniqueProcess, hkeyPreferences, hkeyPolicies);
    }
    // DComp D1: a handle the kernel opened in this process for a message the stack does not take (Translate.h).
    const ULONGLONG hDropped = Translate::HandleToClose(pTable, pMsg);
    // 19041: a visible region win32k made this process's (Translate.h).
    const ULONGLONG hrgnDropped = Translate::RegionToDelete(pTable, pMsg);
    // 19041: a resize DComp SynchronizationObject handle win32k opened in this process on UpdateSprite (Translate.h).
    ULONGLONG hspriteResize = 0;
    const ULONGLONG hResizeSync = Translate::ResizeSyncOf(pTable, pMsg, &hspriteResize);
    Translate::Action action = Translate::Inbound(pTable, pMsg, GetCurrentProcessId(), rgbReply, &sync, &s_translateState);
    if (action == Translate::ActionTranslated && Translate::IsKernel(pMsg) && pReceive->DataLength >= 12)
    {
        UINT idOut = *reinterpret_cast<UINT *>(pMsg + 0x28);
        if (idOut == 0x40000002 && pReceive->DataLength >= 20)
        {
            ULONGLONG hsprite = 0, hwnd = 0;
            memcpy(&hsprite, pMsg + 0x28 + 4, sizeof(hsprite));
            memcpy(&hwnd, pMsg + 0x28 + 12, sizeof(hwnd));
            RememberSprite(hsprite, hwnd);
        }
        else if (idOut == 0x40000003)
        {
            ULONGLONG hsprite = 0;
            memcpy(&hsprite, pMsg + 0x28 + 4, sizeof(hsprite));
            ForgetSprite(hsprite);
        }
    }
    if (hResizeSync)
    {
        NTSTATUS stCommit = (NTSTATUS)0xC000007A;
        if (PFN_NtDCompositionCommitSynchronizationObject pfnCommit = PLATFORM_CALL(
                NtDCompositionCommitSynchronizationObject, PFN_NtDCompositionCommitSynchronizationObject))
        {
            stCommit = pfnCommit(reinterpret_cast<HANDLE>(hResizeSync));
        }
        BOOL fConfirmed = FALSE;
        if (ULONGLONG hwndResize = LookupSpriteWindow(hspriteResize))
        {
            if (PFN_NtUserConfirmResizeCommit pfnConfirm =
                    PLATFORM_CALL(NtUserConfirmResizeCommit, PFN_NtUserConfirmResizeCommit))
            {
                fConfirmed = pfnConfirm(reinterpret_cast<HWND>(hwndResize));
            }
        }
        BOOL fClosed = CloseHandle(reinterpret_cast<HANDLE>(hResizeSync));
        static LONG s_cResizeSyncLogged;
        if (InterlockedIncrement(&s_cResizeSyncLogged) <= 50)
            Hosted::Log(L"id %08X: resize sync %I64X committed (0x%08X) confirmed (%d) closed (%d)", idIn, hResizeSync,
                        (UINT)stCommit, fConfirmed, fClosed);
    }
    if (hDropped && action == Translate::ActionDrop)
    {
        BOOL fClosed = CloseHandle(reinterpret_cast<HANDLE>(hDropped));
        static LONG s_cClosedLogged;
        if (InterlockedIncrement(&s_cClosedLogged) <= 50)
            Hosted::Log(L"id %08X: its handle %I64X closed (%d)", idIn, hDropped, fClosed);
    }
    if (hrgnDropped && (action == Translate::ActionDrop || action == Translate::ActionTranslated))
    {
        BOOL fDeleted = DeleteObject(reinterpret_cast<HGDIOBJ>(hrgnDropped));
        static LONG s_cDeletedLogged;
        if (InterlockedIncrement(&s_cDeletedLogged) <= 50)
            Hosted::Log(L"id %08X: its region %I64X deleted (%d)", idIn, hrgnDropped, fDeleted);
    }
    AnnounceShownDesktop(hPort);
    TellShownShellWindow(hPort, pTable);
    static LONG s_cTakeoverLogged;
    if (InterlockedIncrement(&s_cTakeoverLogged) <= 6000)
        Hosted::Log(L"recv type %04X len %u pid %u id %08X -> action %d id %08X", pReceive->Type, pReceive->DataLength,
                    (UINT)(ULONG_PTR)pReceive->ClientId.UniqueProcess, idIn, (int)action,
                    pReceive->DataLength >= 4 ? *reinterpret_cast<UINT *>(pMsg + 0x28) : 0);
    // 10240's kernel composition attributes (0x2A), which Windows 7's stack refuses for some values (docs/win10-plan.md
    // §6).
    static LONG s_cAttributesLogged;
    if (idIn == 0x4000002A && pReceive->DataLength >= 28 && InterlockedIncrement(&s_cAttributesLogged) <= 20)
    {
        const UINT *pu = reinterpret_cast<const UINT *>(pMsg + 0x28);
        Hosted::Log(L"attribute message (%u bytes): %08X %08X %08X %08X %08X %08X %08X", pReceive->DataLength, pu[0],
                    pu[1], pu[2], pu[3], pu[4], pu[5], pu[6]);
    }
    switch (action)
    {
    case Translate::ActionTranslated:
        if (sync.idOriginal)
            RememberSync(pReceive->MessageId, sync);
        return status;
    case Translate::ActionDrop:
        return c_statusTranslatorConsumed;
    case Translate::ActionAnswer:
        pfnReply(hPort, reinterpret_cast<PORT_MESSAGE *>(rgbReply));
        return c_statusTranslatorConsumed;
    case Translate::ActionAnswerThenDispatch:
        pfnReply(hPort, reinterpret_cast<PORT_MESSAGE *>(rgbReply));
        return status;
    default:    // ActionPass
        return status;
    }
}

// ntdll NtReplyPort: on 10240 a reply to a rewritten sync request gets its 10240 id back (Translate::Outbound).
NTSTATUS NTAPI NtReplyPort(HANDLE hPort, PORT_MESSAGE *pReply)
{
    PFN_NtReplyPort pfn = PLATFORM_CALL(NtReplyPort, PFN_NtReplyPort);
    if (!pfn)
        return (NTSTATUS)0xC000007A;
    Translate::SyncState sync;
    if (!Platform::IsWin7() && !Hosted::IsHosted() && pReply && TakeSync(pReply->MessageId, &sync))
        Translate::Outbound(reinterpret_cast<BYTE *>(pReply), sync);
    return pfn(hPort, pReply);
}

// user32 DwmStartRedirection (Windows 7); 10240: DwmKernelStartup. The original only passes TRUE. (guess) FALSE stops.
BOOL WINAPI DwmStartRedirection(BOOL fStart)
{
    // Hosted mode: win32k redirects to the genuine DWM; the observer stands in for the kernel's bring-up stream.
    if (Hosted::IsHosted())
    {
        if (fStart)
            Hosted::StartObserver();
        else
            Hosted::StopObserver();
        return TRUE;
    }
    if (Platform::IsWin7())
    {
        PFN_DwmStartRedirection pfn = PLATFORM_CALL(DwmStartRedirection, PFN_DwmStartRedirection);
        return pfn ? pfn(fStart) : MissingBool();
    }
    if (fStart)
        InterlockedExchange(&s_fTranslateStateStale, 1);
    PFN_BoolVoid pfn = fStart ? PLATFORM_CALL(DwmKernelStartup, PFN_BoolVoid) : PLATFORM_CALL(DwmKernelShutdown, PFN_BoolVoid);
    BOOL fResult = pfn ? pfn() : MissingBool();
    DWORD dwError = GetLastError();
    Hosted::Log(L"%s: %d (error %lu)", fStart ? L"DwmKernelStartup" : L"DwmKernelShutdown", fResult, dwError);
    SetLastError(dwError);
    return fResult;
}

// user32 DwmStopRedirection (Windows 7); 10240: DwmKernelShutdown.
BOOL WINAPI DwmStopRedirection()
{
    if (Hosted::IsHosted())
    {
        Hosted::StopObserver();
        return TRUE;
    }
    PFN_BoolVoid pfn = Platform::IsWin7() ? PLATFORM_CALL(DwmStopRedirection, PFN_BoolVoid)
                                          : PLATFORM_CALL(DwmKernelShutdown, PFN_BoolVoid);
    BOOL fResult = pfn ? pfn() : MissingBool();
    if (!Platform::IsWin7())
    {
        DWORD dwError = GetLastError();
        Hosted::Log(L"DwmKernelShutdown: %d (error %lu)", fResult, dwError);
        SetLastError(dwError);
    }
    return fResult;
}

// user32 RegisterSessionPort(port, event) (Windows 7); 10240: RegisterSessionPort(port). 10240's win32k takes no
// event (docs/win10-plan.md §6, Q3); what replaces its signal is Phase 4's question.
BOOL WINAPI RegisterSessionPort(HANDLE hPort, HANDLE hEvent)
{
    // Hosted mode: the session's DWM slot is the genuine DWM's; this process registers nothing.
    if (Hosted::IsHosted())
        return TRUE;
    if (Platform::IsWin7())
    {
        PFN_RegisterSessionPort pfn = PLATFORM_CALL(RegisterSessionPort, PFN_RegisterSessionPort);
        return pfn ? pfn(hPort, hEvent) : MissingBool();
    }
    PFN_RegisterSessionPort10240 pfn = PLATFORM_CALL(RegisterSessionPort10240, PFN_RegisterSessionPort10240);
    BOOL fResult = pfn ? pfn(hPort) : MissingBool();
    DWORD dwError = GetLastError();
    Hosted::Log(L"RegisterSessionPort: %d (error %lu)", fResult, dwError);
    SetLastError(dwError);
    return fResult;
}

// user32 CheckDesktopByThreadId (Windows 7); 10240: CheckProcessSession (above).
BOOL WINAPI CheckDesktopByThreadId(DWORD dwThreadId)
{
    if (Platform::IsWin7())
    {
        PFN_CheckDesktopByThreadId pfn = PLATFORM_CALL(CheckDesktopByThreadId, PFN_CheckDesktopByThreadId);
        return pfn ? pfn(dwThreadId) : MissingBool();
    }
    return CheckDesktopByThreadId10240(dwThreadId);
}

// shlwapi #559 SHGetSignatureInfo (Windows 7); 10240: E_NOTIMPL, as 10240's own #559 (SHUNIMPL) fails. The only
// caller (CDwmAppHost::OnAppDisabledComposition) then names the process by its id.
HRESULT WINAPI SHGetSignatureInfo(const WCHAR *pszFile, DWORD dwFlags, SIGNATURE_INFO *pInfo)
{
    if (Platform::IsWin7())
    {
        PFN_SHGetSignatureInfo pfn = PLATFORM_CALL(SHGetSignatureInfo, PFN_SHGetSignatureInfo);
        return pfn ? pfn(pszFile, dwFlags, pInfo) : MissingHr();
    }
    return E_NOTIMPL;
}

// dwmapi #118 DwmpGetAssessment (Windows 7); 10240: no WinSAT assessment, E_NOTIMPL with a score of 0.
HRESULT WINAPI DwmpGetAssessment(const DWM_ASSESSMENT_INPUT *pInput, DWORD *pdwScore)
{
    if (Platform::IsWin7())
    {
        PFN_DwmpGetAssessment pfn = PLATFORM_CALL(DwmpGetAssessment, PFN_DwmpGetAssessment);
        return pfn ? pfn(pInput, pdwScore) : MissingHr();
    }
    if (pdwScore)
        *pdwScore = 0;
    return E_NOTIMPL;
}

// dwmapi #119 DwmpGetAssessmentUsage (Windows 7); 10240: composition is mandatory, so the policy is 2 ("force",
// CDwmAppHost::VerifyGraphicsAssesment) and the assessment's result does not decide.
HRESULT WINAPI DwmpGetAssessmentUsage(HWND hWnd, DWORD *pdwPolicy)
{
    if (Platform::IsWin7())
    {
        PFN_DwmpGetAssessmentUsage pfn = PLATFORM_CALL(DwmpGetAssessmentUsage, PFN_DwmpGetAssessmentUsage);
        return pfn ? pfn(hWnd, pdwPolicy) : MissingHr();
    }
    if (!pdwPolicy)
        return E_INVALIDARG;
    *pdwPolicy = 2;
    return S_OK;
}
}

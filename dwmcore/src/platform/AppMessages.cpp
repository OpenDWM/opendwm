// PORT10: the applications' messages (AppMessages.h; docs/dcomp-plan.md D3). CoreMessaging's interfaces are private:
// CoreMessaging.h declares their slots, and the calls are 10240's dwmcore's.

#include "platform/AppMessages.h"

#include <stddef.h>
#include <string.h>
#include <sddl.h>
#include <unknwn.h>

#include "WPF.h"
#include "platform/CoreMessaging.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
using namespace CoreMessaging;

typedef HRESULT(WINAPI *PFN_CoreUICreate)(IMessageSession **ppSession);
typedef HRESULT(WINAPI *PFN_CoreUICallCreateConversationHost)(IMessageSession *pSession, IUnknown *pConversation,
                                                              IUnknown **ppSendHost, IUnknown **ppReceiveHost);
typedef HRESULT(WINAPIV *PFN_CoreUICallSend)(IUnknown *pSendHost, const void *pAddress, USHORT message, USHORT kind,
                                             const BYTE *pFormat, ...);
// 19041 CoreUICallSend gained a DWORD argument (2) between pAddress and message (docs/win10-19041-plan.md §7 Q7).
typedef HRESULT(WINAPIV *PFN_CoreUICallSend19041)(IUnknown *pSendHost, const void *pAddress, UINT flags, USHORT message,
                                                  USHORT kind, const BYTE *pFormat, ...);

bool Is19041()
{
    DWORD build = Platform::GetOsBuild();
    return build >= Platform::c_build19041 && build <= Platform::c_build19045;
}

const GUID c_iidUnknown = {0x00000000, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
const GUID c_iidConversationCallbacks = {0x6DFAE6DA, 0x7941, 0x4C1E, {0xA5, 0x65, 0xC1, 0x81, 0x61, 0xB3, 0x00, 0x18}};
const GUID c_iidConversationServer = {0x5E648581, 0x8BF0, 0x4F2A, {0x9F, 0x51, 0x28, 0xD0, 0x9A, 0x22, 0x02, 0xD6}};

// 10240's and 19041's values (19041 adds the LPAC composition capability SID, CMessageConversationHost::InitializeServer).
const wchar_t c_szConversation[] = L"System\\CompositionEngine";
const wchar_t c_szAccess[] = L"D:(A;;0x01;;;WD)(A;;0x01;;;AC)";    // everyone, and app containers, may connect
const wchar_t c_szAccess19041[] =
    L"D:(A;;0x01;;;WD)(A;;0x01;;;AC)"
    L"(A;;0x01;;;S-1-15-3-1024-1502825166-1963708345-2616377461-2562897074-4192028372-3968301570-1997628692-1435953622)";
const UINT c_conversationMode = 1;          // CreateConversation's item owner, restart policy and connection mode
const UINT c_runDrain = 3;                  // Run at the end: what is queued, then it returns (MessagingThread)
const UINT c_wmRequests = WM_APP;           // the messaging thread's: requests are queued
const HRESULT c_hrNotHandled = static_cast<HRESULT>(0x87B2000D);   // (guess: name) OnItemMessage's, OnIDFreed's (10240)
const HRESULT c_hrNotHandled19041 = static_cast<HRESULT>(0x87B2080C); // 19041 CMessageConversationHost::OnItemMessage
const HRESULT c_hrAttachDisconnect19041 = static_cast<HRESULT>(0x87B20816); // 19041 Channel_SetConnectionId -> DisconnectClient

// The messages: {conversation, item} addresses an item of a conversation; message 1 is an animation's, kind 0 its time
// events, kind 1 its handoff value. The formats are CoreMessaging's argument lists (a count, the types, 0): 7 a UINT,
// 9 a float (passed as a double); 10240 dwmcore's 0x1801618D2 and 0x1801618D6.
struct Address
{
    UINT conversation;
    UINT item;
};
// 19041 CoreUICallSend addresses use two 64-bit slots (CBaseExpression::NotifyAnimationStateChanged 0x1800AA400).
struct Address19041
{
    UINT64 conversation;
    UINT64 item;
};
const USHORT c_messageAnimation = 1;
const USHORT c_kindTimeEvent = 0;
const USHORT c_kindHandoffValue = 1;
const BYTE c_rgbTimeEventFormat[] = {2, 7, 7, 0};
const BYTE c_rgbHandoffValueFormat[] = {1, 9, 0};

// D7e4: message 0 is an expression's state change, its kind the value's type (0 a scalar, 1-3 a vector2-4, 4 a 3x2
// matrix, 5 a 4x4 one): the event (3, an int), then the scalar (9) or the floats (14, a blob of the next two bytes' size,
// passed by address); 10240's 0x1801618B0 .. 0x1801618CC. Message 3 is a visual's property change, kind 1 a vector2 and
// 2 a vector3: the property (a UINT), then the floats; 0x1801618E0, 0x1801618E6. 10240 takes 0x87B20805 from a state
// change's send as success (guess: no receiver).
// 19041 shifts StateChange kinds (1 Scalar, 2 Vec2, 3 Vec3, 4 Vec4, 7 Mat3x2, 8 Mat4x4) and moves PropertyChange to
// message 13 with kinds 2 (Vec2) and 3 (Vec3) (CPropertyChangeResource 0x1802CE71F/0x1802CE725).
const USHORT c_messageStateChange = 0;
const USHORT c_messagePropertyChange = 3;
const USHORT c_messagePropertyChange19041 = 13;
const USHORT c_rgStateKind19041[6] = {1, 2, 3, 4, 7, 8};
const BYTE c_rgbStateScalarFormat[] = {2, 3, 9, 0};
const BYTE c_rgrgbStateFormat[6][6] = {
    {}, {2, 3, 14, 0x08, 0, 0}, {2, 3, 14, 0x0C, 0, 0}, {2, 3, 14, 0x10, 0, 0}, {2, 3, 14, 0x18, 0, 0},
    {2, 3, 14, 0x40, 0, 0},
};
const BYTE c_rgrgbPropertyFormat[3][6] = {{}, {2, 7, 14, 0x08, 0, 0}, {2, 7, 14, 0x0C, 0, 0}};
// 19041's message 8 is an interaction tracker's (CInteractionTracker::SendPendingStateChangeCallbacks 0x1801CB588,
// SendValuesChangedCallbackIfNecessary 0x1801CB938): the values, an inertia's, or a state with the request's id.
const USHORT c_messageTracker19041 = 8;
const BYTE c_rgbTrackerValuesFormat[] = {3, 14, 12, 0, 9, 3, 0};
const BYTE c_rgbTrackerInertiaFormat[] = {11, 14, 12, 0, 9, 14, 12, 0, 9, 14, 12, 0, 12, 9, 12, 12, 3, 12, 0};
const BYTE c_rgbTrackerStateFormat[] = {2, 3, 12, 0};
const BYTE c_rgbTrackerIgnoredFormat[] = {1, 3, 0};
const USHORT c_kindTrackerIgnored = 2;
const HRESULT c_hrStateChangeSent = static_cast<HRESULT>(0x87B20805);

// The conversation's callbacks (CoreMessaging.h). Ours, as 10240 dwmcore's CMessageConversationHost (vtable
// 0x180167ED8, CMessageConversationHost::OnIDFreed 0x1800995F0 and a function that returns 0 in the other two) and
// 19041's (CMessageConversationHost::OnItemMessage 0x1800E19A0), take nothing from their peers.
HRESULT STDMETHODCALLTYPE CallbacksQueryInterface(ConversationCallbacks *pThis, REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (IsEqualGUID(riid, c_iidUnknown) || IsEqualGUID(riid, c_iidConversationCallbacks))
    {
        *ppv = pThis;
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

// A static object.
ULONG STDMETHODCALLTYPE CallbacksAddRef(ConversationCallbacks *)
{
    return 1;
}

ULONG STDMETHODCALLTYPE CallbacksRelease(ConversationCallbacks *)
{
    return 1;
}

// 19041's connectionId -> resolved conversation id map (owned by the messaging thread).
struct ConnEntry
{
    UINT64 connectionId;
    UINT conversation;
};
ConnEntry *s_pConns;
UINT s_cConns;
UINT s_capConns;

void UnmapConversation(UINT conversation)
{
    for (UINT i = 0; i < s_cConns; )
    {
        if (s_pConns[i].conversation == conversation)
            s_pConns[i] = s_pConns[--s_cConns];
        else
            ++i;
    }
}

void MapConnection(UINT64 connectionId, UINT conversation)
{
    for (UINT i = 0; i < s_cConns; ++i)
    {
        if (s_pConns[i].connectionId == connectionId)
        {
            s_pConns[i].conversation = conversation;
            return;
        }
    }
    if (s_cConns == s_capConns)
    {
        UINT capNew = s_capConns ? s_capConns * 2 : 128;
        void *pv = s_pConns;
        if (s_pConns)
        {
            if (FAILED(WPF::g_pProcessHeap->Realloc(&pv, capNew * sizeof(ConnEntry))))
                return;
        }
        else
        {
            pv = WPF::g_pProcessHeap->Alloc(capNew * sizeof(ConnEntry));
            if (!pv)
                return;
        }
        s_pConns = static_cast<ConnEntry *>(pv);
        s_capConns = capNew;
    }
    s_pConns[s_cConns].connectionId = connectionId;
    s_pConns[s_cConns].conversation = conversation;
    ++s_cConns;
}

UINT ResolveConversation(UINT64 key)
{
    if (!Is19041())
        return static_cast<UINT>(key);
    for (UINT i = 0; i < s_cConns; ++i)
    {
        if (s_pConns[i].connectionId == key)
            return s_pConns[i].conversation;
    }
    return 0;
}

HRESULT STDMETHODCALLTYPE CallbacksOnItemMessage(ConversationCallbacks *, UINT, UINT, void *, void *, UINT)
{
    return Is19041() ? c_hrNotHandled19041 : c_hrNotHandled;
}

HRESULT STDMETHODCALLTYPE CallbacksOnPeerConnected(ConversationCallbacks *, UINT, UINT, UINT, void **)
{
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CallbacksOnPeerDisconnected(ConversationCallbacks *, UINT conversation, void *)
{
    UnmapConversation(conversation);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE CallbacksOnIDFreed(ConversationCallbacks *, UINT, UINT, void *)
{
    return c_hrNotHandled;
}

const ConversationCallbacksVtbl c_callbacksVtbl = {
    CallbacksQueryInterface, CallbacksAddRef, CallbacksRelease, CallbacksOnItemMessage, CallbacksOnPeerConnected,
    CallbacksOnPeerDisconnected, CallbacksOnIDFreed,
};
ConversationCallbacks s_callbacks = {&c_callbacksVtbl};

// The messaging thread's objects (nullptr: none); only it touches them.
IMessageSession *s_pSession;
IMessageLoopExtensions *s_pLoop;
IUnknown *s_pPort;
IUnknown *s_pConversation;
IMessageConversationServer *s_pServer;
IUnknown *s_pSendHost;                      // CoreUICallCreateConversationHost's sender

// What the composition thread queued: pushed there, taken all at once and run oldest first by the messaging thread.
struct Request
{
    SLIST_ENTRY link;                       // first: the heap's 16-byte alignment is the list's
    enum Kind : UINT
    {
        Attach,
        TimeEvent,
        HandoffValue,
        StateChange,
        PropertyChange,
        TrackerChange,
    } kind;
    UINT64 conversation;                    // 10240: 32-bit conversation; 19041: 64-bit connectionId
    UINT item;                              // the callback id; for Attach, the process id
    UINT rgValue[2];                        // a time event's; a state change's event and kind; a property change's
                                            // property and kind; a tracker's kind and flags
    int requestId;                          // a tracker's
    float value;
    float rgf[16];                          // a state change's or property change's value
};
SLIST_HEADER s_requests;
HANDLE s_hThread;
DWORD s_threadId;
AppMessages::Counts s_counts;

// Every CoreMessaging object starts with IUnknown's slots.
template <typename T> void ReleaseObject(T *&p)
{
    if (p)
    {
        reinterpret_cast<IUnknown *>(p)->Release();
        p = nullptr;
    }
}

// 10240's CMessageConversationHost::Initialize (0x180095FC4) and 19041's InitializeServer (0x1800B3E4C): a port anyone
// may connect to, the conversation on it, its server side, and a sender.
HRESULT OpenConversation()
{
    PSECURITY_DESCRIPTOR pDescriptor = nullptr;
    const wchar_t *pszAccess = Is19041() ? c_szAccess19041 : c_szAccess;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(pszAccess, SDDL_REVISION_1, &pDescriptor, nullptr))
        return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr;
    if (Is19041())
    {
        auto *pSession19 = reinterpret_cast<IMessageSession19041 *>(s_pSession);
        hr = pSession19->lpVtbl->CreatePort(pSession19, pDescriptor, &s_pPort);
        if (SUCCEEDED(hr))
        {
            ConversationOptions19041 opts = {0, 1};
            UINT outId = 0;
            hr = pSession19->lpVtbl->CreateConversation(pSession19, c_szConversation, s_pPort, &opts,
                                                        c_conversationMode, c_conversationMode, c_conversationMode,
                                                        &s_callbacks, &outId, &s_pConversation);
        }
    }
    else
    {
        hr = s_pSession->lpVtbl->CreatePort(s_pSession, pDescriptor, &s_pPort);
        if (SUCCEEDED(hr))
        {
            hr = s_pSession->lpVtbl->CreateConversation(s_pSession, c_szConversation, s_pPort, c_conversationMode,
                                                        c_conversationMode, c_conversationMode, &s_callbacks,
                                                        &s_pConversation);
        }
    }
    if (SUCCEEDED(hr))
        hr = s_pConversation->QueryInterface(c_iidConversationServer, reinterpret_cast<void **>(&s_pServer));
    if (SUCCEEDED(hr))
    {
        hr = PLATFORM_CALL(CoreUICallCreateConversationHost, PFN_CoreUICallCreateConversationHost)(
            s_pSession, s_pConversation, &s_pSendHost, nullptr);
    }
    LocalFree(pDescriptor);
    return hr;
}

// 10240's CMessageConversationHost::Disconnect (0x1800E9C98), in its order.
void CloseConversation()
{
    ReleaseObject(s_pSendHost);
    ReleaseObject(s_pConversation);
    ReleaseObject(s_pServer);
    ReleaseObject(s_pPort);
    if (s_pConns)
    {
        WPF::g_pProcessHeap->Free(s_pConns);
        s_pConns = nullptr;
    }
    s_cConns = 0;
    s_capConns = 0;
}

// One request: 10240's CComposition::Channel_SetCallbackId (0x18004C324), 19041's Channel_SetConnectionId (0x1800D507C),
// CAnimation::UpdateAnimateValues (0x1800228A0, a time event) and CAnimation::GetHandoffData (0x180022610, handoff).
void RunRequest(const Request &request)
{
    const bool f19041 = Is19041();
    if (request.kind == Request::Attach)
    {
        bool fAttached = false;
        if (f19041)
        {
            auto *pServer19 = reinterpret_cast<IMessageConversationServer19041 *>(s_pServer);
            UINT outConv = 0;
            HRESULT hrAttach = pServer19->lpVtbl->AttachClient(pServer19, request.conversation, request.item, &outConv);
            if (hrAttach == c_hrAttachDisconnect19041 && s_pSession)
            {
                auto *pSession19 = reinterpret_cast<IMessageSession19041 *>(s_pSession);
                if (pSession19->lpVtbl->DisconnectClient)
                    pSession19->lpVtbl->DisconnectClient(pSession19, request.item, 0);
            }
            fAttached = hrAttach == S_OK;
            if (fAttached && outConv)
                MapConnection(request.conversation, outConv);
        }
        else
        {
            fAttached = s_pServer->lpVtbl->AttachClient(s_pServer, static_cast<UINT>(request.conversation),
                                                        request.item) == S_OK;
        }
        ++(fAttached ? s_counts.attached : s_counts.refused);
        return;
    }
    UINT conv = ResolveConversation(request.conversation);
    if (!conv)
        return;
    Address address = {conv, request.item};
    Address19041 address19 = {conv, request.item};
    PFN_CoreUICallSend pfnSend = PLATFORM_CALL(CoreUICallSend, PFN_CoreUICallSend);
    PFN_CoreUICallSend19041 pfnSend19 = PLATFORM_CALL(CoreUICallSend, PFN_CoreUICallSend19041);
    HRESULT hr;
    if (request.kind == Request::TimeEvent)
    {
        hr = f19041
                 ? pfnSend19(s_pSendHost, &address19, 2, c_messageAnimation, c_kindTimeEvent, c_rgbTimeEventFormat,
                             request.rgValue[0], request.rgValue[1])
                 : pfnSend(s_pSendHost, &address, c_messageAnimation, c_kindTimeEvent, c_rgbTimeEventFormat,
                           request.rgValue[0], request.rgValue[1]);
        if (SUCCEEDED(hr))
            ++s_counts.timeEvents;
    }
    else if (request.kind == Request::HandoffValue)
    {
        hr = f19041
                 ? pfnSend19(s_pSendHost, &address19, 2, c_messageAnimation, c_kindHandoffValue, c_rgbHandoffValueFormat,
                             static_cast<double>(request.value))
                 : pfnSend(s_pSendHost, &address, c_messageAnimation, c_kindHandoffValue, c_rgbHandoffValueFormat,
                           static_cast<double>(request.value));
        if (SUCCEEDED(hr))
            ++s_counts.handoffValues;
    }
    else if (request.kind == Request::StateChange)
    {
        // 10240's CBaseExpression::NotifyAnimationStateChanged (0x18010E508), 19041's (0x1800AA400).
        USHORT kind = static_cast<USHORT>(request.rgValue[1]);
        USHORT kind19 = kind < 6 ? c_rgStateKind19041[kind] : kind;
        int event = static_cast<int>(request.rgValue[0]);
        if (!kind)
            hr = f19041
                     ? pfnSend19(s_pSendHost, &address19, 2, c_messageStateChange, kind19, c_rgbStateScalarFormat, event,
                                 static_cast<double>(request.rgf[0]))
                     : pfnSend(s_pSendHost, &address, c_messageStateChange, kind, c_rgbStateScalarFormat, event,
                               static_cast<double>(request.rgf[0]));
        else
            hr = f19041
                     ? pfnSend19(s_pSendHost, &address19, 2, c_messageStateChange, kind19, c_rgrgbStateFormat[kind], event,
                                 request.rgf)
                     : pfnSend(s_pSendHost, &address, c_messageStateChange, kind, c_rgrgbStateFormat[kind], event,
                               request.rgf);
        if (hr == c_hrStateChangeSent)
            hr = S_OK;
        if (SUCCEEDED(hr))
            ++s_counts.stateChanges;
    }
    else if (request.kind == Request::TrackerChange)
    {
        const USHORT kind = static_cast<USHORT>(request.rgValue[0]);
        const UINT flags = request.rgValue[1];
        if (kind == 0)
            hr = pfnSend19(s_pSendHost, &address19, 2, c_messageTracker19041, kind, c_rgbTrackerValuesFormat, request.rgf,
                           static_cast<double>(request.rgf[3]), request.requestId);
        else if (kind == 1)
            hr = pfnSend19(s_pSendHost, &address19, 2, c_messageTracker19041, kind, c_rgbTrackerInertiaFormat, request.rgf,
                           static_cast<double>(request.rgf[3]), request.rgf + 4, static_cast<double>(request.rgf[7]),
                           request.rgf + 8, flags & 1, static_cast<double>(request.rgf[11]), (flags >> 1) & 1,
                           (flags >> 2) & 1, request.requestId, (flags >> 3) & 1);
        else if (kind == c_kindTrackerIgnored)
            hr = pfnSend19(s_pSendHost, &address19, 2, c_messageTracker19041, kind, c_rgbTrackerIgnoredFormat,
                           request.requestId);
        else
            hr = pfnSend19(s_pSendHost, &address19, 2, c_messageTracker19041, kind, c_rgbTrackerStateFormat,
                           request.requestId, (flags >> 3) & 1);
        if (SUCCEEDED(hr))
            ++s_counts.trackerChanges;
    }
    else
    {
        // 10240's CPropertyChangeResource::NotifyVector2/3PropertyChanged; 19041 uses msg 13, kinds 2/3, props 28/29.
        USHORT kind = static_cast<USHORT>(request.rgValue[1]);
        UINT prop19 = request.rgValue[0];
        if (prop19 == 24)
            prop19 = 28;
        else if (prop19 == 25)
            prop19 = 29;
        hr = f19041
                 ? pfnSend19(s_pSendHost, &address19, 2, c_messagePropertyChange19041, static_cast<USHORT>(kind + 1),
                             c_rgrgbPropertyFormat[kind], prop19, request.rgf)
                 : pfnSend(s_pSendHost, &address, c_messagePropertyChange, kind, c_rgrgbPropertyFormat[kind],
                           request.rgValue[0], request.rgf);
        if (SUCCEEDED(hr))
            ++s_counts.propertyChanges;
    }
    if (FAILED(hr))
        ++s_counts.failed;
}

// The queue's requests, oldest first; with a conversation, run, else dropped.
void RunRequests()
{
    SLIST_ENTRY *pEntry = InterlockedFlushSList(&s_requests);
    SLIST_ENTRY *pOldest = nullptr;
    while (pEntry)
    {
        SLIST_ENTRY *pNext = pEntry->Next;
        pEntry->Next = pOldest;
        pOldest = pEntry;
        pEntry = pNext;
    }
    while (pOldest)
    {
        Request *pRequest = CONTAINING_RECORD(pOldest, Request, link);
        pOldest = pOldest->Next;
        if (s_pSendHost)
            RunRequest(*pRequest);
        WPF::g_pProcessHeap->Free(pRequest);
    }
}

// The messaging thread: a GUI thread with a message queue first, so that CoreMessaging runs its work through the
// queue (its UserAdapter: a window it posts to, UserAdapter::SchedulePostPriorityUserDispatch 0x180039BE8, and a hook
// on the thread's waits), as on an application's UI thread. Then the session (10240's
// CPartitionVerticalBlankScheduler::Run), the conversation, and the message loop: the session's messages dispatched,
// the requests run. At the end a last run of what is queued (c_runDrain).
DWORD WINAPI MessagingThread(void *pvReady)
{
    IsGUIThread(TRUE);
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    SetEvent(static_cast<HANDLE>(pvReady));

    HRESULT hr = PLATFORM_CALL(CoreUICreate, PFN_CoreUICreate)(&s_pSession);
    if (SUCCEEDED(hr))
        hr = s_pSession->lpVtbl->GetMessageLoopExtensions(s_pSession, &s_pLoop);
    if (FAILED(hr))
        PlatformLog::Write(L"appmessages: no session (0x%08X)", (UINT)hr);
    if (SUCCEEDED(hr))
    {
        hr = OpenConversation();
        if (FAILED(hr))
        {
            PlatformLog::Write(L"appmessages: no conversation %s (0x%08X)", c_szConversation, (UINT)hr);
            CloseConversation();
        }
        else
        {
            PlatformLog::Write(L"appmessages: conversation %s on thread %u", c_szConversation, GetCurrentThreadId());
        }
    }
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!msg.hwnd && msg.message == c_wmRequests)
            RunRequests();
        else
            DispatchMessageW(&msg);
    }
    RunRequests();
    CloseConversation();
    // BUG FIX: 10240 runs mode 5 here, which returns only when no resource CoreMessaging tracks (its ALPC senders to the
    // applications) is left: UserAdapter::Callback_HostModeRun (0x1800175E0) waits while EventLoop::get_IsDispatchLocked
    // (0x180050C10), and the tracker holds that lock (ResourceTracker::TrackWorker 0x180027300). At a sign-out with
    // applications attached one never went, so the stop never ended and winlogon waited on the session's end for ever
    // (2026-12-12). Mode 3 runs what is queued and returns; the session's release retires what is left
    // (ResourceTracker::OnDispose 0x180027620).
    // BUG FIX (19041): the run is at +0x18 there; +0x20, 10240's run, is 19041's Wait, which stored its status through
    // an argument this call does not pass, so every session DWM stop faulted in CoreMessaging (+0x1AA5B in 19041.7811)
    // since build 82, and a composition stop took the process with it (../../docs/rdp-plan.md §8.8, 2026-12-22).
    if (s_pLoop && Is19041())
    {
        IMessageLoopExtensions19041 *pLoop = reinterpret_cast<IMessageLoopExtensions19041 *>(s_pLoop);
        pLoop->lpVtbl->Run(pLoop, c_runDrain);
    }
    else if (s_pLoop)
    {
        s_pLoop->lpVtbl->Run(s_pLoop, c_runDrain);
    }
    ReleaseObject(s_pLoop);
    ReleaseObject(s_pSession);
    return 0;
}

// The messaging thread hears of the requests when the queue stops being empty.
void Queue(const Request &request)
{
    if (!s_hThread)
        return;
    Request *pRequest = static_cast<Request *>(WPF::g_pProcessHeap->Alloc(sizeof(Request)));
    if (!pRequest)
    {
        ++s_counts.failed;
        return;
    }
    *pRequest = request;
    if (!InterlockedPushEntrySList(&s_requests, &pRequest->link))
        PostThreadMessageW(s_threadId, c_wmRequests, 0, 0);
}
}

void AppMessages::Start()
{
    if (s_hThread || !PLATFORM_CALL(CoreUICreate, PFN_CoreUICreate) ||
        !PLATFORM_CALL(CoreUICallCreateConversationHost, PFN_CoreUICallCreateConversationHost) ||
        !PLATFORM_CALL(CoreUICallSend, PFN_CoreUICallSend))
    {
        return;
    }
    InitializeSListHead(&s_requests);
    // Its message queue exists before anything is posted to it.
    HANDLE hReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    s_hThread = hReady ? CreateThread(nullptr, 0, MessagingThread, hReady, 0, &s_threadId) : nullptr;
    if (s_hThread)
        WaitForSingleObject(hReady, INFINITE);
    else
        PlatformLog::Write(L"appmessages: no thread (%u)", GetLastError());
    if (hReady)
        CloseHandle(hReady);
}

// The requests queued so far are run first.
void AppMessages::Stop()
{
    if (!s_hThread)
        return;
    PostThreadMessageW(s_threadId, WM_QUIT, 0, 0);
    WaitForSingleObject(s_hThread, INFINITE);
    CloseHandle(s_hThread);
    s_hThread = nullptr;
    s_threadId = 0;
    PlatformLog::Write(L"appmessages: session closed");
}

void AppMessages::AttachClient(UINT64 conversation, UINT processId)
{
    Request request = {};
    request.kind = Request::Attach;
    request.conversation = conversation;
    request.item = processId;
    Queue(request);
}

void AppMessages::SendTimeEvent(UINT64 conversation, UINT callbackId, UINT value0, UINT value1)
{
    Request request = {};
    request.kind = Request::TimeEvent;
    request.conversation = conversation;
    request.item = callbackId;
    request.rgValue[0] = value0;
    request.rgValue[1] = value1;
    Queue(request);
}

void AppMessages::SendHandoffValue(UINT64 conversation, UINT callbackId, float value)
{
    Request request = {};
    request.kind = Request::HandoffValue;
    request.conversation = conversation;
    request.item = callbackId;
    request.value = value;
    Queue(request);
}

void AppMessages::SendStateChange(UINT64 conversation, UINT callbackId, int event, UINT kind, const float *pValue,
                                  UINT cValue)
{
    if (kind > 5 || cValue > 16)
        return;
    Request request = {};
    request.kind = Request::StateChange;
    request.conversation = conversation;
    request.item = callbackId;
    request.rgValue[0] = static_cast<UINT>(event);
    request.rgValue[1] = kind;
    memcpy(request.rgf, pValue, cValue * sizeof(float));
    Queue(request);
}

void AppMessages::SendPropertyChange(UINT64 conversation, UINT callbackId, UINT property, UINT kind,
                                     const float *pValue, UINT cValue)
{
    if (kind < 1 || kind > 2 || cValue > 16)
        return;
    Request request = {};
    request.kind = Request::PropertyChange;
    request.conversation = conversation;
    request.item = callbackId;
    request.rgValue[0] = property;
    request.rgValue[1] = kind;
    memcpy(request.rgf, pValue, cValue * sizeof(float));
    Queue(request);
}

void AppMessages::SendTrackerChange(UINT64 conversation, UINT callbackId, UINT kind, int requestId, const float *pValues,
                                    UINT flags)
{
    if (!Is19041() || (kind <= 1 && !pValues))
        return;
    Request request = {};
    request.kind = Request::TrackerChange;
    request.conversation = conversation;
    request.item = callbackId;
    request.rgValue[0] = kind;
    request.rgValue[1] = flags;
    request.requestId = requestId;
    if (pValues)
    {
        // The third number of each vector3 is 0, and the scale the fourth.
        memcpy(request.rgf, pValues, 12 * sizeof(float));
    }
    Queue(request);
}

const AppMessages::Counts &AppMessages::GetCounts()
{
    return s_counts;
}

void AppMessages::LogCounts()
{
    if (!s_hThread)
        return;
    PlatformLog::Write(L"appmessages: %llu conversations attached, %llu refused; %llu time events, %llu handoff values, "
                       L"%llu state changes, %llu property changes, %llu tracker changes sent (%llu failed)",
                       s_counts.attached, s_counts.refused, s_counts.timeEvents, s_counts.handoffValues,
                       s_counts.stateChanges, s_counts.propertyChanges, s_counts.trackerChanges, s_counts.failed);
}

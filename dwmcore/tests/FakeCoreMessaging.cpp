// Fakes of 10240's CoreMessaging (FakeCoreMessaging.h).

#include "FakeCoreMessaging.h"

#include <stdarg.h>
#include <string.h>
#include <unknwn.h>

#include "platform/Platform.h"

namespace
{
using FakeCoreMessaging::Record;

struct Fake
{
    void *const *pVtbl;
    LONG cRef;
};

const GUID c_iidConversationServer = {0x5E648581, 0x8BF0, 0x4F2A, {0x9F, 0x51, 0x28, 0xD0, 0x9A, 0x22, 0x02, 0xD6}};

Record s_record;
HRESULT s_hrAttach;
HRESULT s_hrSend;
Fake s_session, s_loop, s_port, s_conversation, s_server, s_sendHost;

// Every object starts with IUnknown; the conversation also answers its server side.
HRESULT STDMETHODCALLTYPE FakeQueryInterface(Fake *p, REFIID riid, void **ppv)
{
    if (p == &s_conversation && IsEqualGUID(riid, c_iidConversationServer))
    {
        ++s_server.cRef;
        *ppv = &s_server;
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE FakeAddRef(Fake *p)
{
    return ++p->cRef;
}

ULONG STDMETHODCALLTYPE FakeRelease(Fake *p)
{
    return --p->cRef;
}

Fake *Hand(Fake &fake)
{
    ++fake.cRef;
    return &fake;
}

// Every call after CoreUICreate's on its thread.
void OnCall()
{
    if (GetCurrentThreadId() != s_record.sessionThread)
        s_record.fOtherThread = true;
}

// The session (IExportMessageSession$X__ExportAdapter, vtable 0x180088138).
HRESULT STDMETHODCALLTYPE FakeGetMessageLoopExtensions(Fake *, Fake **ppLoop)
{
    OnCall();
    *ppLoop = Hand(s_loop);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE FakeCreatePort(Fake *, PSECURITY_DESCRIPTOR pDescriptor, Fake **ppPort)
{
    OnCall();
    s_record.fDescriptor = pDescriptor != nullptr;
    *ppPort = Hand(s_port);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE FakeCreateConversation(Fake *, const wchar_t *pszName, Fake *pPort, UINT owner, UINT restart,
                                                 UINT mode, void *pCallbacks, Fake **ppConversation)
{
    OnCall();
    wcsncpy(s_record.szConversation, pszName, 63);
    s_record.rgMode[0] = owner;
    s_record.rgMode[1] = restart;
    s_record.rgMode[2] = mode;
    s_record.pCallbacks = pPort == &s_port ? pCallbacks : nullptr;
    *ppConversation = Hand(s_conversation);
    return S_OK;
}

// The loop extensions (Run +0x20).
HRESULT STDMETHODCALLTYPE FakeRun(Fake *, UINT mode)
{
    OnCall();
    if (s_record.cRun < ARRAYSIZE(s_record.rgRun))
        s_record.rgRun[s_record.cRun] = mode;
    ++s_record.cRun;
    return S_OK;
}

// The conversation's server side (AttachClient +0x18).
HRESULT STDMETHODCALLTYPE FakeAttachClient(Fake *, UINT conversation, UINT processId)
{
    OnCall();
    s_record.attachedConversation = conversation;
    s_record.attachedProcess = processId;
    return s_hrAttach;
}

// The exports.
HRESULT WINAPI FakeCoreUICreate(Fake **ppSession)
{
    s_record.sessionThread = GetCurrentThreadId();
    *ppSession = Hand(s_session);
    return S_OK;
}

HRESULT WINAPI FakeCoreUICallCreateConversationHost(Fake *pSession, Fake *pConversation, Fake **ppSend,
                                                    Fake **ppReceive)
{
    OnCall();
    s_record.fHostArgs = pSession == &s_session && pConversation == &s_conversation && ppSend && !ppReceive;
    *ppSend = Hand(s_sendHost);
    return S_OK;
}

HRESULT WINAPIV FakeCoreUICallSend(Fake *pSend, const UINT *pAddress, USHORT message, USHORT kind,
                                   const BYTE *pFormat, ...)
{
    OnCall();
    if (pSend != &s_sendHost || s_record.cSent >= ARRAYSIZE(s_record.rgSent))
        return E_FAIL;
    FakeCoreMessaging::Sent &sent = s_record.rgSent[s_record.cSent++];
    sent.conversation = pAddress[0];
    sent.item = pAddress[1];
    sent.message = message;
    sent.kind = kind;
    // The count, the arguments' types (a blob's with its size), then 0.
    UINT ib = 1;
    va_list va;
    va_start(va, pFormat);
    for (UINT i = 0, iValue = 0; i < pFormat[0]; ++i)
    {
        BYTE type = pFormat[ib++];
        if ((type == 3 || type == 7) && iValue < 2)
        {
            sent.rgValue[iValue++] = va_arg(va, UINT);
        }
        else if (type == 9)
        {
            sent.value = va_arg(va, double);
        }
        else if (type == 14)
        {
            sent.cbBlob = pFormat[ib] | (pFormat[ib + 1] << 8);
            ib += 2;
            const void *pv = va_arg(va, const void *);
            memcpy(sent.rgf, pv, sent.cbBlob <= sizeof(sent.rgf) ? sent.cbBlob : sizeof(sent.rgf));
        }
    }
    va_end(va);
    memcpy(sent.rgbFormat, pFormat, ib + 1 <= sizeof(sent.rgbFormat) ? ib + 1 : sizeof(sent.rgbFormat));
    return s_hrSend;
}

void *const c_rgUnknownVtbl[] = {(void *)&FakeQueryInterface, (void *)&FakeAddRef, (void *)&FakeRelease};
void *s_rgSessionVtbl[0x140 / 8];
void *s_rgLoopVtbl[0x40 / 8];
void *s_rgServerVtbl[4];

void Fill(void **rgpfn)
{
    memcpy(rgpfn, c_rgUnknownVtbl, sizeof(c_rgUnknownVtbl));
}
}

bool FakeCoreMessaging::Install()
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppCreate = Platform::SlotForTests("CoreUICreate");
    void **ppHost = Platform::SlotForTests("CoreUICallCreateConversationHost");
    void **ppSend = Platform::SlotForTests("CoreUICallSend");
    if (!ppCreate || !ppHost || !ppSend)
        return false;
    *ppCreate = (void *)&FakeCoreUICreate;
    *ppHost = (void *)&FakeCoreUICallCreateConversationHost;
    *ppSend = (void *)&FakeCoreUICallSend;

    Fill(s_rgSessionVtbl);
    s_rgSessionVtbl[0x28 / 8] = (void *)&FakeGetMessageLoopExtensions;
    s_rgSessionVtbl[0x38 / 8] = (void *)&FakeCreatePort;
    s_rgSessionVtbl[0x130 / 8] = (void *)&FakeCreateConversation;
    Fill(s_rgLoopVtbl);
    s_rgLoopVtbl[0x20 / 8] = (void *)&FakeRun;
    Fill(s_rgServerVtbl);
    s_rgServerVtbl[0x18 / 8] = (void *)&FakeAttachClient;
    s_session = {s_rgSessionVtbl, 0};
    s_loop = {s_rgLoopVtbl, 0};
    s_port = {c_rgUnknownVtbl, 0};
    s_conversation = {c_rgUnknownVtbl, 0};
    s_server = {s_rgServerVtbl, 0};
    s_sendHost = {c_rgUnknownVtbl, 0};
    memset(&s_record, 0, sizeof(s_record));
    s_hrAttach = S_OK;
    s_hrSend = S_OK;
    return true;
}

void FakeCoreMessaging::SetSendResult(HRESULT hr)
{
    s_hrSend = hr;
}

void FakeCoreMessaging::SetAttachResult(HRESULT hr)
{
    s_hrAttach = hr;
}

const Record &FakeCoreMessaging::GetRecord()
{
    return s_record;
}

bool FakeCoreMessaging::AllReleased()
{
    return !s_session.cRef && !s_loop.cRef && !s_port.cRef && !s_conversation.cRef && !s_server.cRef &&
           !s_sendHost.cRef;
}

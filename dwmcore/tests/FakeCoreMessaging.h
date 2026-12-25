#pragma once

// Fakes of 10240's CoreMessaging for the applications' messages (src/platform/AppMessages.h): the three exports bound
// into the platform's slots, and a session, its loop extensions, a port, a conversation with its server side and a
// sender, laid out by the slots of CoreMessaging's export adapters (10240's CoreMessaging.dll, public PDB). Each records
// what it was asked, and on which thread. Install pretends the build is 10240; BindPlatformFakes (FakeWin7Imports.h)
// undoes it. WaitFor polls what another thread records.

#include <windows.h>

namespace FakeCoreMessaging
{
struct Sent
{
    UINT conversation, item;
    USHORT message, kind;
    BYTE rgbFormat[8];      // through its terminating 0
    UINT rgValue[2];        // format 3 (an int) and 7 (a UINT) arguments
    double value;           // a format 9 argument
    float rgf[16];          // a format 14 argument: a blob of the size in the next two format bytes
    UINT cbBlob;
};

struct Record
{
    bool fDescriptor;               // CreatePort got a security descriptor
    wchar_t szConversation[64];     // CreateConversation's name
    UINT rgMode[3];                 // its item owner, restart policy, connection mode
    void *pCallbacks;               // the conversation's callbacks (ICallbackMessageConversationHost)
    bool fHostArgs;                 // CoreUICallCreateConversationHost: the session, the conversation, a sender only
    UINT rgRun[8];                  // Run's modes
    UINT cRun;
    DWORD sessionThread;            // CoreUICreate's caller
    bool fOtherThread;              // a call came from another thread
    UINT attachedConversation, attachedProcess;
    Sent rgSent[16];
    UINT cSent;
};

// False when a binding has no slot.
bool Install();
// CoreUICallSend answers hr (S_OK until then; Install resets it).
void SetSendResult(HRESULT hr);
// AttachClient answers hr.
void SetAttachResult(HRESULT hr);
const Record &GetRecord();
// Every object let go: their reference counts are back to 0.
bool AllReleased();

// Whether f() came true within two seconds.
template <typename F> bool WaitFor(F f)
{
    for (int i = 0; i < 2000 && !f(); ++i)
        Sleep(1);
    return f();
}
}

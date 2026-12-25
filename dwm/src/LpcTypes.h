#pragma once

// docs/dwm.md sections 4 and 7: what crosses the session port. The native LPC types (the SDK has none), the ntdll entry
// points dwm.exe imports for them, and the header of a DWM port message.

#include <windows.h>
#include <winternl.h>
#include <stddef.h>

#include "Instrumentation.h"

struct PORT_MESSAGE
{
    SHORT DataLength;       // +0x00
    SHORT TotalLength;      // +0x02
    SHORT Type;             // +0x04 LPC_*; the top bit means that the kernel sent it
    SHORT DataInfoOffset;   // +0x06
    CLIENT_ID ClientId;     // +0x08
    ULONG MessageId;        // +0x18
    SIZE_T ClientViewSize;  // +0x20
};
static_assert(sizeof(PORT_MESSAGE) == 0x28, "PORT_MESSAGE layout");

const SHORT LPC_REQUEST = 1;
const SHORT LPC_DATAGRAM = 3;
const SHORT LPC_PORT_CLOSED = 5;
const SHORT LPC_CONNECTION_REQUEST = 10;
const SHORT c_wLpcTypeMask = 0x7FFF;

// Every DWM message: the command id, then for a user sender the reply's HRESULT. A kernel sender's payload starts at
// hr's offset, so its minimum length is 4 less.
struct LPC_COMMAND_MESSAGE
{
    PORT_MESSAGE header;
    ULONG uCommand;         // +0x28
    LONG hr;                // +0x2C
};
static_assert(sizeof(LPC_COMMAND_MESSAGE) == 0x30, "LPC_COMMAND_MESSAGE layout");

const SHORT c_cbMinUserMessage = 48;
const SHORT c_cbMinKernelMessage = 44;
const UINT c_cbMaxMessage = 512;
const USHORT c_cbMinSyncBuffer = 0x2B0;     // the size of the kernel's sync ghost message

struct PORT_VIEW
{
    ULONG Length;           // +0x00
    HANDLE SectionHandle;   // +0x08
    ULONG SectionOffset;    // +0x10
    SIZE_T ViewSize;        // +0x18
    void *ViewBase;         // +0x20
    void *ViewRemoteBase;   // +0x28
};
static_assert(sizeof(PORT_VIEW) == 0x30, "PORT_VIEW layout");

typedef struct _REMOTE_PORT_VIEW
{
    ULONG Length;           // +0x00
    SIZE_T ViewSize;        // +0x08
    void *ViewBase;         // +0x10
} REMOTE_PORT_VIEW;
static_assert(sizeof(REMOTE_PORT_VIEW) == 0x18, "REMOTE_PORT_VIEW layout");

// One accepted connection, and the kernel's port context for it.
struct PORT_CONTEXT
{
    HANDLE hPort;               // +0x00 the communication port
    REMOTE_PORT_VIEW view;      // +0x08 handed to dwmredir
    void *pvClient;             // +0x20 the client's pid, from ProcessConnect
    DWORD dwProcessId;          // +0x28 the key of CPortBase's connection counts
    // PROTOCOL: the OpenDWM protocol version of the connection (docs/protocol.md), from ProcessConnect; 0.0 for a client
    // without a hello (Windows' own dwmapi, dwminit, uxsms, this process). Padding in the original.
    USHORT wProtocolMajor;      // +0x2C
    USHORT wProtocolMinor;      // +0x2E
};
static_assert(sizeof(PORT_CONTEXT) == 0x30, "PORT_CONTEXT layout");
static_assert(offsetof(PORT_CONTEXT, pvClient) == 0x20, "PORT_CONTEXT layout");
static_assert(offsetof(PORT_CONTEXT, wProtocolMajor) == 0x2C, "PORT_CONTEXT layout");

// The reply to request 1 on \UxSmsApiPort.
struct SESSION_INIT
{
    DWORD fRestart;             // +0x00 1 after uxsms restarted the DWM
    DWORD dwServiceProcessId;   // +0x04
    HANDLE hServiceProcess;     // +0x08 duplicated into this process with SYNCHRONIZE
};
static_assert(sizeof(SESSION_INIT) == 0x10, "SESSION_INIT layout");

const NTSTATUS c_statusPortDisconnected = (NTSTATUS)0xC0000037;
const NTSTATUS c_statusLpcReplyLost = (NTSTATUS)0xC0000253;
const NTSTATUS c_statusInvalidMessage = (NTSTATUS)0xC0000702;

inline HRESULT HrFromNtStatus(NTSTATUS status)
{
    return status | FACILITY_NT_BIT;
}

// lpcshared.h, inlined at each send in the original.
inline void LpcVerifyOutgoingPayloadSize(const PORT_MESSAGE *pMsg)
{
    if (pMsg->TotalLength > (SHORT)c_cbMaxMessage)
    {
        AssertW(nullptr, L"pMsg->u1.s1.TotalLength <= 512", L"LpcVerifyOutgoingPayloadSize",
                L"d:\\w7rtm\\windows\\dwm\\common\\shared\\lpcshared.h", 0x162);
    }
}

extern "C" {
NTSTATUS NTAPI NtCreateWaitablePort(HANDLE *pPortHandle, OBJECT_ATTRIBUTES *pAttributes, ULONG cbMaxConnectionInfo,
                                    ULONG cbMaxMessage, ULONG cbMaxPool);
NTSTATUS NTAPI NtConnectPort(HANDLE *pPortHandle, UNICODE_STRING *pPortName, SECURITY_QUALITY_OF_SERVICE *pQos,
                             PORT_VIEW *pClientView, REMOTE_PORT_VIEW *pServerView, ULONG *pcbMaxMessage,
                             void *pvConnectionInfo, ULONG *pcbConnectionInfo);
NTSTATUS NTAPI NtAcceptConnectPort(HANDLE *pPortHandle, void *pvPortContext, PORT_MESSAGE *pConnectionRequest,
                                   BOOLEAN fAccept, PORT_VIEW *pServerView, REMOTE_PORT_VIEW *pClientView);
NTSTATUS NTAPI NtCompleteConnectPort(HANDLE hPort);
NTSTATUS NTAPI NtReplyPort(HANDLE hPort, PORT_MESSAGE *pReply);
NTSTATUS NTAPI NtReplyWaitReceivePort(HANDLE hPort, void **ppvPortContext, PORT_MESSAGE *pReply, PORT_MESSAGE *pReceive);
NTSTATUS NTAPI NtRequestPort(HANDLE hPort, PORT_MESSAGE *pRequest);
NTSTATUS NTAPI NtRequestWaitReplyPort(HANDLE hPort, PORT_MESSAGE *pRequest, PORT_MESSAGE *pReply);
}

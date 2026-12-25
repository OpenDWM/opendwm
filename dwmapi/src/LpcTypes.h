#pragma once

// docs/dwmapi.md sections 3.5 and 5: what crosses the ports. The native LPC and section types (the SDK has none), the
// ntdll entry points dwmapi.dll imports for them, and the header of a DWM port message. Copied from
// ../dwm/src/LpcTypes.h (the client half).

#include <windows.h>
#include <winternl.h>
#include <stddef.h>

#include "Instrumentation.h"

struct PORT_MESSAGE
{
    SHORT DataLength;       // +0x00
    SHORT TotalLength;      // +0x02
    SHORT Type;             // +0x04 LPC_*; set by the kernel
    SHORT DataInfoOffset;   // +0x06
    CLIENT_ID ClientId;     // +0x08
    ULONG MessageId;        // +0x18
    SIZE_T ClientViewSize;  // +0x20
};
static_assert(sizeof(PORT_MESSAGE) == 0x28, "PORT_MESSAGE layout");

// Every DWM message: the command id, then the reply's HRESULT (0 in a request), then the payload, which starts with the
// id again (docs/dwmapi.md section 3.5).
struct LPC_COMMAND_MESSAGE
{
    PORT_MESSAGE header;
    ULONG uCommand;         // +0x28
    LONG hr;                // +0x2C
};
static_assert(sizeof(LPC_COMMAND_MESSAGE) == 0x30, "LPC_COMMAND_MESSAGE layout");

const UINT c_cbMaxMessage = 512;
const USHORT c_cbMinSyncBuffer = 0x2B0;     // the size of the kernel's largest message, the sync ghost message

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

const NTSTATUS c_statusPortDisconnected = (NTSTATUS)0xC0000037;
const NTSTATUS c_statusLpcReplyLost = (NTSTATUS)0xC0000253;

// An NTSTATUS as an HRESULT: the facility bit, as everywhere in the DWM.
inline HRESULT HrFromNtStatus(NTSTATUS status)
{
    return status | FACILITY_NT_BIT;
}

// lpcshared.h, inlined at each send in the original. The message is sent anyway.
inline void LpcVerifyOutgoingPayloadSize(const PORT_MESSAGE *pMsg)
{
    if (pMsg->TotalLength > (SHORT)c_cbMaxMessage)
    {
        AssertW(nullptr, L"pMsg->u1.s1.TotalLength <= 512", L"LpcVerifyOutgoingPayloadSize",
                L"d:\\w7rtm\\windows\\dwm\\common\\shared\\lpcshared.h", 0x162);
    }
}

enum SECTION_INHERIT_
{
    ViewShare = 1,
    ViewUnmap = 2,
};

extern "C" {
NTSTATUS NTAPI NtConnectPort(HANDLE *pPortHandle, UNICODE_STRING *pPortName, SECURITY_QUALITY_OF_SERVICE *pQos,
                             PORT_VIEW *pClientView, REMOTE_PORT_VIEW *pServerView, ULONG *pcbMaxMessage,
                             void *pvConnectionInfo, ULONG *pcbConnectionInfo);
NTSTATUS NTAPI NtRequestPort(HANDLE hPort, PORT_MESSAGE *pRequest);
NTSTATUS NTAPI NtRequestWaitReplyPort(HANDLE hPort, PORT_MESSAGE *pRequest, PORT_MESSAGE *pReply);
NTSTATUS NTAPI NtCreateSection(HANDLE *pSectionHandle, ACCESS_MASK desiredAccess, OBJECT_ATTRIBUTES *pAttributes,
                               LARGE_INTEGER *pMaximumSize, ULONG sectionPageProtection, ULONG allocationAttributes,
                               HANDLE hFile);
NTSTATUS NTAPI NtMapViewOfSection(HANDLE hSection, HANDLE hProcess, void **ppBaseAddress, ULONG_PTR zeroBits,
                                  SIZE_T commitSize, LARGE_INTEGER *pSectionOffset, SIZE_T *pViewSize,
                                  SECTION_INHERIT_ inheritDisposition, ULONG allocationType, ULONG win32Protect);
NTSTATUS NTAPI NtUnmapViewOfSection(HANDLE hProcess, void *pBaseAddress);
}

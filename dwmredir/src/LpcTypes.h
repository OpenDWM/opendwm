#pragma once

// docs/dwmredir.md section 9: what crosses the session port, from dwmredir's side. Copied from ../dwm/src/LpcTypes.h and
// CPortMessage.h, as far as this module uses it.

#include <windows.h>
#include <winternl.h>
#include <stddef.h>

#include "Instrumentation.h"

struct PORT_MESSAGE
{
    SHORT DataLength;       // +0x00 the payload, the command id included
    SHORT TotalLength;      // +0x02
    SHORT Type;             // +0x04 LPC_*; the top bit means that the kernel sent it
    SHORT DataInfoOffset;   // +0x06
    CLIENT_ID ClientId;     // +0x08 pid, then tid at +0x10
    ULONG MessageId;        // +0x18 for ETW only
    SIZE_T ClientViewSize;  // +0x20
};
static_assert(sizeof(PORT_MESSAGE) == 0x28, "PORT_MESSAGE layout");

const SHORT LPC_REQUEST = 1;
const SHORT LPC_DATAGRAM = 3;
const SHORT c_wLpcTypeMask = 0x7FFF;

// Every DWM message: the command id, then for a user sender the reply's HRESULT. A kernel sender's payload starts at the
// id, and a user sender's after the HRESULT.
struct LPC_COMMAND_MESSAGE
{
    PORT_MESSAGE header;
    ULONG uCommand;         // +0x28
    LONG hr;                // +0x2C
};
static_assert(sizeof(LPC_COMMAND_MESSAGE) == 0x30, "LPC_COMMAND_MESSAGE layout");

typedef struct _REMOTE_PORT_VIEW
{
    ULONG Length;           // +0x00
    SIZE_T ViewSize;        // +0x08
    void *ViewBase;         // +0x10
} REMOTE_PORT_VIEW;
static_assert(sizeof(REMOTE_PORT_VIEW) == 0x18, "REMOTE_PORT_VIEW layout");

// dwm.exe's CPortMessage. dwmredir may keep a reference and reply after the port thread has moved on.
struct IPortMessage
{
    virtual ULONG AddRef() = 0;                     // +0x00
    virtual ULONG Release() = 0;                    // +0x08
    virtual PORT_MESSAGE *GetPortMessage() = 0;     // +0x10
    virtual HRESULT ReplyToRequest() = 0;           // +0x18
    virtual HRESULT SetMessageReplyAsync() = 0;     // +0x20
};

inline LPC_COMMAND_MESSAGE *CommandOf(PORT_MESSAGE *pMsg)
{
    return reinterpret_cast<LPC_COMMAND_MESSAGE *>(pMsg);
}

// The lengths of a reply: each handler knows its own, and the header is 0x28.
inline void SetReplyLength(PORT_MESSAGE *pMsg, SHORT cbData)
{
    pMsg->TotalLength = cbData + (SHORT)sizeof(PORT_MESSAGE);
    pMsg->DataLength = cbData;
}

// lpcshared.h, inlined at each send in the original.
inline void LpcVerifyOutgoingPayloadSize(const PORT_MESSAGE *pMsg)
{
    if (pMsg->TotalLength > 512)
    {
        AssertW(nullptr, L"pMsg->u1.s1.TotalLength <= 512", L"LpcVerifyOutgoingPayloadSize",
                L"d:\\w7rtm\\windows\\dwm\\common\\shared\\lpcshared.h", 0x162);
    }
}

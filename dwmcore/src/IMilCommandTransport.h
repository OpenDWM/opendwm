#pragma once

// The client-to-server packet transport (docs/dwmcore.md section 4): CMilCrossThreadTransport (same process) and
// CMILTransportGroup implement it (Windows 7's third, CMilTsTransport, is gone: ../../docs/rdp-plan.md D8);
// CMilConnection posts its packets through it. HMIL_COMMANDTRANSPORT__ in the exports is this interface. Not an
// IUnknown: the slots are the vtables of the implementations (0x7FF4E17E640, 0x7FF4E182300; CMilTsTransport's was
// 0x7FF4E1822C0).

#include "milcore.h"
#include "WPF.h"

struct IMilCommandTransport
{
    virtual HRESULT PostPacket(UCE_RDP_HEADER *pPacket) = 0;                     // +0x00
    virtual HRESULT Open(IMilNotificationTransport *pNotify) = 0;                // +0x08 the sink of the server's packets
    virtual void Close() = 0;                                                    // +0x10
    virtual bool IsTransportConnected() = 0;                                     // +0x18
    virtual MilMarshalType::Enum GetMarshalType() = 0;                           // +0x20
    virtual ULONG AddRef() = 0;                                                  // +0x28
    virtual ULONG Release() = 0;                                                 // +0x30
    virtual ~IMilCommandTransport() {}                                           // +0x38

    DECLARE_PROCESS_HEAP_DELETE
};

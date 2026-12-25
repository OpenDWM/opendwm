#pragma once

// The receiver of server-to-client packets (docs/dwmcore.md section 4): CMilConnection (the client end),
// CConnectionContext (whose transport sink is the client's notification transport) and CMILGroupNotificationTransport.
// An IUnknown; IID {8053A165-BBE6-4F12-A95B-D64D90786698}.

#include "milcore.h"

extern const IID IID_IMilNotificationTransport;     // 0x7FF4E180E48

struct IMilNotificationTransport : public IUnknown
{
    virtual HRESULT PostMessageToClient(const UCE_RDP_HEADER *pPacket) = 0;     // +0x18
    virtual HRESULT GetMarshalType(MilMarshalType::Enum *pType) = 0;            // +0x20
};

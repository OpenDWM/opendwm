#pragma once

// docs/CMILGroupNotificationTransport.md: the sink a CMILTransportGroup gives each member transport. It reports the
// member's version reply (or its loss) to the group and, for the primary, forwards everything else to the client.

#include "CMILCOMBase.h"
#include "IMilNotificationTransport.h"

class CMILTransportGroup;

class CMILGroupNotificationTransport : public IMilNotificationTransport, public CMILCOMBase
{
public:
    static HRESULT Create(CMILTransportGroup *pGroup, IMilNotificationTransport *pNotify, bool fForward,
                          CMILGroupNotificationTransport **ppTransport);

    CMILGroupNotificationTransport(CMILTransportGroup *pGroup, IMilNotificationTransport *pNotify, bool fForward);
    ~CMILGroupNotificationTransport() override;

    // IUnknown and CMILCOMBase (vtables 0x7FF4E176560 and 0x7FF4E1826D0).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // IMilNotificationTransport
    HRESULT PostMessageToClient(const UCE_RDP_HEADER *pPacket) override;
    HRESULT GetMarshalType(MilMarshalType::Enum *pType) override;

private:
    CMILTransportGroup *m_pGroup;               // +0x18 a reference
    IMilNotificationTransport *m_pNotify;       // +0x20 the client's sink (a reference)
    bool m_fForward;                            // +0x28 forward to m_pNotify (the primary's sink)
    bool m_fVersionReplied;                     // +0x29
};
static_assert(sizeof(CMILGroupNotificationTransport) == 0x30, "CMILGroupNotificationTransport layout");

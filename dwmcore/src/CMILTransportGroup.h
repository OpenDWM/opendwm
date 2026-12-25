#pragma once

// docs/CMILTransportGroup.md: a transport that sends every packet to a primary transport and to secondary ones, and
// runs the version handshake across all of them (MIL_TRANSPORT_PARAMETERS.fGroup). Nothing in dwmcore adds a
// secondary transport, so in practice the group wraps its primary.

#include "IMilCommandTransport.h"
#include "CCriticalSection.h"

class CMILGroupNotificationTransport;

class CMILTransportGroup : public IMilCommandTransport
{
public:
    static HRESULT Create(IMilCommandTransport *pPrimary, CMILTransportGroup **ppGroup);

    explicit CMILTransportGroup(IMilCommandTransport *pPrimary);
    ~CMILTransportGroup() override;

    // IMilCommandTransport (vtable 0x7FF4E182300)
    HRESULT PostPacket(UCE_RDP_HEADER *pPacket) override;
    HRESULT Open(IMilNotificationTransport *pNotify) override;
    void Close() override;
    bool IsTransportConnected() override;
    MilMarshalType::Enum GetMarshalType() override;
    ULONG AddRef() override;
    ULONG Release() override;

    HRESULT RemoveSecondaryTransport(IMilCommandTransport *pTransport);
    HRESULT CreateNotificationTransports(IMilNotificationTransport *pNotify);
    HRESULT SupportedVersionCallback(bool fSupported);

    // A secondary transport (heap node).
    struct SECONDARY
    {
        LIST_ENTRY link;                                // +0x00
        IMilCommandTransport *pTransport;               // +0x10 a reference
        CMILGroupNotificationTransport *pNotify;        // +0x18 its sink (a reference)
        bool fOpen;                                     // +0x20
    };

private:
    HRESULT Initialize();
    HRESULT PostPacketImpl(UCE_RDP_HEADER *pPacket);
    void ReleaseSecondaryTransports();

    IMilCommandTransport *m_pPrimary;                   // +0x08 a reference
    MilMarshalType::Enum m_primaryMarshalType;          // +0x10
    IMilNotificationTransport *m_pNotify;               // +0x18 the client's sink (a reference)
    CMILGroupNotificationTransport *m_pPrimaryNotify;   // +0x20 the primary's sink (a reference)
    bool m_fPrimaryOpen;                                // +0x28
    volatile LONG m_cPendingVersionReplies;             // +0x2C
    bool m_fVersionSupported;                           // +0x30 by every member
    HANDLE m_hVersionEvent;                             // +0x38 set when every member has replied
    UINT m_cTransports;                                 // +0x40 the primary and the secondaries
    CCriticalSection m_lock;                            // +0x48
    LIST_ENTRY m_secondaries;                           // +0x78 SECONDARY nodes
    volatile LONG m_cRef;                               // +0x88
};
static_assert(sizeof(CMILTransportGroup) == 0x90, "CMILTransportGroup layout");

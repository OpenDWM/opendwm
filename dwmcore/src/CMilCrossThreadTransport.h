#pragma once

// docs/CMilCrossThreadTransport.md: the same-process transport. Open creates the server end of the connection
// (CConnectionContext); each packet goes to it synchronously on the caller's thread.

#include "IMilCommandTransport.h"

class CConnectionContext;
class CMilServerConnectionManager;

class CMilCrossThreadTransport : public IMilCommandTransport
{
public:
    static HRESULT CreatePacketTransport(CMilServerConnectionManager *pManager, MilMarshalType::Enum marshalType,
                                         CMilCrossThreadTransport **ppTransport);

    CMilCrossThreadTransport(CMilServerConnectionManager *pManager, MilMarshalType::Enum marshalType);
    ~CMilCrossThreadTransport() override;

    // IMilCommandTransport (vtable 0x7FF4E17E640)
    HRESULT PostPacket(UCE_RDP_HEADER *pPacket) override;
    HRESULT Open(IMilNotificationTransport *pNotify) override;
    void Close() override;
    bool IsTransportConnected() override;
    MilMarshalType::Enum GetMarshalType() override;
    ULONG AddRef() override;
    ULONG Release() override;

    CConnectionContext *GetConnectionContext() const { return m_pConnection; }

private:
    CConnectionContext *m_pConnection;          // +0x08 a reference, from Open
    CMilServerConnectionManager *m_pManager;    // +0x10 a reference (its count at +0x38)
    MilMarshalType::Enum m_marshalType;         // +0x18
    bool m_fConnected;                          // +0x1C
    volatile LONG m_cRef;                       // +0x20
};
static_assert(sizeof(CMilCrossThreadTransport) == 0x28, "CMilCrossThreadTransport layout");

#pragma once

// docs/CMilServerChannel.md: the server end of one channel. Forwards the channel's batches to its composition, owns
// the channel's CMilSlaveHandleTable, and sends the channel's notifications to the client.

#include "CMILRefCountBase.h"
#include "IMilServerChannel.h"
#include "IMilNotificationTransport.h"

class CMilServerChannel : public IMilServerChannel, public CMILRefCountBase
{
public:
    static HRESULT Create(IMilNotificationTransport *pTransport, IMilBatchDevice *pBatchDevice, UINT channelId,
                          CMilServerChannel **ppChannel);

    CMilServerChannel(IMilNotificationTransport *pTransport, IMilBatchDevice *pBatchDevice, UINT channelId);
    ~CMilServerChannel() override;

    // IMilChannelNotification
    HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage) override;
    void SignalFinishedFlush(HRESULT hr) override;
    CMilSlaveHandleTable *GetChannelTable() override;
    CComposition *GetComposition() override;
    void SetServerSideFlushEvent(HANDLE hEvent) override;
    MilMarshalType::Enum GetMarshalType() override;

    // IMilBatchDevice and CMILRefCountBase (the adjustor thunks 0x7FF4E15CFD0 / 0x7FF4E144CB4).
    ULONG AddRef() override;
    ULONG Release() override;
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override;

    UINT GetChannelId() const { return m_channelId; }

    UINT m_channelId;                           // +0x20
    IMilBatchDevice *m_pBatchDevice;            // +0x28 the composition's (not a reference)
    CMilSlaveHandleTable *m_pTable;             // +0x30
    IMilNotificationTransport *m_pTransport;    // +0x38 the connection's (a reference)
    HANDLE m_hFlushEvent;                       // +0x40 set by SetServerSideFlushEvent, signalled by the next flush
};
static_assert(offsetof(CMilServerChannel, m_channelId) == 0x20, "CMilServerChannel layout");
static_assert(offsetof(CMilServerChannel, m_pBatchDevice) == 0x28, "CMilServerChannel layout");
static_assert(offsetof(CMilServerChannel, m_pTable) == 0x30, "CMilServerChannel layout");
static_assert(offsetof(CMilServerChannel, m_pTransport) == 0x38, "CMilServerChannel layout");
static_assert(offsetof(CMilServerChannel, m_hFlushEvent) == 0x40, "CMilServerChannel layout");
static_assert(sizeof(CMilServerChannel) == 0x48, "CMilServerChannel layout");

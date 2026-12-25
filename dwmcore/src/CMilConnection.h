#pragma once

// docs/CMilConnection.md: the client end of a connection. Owns the channel table and the transport; receives the
// server's packets (IMilNotificationTransport) and sends the channels' batches (IMilBatchDevice). HMIL_CONNECTION__ in
// the exports is this class.

#include "CMILCOMBase.h"
#include "CMilClientChannelTable.h"
#include "IMilCommandTransport.h"
#include "IMilNotificationTransport.h"
#include "IMilServerChannel.h"

class CMilChannel;

class CMilConnection : public IMilNotificationTransport, public IMilBatchDevice, public CMILCOMBase
{
public:
    explicit CMilConnection(IMilCommandTransport *pTransport);
    ~CMilConnection() override;

    // IUnknown, IMilBatchDevice, CMILCOMBase (vtables 0x7FF4E17E680, 0x7FF4E17E780, 0x7FF4E17FAE8).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // IMilNotificationTransport
    HRESULT PostMessageToClient(const UCE_RDP_HEADER *pPacket) override;
    HRESULT GetMarshalType(MilMarshalType::Enum *pType) override;

    // IMilBatchDevice
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override;

    HRESULT InitializeClientTransport(const MIL_TRANSPORT_PARAMETERS *pParameters);
    HRESULT CreateChannel(UINT parentChannelId, CMilChannel **ppChannel);
    HRESULT DestroyChannel(UINT channelId);
    HRESULT SynchronizeChannel(UINT channelId, bool fWait);
    HRESULT HandleSFMEventOnPartition(UINT channelId, int fSet);

    IMilBatchDevice *GetBatchDevice() { return static_cast<IMilBatchDevice *>(this); }
    IMilCommandTransport *GetTransport() const { return m_pTransport; }

private:
    HRESULT CreateChannelHelper(UINT channelId, UINT parentChannelId, CLIENT_CHANNEL_HANDLE_ENTRY *pEntry,
                                CMilChannel **ppChannel);
    HRESULT OnVersionReplyNotification(const MIL_MESSAGE *pMessage, const void *pvData, UINT cbData);
    HRESULT OnConnectionLostNotification();
    void HandleRenderThreadFailures(CMilChannel *pChannel, const MIL_MESSAGE *pMessage);
    DWORD GetSyncFlushTimeout();

public:
    CMilClientChannelTable m_channelTable;  // +0x20
    IMilCommandTransport *m_pTransport;     // +0x78 a reference
    HANDLE m_hVersionEvent;                 // +0x80 during the handshake
    bool m_fVersionSupported;               // +0x88
    CCriticalSection m_lock;                // +0x90
};
static_assert(offsetof(CMilConnection, m_channelTable) == 0x20, "CMilConnection layout");
static_assert(offsetof(CMilConnection, m_pTransport) == 0x78, "CMilConnection layout");
static_assert(offsetof(CMilConnection, m_hVersionEvent) == 0x80, "CMilConnection layout");
static_assert(offsetof(CMilConnection, m_fVersionSupported) == 0x88, "CMilConnection layout");
static_assert(offsetof(CMilConnection, m_lock) == 0x90, "CMilConnection layout");
static_assert(sizeof(CMilConnection) == 0xC0, "CMilConnection layout");

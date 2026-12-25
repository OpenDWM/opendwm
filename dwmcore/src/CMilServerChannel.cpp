// docs/CMilServerChannel.md

#include "CMilServerChannel.h"
#include "CComposition.h"
#include "CMilCommandBatch.h"
#include "CMilSlaveHandleTable.h"
#include "CTransportCmdPacker.h"
#include "Instrumentation.h"

// 0x7FF4E0FEA64 CMilServerChannel::CMilServerChannel
CMilServerChannel::CMilServerChannel(IMilNotificationTransport *pTransport, IMilBatchDevice *pBatchDevice,
                                     UINT channelId)
{
    m_pTransport = pTransport;
    if (pTransport)
        pTransport->AddRef();
    m_pTable = nullptr;
    m_hFlushEvent = nullptr;
    m_pBatchDevice = pBatchDevice;
    m_channelId = channelId;
    m_cRef = 1;
}

// 0x7FF4E118950 CMilServerChannel::~CMilServerChannel (deleting destructor thunk 0x7FF4E1188FC)
CMilServerChannel::~CMilServerChannel()
{
    if (m_pTable)
    {
        m_pTable->Release();
        m_pTable = nullptr;
    }
    if (m_pTransport)
    {
        m_pTransport->Release();
        m_pTransport = nullptr;
    }
}

// 0x7FF4E0FF3BC CMilServerChannel::Create
// The channel with its handle table.
HRESULT CMilServerChannel::Create(IMilNotificationTransport *pTransport, IMilBatchDevice *pBatchDevice,
                                  UINT channelId, CMilServerChannel **ppChannel)
{
    HRESULT hr = S_OK;
    *ppChannel = nullptr;

    CMilServerChannel *pChannel = HeapNewClear<CMilServerChannel>(pTransport, pBatchDevice, channelId);
    if (!pChannel)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 50);
        return hr;
    }

    *ppChannel = pChannel;
    CMilSlaveHandleTable *pTable = HeapNew<CMilSlaveHandleTable>();
    if (pTable)
    {
        pTable->AddRef();
        pChannel->m_pTable = pTable;
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 55);
        // BUG FIX (dwmcore.md §16.13): the original deletes the channel but leaves it in *ppChannel, which the caller
        // releases again.
        *ppChannel = nullptr;
        delete static_cast<CMILRefCountBase *>(pChannel);
    }
    return hr;
}

// 0x7FF4E0D9D7C CMilServerChannel::AddRef
ULONG CMilServerChannel::AddRef()
{
    return CMILRefCountBase::AddRef();
}

// 0x7FF4E0D9CA4 CMilServerChannel::Release
ULONG CMilServerChannel::Release()
{
    return CMILRefCountBase::Release();
}

// 0x7FF4E0DA7B0 CMilServerChannel::SubmitBatch
// The batch now names this channel; the composition takes it.
HRESULT CMilServerChannel::SubmitBatch(CMilCommandBatch **ppBatch)
{
    (*ppBatch)->SetChannelPtr(this);
    return m_pBatchDevice->SubmitBatch(ppBatch);
}

// 0x7FF4E0DA948 CMilServerChannel::GetChannelTable
CMilSlaveHandleTable *CMilServerChannel::GetChannelTable()
{
    return m_pTable;
}

// 0x7FF4E118B00 CMilServerChannel::GetComposition
CComposition *CMilServerChannel::GetComposition()
{
    return m_pBatchDevice ? static_cast<CComposition *>(m_pBatchDevice) : nullptr;
}

// 0x7FF4E144C80 CMilServerChannel::SetServerSideFlushEvent
void CMilServerChannel::SetServerSideFlushEvent(HANDLE hEvent)
{
    m_hFlushEvent = hEvent;
}

// 0x7FF4E144C8C CMilServerChannel::GetMarshalType
MilMarshalType::Enum CMilServerChannel::GetMarshalType()
{
    MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
    m_pTransport->GetMarshalType(&marshalType);
    return marshalType;
}

// 0x7FF4E0E0630 CMilServerChannel::PostMessageToChannel
// A channel notification (type 10) to the client. DataReply and SyncReply carry their data after the message, and
// the message's data pointer is pointed at that copy.
HRESULT CMilServerChannel::PostMessageToChannel(const MIL_MESSAGE *pMessage)
{
    HRESULT hr;
    UCE_RDP_HEADER *pPacket = nullptr;
    MIL_MESSAGE *pOut = nullptr;
    void *pvData = nullptr;

    // OpenDWM: an expression's state change points at its value, which no client of ours reads (only the decoder's
    // channels send it on, docs/CMilBaseExpressionDuce.md). An interaction tracker's message likewise.
    if (pMessage->type == MilMessageClass::ExpressionStateChange ||
        pMessage->type == MilMessageClass::InteractionTrackerChange)
        return S_OK;

    if (pMessage->type == MilMessageClass::DataReply)
    {
        IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::ChannelNotification, MilMessageClass::DataReply,
                                                      pMessage->reply.cbData, &pPacket, &pOut, &pvData), 253);
        memcpy(pOut, pMessage, sizeof(MIL_MESSAGE));
        pOut->reply.pvData = pvData;
        memcpy(pvData, pMessage->reply.pvData, pMessage->reply.cbData);
    }
    else if (pMessage->type == MilMessageClass::SyncReply)
    {
        IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::ChannelNotification, MilMessageClass::SyncReply,
                                                      pMessage->reply.cbData, &pPacket, &pOut, &pvData), 277);
        memcpy(pOut, pMessage, sizeof(MIL_MESSAGE));
        pOut->reply.pvData = pvData;
        if (pMessage->reply.cbData)
            memcpy(pvData, pMessage->reply.pvData, pMessage->reply.cbData);
    }
    else
    {
        IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::ChannelNotification, pMessage->type, 0, &pPacket,
                                                      &pOut, nullptr), 303);
        memcpy(pOut, pMessage, sizeof(MIL_MESSAGE));
    }

    reinterpret_cast<MilNotificationPacket *>(pPacket)->channelId = m_channelId;
    IFC(m_pTransport->PostMessageToClient(pPacket), 312);

Cleanup:
    GpFree(pPacket);
    return hr;
}

// 0x7FF4E10C0AC CMilServerChannel::SignalFinishedFlush
// The end of a sync flush: the server-side waiter's event when one is set (CConnectionContext::CloseChannelForced),
// else a SyncFlushReply to the client.
void CMilServerChannel::SignalFinishedFlush(HRESULT hrFlush)
{
    if (m_hFlushEvent)
    {
        SetLastError(0);
        if (!SetEvent(m_hFlushEvent))
            DoStackCapture(HrFromLastError(), 137);
        m_hFlushEvent = nullptr;
    }
    else
    {
        MIL_MESSAGE message;
        memset(&message, 0, sizeof(message));
        message.type = MilMessageClass::SyncFlushReply;
        message.reply.hr = hrFlush;
        HRESULT hr = PostMessageToChannel(&message);
        if (FAILED(hr))
            DoStackCapture(hr, 151);
    }
}

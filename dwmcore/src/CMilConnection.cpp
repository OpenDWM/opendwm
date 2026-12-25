// docs/CMilConnection.md

#include "CMilConnection.h"
#include "CMilChannel.h"
#include "CMilCommandBatch.h"
#include "CTransportCmdPacker.h"
#include "Instrumentation.h"

// 0x7FF4E180E48 IID_IMilNotificationTransport
const IID IID_IMilNotificationTransport = { 0x8053A165, 0xBBE6, 0x4F12, { 0xA9, 0x5B, 0xD6, 0x4D, 0x90, 0x78, 0x66, 0x98 } };

// 0x7FF4E182184 MILINSTRUMENTATIONHRESULTLIST of InitializeClientTransport: a refused version is expected (no trace).
static const HRESULT s_rgInitializeClientTransportIgnore[] = { UCEERR_UNSUPPORTEDTRANSPORTVERSION };

// 0x7FF4E100B7C CMilConnection::CMilConnection
CMilConnection::CMilConnection(IMilCommandTransport *pTransport)
{
    m_lock.m_fInitialized = false;
    m_pTransport = pTransport;
    if (pTransport)
        pTransport->AddRef();
}

// 0x7FF4E11A680 CMilConnection::~CMilConnection
CMilConnection::~CMilConnection()
{
    if (m_pTransport)
        m_pTransport->Close();
    if (m_pTransport)
    {
        m_pTransport->Release();
        m_pTransport = nullptr;
    }
    CloseHandle(m_hVersionEvent);
    m_lock.DeInit();
}

// 0x7FF4E1419F0 CMilConnection::QueryInterface (adjustor thunk 0x7FF4E141998)
HRESULT STDMETHODCALLTYPE CMilConnection::QueryInterface(REFIID riid, void **ppv)
{
    return InternalQueryInterface(riid, ppv);
}

// 0x7FF4E0FE8A0 CMilConnection::AddRef (adjustor thunks 0x7FF4E1419C4, 0x7FF4E1419D4)
ULONG STDMETHODCALLTYPE CMilConnection::AddRef()
{
    return InternalAddRef();
}

// 0x7FF4E118A70 CMilConnection::Release (adjustor thunks 0x7FF4E1419A4, 0x7FF4E1419B4)
ULONG STDMETHODCALLTYPE CMilConnection::Release()
{
    return InternalRelease();
}

// 0x7FF4E141820 CMilConnection::HrFindInterface
HRESULT CMilConnection::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMilNotificationTransport)
        return E_NOINTERFACE;
    *ppv = static_cast<IMilNotificationTransport *>(this);
    return S_OK;
}

// 0x7FF4E0D7218 CMilConnection::GetMarshalType
HRESULT CMilConnection::GetMarshalType(MilMarshalType::Enum *pType)
{
    *pType = m_pTransport->GetMarshalType();
    return S_OK;
}

// 0x7FF4E0D9E04 CMilConnection::SubmitBatch
// Marshal types above 2 (other processes) pack the item stream into a type-7 packet and free the batch. In the same
// process the batch itself travels: a type-8 packet carries the pointer and the server takes the batch.
HRESULT CMilConnection::SubmitBatch(CMilCommandBatch **ppBatch)
{
    HRESULT hr;
    MilMarshalType::Enum marshalType;
    UCE_RDP_HEADER *pPacket = nullptr;

    IFC(GetMarshalType(&marshalType), 574);

    if (marshalType > MilMarshalType::CrossThread)
    {
        IFC(CTransportCmdPacker::PackBatch(*ppBatch, &pPacket), 581);

        // E_NOTIMPL from the transport counts as sent.
        HRESULT hrPost = m_pTransport->PostPacket(pPacket);
        if (hrPost != E_NOTIMPL && FAILED(hrPost))
            IFCFAIL(hrPost, 594);

        FreeBatch(*ppBatch);
        *ppBatch = nullptr;
        GpFree(pPacket);
        return hr;
    }

    {
        struct
        {
            MilRequestPacket request;
            CMilCommandBatch *pBatch;
        } packet;
        memset(&packet.request, 0, sizeof(packet.request));
        packet.pBatch = *ppBatch;
        packet.request.header.cbSize = sizeof(packet);
        packet.request.param1 = (*ppBatch)->m_channelId;
        packet.request.header.cmdType = MilRdpControl::BatchPointer;
        static_assert(sizeof(packet) == 24, "type-8 packet");

        IFC(m_pTransport->PostPacket(&packet.request.header), 625);
        *ppBatch = nullptr;
    }

Cleanup:
    // BUG FIX (dwmcore.md §16.12): the original leaks the packet when PostPacket fails.
    GpFree(pPacket);
    return hr;
}

// 0x7FF4E0E0380 CMilConnection::PostMessageToClient
// The server's packets: control notifications (version reply, connection lost), channel notifications routed by
// channel id, and broadcasts to every channel that asked for them.
HRESULT CMilConnection::PostMessageToClient(const UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);
    const MIL_MESSAGE *pMessage = nullptr;
    const void *pvData = nullptr;
    UINT cbData = 0;

    IFC(CTransportCmdPacker::ParseNotificationPacket(pPacket, &pMessage, &cbData, &pvData), 674);

    if (pPacket->cmdType == MilRdpControl::ControlNotification)
    {
        switch (pMessage->type)
        {
        case MilMessageClass::Invalid:
        case MilMessageClass::ConnectionLost:
            IFC(OnConnectionLostNotification(), 682);
            break;
        case MilMessageClass::VersionReply:
            IFC(OnVersionReplyNotification(pMessage, pvData, cbData), 686);
            break;
        default:
            IFCFAIL(UCEERR_MALFORMEDPACKET, 691);
        }
    }
    else if (pPacket->cmdType != MilRdpControl::BroadcastNotification)
    {
        CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        hr = m_channelTable.GetMasterTableEntry(reinterpret_cast<const MilNotificationPacket *>(pPacket)->channelId,
                                                &pEntry);
        if (FAILED(hr))
        {
            // A channel the client has already destroyed: dropped.
            DoStackCapture(hr, 721);
            hr = S_OK;
            goto Cleanup;
        }

        // The message is changed in place (the data pointer of a DataReply).
        MIL_MESSAGE *pChannelMessage = const_cast<MIL_MESSAGE *>(pMessage);
        HandleRenderThreadFailures(pEntry->pChannel, pChannelMessage);

        switch (pChannelMessage->type)
        {
        case MilMessageClass::SyncFlushReply:
            SetLastError(0);
            if (!SetEvent(pEntry->hSyncEvent))
                IFCFAIL(HrFromLastError(), 738);
            break;

        case MilMessageClass::DataReply:
            // The data follows the message in the packet; the client gets a heap copy (FreeSyncCommandReplay).
            if (pChannelMessage->reply.cbData &&
                pChannelMessage->reply.pvData == reinterpret_cast<const BYTE *>(pChannelMessage) + sizeof(MIL_MESSAGE))
            {
                void *pvCopy = nullptr;
                IFC(WPF::HrAlloc(0, pChannelMessage->reply.cbData, &pvCopy), 792);
                memcpy(pvCopy, reinterpret_cast<const BYTE *>(pChannelMessage) + sizeof(MIL_MESSAGE),
                       pChannelMessage->reply.cbData);
                pChannelMessage->reply.pvData = pvCopy;
            }
            [[fallthrough]];
        case MilMessageClass::CaptureBitsReply:
        case MilMessageClass::SyncReply:
            memcpy(&pEntry->pChannel->m_syncReply, pChannelMessage, sizeof(MIL_MESSAGE));
            break;

        default:
            IFC(pEntry->pChannel->PostMessageToChannel(pChannelMessage), 813);
            break;
        }
    }
    else
    {
        hr = S_OK;
        for (UINT id = 1; id < m_channelTable.GetCapacity(); id++)
        {
            if (!m_channelTable.ValidEntry(id))
                continue;
            CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
            if (FAILED(m_channelTable.GetMasterTableEntry(id, &pEntry)))
                continue;
            CMilChannel *pChannel = pEntry->pChannel;
            if (pChannel->m_flags & MilChannelFlag_ReceiveBroadcast)
            {
                HRESULT hrPost = pChannel->PostMessageToChannel(pMessage);
                if (FAILED(hrPost))
                    DoStackCapture(hrPost, 710);
                if (SUCCEEDED(hr) && FAILED(hrPost))
                    hr = hrPost;
            }
        }
    }

Cleanup:
    return hr;
}

// 0x7FF4E0E0514 CMilConnection::HandleRenderThreadFailures
// A failed sync-flush reply or a zombie partition: the channel's next sync flush returns the HRESULT.
void CMilConnection::HandleRenderThreadFailures(CMilChannel *pChannel, const MIL_MESSAGE *pMessage)
{
    MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
    GetMarshalType(&marshalType);
    if ((pMessage->type == MilMessageClass::PartitionIsZombie || pMessage->type == MilMessageClass::SyncFlushReply) &&
        pMessage->reply.hr < 0)
    {
        pChannel->m_hrSync = pMessage->reply.hr;
        if (marshalType >= 3)
            DoStackCapture(pMessage->reply.hr, 981);
    }
}

// 0x7FF4E0E06E0 CMilConnection::GetSyncFlushTimeout
// 20 s for the remote transports; the same process waits forever.
DWORD CMilConnection::GetSyncFlushTimeout()
{
    MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
    GetMarshalType(&marshalType);
    return marshalType >= 3 ? 20000 : INFINITE;
}

// 0x7FF4E0FEBD0 CMilConnection::CreateChannel
HRESULT CMilConnection::CreateChannel(UINT parentChannelId, CMilChannel **ppChannel)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);
    UINT channelId = 0;
    CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;

    IFC(m_channelTable.GetNewChannelEntry(&channelId, &pEntry), 388);
    IFC(CreateChannelHelper(channelId, parentChannelId, pEntry, ppChannel), 390);

Cleanup:
    return hr;
}

// 0x7FF4E0FEC70 CMilConnection::CreateChannelHelper
// Tells the server (a channel with a parent shares the parent's composition) and creates the CMilChannel. On failure
// the server is told to destroy the channel again and the id is freed.
HRESULT CMilConnection::CreateChannelHelper(UINT channelId, UINT parentChannelId, CLIENT_CHANNEL_HANDLE_ENTRY *pEntry,
                                            CMilChannel **ppChannel)
{
    HRESULT hr;
    CMilChannel *pChannel = nullptr;
    bool fCreatedOnServer = false;
    MilRequestPacket request;

    memset(&request, 0, sizeof(request));
    CTransportCmdPacker::PackChannelCreate(&request.header, channelId, parentChannelId);
    hr = m_pTransport->PostPacket(&request.header);
    if (hr == E_NOTIMPL || SUCCEEDED(hr))
    {
        fCreatedOnServer = true;
        hr = CMilChannel::Create(this, channelId, &pChannel);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 299);
        }
        else
        {
            pEntry->pChannel = pChannel;
            pChannel->AddRef();
            channelId = 0;
            *ppChannel = pChannel;
            pChannel = nullptr;
        }
    }
    else
    {
        DoStackCapture(hr, 288);
    }

    if (FAILED(hr))
    {
        while (fCreatedOnServer)
        {
            memset(&request, 0, sizeof(request));
            CTransportCmdPacker::PackChannelDestroy(&request.header, channelId);
            hr = m_pTransport->PostPacket(&request.header);
            if (SUCCEEDED(hr))
                break;
            DoStackCapture(hr, 322);
        }
    }

    if (pChannel)
        pChannel->Release();
    if (channelId)
        m_channelTable.DestroyHandle(channelId);
    return hr;
}

// 0x7FF4E0FFBB8 CMilConnection::HandleSFMEventOnPartition
HRESULT CMilConnection::HandleSFMEventOnPartition(UINT channelId, int fSet)
{
    MilRequestPacket request;
    memset(&request, 0, sizeof(request));
    request.header.cmdType = MilRdpControl::SfmEvent;
    request.param1 = channelId;
    request.param2 = fSet;
    request.header.cbSize = sizeof(request);

    return TraceHR(m_pTransport->PostPacket(&request.header), 361);
}

// 0x7FF4E1005C4 CMilConnection::InitializeClientTransport
// The handshake: open the transport with this connection as the sink, send the hello and a version request, wait for
// the reply (OnVersionReplyNotification), and announce the version.
HRESULT CMilConnection::InitializeClientTransport(const MIL_TRANSPORT_PARAMETERS *pParameters)
{
    HRESULT hr;
    UINT line = 0;
    MilRequestPacket hello;
    MilRequestPacket versionRequest;
    MilRequestPacket versionAnnouncement;

    memset(&hello, 0, sizeof(hello));
    hello.header.cbSize = sizeof(hello);
    hello.header.cmdType = MilRdpControl::Hello;
    if (pParameters)
    {
        hello.param1 = pParameters->generation;
        hello.param2 = pParameters->fIsDwm != 0;
        if (pParameters->fIsHost)
            hello.param2 |= 2;
    }
    else
    {
        hello.param1 = 0;
        hello.param2 = 0;
    }

    hr = m_lock.Init();
    if (FAILED(hr))
    {
        line = 144;
        goto Cleanup;
    }

    hr = m_channelTable.Initialize();
    if (FAILED(hr))
    {
        line = 146;
        goto Cleanup;
    }

    SetLastError(0);
    m_hVersionEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_hVersionEvent)
    {
        hr = HrFromLastError();
        line = 159;
        goto Cleanup;
    }

    hr = m_pTransport->Open(this);
    if (FAILED(hr))
    {
        line = 165;
        goto Cleanup;
    }

    hr = m_pTransport->PostPacket(&hello.header);
    if (FAILED(hr))
    {
        line = 167;
        goto Cleanup;
    }

    CTransportCmdPacker::PackVersionRequest(&versionRequest.header);
    hr = m_pTransport->PostPacket(&versionRequest.header);
    if (FAILED(hr))
    {
        line = 175;
        goto Cleanup;
    }

    SetLastError(0);
    if (WaitForSingleObject(m_hVersionEvent, GetSyncFlushTimeout()) == WAIT_FAILED)
    {
        hr = HrFromLastError();
        line = 189;
        goto Cleanup;
    }

    if (!m_fVersionSupported)
    {
        hr = UCEERR_UNSUPPORTEDTRANSPORTVERSION;
        line = 221;
        goto Cleanup;
    }

    CTransportCmdPacker::PackVersionAnnouncement(MIL_SDK_VERSION, &versionAnnouncement.header);
    hr = m_pTransport->PostPacket(&versionAnnouncement.header);
    if (FAILED(hr))
        line = 213;

Cleanup:
    if (FAILED(hr))
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgInitializeClientTransportIgnore,
                                  ARRAYSIZE(s_rgInitializeClientTransportIgnore), hr, line);
    CloseHandle(m_hVersionEvent);
    m_hVersionEvent = nullptr;
    return hr;
}

// 0x7FF4E100C54 CMilConnection::OnVersionReplyNotification
HRESULT CMilConnection::OnVersionReplyNotification(const MIL_MESSAGE *pMessage, const void *pvData, UINT cbData)
{
    bool fSupported = false;
    HRESULT hr = CTransportCmdPacker::CheckVersionReply(pMessage, pvData, cbData, &fSupported);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 920);
        return hr;
    }

    m_fVersionSupported = fSupported;
    for (;;)
    {
        SetLastError(0);
        if (SetEvent(m_hVersionEvent))
            break;
        hr = HrFromLastError();
        DoStackCapture(hr, 933);
    }
    return hr;
}

// 0x7FF4E141870 CMilConnection::OnConnectionLostNotification
// Wakes every channel's sync flush (which then fails with UCEERR_TRANSPORTDISCONNECTED) and a pending handshake (which
// then fails as an unsupported version).
HRESULT CMilConnection::OnConnectionLostNotification()
{
    HRESULT hr = S_OK;

    for (UINT id = 1; id < m_channelTable.GetCapacity(); id++)
    {
        if (!m_channelTable.ValidEntry(id))
            continue;
        CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        if (FAILED(m_channelTable.GetMasterTableEntry(id, &pEntry)))
            continue;
        pEntry->pChannel->m_flags |= MilChannelFlag_ConnectionLost;
        SetLastError(0);
        if (!SetEvent(pEntry->hSyncEvent))
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 865);
        }
    }

    if (m_hVersionEvent && WaitForSingleObject(m_hVersionEvent, 0) == WAIT_TIMEOUT)
    {
        m_fVersionSupported = false;
        SetLastError(0);
        if (!SetEvent(m_hVersionEvent))
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 880);
        }
    }
    return hr;
}

// 0x7FF4E10BE84 CMilConnection::SynchronizeChannel
// Sends a SYNCFLUSH on the channel, commits, and waits for the reply that sets the channel's sync event. Without a
// connected transport there is nothing to wait for: fWait makes that UCEERR_TRANSPORTUNAVAILABLE.
HRESULT CMilConnection::SynchronizeChannel(UINT channelId, bool fWait)
{
    HRESULT hr;
    CLIENT_CHANNEL_HANDLE_ENTRY entry;
    MILCMD_TRANSPORT_SYNCFLUSH cmd = { MilCmdTransportSyncFlush };

    {
        CCriticalSectionLock lock(&m_lock);
        CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        hr = m_channelTable.GetMasterTableEntry(channelId, &pEntry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 483);
            return hr;
        }
        memcpy(&entry, pEntry, sizeof(entry));
    }

    IFC(entry.pChannel->SendCommand(&cmd, sizeof(cmd)), 500);
    IFC(entry.pChannel->Commit(), 506);

    if (!m_pTransport->IsTransportConnected())
    {
        if (fWait)
            IFCFAIL(UCEERR_TRANSPORTUNAVAILABLE, 548);
        return hr;
    }

    {
        SetLastError(0);
        DWORD dwWait = WaitForSingleObject(entry.hSyncEvent, GetSyncFlushTimeout());
        if (dwWait == WAIT_FAILED)
            IFCFAIL(HrFromLastError(), 518);
        if (dwWait == WAIT_ABANDONED)
            IFCFAIL(UCEERR_CHANNELSYNCABANDONED, 527);
        if (dwWait == WAIT_TIMEOUT)
            IFCFAIL(UCEERR_CHANNELSYNCTIMEDOUT, 532);
        if (dwWait != WAIT_OBJECT_0)
            IFCFAIL(E_UNEXPECTED, 537);
    }

Cleanup:
    return hr;
}

// 0x7FF4E118B94 CMilConnection::DestroyChannel
// Drops the table's reference on the channel, frees the id and tells the server.
HRESULT CMilConnection::DestroyChannel(UINT channelId)
{
    HRESULT hr;
    CCriticalSectionLock lock(&m_lock);
    CLIENT_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    MilRequestPacket request;

    memset(&request, 0, sizeof(request));
    IFC(m_channelTable.GetMasterTableEntry(channelId, &pEntry), 426);

    if (pEntry->pChannel)
    {
        pEntry->pChannel->Release();
        pEntry->pChannel = nullptr;
    }
    m_channelTable.DestroyHandle(channelId);

    CTransportCmdPacker::PackChannelDestroy(&request.header, channelId);
    IFC(m_pTransport->PostPacket(&request.header), 452);

Cleanup:
    return hr;
}

// docs/CConnectionContext.md

#include "CConnectionContext.h"
#include "CComposition.h"
#include "CCrossThreadComposition.h"
#include "CMilCommandBatch.h"
#include "CMilServerChannel.h"
#include "CMilServerConnectionManager.h"
#include "CSameThreadComposition.h"
#include "CTransportCmdPacker.h"
#include "CWindowManager.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "Instrumentation.h"

// 0x7FF4E100D14 CConnectionContext::CConnectionContext
// The creator's reference is taken here.
CConnectionContext::CConnectionContext(MilMarshalType::Enum marshalType, IMilNotificationTransport *pTransport,
                                       IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                       CMilServerConnectionManager *pManager)
{
    m_lock.m_fInitialized = false;
    m_marshalType = marshalType;
    InternalAddRef();
    m_pTransport = pTransport;
    if (pTransport)
        pTransport->AddRef();
    m_pSurfaceManager = pSurfaceManager;
    if (pSurfaceManager)
        pSurfaceManager->AddRef();
    m_pManager = pManager;
    if (pManager)
        pManager->AddRef();
}

// 0x7FF4E119890 CConnectionContext::~CConnectionContext (deleting destructor thunk 0x7FF4E119844)
CConnectionContext::~CConnectionContext()
{
    m_pManager->RemoveConnection(this);

    if (m_pWindowManager)
    {
        m_pWindowManager->Release();
        m_pWindowManager = nullptr;
    }
    if (m_pSurfaceManager)
    {
        m_pSurfaceManager->Release();
        m_pSurfaceManager = nullptr;
    }
    if (m_pManager)
    {
        m_pManager->Release();
        m_pManager = nullptr;
    }
    if (m_hFlushEvent)
        CloseHandle(m_hFlushEvent);
    m_lock.DeInit();
}

// 0x7FF4E146938 CConnectionContext::HrFindInterface (folded with CMILGroupNotificationTransport::HrFindInterface)
HRESULT CConnectionContext::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMilNotificationTransport)
        return E_NOINTERFACE;
    *ppv = static_cast<IMilNotificationTransport *>(this);
    return S_OK;
}

// 0x7FF4E100B60 CConnectionContext::Initialize
HRESULT CConnectionContext::Initialize()
{
    m_fConnected = TRUE;
    return m_lock.Init();
}

// 0x7FF4E14217C CConnectionContext::GetMarshalType
HRESULT CConnectionContext::GetMarshalType(MilMarshalType::Enum *pType)
{
    return m_pTransport->GetMarshalType(pType);
}

// 0x7FF4E142150 CConnectionContext::GetWindowManager
// AddRef'd.
CWindowManager *CConnectionContext::GetWindowManager()
{
    if (m_pWindowManager)
        m_pWindowManager->AddRef();
    return m_pWindowManager;
}

// 0x7FF4E0DA200 CConnectionContext::SendPacketToConnection
// A client packet: pvData/cbData are the bytes after the 16-byte header (both or neither).
HRESULT CConnectionContext::SendPacketToConnection(const UCE_RDP_HEADER *pPacket, const void *pvData, UINT cbData)
{
    HRESULT hr;
    const MilRequestPacket *pRequest = reinterpret_cast<const MilRequestPacket *>(pPacket);

    if ((cbData != 0) != (pvData != nullptr))
        IFCFAIL(UCEERR_MALFORMEDPACKET, 487);

    switch (pPacket->cmdType)
    {
    case MilRdpControl::VersionRequest:
        IFC(OnVersionRequest(), 494);
        break;

    case MilRdpControl::VersionAnnouncement:
        IFC(OnVersionAnnouncement(pRequest->param1), 499);
        break;

    case MilRdpControl::Hello:
        if (pRequest->param2 & 2)
        {
            m_pManager->SetHostConnection(this);
            m_fIsHost = TRUE;
        }
        IFC(m_pManager->GetWindowManagerForGeneration(pRequest->param1, this, &m_pWindowManager), 521);
        m_generation = pRequest->param1;
        m_fIsDwm = pRequest->param2 & 1;
        break;

    case MilRdpControl::ShutdownChannels:
        IFC(ShutDownAllChannels(), 571);
        // Then falls into the unknown-packet failure (the original's control flow).
        IFCFAIL(UCEERR_MALFORMEDPACKET, 575);

    case MilRdpControl::ChannelCreate:
        IFC(OpenChannel(pRequest->param1, pRequest->param2), 558);
        break;

    case MilRdpControl::ChannelDestroy:
        IFC(CloseChannel(pRequest->param1), 565);
        break;

    case MilRdpControl::Batch:
        IFC(SendDataToChannel(pRequest->param1, pvData, cbData), 529);
        break;

    case MilRdpControl::BatchPointer:
        // The batch itself (same process): refused from other processes.
        if (static_cast<int>(m_marshalType) > MilMarshalType::CrossThread)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 538);
        IFC(SendBatchToChannel(pRequest->param1, *static_cast<CMilCommandBatch *const *>(pvData)), 541);
        break;

    case MilRdpControl::SfmEvent:
        IFC(HandleSFMEvent(pRequest->param1, pRequest->param2), 549);
        break;

    default:
        IFCFAIL(UCEERR_MALFORMEDPACKET, 575);
    }

Cleanup:
    return hr;
}

// 0x7FF4E0DA2B0 CConnectionContext::SendBatchToChannel
// Takes the batch.
HRESULT CConnectionContext::SendBatchToChannel(UINT channelId, CMilCommandBatch *pBatch)
{
    HRESULT hr;
    IMilServerChannel *pChannel = nullptr;

    IFC(GetServerChannel(channelId, &pChannel), 646);
    IFC(pChannel->GetBatchDevice()->SubmitBatch(&pBatch), 653);

Cleanup:
    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E141F50 CConnectionContext::SendDataToChannel
// A packed batch (type 7): the item stream goes into a new batch unchanged.
HRESULT CConnectionContext::SendDataToChannel(UINT channelId, const void *pvData, UINT cbData)
{
    HRESULT hr;
    IMilServerChannel *pChannel = nullptr;
    CMilCommandBatch *pBatch = nullptr;

    IFC(GetServerChannel(channelId, &pChannel), 604);
    if (pvData)
    {
        IFC(AllocBatch(0, &pBatch), 608);
        IFC(pBatch->AddBlockData(pvData, cbData), 609);
        IFC(pChannel->GetBatchDevice()->SubmitBatch(&pBatch), 616);
    }

Cleanup:
    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E0DA310 CConnectionContext::GetServerChannel
HRESULT CConnectionContext::GetServerChannel(UINT channelId, IMilServerChannel **ppChannel)
{
    CMilServerChannel *pChannel = nullptr;
    HRESULT hr = m_channelTable.GetServerChannel(channelId, &pChannel);
    if (FAILED(hr))
        DoStackCapture(hr, 965);
    else
        *ppChannel = pChannel;
    return hr;
}

// 0x7FF4E0E0558 CConnectionContext::PostMessageToClient
// Sends a notification to the client. To a remote client (marshal type 4) the replies that point into this process
// are made self-contained first: a CaptureBitsReply's section and a DataReply's buffer are copied into the packet.
HRESULT CConnectionContext::PostMessageToClient(const UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;
    const MIL_MESSAGE *pMessage = nullptr;
    const void *pvData = nullptr;
    UINT cbData = 0;
    UCE_RDP_HEADER *pCopy = nullptr;
    MIL_MESSAGE *pCopyMessage = nullptr;
    void *pvCopyData = nullptr;
    void *pvView = nullptr;

    IFC(CTransportCmdPacker::ParseNotificationPacket(pPacket, &pMessage, &cbData, &pvData), 1058);

    if (m_marshalType == MilMarshalType::Remote)
    {
        if (pMessage->type == MilMessageClass::CaptureBitsReply)
        {
            IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::ChannelNotification,
                                                          MilMessageClass::CaptureBitsReply,
                                                          pMessage->captureBits.cbSection, &pCopy, &pCopyMessage,
                                                          &pvCopyData), 1092);
            if (pMessage->captureBits.cbSection)
            {
                SetLastError(0);
                pvView = MapViewOfFile(pMessage->captureBits.hSection, FILE_MAP_READ, 0, 0,
                                       pMessage->captureBits.cbSection);
                if (!pvView)
                    IFCFAIL(HrFromLastError(), 1107);

                MEMORY_BASIC_INFORMATION info;
                SetLastError(0);
                if (!VirtualQuery(pvView, &info, sizeof(info)))
                    IFCFAIL(HrFromLastError(), 1117);
                if (info.RegionSize < pMessage->captureBits.cbSection)
                    IFCFAIL(UCEERR_MALFORMEDPACKET, 1122);

                memcpy(pvCopyData, pvView, pMessage->captureBits.cbSection);
            }
            memcpy(pCopyMessage, pMessage, sizeof(MIL_MESSAGE));
            if (pvView)
                UnmapViewOfFile(pvView);
            CloseHandle(pMessage->captureBits.hSection);
            reinterpret_cast<MilNotificationPacket *>(pCopy)->channelId =
                reinterpret_cast<const MilNotificationPacket *>(pPacket)->channelId;
            pPacket = pCopy;
        }
        else if (pMessage->type == MilMessageClass::DataReply)
        {
            IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::ChannelNotification,
                                                          MilMessageClass::DataReply, pMessage->reply.cbData, &pCopy,
                                                          &pCopyMessage, &pvCopyData), 1232);
            memcpy(pCopyMessage, pMessage, sizeof(MIL_MESSAGE));
            if (pMessage->reply.hr >= 0 && pMessage->reply.cbData)
                memcpy(pvCopyData, pMessage->reply.pvData, pMessage->reply.cbData);
            pCopyMessage->reply.pvData = pvCopyData;
            reinterpret_cast<MilNotificationPacket *>(pCopy)->channelId =
                reinterpret_cast<const MilNotificationPacket *>(pPacket)->channelId;
            pPacket = pCopy;
        }
    }

    {
        CCriticalSectionLock lock(&m_lock);
        if (m_fConnected)
        {
            hr = m_pTransport->PostMessageToClient(pPacket);
            if (FAILED(hr))
                DoStackCapture(hr, 1272);
        }
    }

Cleanup:
    GpFree(pCopy);
    return hr;
}

// 0x7FF4E0FE45C CConnectionContext::GetOwningComposition
// The composition a new channel submits to: its parent channel's, or (no parent) a new one. Channel 0 compositions of
// the same-thread marshal type are CSameThreadComposition, the others CCrossThreadComposition. The host connection's
// window manager is passed along when this is not the host. AddRef'd.
HRESULT CConnectionContext::GetOwningComposition(UINT parentChannelId,
                                                 IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                                 CComposition **ppComposition)
{
    HRESULT hr;
    CConnectionContext *pHost = nullptr;
    CWindowManager *pHostWindowManager = nullptr;

    if (!m_fIsHost)
    {
        pHost = m_pManager->GetHostConnection();
        if (pHost)
            pHostWindowManager = pHost->GetWindowManager();
    }

    if (parentChannelId == 0)
    {
        if (m_marshalType == MilMarshalType::SameThread)
        {
            CSameThreadComposition *pComposition = nullptr;
            IFC(CSameThreadComposition::Create(m_marshalType, pSurfaceManager, m_pWindowManager, pHostWindowManager,
                                               &pComposition), 926);
            *ppComposition = pComposition;
        }
        else
        {
            CCrossThreadComposition *pComposition = nullptr;
            IFC(CCrossThreadComposition::Create(m_marshalType, pSurfaceManager, m_pWindowManager, pHostWindowManager,
                                                &pComposition), 940);
            *ppComposition = pComposition;
        }
    }
    else
    {
        SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        IFC(m_channelTable.GetServerChannelTableEntry(parentChannelId, &pEntry), 904);
        pEntry->pComposition->AddRef();
        *ppComposition = pEntry->pComposition;
    }

Cleanup:
    if (pHost)
        pHost->Release();
    if (pHostWindowManager)
        pHostWindowManager->Release();
    return hr;
}

// 0x7FF4E0FF170 CConnectionContext::OpenChannel
// A server channel for the client's id, in the table, attached to its composition (batch kind 2). When the attach
// fails, a detach batch follows.
HRESULT CConnectionContext::OpenChannel(UINT channelId, UINT parentChannelId)
{
    HRESULT hr;
    CComposition *pComposition = nullptr;
    CMilServerChannel *pChannel = nullptr;
    CMilCommandBatch *pBatch = HeapNewClear<CMilCommandBatch>();

    if (!pBatch)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 342);
        return hr;
    }

    pBatch->m_kind = MilBatchKind::AttachChannel;
    hr = GetOwningComposition(parentChannelId, m_pSurfaceManager, &pComposition);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 350);
        goto Cleanup;
    }

    hr = CMilServerChannel::Create(this, pComposition->GetBatchDevice(), channelId, &pChannel);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 357);
    }
    else
    {
        hr = AssignChannelInTable(channelId, parentChannelId, pChannel, pComposition);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 364);
        }
        else
        {
            pBatch->m_channelId = channelId;
            pBatch->SetChannelPtr(pChannel);
            hr = pComposition->GetBatchDevice()->SubmitBatch(&pBatch);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 379);

                CMilCommandBatch *pDetach = HeapNewClear<CMilCommandBatch>();
                if (pDetach)
                {
                    pDetach->m_channelId = channelId;
                    pDetach->m_kind = MilBatchKind::DetachChannel;
                    HRESULT hrDetach = pComposition->GetBatchDevice()->SubmitBatch(&pDetach);
                    if (FAILED(hrDetach))
                        DoStackCapture(hrDetach, 395);
                }
                else
                {
                    DoStackCapture(E_OUTOFMEMORY, 388);
                }
                FreeBatch(pDetach);
            }
        }
    }

    if (pChannel)
        pChannel->GetBatchDevice()->Release();

Cleanup:
    if (pComposition)
        pComposition->Release();
    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E0FF2D4 CConnectionContext::AssignChannelInTable
HRESULT CConnectionContext::AssignChannelInTable(UINT channelId, UINT parentChannelId, CMilServerChannel *pChannel,
                                                 CComposition *pComposition)
{
    HRESULT hr;
    bool fAssigned = false;
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;

    IFC(m_channelTable.AssignChannelEntry(channelId), 162);
    fAssigned = true;
    IFC(m_channelTable.GetServerChannelTableEntry(channelId, &pEntry), 167);

    pEntry->pComposition = pComposition;
    if (pComposition)
        pComposition->AddRef();
    pEntry->pChannel = pChannel;
    pChannel->GetBatchDevice()->AddRef();
    pEntry->parentChannelId = parentChannelId;
    m_cChannels++;

Cleanup:
    if (FAILED(hr) && fAssigned)
        m_channelTable.DestroyHandle(channelId);
    return hr;
}

// 0x7FF4E0FFC50 CConnectionContext::HandleSFMEvent
// Surface notifications on or off for the composition of a channel (batch kinds 4 / 5).
HRESULT CConnectionContext::HandleSFMEvent(UINT channelId, int fSet)
{
    HRESULT hr;
    CComposition *pComposition = nullptr;
    CMilCommandBatch *pBatch = HeapNewClear<CMilCommandBatch>();

    if (!pBatch)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 289);
        return hr;
    }

    IFC(GetOwningComposition(channelId, m_pSurfaceManager, &pComposition), 295);

    pBatch->m_kind = fSet ? MilBatchKind::SurfaceNotificationOn : MilBatchKind::SurfaceNotificationOff;
    pBatch->m_channelId = 0;
    pBatch->SetChannelPtr(nullptr);
    IFC(pComposition->GetBatchDevice()->SubmitBatch(&pBatch), 309);

Cleanup:
    if (pComposition)
        pComposition->Release();
    // BUG FIX (dwmcore.md §16.14): the original leaks the batch when it is not submitted.
    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E100FEC CConnectionContext::OnVersionRequest
// This server accepts exactly MIL_SDK_VERSION.
HRESULT CConnectionContext::OnVersionRequest()
{
    HRESULT hr = S_OK;
    CCriticalSectionLock lock(&m_lock);
    if (m_fConnected)
        hr = TraceHR(CTransportCmdPacker::PostVersionReplyNotification(m_pTransport, true), 242);
    return hr;
}

// 0x7FF4E101120 CConnectionContext::OnVersionAnnouncement
HRESULT CConnectionContext::OnVersionAnnouncement(ULONG version)
{
    return version != MIL_SDK_VERSION ? UCEERR_UNSUPPORTEDTRANSPORTVERSION : S_OK;
}

// 0x7FF4E118D9C CConnectionContext::RemoveChannelFromTable
HRESULT CConnectionContext::RemoveChannelFromTable(UINT channelId)
{
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    HRESULT hr = m_channelTable.GetServerChannelTableEntry(channelId, &pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 204);
        return hr;
    }

    if (pEntry->pComposition)
    {
        pEntry->pComposition->Release();
        pEntry->pComposition = nullptr;
    }
    if (pEntry->pChannel)
    {
        pEntry->pChannel->GetBatchDevice()->Release();
        pEntry->pChannel = nullptr;
    }
    m_channelTable.DestroyHandle(channelId);
    m_cChannels--;
    return hr;
}

// 0x7FF4E118EA8 CConnectionContext::CloseChannel
// Detaches the channel from its composition (batch kind 3) and removes it from the table.
HRESULT CConnectionContext::CloseChannel(UINT channelId)
{
    HRESULT hr;
    CMilCommandBatch *pBatch = HeapNewClear<CMilCommandBatch>();

    if (pBatch)
    {
        pBatch->m_kind = MilBatchKind::DetachChannel;
        IMilServerChannel *pChannel = nullptr;
        hr = GetServerChannel(channelId, &pChannel);
        if (SUCCEEDED(hr))
        {
            CComposition *pComposition = pChannel->GetComposition();
            pBatch->m_channelId = channelId;
            pComposition->GetBatchDevice()->SubmitBatch(&pBatch);
        }
        else
        {
            DoStackCapture(hr, 435);
        }
    }
    else
    {
        DoStackCapture(E_OUTOFMEMORY, 424);
    }

    hr = RemoveChannelFromTable(channelId);
    if (FAILED(hr))
        DoStackCapture(hr, 461);

    FreeBatch(pBatch);
    return hr;
}

// 0x7FF4E14200C CConnectionContext::CloseChannelForced
// Destroys the channel's resources on the server and waits until that is done: a batch {DESTROYRESOURCESONCHANNEL,
// SYNCFLUSH} whose flush signals m_hFlushEvent. fLast is ignored in the binary.
HRESULT CConnectionContext::CloseChannelForced(UINT channelId, int fLast)
{
    UNREFERENCED_PARAMETER(fLast);
    HRESULT hr;
    SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
    MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL destroy = { MilCmdTransportDestroyResourcesOnChannel, channelId };
    MILCMD_TRANSPORT_SYNCFLUSH flush = { MilCmdTransportSyncFlush };

    IFC(m_channelTable.GetServerChannelTableEntry(channelId, &pEntry), 677);
    IFC(EnsureRecorder(), 679);
    IFC(m_pRecorder->EnsureItem(sizeof(destroy)), 692);
    IFC(m_pRecorder->BeginAddEndItem(&destroy, sizeof(destroy)), 694);
    IFC(m_pRecorder->EnsureItem(sizeof(flush)), 696);
    IFC(m_pRecorder->BeginAddEndItem(&flush, sizeof(flush)), 698);

    pEntry->pChannel->SetServerSideFlushEvent(m_hFlushEvent);
    IFC(pEntry->pChannel->GetBatchDevice()->SubmitBatch(&m_pRecorder), 702);

    WaitForSingleObject(m_hFlushEvent, INFINITE);

Cleanup:
    return hr;
}

// 0x7FF4E141EB0 CConnectionContext::EnsureRecorder
HRESULT CConnectionContext::EnsureRecorder()
{
    HRESULT hr = S_OK;
    if (!m_hFlushEvent)
    {
        SetLastError(0);
        m_hFlushEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!m_hFlushEvent)
            IFCFAIL(HrFromLastError(), 107);
    }
    if (!m_pRecorder)
        IFC(AllocBatch(0x1000, &m_pRecorder), 112);
Cleanup:
    return hr;
}

// 0x7FF4E11A5E0 CConnectionContext::Close
// The client is gone: nothing more is sent to it.
void CConnectionContext::Close()
{
    CCriticalSectionLock lock(&m_lock);
    m_fConnected = FALSE;
    if (m_pTransport)
    {
        m_pTransport->Release();
        m_pTransport = nullptr;
    }
}

// 0x7FF4E11A8C0 CConnectionContext::ShutDownAllChannels
// Destroys every channel's resources (waiting for each), then closes the channel. The DWM's own connection first turns
// its surface notifications off.
HRESULT CConnectionContext::ShutDownAllChannels()
{
    HRESULT hr = S_OK;
    UINT cChannels = m_cChannels;
    UINT cClosed = 0;
    bool fSfmCleared = false;

    if (!cChannels)
        return hr;

    for (UINT id = 1; id < m_channelTable.GetCapacity(); id++)
    {
        if (!m_channelTable.ValidEntry(id))
            continue;

        if (m_fIsDwm && !fSfmCleared)
        {
            HandleSFMEvent(id, 0);
            fSfmCleared = true;
        }

        SERVER_CHANNEL_HANDLE_ENTRY *pEntry = nullptr;
        hr = m_channelTable.GetServerChannelTableEntry(id, &pEntry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 841);
            break;
        }

        if (SUCCEEDED(CloseChannelForced(id, cClosed == cChannels - 1)))
        {
            cClosed++;
            hr = CloseChannel(id);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 858);
                break;
            }
        }
    }
    return hr;
}

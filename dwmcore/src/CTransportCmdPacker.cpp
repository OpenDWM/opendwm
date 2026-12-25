// docs/CTransportCmdPacker.md

#include "CTransportCmdPacker.h"
#include "CMilCommandBatch.h"
#include "IMilNotificationTransport.h"
#include "Instrumentation.h"

// 0x7FF4E0E02B0 CTransportCmdPacker::AllocateNotification
// A zeroed notification packet of 76 + cbData bytes; *ppData only when there is data.
HRESULT CTransportCmdPacker::AllocateNotification(MilRdpControl::Enum type, MilMessageClass::Enum messageClass,
                                                  UINT cbData, UCE_RDP_HEADER **ppPacket, MIL_MESSAGE **ppMessage,
                                                  void **ppData)
{
    HRESULT hr = S_OK;
    MilNotificationPacket *pPacket = nullptr;

    UINT cbPacket = cbData + c_cbNotificationHeader;
    if (cbPacket < cbData)
        IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 194);

    IFC(WPF::HrAlloc(0, cbPacket, &pPacket), 196);

    memset(pPacket, 0, cbPacket);
    pPacket->header.cmdType = type;
    pPacket->header.cbSize = cbPacket;
    *ppPacket = &pPacket->header;
    *ppMessage = &pPacket->message;
    pPacket->message.type = messageClass;
    if (ppData && cbData)
        *ppData = pPacket + 1;
    pPacket = nullptr;

Cleanup:
    GpFree(pPacket);
    return hr;
}

// 0x7FF4E0E0490 CTransportCmdPacker::ParseNotificationPacket
// Packet types 9..11 of at least 76 bytes. The data pointer is NULL when there is none.
HRESULT CTransportCmdPacker::ParseNotificationPacket(const UCE_RDP_HEADER *pPacket, const MIL_MESSAGE **ppMessage,
                                                     UINT *pcbData, const void **ppData)
{
    UINT cbPacket = pPacket->cbSize;
    bool fNotification = pPacket->cmdType == MilRdpControl::ControlNotification ||
                         pPacket->cmdType == MilRdpControl::ChannelNotification ||
                         pPacket->cmdType == MilRdpControl::BroadcastNotification;

    if (cbPacket < c_cbNotificationHeader || !fNotification)
    {
        DoStackCapture(UCEERR_MALFORMEDPACKET, 301);
        return UCEERR_MALFORMEDPACKET;
    }

    const MilNotificationPacket *pNotification = reinterpret_cast<const MilNotificationPacket *>(pPacket);
    *ppMessage = &pNotification->message;
    if (pcbData)
        *pcbData = cbPacket > c_cbNotificationHeader ? cbPacket - c_cbNotificationHeader : 0;
    if (ppData)
        *ppData = cbPacket > c_cbNotificationHeader ? pNotification + 1 : nullptr;
    return S_OK;
}

// 0x7FF4E0FE84C CTransportCmdPacker::PackChannelCreate
void CTransportCmdPacker::PackChannelCreate(UCE_RDP_HEADER *pPacket, UINT channelId, UINT parentChannelId)
{
    MilRequestPacket *pRequest = reinterpret_cast<MilRequestPacket *>(pPacket);
    memset(pRequest, 0, sizeof(*pRequest));
    pRequest->param1 = channelId;
    pRequest->param2 = parentChannelId;
    pRequest->header.cmdType = MilRdpControl::ChannelCreate;
    pRequest->header.cbSize = sizeof(*pRequest);
}

// 0x7FF4E118C60 CTransportCmdPacker::PackChannelDestroy
void CTransportCmdPacker::PackChannelDestroy(UCE_RDP_HEADER *pPacket, UINT channelId)
{
    MilRequestPacket *pRequest = reinterpret_cast<MilRequestPacket *>(pPacket);
    memset(pRequest, 0, sizeof(*pRequest));
    pRequest->param1 = channelId;
    pRequest->header.cmdType = MilRdpControl::ChannelDestroy;
    pRequest->header.cbSize = sizeof(*pRequest);
}

// 0x7FF4E0FFDE8 CTransportCmdPacker::PackVersionRequest
void CTransportCmdPacker::PackVersionRequest(UCE_RDP_HEADER *pPacket)
{
    memset(pPacket, 0, sizeof(MilRequestPacket));
    pPacket->cmdType = MilRdpControl::VersionRequest;
    pPacket->cbSize = sizeof(MilRequestPacket);
}

// 0x7FF4E100750 CTransportCmdPacker::PackVersionAnnouncement
// The version argument is ignored in the binary (the caller passes MIL_SDK_VERSION, which is written).
void CTransportCmdPacker::PackVersionAnnouncement(ULONG version, UCE_RDP_HEADER *pPacket)
{
    UNREFERENCED_PARAMETER(version);
    MilRequestPacket *pRequest = reinterpret_cast<MilRequestPacket *>(pPacket);
    memset(pRequest, 0, sizeof(*pRequest));
    pRequest->header.cmdType = MilRdpControl::VersionAnnouncement;
    pRequest->header.cbSize = sizeof(*pRequest);
    pRequest->param1 = MIL_SDK_VERSION;
}

// 0x7FF4E100CC8 CTransportCmdPacker::CheckVersionReply
// The data is the list of versions the server accepts; *pfSupported when MIL_SDK_VERSION is one of them.
HRESULT CTransportCmdPacker::CheckVersionReply(const MIL_MESSAGE *pMessage, const void *pvData, UINT cbData,
                                               bool *pfSupported)
{
    UINT cVersions = pMessage->versionReply.cVersions;
    if ((cbData & 3) != 0 || cbData >> 2 != cVersions)
    {
        DoStackCapture(UCEERR_MALFORMEDPACKET, 360);
        return UCEERR_MALFORMEDPACKET;
    }

    bool fSupported = false;
    const UINT *pVersions = static_cast<const UINT *>(pvData);
    for (UINT i = 0; i < cVersions; i++)
    {
        if (pVersions[i] == MIL_SDK_VERSION)
        {
            fSupported = true;
            break;
        }
    }
    *pfSupported = fSupported;
    return S_OK;
}

// 0x7FF4E101050 CTransportCmdPacker::PostVersionReplyNotification
// The server's reply to a version request: {count = fSupported, MIL_SDK_VERSION when supported}.
HRESULT CTransportCmdPacker::PostVersionReplyNotification(IMilNotificationTransport *pTransport, bool fSupported)
{
    HRESULT hr;
    UCE_RDP_HEADER *pPacket = nullptr;
    MIL_MESSAGE *pMessage = nullptr;
    void *pvData = nullptr;

    IFC(AllocateNotification(MilRdpControl::ControlNotification, MilMessageClass::VersionReply, fSupported ? 4 : 0,
                             &pPacket, &pMessage, &pvData), 252);

    pMessage->versionReply.cVersions = fSupported;
    if (fSupported)
        *static_cast<UINT *>(pvData) = MIL_SDK_VERSION;

    IFC(pTransport->PostMessageToClient(pPacket), 262);

Cleanup:
    GpFree(pPacket);
    return hr;
}

// 0x7FF4E141454 CTransportCmdPacker::PackBatch
// A type-7 packet with the batch's item stream. The batch's current block is linked into its list first.
HRESULT CTransportCmdPacker::PackBatch(CMilCommandBatch *pBatch, UCE_RDP_HEADER **ppPacket)
{
    HRESULT hr;
    MilRequestPacket *pPacket = nullptr;

    UINT cbLeft = pBatch->GetWrittenByteCount();
    UINT cbPacket = cbLeft + sizeof(MilRequestPacket);
    if (cbPacket < cbLeft)
        IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 83);

    IFC(WPF::HrAlloc(0, cbPacket, &pPacket), 85);

    {
        memset(pPacket, 0, sizeof(*pPacket));
        pPacket->header.cbSize = cbPacket;
        pPacket->param1 = pBatch->m_channelId;
        pPacket->header.cmdType = MilRdpControl::Batch;

        pBatch->LinkCurrentBlock();

        BYTE *pbOut = reinterpret_cast<BYTE *>(pPacket + 1);
        LIST_ENTRY *pHead = pBatch->GetBlockList();
        for (LIST_ENTRY *pEntry = pHead->Flink; pEntry != pHead; pEntry = pEntry->Flink)
        {
            MilDataBlock *pBlock = CONTAINING_RECORD(pEntry, MilDataBlock, link);
            if (cbLeft < pBlock->cbUsed)
                IFCFAIL(E_FAIL, 128);
            memcpy(pbOut, pBlock->data, pBlock->cbUsed);
            pbOut += pBlock->cbUsed;
            cbLeft -= pBlock->cbUsed;
        }
    }

    *ppPacket = &pPacket->header;
    pPacket = nullptr;

Cleanup:
    GpFree(pPacket);
    return hr;
}

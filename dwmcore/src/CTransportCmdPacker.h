#pragma once

// docs/CTransportCmdPacker.md: builds and parses the transport packets (milcore.h, MilRdpControl). Static only.

#include "milcore.h"

class CMilCommandBatch;

// The 16-byte request packets: the header, then two DWORDs.
struct MilRequestPacket
{
    UCE_RDP_HEADER header;
    UINT param1;            // +0x08 channel id, generation, version
    UINT param2;            // +0x0C
};
static_assert(sizeof(MilRequestPacket) == 16, "MilRequestPacket");

// The notification packets: the header, the channel id, the message, then the data.
struct MilNotificationPacket
{
    UCE_RDP_HEADER header;
    UINT channelId;         // +0x08
    UINT reserved;          // +0x0C
    MIL_MESSAGE message;    // +0x10
    // +0x4C data
};
static_assert(sizeof(MilNotificationPacket) == c_cbNotificationHeader, "MilNotificationPacket");

class CTransportCmdPacker
{
public:
    static HRESULT AllocateNotification(MilRdpControl::Enum type, MilMessageClass::Enum messageClass, UINT cbData,
                                        UCE_RDP_HEADER **ppPacket, MIL_MESSAGE **ppMessage, void **ppData);
    static HRESULT ParseNotificationPacket(const UCE_RDP_HEADER *pPacket, const MIL_MESSAGE **ppMessage, UINT *pcbData,
                                           const void **ppData);
    static void PackChannelCreate(UCE_RDP_HEADER *pPacket, UINT channelId, UINT parentChannelId);
    static void PackChannelDestroy(UCE_RDP_HEADER *pPacket, UINT channelId);
    static void PackVersionRequest(UCE_RDP_HEADER *pPacket);
    static void PackVersionAnnouncement(ULONG version, UCE_RDP_HEADER *pPacket);
    static HRESULT CheckVersionReply(const MIL_MESSAGE *pMessage, const void *pvData, UINT cbData, bool *pfSupported);
    static HRESULT PostVersionReplyNotification(IMilNotificationTransport *pTransport, bool fSupported);
    static HRESULT PackBatch(CMilCommandBatch *pBatch, UCE_RDP_HEADER **ppPacket);
};

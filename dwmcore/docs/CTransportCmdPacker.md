# CTransportCmdPacker

**Base:** none (static methods) · **Source:** `export/classes/CTransportCmdPacker.c` (9 functions, 285 lines) ·
**Re-implemented:** `src/CTransportCmdPacker.h/.cpp` (layer 4)

## Purpose
Builds and parses the transport packets (`MilRdpControl`, `src/milcore.h`; the table is in `dwmcore.md` §4). Every packet starts with
`UCE_RDP_HEADER {type; size}`; the client's requests are 16 bytes (`MilRequestPacket`: header, two DWORDs); the notifications are 76
bytes (`MilNotificationPacket`: header, channel id at +8, `MIL_MESSAGE` at +16) followed by data.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0E02B0 | `AllocateNotification(type, class, cbData, &packet, &message, &data)` | `HrAlloc(76 + cbData)` (overflow 194, 196), zeroed; type, size, message type; `*data = packet + 76` only when `data` and `cbData` are non-zero |
| 0x7FF4E0E0490 | `ParseNotificationPacket(packet, &message, &cbData, &data)` | types 9..11 of at least 76 bytes, else `UCEERR_MALFORMEDPACKET` (301). `cbData = size - 76`, `data = packet + 76` (NULL for none); either out pointer may be NULL |
| 0x7FF4E0FE84C | `PackChannelCreate(packet, id, parentId)` | `{5, 16, id, parentId}`: a non-zero parent makes the server channel share the parent's composition |
| 0x7FF4E118C60 | `PackChannelDestroy(packet, id)` | `{6, 16, id, 0}` |
| 0x7FF4E0FFDE8 | `PackVersionRequest(packet)` | `{1, 16, 0, 0}` |
| 0x7FF4E100750 | `PackVersionAnnouncement(version, packet)` | `{2, 16, 0x1042EA27, 0}`; the argument is ignored in the binary |
| 0x7FF4E100CC8 | `CheckVersionReply(message, data, cbData, &fSupported)` | `cbData` must be `4 * message.cVersions` (else `UCEERR_MALFORMEDPACKET`, 360); supported when `MIL_SDK_VERSION` is among the versions |
| 0x7FF4E101050 | `PostVersionReplyNotification(transport, fSupported)` | the server's reply: `AllocateNotification(9, VersionReply, fSupported ? 4 : 0)` (252), `cVersions = fSupported`, data `MIL_SDK_VERSION`; `transport->PostMessageToClient` (262) |
| 0x7FF4E141454 | `PackBatch(batch, &packet)` | `{7, 16 + written, channelId, 0}` + the item bytes: links the batch's current block into its list first, then copies every block (a block larger than the bytes left: `E_FAIL`, 128). Overflow 83, `HrAlloc` 85 |

## Tests
`Diff_CTransportCmdPacker_Parse` (random packets and version replies against the original), `Diff_CMilDataStreamWriter` (`PackBatch`),
`Diff_ClientPackets` (every packet the client builds).

# CMILTransportGroup

**Implements:** `IMilCommandTransport` (vtable 0x7FF4E182300) · **Size:** 0x90 bytes (144; AllocClear in `Create`) · **Source:**
`export/classes/CMILTransportGroup.c` (16 functions, 538 lines) · **Re-implemented:** `src/CMILTransportGroup.h/.cpp` (layer 4)

## Purpose
A transport that sends every packet to a primary transport and to secondary ones, and runs the version handshake across all of them
(`MIL_TRANSPORT_PARAMETERS.fGroup`, `CConnectionHelpers::InitializeTransportGroup`). Nothing in dwmcore adds a secondary transport (there
is no method for it), so in practice the group wraps its primary: a version request then waits for the primary's reply (at most 1 s)
and the group answers the client itself.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | IMilCommandTransport * | `m_pPrimary` | a reference |
| +0x10 | MilMarshalType | `m_primaryMarshalType` | read in the constructor |
| +0x18 | IMilNotificationTransport * | `m_pNotify` | the client's sink (a reference, from `Open`) |
| +0x20 | CMILGroupNotificationTransport * | `m_pPrimaryNotify` | the primary's sink (forwards to `m_pNotify`) |
| +0x28 | bool | `m_fPrimaryOpen` | |
| +0x2C | LONG | `m_cPendingVersionReplies` | |
| +0x30 | bool | `m_fVersionSupported` | by every member |
| +0x38 | HANDLE | `m_hVersionEvent` | manual reset |
| +0x40 | UINT | `m_cTransports` | the primary plus the secondaries (1 in the constructor) |
| +0x48 | CCriticalSection | `m_lock` | flag at +0x70 |
| +0x78 | LIST_ENTRY | `m_secondaries` | nodes `{LIST_ENTRY; +0x10 transport; +0x18 CMILGroupNotificationTransport *; +0x20 bool open}` |
| +0x88 | LONG | `m_cRef` | 1 |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E1435F0 | `CMILTransportGroup(primary)` | AddRefs the primary, reads its marshal type |
| 0x7FF4E1436DC | `Create(primary, &group)` | AllocClear (76), `Initialize` (78); `*group` gets a reference, the constructor's is dropped |
| 0x7FF4E14377C | `Initialize()` | lock (110), version event (122) |
| 0x7FF4E14369C | `~CMILTransportGroup()` | closes the event, deletes the lock (the members are released by `Close`) |
| 0x7FF4E143800 | `PostPacket(packet)` | a version request: pending replies = `m_cTransports` (151), supported = true, `PostPacketImpl` (164), waits 1 s for the members' replies (any other result than `WAIT_OBJECT_0` fails, 173), then `PostVersionReplyNotification(m_pNotify, supported)` (183). Other packets: `PostPacketImpl` (191) |
| 0x7FF4E1438D8 | `PostPacketImpl(packet)` | under the lock: each secondary gets a copy (`HrAlloc`, 235; a failing one is traced, 260, and removed, 264); then the primary when open (276) |
| 0x7FF4E1439E0 | `Open(sink)` | under the lock: keeps the sink, `CreateNotificationTransports` (318), opens the secondaries with their sinks (336) and the primary with `m_pPrimaryNotify` (345); on failure `Close` |
| 0x7FF4E143ACC | `Close()` | under the lock: releases the secondaries; closes and releases the primary and its sink; releases the client's sink |
| 0x7FF4E143B60 | `IsTransportConnected()` | the primary's, when open |
| 0x7FF4E143B90 | `GetMarshalType()` | the highest of the members' |
| 0x7FF4E143C04 | `RemoveSecondaryTransport(t)` | unlinks and frees the node; `E_INVALIDARG` when absent |
| 0x7FF4E143CD0 | `ReleaseSecondaryTransports()` | closes (when open) and frees every node |
| 0x7FF4E143D80 | `CreateNotificationTransports(sink)` | a non-forwarding sink per secondary (645), the forwarding one for the primary (662) |
| 0x7FF4E143E40 | `SupportedVersionCallback(fSupported)` | a member's reply; the last one sets the event (704) |
| 0x7FF4E143EE4 / 0x7FF4E143EB0 | `AddRef` / `Release` | |

The group and its primary's sink reference each other; `Close` breaks the cycle.

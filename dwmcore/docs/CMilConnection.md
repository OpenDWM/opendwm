# CMilConnection

**Bases:** `IMilNotificationTransport` (primary, vtable 0x7FF4E17E680), `IMilBatchDevice` (`+0x08`, 0x7FF4E17E780), `CMILCOMBase`
(`+0x10`, 0x7FF4E17FAE8) · **Size:** 0xC0 bytes (192; AllocClear in `CConnectionHelpers::CreateConnectionFromTransport`) ·
**Source:** `export/classes/CMilConnection.c` (19 functions, 899 lines) · **Re-implemented:** `src/CMilConnection.h/.cpp` (layer 4)

## Purpose
The client end of a connection; `HMIL_CONNECTION__` in the exports. It owns the channel table and the transport, runs the
handshake, receives the server's packets (`PostMessageToClient`, the transport's sink) and sends the channels' batches
(`SubmitBatch`, the channels' batch device).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | IMilNotificationTransport | QI, AddRef, Release, PostMessageToClient, GetMarshalType |
| +0x08 | vptr | IMilBatchDevice | AddRef, Release, SubmitBatch (adjustor thunks 0x7FF4E1419C4, 0x7FF4E1419A4) |
| +0x10 | CMILCOMBase | | refcount at +0x18 (thunks 0x7FF4E141998, 0x7FF4E1419D4, 0x7FF4E1419B4, deleting destructor 0x7FF4E11A634) |
| +0x20 | CMilClientChannelTable | `m_channelTable` | |
| +0x78 | IMilCommandTransport * | `m_pTransport` | a reference |
| +0x80 | HANDLE | `m_hVersionEvent` | manual reset, only during the handshake |
| +0x88 | bool | `m_fVersionSupported` | |
| +0x90 | CCriticalSection | `m_lock` | flag at +0xB8 |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E100B7C | `CMilConnection(transport)` | AddRefs the transport |
| 0x7FF4E11A680 | `~CMilConnection()` | `transport->Close()`, `Release()`; closes the version event; deletes the lock |
| 0x7FF4E1419F0 / 0x7FF4E0FE8A0 / 0x7FF4E118A70 | `QueryInterface` / `AddRef` / `Release` | `CMILCOMBase`'s |
| 0x7FF4E141820 | `HrFindInterface` | `IID_IMilNotificationTransport` {8053A165-BBE6-4F12-A95B-D64D90786698}: the primary; else `E_NOINTERFACE` |
| 0x7FF4E1005C4 | `InitializeClientTransport(params)` | the handshake, below |
| 0x7FF4E0D7218 | `GetMarshalType(&type)` | the transport's |
| 0x7FF4E0E06E0 | `GetSyncFlushTimeout()` | 20,000 ms for marshal types >= 3, else `INFINITE` |
| 0x7FF4E0D9E04 | `SubmitBatch(&batch)` | marshal type > 2: `PackBatch` (581), `PostPacket` (594; `E_NOTIMPL` counts as sent), frees the batch and the packet. Otherwise a 24-byte type-8 packet `{8, 24, channelId, 0, CMilCommandBatch *}` (625): the server takes the batch object. Either way `*batch = NULL` on success |
| 0x7FF4E0E0380 | `PostMessageToClient(packet)` | the router, below |
| 0x7FF4E0E0514 | `HandleRenderThreadFailures(ch, msg)` | a failed SyncFlushReply or PartitionIsZombie: the HRESULT goes to the channel's `m_hrSync` (traced, line 981, for marshal types >= 3) |
| 0x7FF4E0FEBD0 | `CreateChannel(parentId, &ch)` | under the lock: `GetNewChannelEntry` (388), `CreateChannelHelper` (390) |
| 0x7FF4E0FEC70 | `CreateChannelHelper(id, parentId, entry, &ch)` | `PackChannelCreate(id, parentId)` posted (288; `E_NOTIMPL` counts), `CMilChannel::Create` (299), the entry keeps a reference. On failure after the post: `PackChannelDestroy` until it is sent (322); the id is freed |
| 0x7FF4E118B94 | `DestroyChannel(id)` | under the lock: the entry's channel released, the id freed, `PackChannelDestroy` posted (426, 452) |
| 0x7FF4E10BE84 | `SynchronizeChannel(id, fWait)` | copies the entry under the lock (483); `SYNCFLUSH {1}` (500) and `Commit` (506); a disconnected transport returns at once (`UCEERR_TRANSPORTUNAVAILABLE` with `fWait`, 548); else waits on the entry's sync event for `GetSyncFlushTimeout`: `WAIT_FAILED` (518), `WAIT_ABANDONED` `UCEERR_CHANNELSYNCABANDONED` (527), `WAIT_TIMEOUT` `UCEERR_CHANNELSYNCTIMEDOUT` (532), other `E_UNEXPECTED` (537) |
| 0x7FF4E0FFBB8 | `HandleSFMEventOnPartition(id, fSet)` | posts `{12, 16, id, fSet}` (361) |
| 0x7FF4E100C54 | `OnVersionReplyNotification(msg, data, cb)` | `CheckVersionReply` (920), stores the result, sets the version event (retried until it succeeds, 933) |
| 0x7FF4E141870 | `OnConnectionLostNotification()` | every channel gets the connection-lost flag (0x08) and its sync event set (865); a pending handshake is woken with "not supported" (880) |

**Handshake** (`InitializeClientTransport`; failures go through `MilInstrumentationCheckHR(STACKCAPTURE, {UCEERR_UNSUPPORTEDTRANSPORTVERSION}, ...)`
(list 0x7FF4E182184), so a refused version is not traced): the lock (144), the channel table (146), the version event (159),
`transport->Open(this)` (165), the hello `{3, 16, params->generation, (params->fIsDwm != 0) | (params->fIsHost ? 2 : 0)}` (167; all
zero without parameters), `PackVersionRequest` (175), the wait (`GetSyncFlushTimeout`; only `WAIT_FAILED` is an error, 189); not
supported: `UCEERR_UNSUPPORTEDTRANSPORTVERSION` (221); `PackVersionAnnouncement` (213). The event is closed in every case.

**Router** (`PostMessageToClient`, under the lock; `ParseNotificationPacket` 674):
- type 9 (control): class 0 or 11 `OnConnectionLostNotification` (682); 3 `OnVersionReplyNotification` (686); else
  `UCEERR_MALFORMEDPACKET` (691).
- type 10: the channel by id (an unknown id is traced, 721, and dropped). `HandleRenderThreadFailures`, then by class:
  SyncFlushReply sets the sync event (738); DataReply moves inline data to a heap copy (`HrAlloc`, 792) and, like CaptureBitsReply and
  SyncReply, is copied to the channel's `m_syncReply`; every other class is queued (`PostMessageToChannel`, 813).
- type 11 (broadcast): queued on every channel with the broadcast flag (failures traced, 710; the first one returned).

## Tests
`Diff_ClientPackets` (the original's connection and ours over a recording transport, marshal types 2 and 4: identical packets and
results), `ServerEndToEnd_*`.

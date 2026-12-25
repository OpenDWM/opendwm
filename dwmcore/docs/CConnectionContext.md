# CConnectionContext

**Bases:** `IMilNotificationTransport` (primary, vtable 0x7FF4E1764E8, which adds `RemoveChannelFromTable` at `+0x28`),
`CMILCOMBase` (`+0x08`, 0x7FF4E17FB18; deleting destructor thunk 0x7FF4E119844) · **Size:** 0xB8 bytes (184; AllocClear in
`CMilServerConnectionManager::OpenConnection`) · **Source:** `export/classes/CConnectionContext.c` (22 functions, 1,145 lines) ·
**Re-implemented:** `src/CConnectionContext.h/.cpp` (layer 4)

## Purpose
The server end of one client connection. Its transport hands it the client's packets (`SendPacketToConnection`); it owns the
connection's server channels and their compositions, and sends notifications back through the client's notification transport
(`PostMessageToClient`, which is also the transport of its server channels).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | IMilNotificationTransport | |
| +0x08 | CMILCOMBase | | refcount at +0x10; the constructor takes the creator's reference |
| +0x18 | UINT | `m_cChannels` | |
| +0x20 | CMilCommandBatch * | `m_pRecorder` | `CloseChannelForced`'s batch (`EnsureRecorder`) |
| +0x28 | HANDLE | `m_hFlushEvent` | auto-reset, `EnsureRecorder` |
| +0x30 | CMilServerChannelTable | `m_channelTable` | |
| +0x50 | CWindowManager * | `m_pWindowManager` | of the connection's generation (hello packet), a reference |
| +0x58 | IMilNotificationTransport * | `m_pTransport` | the client's sink (a reference; `Close` drops it) |
| +0x60 | CCriticalSection | `m_lock` | the sending side; flag at +0x88 |
| +0x90 | BOOL | `m_fConnected` | `Initialize` / `Close` |
| +0x98 | IMilRedirectedGDISurfaceManager * | `m_pSurfaceManager` | a reference |
| +0xA0 | CMilServerConnectionManager * | `m_pManager` | a reference (its count at +0x38) |
| +0xA8 | MilMarshalType | `m_marshalType` | from the transport: 1 same thread, 2 cross thread, 4 remote |
| +0xAC | DWORD | `m_generation` | hello |
| +0xB0 | BOOL | `m_fIsDwm` | hello flag 1 |
| +0xB4 | BOOL | `m_fIsHost` | hello flag 2 |

(First-pass doc: +0x80 window manager and "protocol version" at +0xA8 were wrong.)

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E100D14 | `CConnectionContext(marshal, transport, surfaceManager, manager)` | AddRefs all three, takes the first reference |
| 0x7FF4E100B60 | `Initialize()` | connected, `m_lock.Init()` |
| 0x7FF4E119890 | `~CConnectionContext()` | removes itself from the manager's list (inlined), releases the window manager, surface manager and manager, closes the flush event, deletes the lock |
| 0x7FF4E146938 | `HrFindInterface` | folded with `CMILGroupNotificationTransport`'s |
| 0x7FF4E0DA200 | `SendPacketToConnection(packet, data, cbData)` | `data` and `cbData` both or neither (487). By type: 1 `OnVersionRequest` (494); 2 `OnVersionAnnouncement` (499); 3 hello: flag 2 makes it the host (`SetHostConnection`), `GetWindowManagerForGeneration(generation)` (521), stores the generation and flag 1; 4 `ShutDownAllChannels` (571) **and then `UCEERR_MALFORMEDPACKET` (575) in every case**; 5 `OpenChannel(id, parentId)` (558); 6 `CloseChannel` (565); 7 `SendDataToChannel` (529); 8 refused above marshal type 2 (538), else `SendBatchToChannel(id, *(batch **)data)` (541); 12 `HandleSFMEvent(id, fSet)` (549); others `UCEERR_MALFORMEDPACKET` (575) |
| 0x7FF4E0DA2B0 | `SendBatchToChannel(id, batch)` | the channel (646), `SubmitBatch` (653); frees what is left of the batch |
| 0x7FF4E141F50 | `SendDataToChannel(id, data, cb)` | the channel (604); with data: `AllocBatch(0)` (608), `AddBlockData` (609, the items unchanged), `SubmitBatch` (616) |
| 0x7FF4E0DA310 | `GetServerChannel(id, &ch)` | the table's (965); no reference |
| 0x7FF4E0E0558 | `PostMessageToClient(packet)` | parse (1058). Marshal type 4: a CaptureBitsReply gets its section's bytes inline (map 1107, `VirtualQuery` 1117, size 1122; the section handle is closed) and a DataReply its buffer (1232), in a new packet with the same channel id. Then, under the lock and when connected, `m_pTransport->PostMessageToClient` (1272) |
| 0x7FF4E14217C | `GetMarshalType(&type)` | the client sink's |
| 0x7FF4E142150 | `GetWindowManager()` | AddRef'd |
| 0x7FF4E0FE45C | `GetOwningComposition(parentId, surfaceManager, &comp)` | not the host: the host connection's window manager (AddRef'd, released at the end). `parentId == 0`: a new composition with `(marshal, surfaceManager, m_pWindowManager, hostWindowManager)`: `CSameThreadComposition` for marshal type 1 (926), else `CCrossThreadComposition` (940). Otherwise the parent channel's composition (904), AddRef'd |
| 0x7FF4E0FF170 | `OpenChannel(id, parentId)` | an attach batch (kind 2, AllocClear 96, 342); `GetOwningComposition` (350); `CMilServerChannel::Create(this, composition's batch device, id)` (357); `AssignChannelInTable` (364); the batch names the channel and goes to the composition (379). A failed submit is followed by a detach batch (388, 395); the table entry stays |
| 0x7FF4E0FF2D4 | `AssignChannelInTable(id, parentId, ch, comp)` | the client's id (162), the entry (167): composition and channel AddRef'd, parent id; count++. Failure after the assign frees the entry |
| 0x7FF4E118EA8 | `CloseChannel(id)` | a detach batch (kind 3, 424) with the id to the channel's composition (the channel 435; the submit result is ignored), then `RemoveChannelFromTable` (virtual, 461) |
| 0x7FF4E118D9C | `RemoveChannelFromTable(id)` | the entry (204): releases the composition and the channel, frees the id, count-- |
| 0x7FF4E14200C | `CloseChannelForced(id, fLast)` | the entry (677), `EnsureRecorder` (679), items `{DESTROYRESOURCESONCHANNEL, id}` and `{SYNCFLUSH}` (692..698), the channel's server-side flush event set, the recorder submitted through the channel (702), then waits for the event (the flush's `SignalFinishedFlush`). `fLast` is ignored in the binary |
| 0x7FF4E11A8C0 | `ShutDownAllChannels()` | for each used id: the DWM's connection first turns surface notifications off (`HandleSFMEvent(id, 0)`, once); the entry (841); `CloseChannelForced`, then `CloseChannel` (858) |
| 0x7FF4E0FFC50 | `HandleSFMEvent(id, fSet)` | a batch (289) of kind 4 (`fSet`) or 5, no channel, to `GetOwningComposition(id)` (295, 309). See dwmcore.md §16.14 |
| 0x7FF4E100FEC | `OnVersionRequest()` | under the lock, when connected: `PostVersionReplyNotification(m_pTransport, true)` (242) |
| 0x7FF4E101120 | `OnVersionAnnouncement(version)` | `UCEERR_UNSUPPORTEDTRANSPORTVERSION` unless `MIL_SDK_VERSION` (no trace) |
| 0x7FF4E141EB0 | `EnsureRecorder()` | the flush event (107) and `AllocBatch(0x1000)` (112) |
| 0x7FF4E11A5E0 | `Close()` | under the lock: not connected, the client's sink released |

## Tests
`ServerEndToEnd_CrossThread` / `_Remote` / `_HostEvent` (our client over this server).

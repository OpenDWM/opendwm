# CMilServerChannel

**Bases:** `IMilServerChannel` = `IMilChannelNotification` (primary, vtable 0x7FF4E17E6D8) + `IMilBatchDevice` (`+0x08`,
0x7FF4E17E708), `CMILRefCountBase` (`+0x10`, 0x7FF4E17FA30: adjustor thunks 0x7FF4E15CFD0 / 0x7FF4E144CB4 and deleting destructor
0x7FF4E1188FC) · **Size:** 0x48 bytes (72; AllocClear in `Create`) · **Source:** `export/classes/CMilServerChannel.c` (12 functions,
270 lines) · **Re-implemented:** `src/CMilServerChannel.h/.cpp` (layer 4)

## Purpose
The server end of one channel: forwards the channel's batches to its composition, owns the channel's `CMilSlaveHandleTable`, and
sends the channel's notifications to the client. `IMilServerChannel *` (the primary) is what batches and compositions hold; references
go through the `IMilBatchDevice` view.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | IMilChannelNotification | `PostMessageToChannel`, `SignalFinishedFlush`, `GetChannelTable`, `GetComposition`, `SetServerSideFlushEvent`, `GetMarshalType` |
| +0x08 | vptr | IMilBatchDevice | `AddRef`, `Release`, `SubmitBatch` |
| +0x10 | CMILRefCountBase | | refcount at +0x18, 1 after the constructor |
| +0x20 | UINT | `m_channelId` | |
| +0x28 | IMilBatchDevice * | `m_pBatchDevice` | the composition's view (`CComposition +0x30`); not a reference |
| +0x30 | CMilSlaveHandleTable * | `m_pTable` | a reference |
| +0x38 | IMilNotificationTransport * | `m_pTransport` | the `CConnectionContext` (a reference) |
| +0x40 | HANDLE | `m_hFlushEvent` | set by `SetServerSideFlushEvent` (`CConnectionContext::CloseChannelForced`), signalled and cleared by the next flush |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FEA64 | `CMilServerChannel(transport, batchDevice, id)` | AddRefs the transport |
| 0x7FF4E0FF3BC | `Create(transport, batchDevice, id, &ch)` | AllocClear 72 (50); the table (`Alloc` 72, AddRef'd; 55). See dwmcore.md §16.13 |
| 0x7FF4E118950 | `~CMilServerChannel()` | releases the table and the transport |
| 0x7FF4E0D9D7C / 0x7FF4E0D9CA4 | `AddRef` / `Release` | `CMILRefCountBase`'s |
| 0x7FF4E0DA7B0 | `SubmitBatch(&batch)` | the batch names this channel (`SetChannelPtr`), then the composition's `SubmitBatch` |
| 0x7FF4E0DA948 | `GetChannelTable()` | |
| 0x7FF4E118B00 | `GetComposition()` | the batch device's composition (`device - 0x30`), NULL for none |
| 0x7FF4E144C80 | `SetServerSideFlushEvent(h)` | |
| 0x7FF4E144C8C | `GetMarshalType()` | the transport's |
| 0x7FF4E0E0630 | `PostMessageToChannel(msg)` | a type-10 packet with the channel id: DataReply (253) and SyncReply (277) carry `cbData` bytes from `msg.pvData` after the message, whose `pvData` points at them; other classes the 60-byte message (303); `m_pTransport->PostMessageToClient` (312). OpenDWM: an `ExpressionStateChange` (0x4F02) is dropped, `S_OK`: it points at its value, which only the DComp decoder's channels send on (D7e4) |
| 0x7FF4E10C0AC | `SignalFinishedFlush(hr)` | with a server-side flush event: `SetEvent` (137) and clear it. Else a SyncFlushReply `{type 1, hr}` through `PostMessageToChannel` (151) |

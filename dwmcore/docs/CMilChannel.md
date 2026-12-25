# CMilChannel

**Base:** `CMILRefCountBase` (vtable 0x7FF4E175FD0: AddRef, Release, scalar deleting destructor) · **Size:** 0x120 bytes (288;
AllocClear in `Create`) · **Source:** `export/classes/CMilChannel.c` (27 functions, 843 lines) · **Re-implemented:**
`src/CMilChannel.h/.cpp` (layer 4)

## Purpose
The client (sending) end of one channel; `MIL_CHANNEL__` in the exports. It records commands into a batch (the recorder), owns the
client handle table, queues the server's notifications, and runs sync flushes and sync commands through its connection. The send path
is serialized by the send lock (`+0xD8`), held from `BeginCommand` to `EndCommand`; the message queue and the notification window by
the message lock (`+0x60`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | LONG | refcount | 1 after the constructor |
| +0x10 | UINT | `m_hPendingRelease` | head of the handles to free at the next commit (`CMilMasterHandleTable`) |
| +0x18 | CMilMasterHandleTable | `m_handleTable` | |
| +0x38 | CMilConnection * | `m_pConnection` | a reference (released by the destructor). `FlushCommands` submits through its `IMilBatchDevice` view; `MilChannel_GetMarshalType` asks it |
| +0x40 | UINT | `m_channelId` | |
| +0x48 | LIST_ENTRY | `m_messages` | 80-byte nodes `{LIST_ENTRY; MIL_MESSAGE @+0x10}` |
| +0x58 | HANDLE | `m_hMessageEvent` | auto-reset; set when the message list stops being empty (the original: with every message) |
| +0x60 | CCriticalSection | `m_messageLock` | flag at `+0x88` |
| +0x90 | MIL_MESSAGE | `m_syncReply` | the last SyncReply / DataReply / CaptureBitsReply (`CMilConnection::PostMessageToClient` copies it) |
| +0xD0 | CMilCommandBatch * | `m_pRecorder` | created on demand (`AllocBatch(0x1000)`), taken by the connection at each commit |
| +0xD8 | CCriticalSection | `m_sendLock` | flag at `+0x100` |
| +0x108 | HWND | `m_hwndNotify` | `SetNotificationWindow` |
| +0x110 | UINT | `m_notifyMessage` | posted to the window when the queue stops being empty |
| +0x114 | BYTE | `m_flags` | 0x01 in `SyncFlush`; 0x02 command open; 0x04 receives broadcasts (`MilChannel_SetReceiveBroadcastMessages`); 0x08 connection lost (`CMilConnection::OnConnectionLostNotification`) |
| +0x118 | HRESULT | `m_hrSync` | a failure the server reported (`CMilConnection::HandleRenderThreadFailures`), returned by every later `SyncFlush` |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FED50 | `Create(conn, id, &ch)` | AllocClear 288 (903), constructor, `Initialize` (912); `*ch` gets a reference, the constructor's is dropped |
| 0x7FF4E0FEE50 | `CMilChannel(conn, id)` | lock flags 0, connection (AddRef), id, empty queue, refcount 1 |
| 0x7FF4E0FEDDC | `Initialize()` | message lock (85), message event (86), send lock (87) |
| 0x7FF4E118CE0 | `~CMilChannel()` | releases the connection, closes the event, frees the queue and the recorder, deletes the locks |
| 0x7FF4E0D6F84 | `FlushCommands()` | with a recorder: its channel id, then `conn->SubmitBatch(&m_pRecorder)` (786), which takes it |
| 0x7FF4E0D6FB0 | `Commit()` | under the send lock: a command open is `UCEERR_MISSINGENDCOMMAND` (688); `FlushCommands` (691), then `FlushChannelHandles(m_hPendingRelease)` and the list is emptied |
| 0x7FF4E0D710C | `WaitForNextMessage(n, handles, fAll, timeout, &result)` | `n > 63`: `E_INVALIDARG` (1235); `Commit` (1238); a queued message returns at once with `*result = n`; else resets the event, if it was set since the last wait (`m_fMessageEventSet`, +0x115), and waits on the handles plus the event (last); `WAIT_FAILED` maps `GetLastError` (1278) |
| 0x7FF4E0D9F30 | `SendCommand(cmd, cb)` | `BeginCommand(cmd, cb, 0)` (299), `EndCommand` (300) |
| 0x7FF4E0D9FD0 | `BeginCommand(cmd, cb, cbExtra)` | a command open: `UCEERR_MISSINGENDCOMMAND` (408). Takes the send lock. `cb < 4`: `UCEERR_MALFORMEDPACKET` (420). A `BITMAP_SECTION` (17): `SendHandleRecord(cmd, cmd + 0x20, cb, cbExtra)` (432). Otherwise `EnsureSize(cb + cbExtra)` (overflow 445, 447), `BeginItem` (453), `AddItemData(cmd, cb)` (455; on failure `EndItem`, 462). Sets the open flag; on failure leaves the lock. See dwmcore.md §16.11 |
| 0x7FF4E0DBFAC | `AppendCommandData(p, cb)` | no command open: `UCEERR_MISSINGBEGINCOMMAND` (508); `AddItemData` (511) |
| 0x7FF4E0D9F74 | `EndCommand()` | no command open: `UCEERR_MISSINGBEGINCOMMAND` (539); `EndItem`, clears the flag, leaves the send lock |
| 0x7FF4E0D9F10 / 0x7FF4E0D9FBC / 0x7FF4E0DA09C | `BeginItem` / `EndItem` / `AddItemData` | the recorder's |
| 0x7FF4E0DA0B0 | `EnsureSize(cb)` | `EnsureRecorder` (724), `EnsureItem(cb)` (732) |
| 0x7FF4E0DA104 | `EnsureRecorder()` | `AllocBatch(0x1000)` when there is none (755) |
| 0x7FF4E141A00 | `SendHandleRecord(cmd, &hSection, cb, cbExtra)` | duplicates the section handle (a value above 32 bits counts as -1) into the same process (`DuplicateHandle`, `DUPLICATE_SAME_ACCESS`, 345), `EnsureSize` (352), writes the duplicate into the command, opens the item (364) and copies the command (365), then puts the caller's handle back: the record owns the duplicate. The item stays open for `EndCommand` |
| 0x7FF4E0DAFA4 | `ReleaseOnChannel(h, &fDeleted)` | under the send lock; command open: 267; the table's (270) |
| 0x7FF4E0DB100 | `CreateOrAddRefOnChannel(type, &h)` | the same (153, 162) |
| 0x7FF4E0E17E0 | `DuplicateHandle(h, target, &hDup)` | the same (212); channels of different connections: `E_INVALIDARG` (222); the table's (234) |
| 0x7FF4E0E34F0 | `PostMessageToChannel(msg)` | an 80-byte node (`HrAlloc`, 1045) with the 60-byte message, appended under the message lock; posts `m_notifyMessage` to the window and sets the event when the queue was empty |
| 0x7FF4E0E3670 | `PeekNextMessage(msg, cb, &fGot)` | under the message lock: the oldest node's message (`min(cb, 60)` bytes) and frees it, or zeroes `min(cb, 60)` bytes; always `S_OK` |
| 0x7FF4E10BE10 | `SyncFlush(fWait)` | flag 0x01; `conn->SynchronizeChannel(id, fWait)` (991); then `m_hrSync` (1002); `fWait` with the connection lost: `UCEERR_TRANSPORTDISCONNECTED` (1012) |
| 0x7FF4E10C5D0 | `SendSyncCommand(cmd, cb, reply, cbReply)` | clears `m_syncReply`, `SendCommand` (590), `SyncFlush(true)` (598), copies `min(cbReply, 60)` bytes of `m_syncReply` |
| 0x7FF4E141B4C | `FreeSyncCommandReplay(msg, cb)` | a successful DataReply / SyncReply with data that is not inline (`!= msg + 60`): `GpFree` |
| 0x7FF4E141B88 | `SetNotificationWindow(hwnd, message)` | under the message lock |
| 0x7FF4E118B4C | `Destroy()` | `SyncFlush(false)`, `conn->DestroyChannel(id)` (953), `Release` |

## Tests
`Diff_ClientPackets` (the original's channel and ours behind the same export calls), `ServerEndToEnd_*`.

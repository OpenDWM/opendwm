# CMilMasterHandleTable

**Base:** `HANDLE_TABLE` (12-byte entries; no vtable of its own) · **Embedded in:** `CMilChannel` at `+0x18` · **Size:** 0x20 bytes ·
**Source:** `export/classes/CMilMasterHandleTable.c` (6 functions, 240 lines) · **Re-implemented:** `src/CMilMasterHandleTable.h/.cpp`
(layer 4)

## Purpose
The client handle table of one channel: allocates the resource handles, counts the client's references, and sends the create,
delete and duplicate commands. The handles are the server's handles too (`CMilSlaveHandleTable::AllocateEntryAtHandle`). All master
tables share `g_csCompositionEngine`.

## Entry (`HANDLE_ENTRY`, 12 bytes)
`{DWORD type; UINT cRef; UINT hNextPending}`. `hNextPending` links the channel's list of handles to free at the next commit; its head
is the DWORD at `CMilChannel +0x10` (nothing else uses that field).

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FEEC4 | `CMilMasterHandleTable()` | `HANDLE_TABLE(12)` |
| 0x7FF4E0D9CE0 | `GetEntry(h)` | the entry when `ValidEntry(h)`, else NULL |
| 0x7FF4E0D7028 | `FlushChannelHandles(hPending)` | under the lock: frees every handle of the pending list (the server was told in the batch just committed) |
| 0x7FF4E0DB024 | `ReleaseOnChannel(ch, h, &fDeleted)` | under the lock, `*fDeleted = 0`. A missing entry or a zero count: `MilUnexpectedError(E_UNEXPECTED, "ReleaseOnChannel was called on a resource that is not anymore on this channel")`, `E_UNEXPECTED` (290). The last reference sends `CHANNEL_DELETERESOURCE {11, h, type}` (308), queues the handle on the channel's pending list and sets `*fDeleted = 1`; then `cRef--` |
| 0x7FF4E0DB180 | `CreateOrAddRefOnChannel(ch, type, &h)` | under the lock. `*h != 0`: one more reference (`E_HANDLE` at 140 for a stale handle). Else `GetNewEntry(type)` (87) and `CHANNEL_CREATERESOURCE {10, h, type}` (113, the entry is freed on failure); `cRef = 1` |
| 0x7FF4E0E1884 | `DuplicateHandle(ch, h, target, &hDup)` | under the lock: a new entry of the same type in the target channel's table (184, 193, 202) and `CHANNEL_DUPLICATEHANDLE {12, h, targetId, hDup}` on this channel (223); `cRef = 1` |

The commands go through `CMilChannel::SendCommand`, so they are recorded in order with the other commands.

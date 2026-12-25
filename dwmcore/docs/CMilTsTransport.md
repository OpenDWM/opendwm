# CMilTsTransport

**Removed from OpenDWM's dwmcore** (`../../docs/rdp-plan.md` D8, 2026-11-28): a remote session is composed by the
session's own DWM and goes out through rdsdwmdr (`CDWMOffScreenSwapChain.md`), on Windows 7 as on 10240. This file
describes Windows 7's class; `CConnectionHelpers::CreatePacketTransport` names its functions where they were.

**Implements:** `IMilCommandTransport` (vtable 0x7FF4E1822C0) · **Size:** 0x78 bytes (120; AllocClear in `CreatePacketTransport`) ·
**Source:** `export/classes/CMilTsTransport.c` (21 functions, 1,190 lines) · **Re-implemented:** `src/CMilTsTransport.h/.cpp`
(layer 4; not testable on the host: it needs a remote session)

## Purpose
The client transport of a remote session's DWM (`MIL_TRANSPORT_PARAMETERS.type == 2`): packets go over the dynamic WTS virtual channel
`dwmprox`, and a back-channel thread reads the server's packets. Marshal type 4 (`Remote`): batches are packed (type 7), and the
replies that refer to server memory arrive inline (`CConnectionContext::PostMessageToClient` makes them self-contained) and are turned
back into their local form here before the client sees them.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | | | not used |
| +0x10 | IMilNotificationTransport * | `m_pNotify` | the client (not a reference), from `Open` |
| +0x18 | PFN | `CancelIoEx` | from KERNEL32 |
| +0x20 | HMODULE | WTSAPI32 | `LoadLibraryW`, never freed |
| +0x28 | HANDLE | channel | `WTSVirtualChannelOpenEx(WTS_CURRENT_SESSION, "dwmprox", 5)` (dynamic, high priority) |
| +0x30 | HANDLE | channel file | `WTSVirtualChannelQuery(WTSVirtualFileHandle)` |
| +0x38 | | | not used |
| +0x40 / +0x48 / +0x50 | PFN | `WTSVirtualChannelOpenEx` / `Query` / `Close` | |
| +0x58 | bool | shutdown | |
| +0x59 | bool | connected | |
| +0x60 | HANDLE | shutdown event | manual reset |
| +0x68 | HANDLE | back-channel thread | |
| +0x70 | LONG | refcount | 1 |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E142190 / 0x7FF4E1421EC | constructor / destructor | refcount 1 / closes the shutdown event |
| 0x7FF4E142220 | `CreatePacketTransport(&t)` | AllocClear 120 (57) |
| 0x7FF4E142660 | `Open(sink)` | shutdown event (358); `CancelIoEx` (366; missing: `UCEERR_TRANSPORTUNAVAILABLE`, 375); WTSAPI32 and its three functions (382; missing: 406); open the channel (425, `UCEERR_TRANSPORTUNAVAILABLE`); query its file handle (430, the buffer `LocalFree`d); the thread (445); connected, sink stored. Any failure: `ShutdownHelper` |
| 0x7FF4E142888 | `Close()` | not connected, `ShutdownHelper` |
| 0x7FF4E1424A8 | `ShutdownHelper()` | with a thread: shutdown flag and event, `CancelIoEx(file, NULL)`, waits for the thread, closes it and the event. Closes the channel |
| 0x7FF4E142898 / 0x7FF4E1428A4 | `IsTransportConnected` / `GetMarshalType` | connected / 4 |
| 0x7FF4E1425BC | `PostPacket(packet)` | always `S_OK`: smaller than 16 bytes (traced `UCEERR_MALFORMEDPACKET`, 316) or a failed write (325) marks the transport disconnected |
| 0x7FF4E142280 | `ThreadMain(this)` | `BackChannelThread` |
| 0x7FF4E142298 | `BackChannelThread()` | until shutdown: a 16-byte message (the header, 105), a buffer of `max(16, size)` (`HrAlloc`, 120), then for larger packets a second message with the whole packet (124; its size must match, 128). Parse (154). Type-10 CaptureBitsReply / DataReply / SyncReply: `TranslateReplyAndPostMessageToClient` (169); others to the sink (175 / 181). A bad packet is answered with a class-0 control notification (193 when that fails, which ends the loop). At the end: disconnected and a ConnectionLost control notification (205) |
| 0x7FF4E142530 | `ReadPacketFromChannel(p, cb, timeout)` | `DynVirtualChanRead` (`GetLastError` mapped, 290); the timeout is ignored |
| 0x7FF4E1432E4 | `DynVirtualChanRead(p, cb, &cbRead, timeout)` | one channel message: overlapped reads of 0x740-byte chunks (`LocalAlloc`), each `{UINT length; UINT flags (1 first, 2 last)}` + data; waits on the read and the shutdown event (then `CancelIo`, `ERROR_IO_INCOMPLETE`); errors `ERROR_INVALID_DATA` (short chunk, a second first chunk), `ERROR_INSUFFICIENT_BUFFER` (too long); `OVERLAPPED.Offset` advances by each chunk |
| 0x7FF4E1434D8 | `DynVirtualChanWrite(p, cb, &cbWritten)` | overlapped `WriteFile`, waiting on `ERROR_IO_PENDING` |
| 0x7FF4E14317C | `TranslateReplyAndPostMessageToClient(packet, msg, data, cb)` | by class: CaptureBitsReply (964), SyncReply (976), DataReply (988); the translated packet keeps the channel id and goes to the sink (1002) |
| 0x7FF4E1428B0 | `TranslateCaptureReply` | packet size must be `cbSection + 76` (566, 570); the HRESULT; with data: a pagefile section of `cbSection` (599) mapped (606) and filled; the reply carries the section, its size and `uParam` |
| 0x7FF4E142AA4 | `TranslateMetaRTCaptureReply` | a SyncReply whose data is a 208-byte header `{cImages, DXGI_FORMAT, width, height, ...}` and a PNG (sizes 716, 720, 735). A section of `RequiredBufferSize(format, stride, width, height) * cImages + 208` (741..763) gets the header and the PNG decoded by WIC to 32bpp ARGB (factory 770, stream 771/772, PNG decoder 774/775, frame 776, converter 778/785, `CreateBitmapFromSource` 789, `Lock {0, 0, cImages * width, height}` 796/798); the reply's `pvData` is the section, `cbData` its size. See dwmcore.md §16.15 |
| 0x7FF4E14303C | `TranslateVariablePayloadReply` | a DataReply's inline data to a heap copy the client frees (`FreeSyncCommandReplay`); size checks 891, 895, 908 |
| 0x7FF4E143260 | `PostSimpleTransportNotificationToClient(class)` | a control notification without data (1037, 1039) |
| 0x7FF4E1435DC / 0x7FF4E1435AC | `AddRef` / `Release` | |

# dwmcore.dll: architecture

Cross-class reference for `dwmcore.dll` 6.1.7601.18917 (Windows 7 SP1 GDR, x64, image base `0x7FF4E0B0000`). Class
details are in `docs/<Class>.md`, free functions and globals in `Globals.md`. Addresses are dwmcore IDA addresses
unless a module is named. Facts read from code are unmarked; `(guess)` marks inferences.

First-pass status (2026-10-17): every class of the binary has a doc, written by eight analysis passes, one per
subsystem. Depth varies. §17 lists the regions that were only summarised; read those in full (asm included) before
implementing them.

## Contents
1. Position in the DWM
2. Startup and shutdown
3. Runtime foundation: heap, refcounting, locks, containers
4. Connections, channels and transports (client and server sides)
5. The command protocol (batches, opcode table)
6. Handles and the slave resource graph
7. Visual tree and render data
8. Redirected windows: window nodes, sprites, surfaces (contract with dwmredir)
9. Threads, partitions and the frame loop
10. The render pass
11. Render targets, displays and presentation
12. The D3D device layer and HW pipeline
13. Imaging, colour sources, brushes, glyphs
14. Geometry and scan conversion
15. Error codes
16. Known bugs and oddities in the original
17. Coverage
18. Corrections to the udwm docs
19. First-pass cross-class notes

---

## 1. Position in the DWM

```
dwm.exe ──► uDWM.dll ──(MilChannel_* / MilResource_*: command batches)──► dwmcore.dll ──► D3D10.1 / DXGI ──► display
                                                                              ▲
dwmredir.dll ──(MilTransport_*, MilConnection_*, MilCompositionEngine_*)──────┘  (redirected window surfaces,
win32k / dxgkrnl ◄── SfmDx*, DwmHLSurf*, DwmGetNotificationTokens ──────────────   present-history tokens)
```

- dwmcore is WPF's milcore, adapted to the DWM: the client side (`CMilChannel`, `CMilConnection`, master handle table)
  and the server side (compositions, slave resources, renderer) live in the same DLL.
- **udwm** builds the scene: it creates resources and visuals on a channel and sends commands. It imports the 13
  channel/resource exports and, from build 15063, attaches its extended frames' hit test to the Master Input Thread
  (`MilInput_*`, §9; `../udwm/src/import/dwmcore.def`).
- **dwmredir** owns the transport and the composition engine's lifetime (`MilTransport_*`,
  `MilCompositionEngine_InitializePartitionManager`, `MilCoreClientIsDwm`, SFM events). It tells dwmcore about
  redirected GDI and DX surfaces.
- **dwm.exe** uses a few exports at startup.
- The server side renders on its own partition thread (§9). Everything in §6–§14 runs on that thread.

## 2. Startup and shutdown

Details: `Globals.md` §1 (entry and heap), §2 (exports).
- Entry `_DllMainStartup`: process heap first (`WPF::g_pProcessHeap` over `GetProcessHeap()`), then the CRT, then
  `DllMain`.
- `DllMain(PROCESS_ATTACH)`: initializes `g_csCompositionEngine`, then `Startup` (registry settings, the D3D module loader,
  `CDisplayManager`, DPI, loading the precompiled shader blobs from RCDATA), then `HwStartup` (`CD3DDeviceManager::Create`),
  then ETW registration. Detach reverses this.
- Shader blobs: 46 vertex shaders (resource ids `0x3E8..0x415`) and 282 pixel shaders (`0x7D0..0x8E9`) are loaded into
  `g_rgVertexShaders` / `g_rgPixelShaders`. Each entry is 16 bytes: `{WORD cDwords; pad; const DWORD *pBytecode}`
  (`CHwSurfaceRenderTargetSharedData::Load*ShaderFromPrecompiledEntry` create the shaders with byte size
  `4 * cDwords`). Our DLL must ship the same blobs as RCDATA resources (extract them from the original; see Plan.md).
- The partition manager is reference-counted under `g_csCompositionEngine`
  (`MilCompositionEngine_Initialize/DeinitializePartitionManager`). Deinitialize always runs the device-table cleanup,
  even when the count does not reach zero.
- `MILCreateFactory(version)` and the transport handshake both check the MIL SDK version `0x1042EA27`; a mismatch gives
  `WINCODEC_ERR_UNSUPPORTEDVERSION` (`0x88982F0B`).

## 3. Runtime foundation

- **Heap.** All allocations go through `WPF::g_pProcessHeap` (`0x7FF4E189120`), a `ProcessHeapImpl` with vtable `+0x08 Alloc`,
  `+0x10 AllocClear`, `+0x18 Realloc(void**, size)`, `+0x20 Free`, over `g_hProcessHeap`. Helpers: `WPF::HrAlloc`, `HrMalloc`,
  `HrMallocClear`, `GpFree`, `AllocHeap`/`ReallocHeap` (`WPF.md`). Never use `new`/`delete`.
- **Two refcount families** (`CMILRefCountBase.md`, `CMILCOMBase.md`):
  - `CMILRefCountBase`: vtable `AddRef`/`Release`, DWORD count at `+0x08`, no QI. Used by composition objects, pool objects
    and HW colour sources.
  - `CMILCOMBase`: COM refcount at `+0x08` with a `-1` "freed" marker. `InternalQueryInterface` answers `IID_IUnknown` and calls
    the virtual `HrFindInterface` (slot 4). Used by bitmaps, palettes, brushes, `CMILFactory` and every slave resource.
  - `CMILPoolResource`: the last `Release` hands the object to its `IMILPoolManager` instead of deleting it. Brush pools,
    destination-texture pools and `CD3DDeviceLevel1` itself use it.
- **Cacheable resources** (`CMILResourceCache`, `CMILResourceCacheIndexManager`): per-object caches indexed by a
  process-wide index, 31 usable (32-bit bitmap, bit 0 reserved). Each D3D device owns one index (`CMILResourceIndex` at
  device `+0x18`). A bitmap's realizations are stored in its cache slot for that device.
- **Locks.** `CCriticalSection` (`InitializeCriticalSectionAndSpinCount(cs, 0)` plus an "initialized" byte at `cs+0x28`,
  tested before `DeleteCriticalSection`). `CMTALock` locks only on threads that are not in an STA. `g_csCompositionEngine`
  guards the engine globals and master handle tables. `CD3DDeviceLevel1::Enter/Leave` (with `CD3DUseContextGuard`) wraps every
  D3D call.
- **Containers** (group 8 docs): `DynArray`/`DynArrayImpl` (header `data, inlinePtr, inlineCap, capacity, count`; growth by
  `min(max(cap,16), 8092)`), `CPtrArrayBase` (tagged pointer word: one inline element, or a heap block), `CGenericTableMap`
  (callbacks over `RtlGenericTable`), `TMemBlockBase` (4088-byte blocks with a free list), `CBufferDispenser` (bump allocator),
  `CHeap` (binary heap), the MROW buffers (§9).

## 4. Connections, channels and transports

Re-implemented in layer 4 (`docs/Plan.md`); the class docs have the details.

**Client side** (inside dwmcore, used by udwm, dwmredir and dwm.exe through the exports):
- `CMilConnection` (192 bytes, `HMIL_CONNECTION__`) owns the `CMilClientChannelTable` (`+0x20`) and the transport (`+0x78`). Handshake
  (`InitializeClientTransport`): `transport->Open(connection)`, hello `{3, 16, generation, flags}` (flag 1 = the DWM's connection,
  2 = the host; from `MIL_TRANSPORT_PARAMETERS`), version request `{1, 16}`, wait for the reply (20 s for marshal types >= 3, else
  infinite), version announcement `{2, 16, 0x1042EA27}`. It is the transport's sink (`PostMessageToClient` routes the server's
  packets) and the channels' batch device (`SubmitBatch`).
- `CMilChannel` (288 bytes, `MIL_CHANNEL__`): the recorder (`+0xD0`), the master handle table (`+0x18`), the message queue, the sync
  reply slot (`+0x90`), flags `+0x114` (0x01 in a sync flush, 0x02 command open, 0x04 receives broadcasts, 0x08 connection lost) and
  `+0x38` = its `CMilConnection` (a reference).
- `CMilMasterHandleTable`: 12-byte entries `{type, refcount, next pending}`. Handles are per-channel indices, the same on the server;
  0 is never used; a freed handle is not reused at once (the search continues from a hint). The last release sends
  `CHANNEL_DELETERESOURCE` and frees the handle at the next commit.
- Commit: `MilChannel_CommitChannel` → `CMilChannel::Commit` → `FlushCommands` → `CMilConnection::SubmitBatch`: for marshal types
  above 2 the item stream is packed into a type-7 packet (`CTransportCmdPacker::PackBatch`) and the batch freed; in the same process
  a 24-byte type-8 packet carries the `CMilCommandBatch` pointer and the server takes the batch object.

**Transports** (`IMilCommandTransport`: PostPacket, Open, Close, IsTransportConnected, GetMarshalType, AddRef, Release; sinks are
`IMilNotificationTransport`: IUnknown + PostMessageToClient, GetMarshalType), built by `CConnectionHelpers` from the 32-byte
`MIL_TRANSPORT_PARAMETERS` (`CConnectionHelpers.md`):
- `CMilCrossThreadTransport`: same process. `Open` creates the server's `CConnectionContext`; `PostPacket` calls
  `CConnectionContext::SendPacketToConnection` synchronously. Marshal type 1..4 (default 2).
- `CMilTsTransport` (Windows 7's; removed from OpenDWM by `../../docs/rdp-plan.md` D8, `CMilTsTransport.md`): a remote session,
  over the WTS dynamic virtual channel `"dwmprox"`, with a reader thread; marshal type 4. The replies that refer to server memory
  arrived inline and were translated back (a section, a heap buffer, a PNG decoded to ARGB). OpenDWM composes a remote session
  itself (`CDWMOffScreenSwapChain.md`).
- `CMILTransportGroup` (`fGroup`): a primary plus secondary transports (none are ever added), the version handshake across them;
  `CMILGroupNotificationTransport` is each member's sink.

**Packets** (`MilRdpControl`, `src/milcore.h`; `UCE_RDP_HEADER {type; size}` + data; `CTransportCmdPacker.md`):

| Type | Direction | Layout |
|---|---|---|
| 1 | client → server | version request `{1, 16, 0, 0}` |
| 2 | client → server | version announcement `{2, 16, 0x1042EA27, 0}` |
| 3 | client → server | hello `{3, 16, generation, flags}`: flag 1 = the DWM's connection (`FindDwmConnection`), flag 2 = the host (`SetHostConnection`) |
| 4 | client → server | shut down all channels (always answered `UCEERR_MALFORMEDPACKET` afterwards, §16.17) |
| 5 / 6 | client → server | channel create `{5, 16, id, parentId}` (a parent shares its composition) / destroy `{6, 16, id, 0}` |
| 7 | client → server | batch `{7, 16 + n, channelId, 0, items...}` (marshal types > 2) |
| 8 | client → server | batch object `{8, 24, channelId, 0, CMilCommandBatch *}` (same process; refused above marshal type 2) |
| 9 | server → client | control notification `{9, 76 + n, 0, 0, MIL_MESSAGE, data}`: class 0 / 11 connection lost, 3 version reply |
| 10 | server → client | channel notification `{10, 76 + n, channelId, 0, MIL_MESSAGE, data}` |
| 11 | server → client | broadcast notification (channels with the receive flag; `MilConnectionManager_NotifyHostEvent` sends one to the DWM's connection) |
| 12 | client → server | surface notifications on / off for a channel's composition `{12, 16, channelId, fSet}` |

`MIL_MESSAGE` (60 bytes, packed to 4): `type @0` (1 sync-flush reply, 2 capture-bits reply, 3 version reply, 4 tier change, 5 rendering
status, 6 batch refused / zombie partition, 7 composition exceeded, 8 round trip, 14 render status, 15 host event, 16 data reply,
17 sync reply; OpenDWM's 0x4F00 an animation's time event `{callbackId @8, UINT[2] @12}`, 0x4F01 its handoff value
`{callbackId @8, float @12}` (`CMilAnimationDuce.md`), 0x4F02 an expression's or keyframe animation's state change
`{callbackId @8, event @12, valueType @16, const float *pValue @24}` (`CMilBaseExpressionDuce.md`; a client channel drops
it), 0x4F03 a visual's property change `{callbackId @8, property @12, valueType @16, float[3] @20}` (`CMilVisual.md`),
which the DirectComposition decoder's channels send to the application through CoreMessaging, `platform/AppMessages.h`),
then per class: `{HRESULT hr @8; UINT cbData @12; void *pvData @16}` for the replies (inline data at +60 in a
packet), `{HANDLE hSection @8; UINT cbSection @16; UINT @20; HRESULT hr @24}` for a capture reply, `cVersions @8` for the version reply. A magnifier
target's capture reply (17) is the replies' layout, and OpenDWM adds `UINT cSlices @24`, the slices its slicer took (`magnifierReply`).
The client copies DataReply / SyncReply / CaptureBitsReply into the channel's sync-reply slot, sets the channel's sync event for a
SyncFlushReply, and queues the other classes (`MilComposition_PeekNextMessage`).

**Server side:**
- `CMilConnectionManager` (`HMIL_CONNECTIONMANAGER__`) → `CMilServerConnectionManager`: the connections, the surface manager, the host
  connection, a window manager per session generation (created with the hello).
- `CConnectionContext` (184 bytes, one per client connection): `SendPacketToConnection` dispatches the packets; the
  `CMilServerChannelTable` (`+0x30`, entries `{type, parentId, channel, composition}`); the window manager (`+0x50`); the client's
  sink (`+0x58`); the marshal type (`+0xA8`). A channel without a parent gets a new composition: `CSameThreadComposition` for marshal
  type 1, otherwise `CCrossThreadComposition`; channels then attach (batch kind 2) and detach (kind 3) through batches.
- `CMilServerChannel` (72 bytes): the batch device of one channel id (forwards to its composition), its `CMilSlaveHandleTable`, and the
  reply path (`PostMessageToChannel` → packet 10 through the `CConnectionContext`).
- Shutdown of a connection (`CMilCrossThreadTransport`'s destructor → `ShutDownAllChannels`): for each channel a batch
  `{DESTROYRESOURCESONCHANNEL, id}{SYNCFLUSH}` whose flush signals a server-side event the context waits for, then the detach.
- **OpenDWM, build 10240: the kernel's DirectComposition channels** (`src/platform/DCompDecoder.h`,
  `../../docs/dcomp-plan.md` §5.1). The decoder attaches one channel per kernel channel to the desktop composition, id
  0x1000 + the kernel's (`CComposition::AttachDecoderChannel`), with no connection behind it: no notifications, no
  flushes. Each decoded command runs through the dispatcher's checks (`CComposition::ProcessDecodedCommand`), on the
  composition thread at the start of a pass. A closed channel releases its handle table's resources and detaches.

**Replies:** sync flush (op 1 → `SignalFinishedFlush` → message 1, or the server-side flush event), async flush (op 4 →
`AsyncFlushResponse` completed after present), capture (ops 73/74 → `CaptureBitsResponse` / `CaptureMetaRTBitsResponse`), round trip
(op 3 → message 8 when the frame is composed), notifications through `CComposition::NotifyHelper` to the channels registered with op 5.

## 5. The command protocol

Source: `CComposition::ProcessCommandBatch` (`0x7FF4E0DAA88`); see `CComposition.md`.

**Framing.** A batch is a `LIST_ENTRY` chain of blocks (`CMilDataBlockReader`, `CMilDataStreamReader`). Each item is
`{DWORD itemSize; command}`, where `itemSize` counts itself and is a multiple of 4. A command is
`{DWORD opcode; DWORD handle; payload}`. Sizes in the table are **command sizes** (opcode and handle included, item size
excluded):
- `= N` items must be exactly N bytes.
- `>= N` items are a fixed N-byte struct followed by a blob; the handler gets `(cmd, cmd + N, size - N)`.

**Handle checks.** `CMilSlaveHandleTable::GetResource(handle, type)` returns NULL unless the entry exists and
`resource->IsOfType(type)` (vtable `+0x30`) is true. The `IsOfType` methods give the hierarchy (abstract types are
never created): 2 camera ⊃ 3; 4 Model3D ⊃ 5, 7, 8; 6 light ⊃ 7; 9 Geometry3D ⊃ 10; 11 Geometry2D ⊃ 12, 13; 14 Transform3D ⊃
16; 18 visual ⊃ 19 (a window node is a visual); 23 render target ⊃ 24, 25 (`CSlaveHWndRenderTarget`), 26, 27
(`CWindowRenderTarget`), 35; 36 image source ⊃ 37, 54; 54 bitmap ⊃ 55, 56, 57; 38 transform ⊃ 39..42; 43 geometry ⊃ 44..46;
47 brush ⊃ 48, 49, 51; 49 gradient brush ⊃ 50; 51 tile brush ⊃ 52. 22 is `CDrawingContext::IsOfType` (not a resource
type a handle can have). `src/milcore.h` has the enum.

**Checks, in order** (layer 5; the per-opcode lines are the table `c_rgDispatch` in `src/CComposition.cpp`, exposed as
`CComposition::GetDispatchTable`):
1. the size (`= N` or `>= N`), else `UCEERR_MALFORMEDPACKET`;
2. the optional secondary handle (column "Optional +8"; +0x0C for op 53): 0, or a resource of that type, else
   `UCEERR_MALFORMEDPACKET`. OpenDWM: a row may name a second type (`MilDispatchEntry::optType2`), which the handle may
   have instead;
3. the marshal-type gate below (`UCEERR_COMMANDTRANSPORTDENIED`, or the command is skipped: no resource lookup, no handler);
4. the command's resource (the handle at +4, of the handle type), else `UCEERR_MALFORMEDPACKET`;
5. the handler, with `(table, cmd)`, or `(table, cmd, cmd + N, size - N)` for a variable command. The composition commands
   get `(channel, table, cmd)`.

**Errors.** The first failure stops the batch: `DoStackCapture(hr, line)` with the line of the failing check (or of the
handler call), then `MilUnexpectedError(hr, L"batch processing error")` unless the error is OOM; the batch is freed and the
HRESULT returned (`ProcessPartitionCommand` traces it again at line 253, the same-thread `SubmitBatch` at 133). A handler's
positive HRESULT does **not** stop the batch: the dispatcher overwrites it with the next `GetNextItemSafe`, whose `S_FALSE`
(1) ends the loop (the first-pass reading that "a handler returning 1 stops the batch" was wrong; `CMilVisual::
ProcessRemoveRenderParameter`'s 1, §16.8, is harmless). `GetFirstItemSafe` failures trace line 362, `GetNextItemSafe`
failures line 473; unknown opcodes fail at line 3792. A cross-thread submitter never sees a processing failure (the batch is
queued; the partition thread processes it), so `CCrossThreadComposition::SubmitBatch` returns `S_OK`.

**Marshal-type gates** (`CComposition +0x198`; 1 same-thread, 2 cross-thread, 4 TS/remote; 3 unseen):
- These ops fail with `UCEERR_COMMANDTRANSPORTDENIED` (`0x88980418`) when the type is `> 2`: 0x0D, 0x10, 0x2D, 0x31, 0x3D,
  0x3E, 0x40, 0x44, 0x5D–0x64; also 0x11 when `> 3`.
- These are silently skipped when `> 2`: 0x06, 0x07, 0x08, 0x33, 0x5C.

**Opcode table** (from the dispatcher; it supersedes `../udwm/docs/udwm.md` §5, see §18):

| Op | Hex | MILCMD struct | Size | Handle type | Optional +8 | Handler (class::method) | Gate / notes |
|---|---|---|---|---|---|---|---|
| 1 | 0x01 | TRANSPORT_SYNCFLUSH | = 4 | - | - | `CComposition::Transport_SyncFlush` | |
| 2 | 0x02 | TRANSPORT_DESTROYRESOURCESONCHANNEL | = 8 | - | - | `CComposition::Transport_DestroyResourcesOnChannel` | |
| 3 | 0x03 | TRANSPORT_ROUNDTRIPREQUEST | = 8 | - | - | `CComposition::Transport_RoundTripRequest` | appends a 16-byte record to `this+0x248` |
| 4 | 0x04 | TRANSPORT_ASYNCFLUSH | = 12 | - | - | `CComposition::Transport_AsyncFlush` | |
| 5 | 0x05 | PARTITION_REGISTERFORNOTIFICATIONS | = 8 | - | - | `CComposition::Partition_RegisterForNotifications` | add/remove channel in `this+0x228` list |
| 6 | 0x06 | PARTITION_SETCURRENTMMTASK | = 148 | - | - | `CComposition::Partition_SetCurrentMmTask` | `<= 2` run, else skip |
| 7 | 0x07 | PARTITION_SETMEMORYPRIORITY | = 8 | - | - | `CComposition::Partition_SetMemoryPriority` | `<= 2` run, else skip |
| 8 | 0x08 | PARTITION_SETTUNINGSCHEME | = 12 | - | - | `CComposition::Partition_SetTuningScheme` | `<= 2` run, else skip; calls `CPartitionManager::RequestTuningSchemeChange` if scheme < 3 |
| 9 | 0x09 | CHANNEL_REQUESTTIER | = 8 | - | - | `CComposition::Channel_RequestTier` | reads WinSAT `VideoMemoryBandwidth`/`VideoMemorySize` |
| 10 | 0x0A | CHANNEL_CREATERESOURCE | = 12 | - | - | `CComposition::Channel_CreateResource` | `CMilSlaveHandleTable::CreateEmptyResource`; type 20 rejected |
| 11 | 0x0B | CHANNEL_DELETERESOURCE | = 12 | (by object type) | - | `CComposition::Channel_DeleteResource` | payload type 24 + object type 26 -> 26; payload 25 + object type 27 -> 27; then `ReleaseResource` |
| 12 | 0x0C | CHANNEL_DUPLICATEHANDLE | = 16 | - | - | `CComposition::Channel_DuplicateHandle` | `GetAttachedChannel` + `CMilSlaveHandleTable::DuplicateHandle` |
| 13 | 0x0D | BITMAP_SOURCE | = 36 | 54 (bitmap) | - | `CMilSlaveBitmap::ProcessSource` | `> 2` error |
| 14 | 0x0E | BITMAP_PIXELS | >= 52 | 54 | - | `CMilSlaveBitmap::ProcessPixels(ptr, len)` | variable |
| 15 | 0x0F | BITMAP_COMPRESSEDPIXELS | >= 24 | 54 | - | `CMilSlaveBitmap::ProcessCompressedPixels(ptr, len)` | variable |
| 16 | 0x10 | BITMAP_COMPRESSEDSOURCE | = 48 | 54 | - | `CMilSlaveBitmap::ProcessCompressedSource` | `> 2` error |
| 17 | 0x11 | BITMAP_SECTION | = 56 | 54 | - | `vtbl+0x80` = `CMilSlaveBitmap::ProcessSection` | `> 3` error (udwm.md calls 17 "double": wrong) |
| 18 | 0x12 | DOUBLERESOURCE | = 16 | 28 (double) | - | `TMilSlaveValue<double,...,28>::ProcessUpdate` | |
| 19 | 0x13 | COLORRESOURCE | = 24 | 29 (colour) | - | `TMilSlaveValue<_D3DCOLORVALUE,...,29>::ProcessUpdate` (folded body, see 1.5) | udwm.md calls 19 "point": wrong, it is a colour |
| 20 | 0x14 | POINTRESOURCE | = 24 | 30 (point) | - | `TMilSlaveValue<MilPoint2D,...,30>::ProcessUpdate` | |
| 21 | 0x15 | RECTRESOURCE | = 40 | 31 (rect) | - | `TMilSlaveValue<MilPointAndSizeD,...,31>::ProcessUpdate` | |
| 22 | 0x16 | SIZERESOURCE | = 24 | 32 (size) | - | `TMilSlaveValue<MilSizeD,...,32>::ProcessUpdate` (folded body) | udwm.md calls 22 "point": wrong |
| 23 | 0x17 | MATRIXRESOURCE | = 56 | 33 (3x2 matrix) | - | `TMilSlaveValue<_MilMatrix3x2D,...,33>::ProcessUpdate` | |
| 24 | 0x18 | COLORTRANSFORMRESOURCE | = 108 | 34 (colour transform) | - | `TMilSlaveValue<MilColorTransform,...,34>::ProcessUpdate` | |
| 25 | 0x19 | RENDERDATA | >= 12 | 21 (render data) | - | `CMilSlaveRenderData::ProcessUpdate(ptr, len)` | variable; blob = render instruction stream |
| 26 | 0x1A | TILEBRUSH_SETSOURCEMODIFICATIONS | = 20 | 51 (tile brush) | - | `CMilTileBrushDuce::ProcessSetSourceModifications` | |
| 27 | 0x1B | (visual, size 8) | = 8 | 18 (visual) | - | folded `return E_UNEXPECTED` (PDB name `CRenderTarget::ProcessSetFlags`) | rejected in SP1: aborts the batch |
| 28 | 0x1C | VISUAL_SETOFFSET | = 32 | 18 | - | `CMilVisual::ProcessSetOffset` | OpenDWM's extended form: `{x, y, z}` doubles (z at +0x18, 10240's); Windows 7's is 24 bytes, without z |
| 29 | 0x1D | VISUAL_SETTRANSFORM | = 12 | 18 | 38 (transform) or 0x0E (3D transform) | `CMilVisual::ProcessSetTransform` | OpenDWM's extended form: a 3D transform too (10240's); Windows 7's takes 38 only |
| 30 | 0x1E | VISUAL_SETCLIP | = 12 | 18 | 43 (geometry) | `CMilVisual::ProcessSetClip` | |
| 31 | 0x1F | VISUAL_SETALPHA | = 16 | 18 | - | `CMilVisual::ProcessSetAlpha` | |
| 32 | 0x20 | VISUAL_SETRENDEROPTIONS | = 28 | 18 | - | `CMilVisual::ProcessSetRenderOptions` | |
| 33 | 0x21 | VISUAL_SETCONTENT | = 12 | 18 | 21 (render data); OpenDWM: or 0x4F07 (a primitive group or a composition-surface bitmap) | `vtbl+0x48` = `CMilVisual::ProcessSetContent` | PORT10: 10240's 0x31 |
| 34 | 0x22 | VISUAL_REMOVEALLCHILDREN | = 8 | 18 | - | `vtbl+0x50` = `CMilVisual::ProcessRemoveAllChildren` | |
| 35 | 0x23 | VISUAL_REMOVECHILD | = 12 | 18 | 18 (child) | `vtbl+0x58` = `CMilVisual::ProcessRemoveChild` | OpenDWM: a visual that is not a child is no error (10240's); Windows 7 fails it |
| 36 | 0x24 | VISUAL_INSERTCHILDAT | = 16 | 18 | 18 (child) | `vtbl+0x60` = `CMilVisual::ProcessInsertChildAt` | OpenDWM: a child of another parent moves (10240's); Windows 7 fails it |
| 37 | 0x25 | VISUAL_SETCOLORTRANSFORM | = 12 | 18 | 34 (colour transform) | `vtbl+0x68` = `CMilVisual::ProcessSetColorTransform` | |
| 38 | 0x26 | VISUAL_ADDRENDERPARAMETER | = 48 | 18 | - | `CMilVisual::ProcessAddRenderParameter` | |
| 39 | 0x27 | VISUAL_REMOVERENDERPARAMETER | = 12 | 18 | - | `CMilVisual::ProcessRemoveRenderParameter` | (missed by the first scan; from the `'\''` case) |
| 40 | 0x28 | VISUAL_SETCONTEXTUALIZEDOPACITY | = 12 | 18 | - | `CMilVisual::ProcessSetContextualizedOpacity` | |
| 41 | 0x29 | VISUAL_SETCOLORTRANSFORMROOT | = 12 | 18 | - | `CMilVisual::ProcessSetColorTransformRoot` | |
| 42 | 0x2A | VISUAL_SETRENDERFORCAPTURE | = 12 | 18 | - | `CMilVisual::ProcessSetRenderForCapture` | |
| 43 | 0x2B | WINDOWNODE_CREATE | = 28 | 19 (window node) | - | `CWindowNode::ProcessCreate` | |
| 44 | 0x2C | WINDOWNODE_DETACH | = 8 | 19 | - | `CWindowNode::ProcessDetach` | |
| 45 | 0x2D | WINDOWNODE_FLUSHDXUPDATES | = 8 | 19 | - | `CWindowNode::ProcessFlushDxUpdates` | `> 2` error |
| 46 | 0x2E | WINDOWNODE_SETBOUNDS | = 56 | 19 | - | `CWindowNode::ProcessSetBounds` | |
| 47 | 0x2F | WINDOWNODE_ADDDIRTYREGION | >= 12 | 19 | - | `CWindowNode::ProcessAddDirtyRegion(ptr, len)` | variable |
| 48 | 0x30 | WINDOWNODE_UPDATESPRITEHANDLE | = 16 | 19 | - | `CWindowNode::ProcessUpdateSpriteHandle` | |
| 49 | 0x31 | WINDOWNODE_NOTIFYDXUPDATE | = 64 | 19 | 55 (flip chain) | `CWindowNode::ProcessNotifyDxUpdate` | `> 2` error |
| 50 | 0x32 | WINDOWNODE_SETSPRITEIMAGE | = 12 | 19 | 56 (GDI sprite) | `CWindowNode::ProcessSetSpriteImage` | |
| 51 | 0x33 | WINDOWNODE_SETDXIMAGE | = 12 | 19 | 55 (flip chain) | `CWindowNode::ProcessSetDxImage` | `<= 2` run, else skip |
| 52 | 0x34 | WINDOWNODE_SETLOGICALSURFACEIMAGE | = 12 | 19 | 56 (GDI sprite) | `CWindowNode::ProcessSetLogicalSurfaceImage` | |
| 53 | 0x35 | WINDOWNODE_SETSPRITECLIP | = 16 | 19 | 46 (path geometry) | `CWindowNode::ProcessSetSpriteClip` | |
| 54 | 0x36 | WINDOWNODE_SETDXCLIP | = 12 | 19 | 43 (geometry) | `CWindowNode::ProcessSetDxClip` | |
| 55 | 0x37 | WINDOWNODE_SETSOURCEMODIFICATIONS | = 20 | 19 | - | `CWindowNode::ProcessSetSourceModifications` | |
| 56 | 0x38 | WINDOWNODE_SETALPHAMARGINS | = 24 | 19 | - | `CWindowNode::ProcessSetAlphaMargins` | |
| 57 | 0x39 | WINDOWNODE_SETCOMPOSEONCE | = 12 | 19 | - | `CWindowNode::ProcessSetComposeOnce` | |
| 58 | 0x3A | WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES | = 12 | 19 | 19 (window node) | `CWindowNode::ProcessCopyCompositorOwnedResources` | |
| 59 | 0x3B | WINDOWNODE_SETMAXIMIZEDCLIPMARGINS | = 24 | 19 | - | `CWindowNode::ProcessSetMaximizedClipMargins` | |
| 60 | 0x3C | WINDOWNODE_NOTIFYVISRGNUPDATE | = 8 | 19 | - | `CWindowNode::ProcessNotifyVisRgnUpdate` | |
| 61 | 0x3D | WINDOWNODE_SETDXALPHA | = 12 | 19 | - | `CWindowNode::ProcessSetDxAlpha` | `> 2` error |
| 62 | 0x3E | WINDOWNODE_SETDXFLIPMODELSURFACE | = 12 | 19 | - | `CWindowNode::ProcessSetDxFlipModelSurface` | `> 2` error |
| 63 | 0x3F | WINDOWNODE_PROTECTCONTENT | = 12 | 19 | - | `CWindowNode::ProcessProtectContent` | |
| 64 | 0x40 | WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE | = 60 | 19 | 55 (flip chain) | `CWindowNode::ProcessNotifyDxImmediateUpdate` | `> 2` error |
| 65 | 0x41 | VISUALGROUP | >= 16 | 53 (visual group) | - | `CMilVisualGroupDuce::ProcessUpdate(ptr, len)` | variable; magnifier filter list |
| 66 | 0x42 | HWNDTARGET_CREATE | = 48 | (none; creates) | - | `CComposition::HwndTarget_Create` | |
| 67 | 0x43 | TARGET_UPDATEWINDOWSETTINGS | = 68 | 23 (render target) | - | `vtbl+0x80` = `CSlaveHWndRenderTarget::ProcessUpdateWindowSettings` | |
| 68 | 0x44 | HWNDTARGET_RECREATEDISPLAYSET | = 8 | 24 (HWND target) | - | `CSlaveHWndRenderTarget::ProcessRecreateDisplaySet` | `> 2` error |
| 69 | 0x45 | TARGET_SETROOT | = 12 | 23 | 18 (visual) | `vtbl+0x60` = `CRenderTarget::ProcessSetRoot` | |
| 70 | 0x46 | TARGET_SETCLEARCOLOR | = 24 | 23 | - | `vtbl+0x68` = `CSlaveHWndRenderTarget::ProcessSetClearColor` | `MilColorF` payload |
| 71 | 0x47 | TARGET_INVALIDATE | >= 24 | 23 | - | `vtbl+0x70` = `CSlaveHWndRenderTarget::ProcessInvalidate(ptr, len)` | variable |
| 72 | 0x48 | (render target, size 12) | = 12 | 23 | - | `vtbl+0x78`: `E_UNEXPECTED` (base, off-screen), `E_NOTIMPL` (`CSlaveHWndRenderTarget`), `S_OK` (`CWindowRenderTarget`) | no-op in SP1 |
| 73 | 0x49 | TARGET_CAPTUREBITS | = 36 | (sync) | - | `CComposition::Target_CaptureBits` | replies with `CaptureBitsResponse` |
| 74 | 0x4A | METABITMAPRENDERTARGET_CAPTUREBITS | = 72 | (sync) | - | `CComposition::MetaBitmapRenderTarget_CaptureBits` | replies with `CaptureMetaRTBitsResponse`. OpenDWM: flags (`+0x18`) bit 1 asks for the slicer's result instead, answered at once (`../../docs/magnifier-plan.md` §8) |
| 75 | 0x4B | METABITMAPRENDERTARGET_CREATE | = 224 | (creates) | - | `CComposition::MetaBitmapRenderTarget_Create` | |
| 76 | 0x4C | METABITMAPRENDERTARGET_SETTRANSFORM | = 12 | 35 (off-screen RT) | 38 (transform) | `CSlaveOffScreenRenderTarget::ProcessSetTransform` | |
| 77 | 0x4D | METABITMAPRENDERTARGET_SETCOLORTRANSFORM | = 12 | 35 | 34 (colour transform) | `CSlaveOffScreenRenderTarget::ProcessSetColorTransform` | |
| 78 | 0x4E | METABITMAPRENDERTARGET (update) | = 216 | 35 | - | `CSlaveOffScreenRenderTarget::ProcessUpdate` | |
| 79 | 0x4F | PARTITION_VARIABLEPAYLOAD | = 4 | - | - | `CComposition::Partition_VariablePayload` | |
| 80 | 0x50 | METABITMAPRENDERTARGET_SETFILTERLIST | = 12 | 35 | 53 (visual group) | `CSlaveOffScreenRenderTarget::ProcessSetFilterList` | |
| 81 | 0x51 | (glyph cache, size 8) | = 8 | 17 (glyph cache) | - | folded `return S_OK` | no-op in SP1 |
| 82 | 0x52 | GLYPHCACHE_ADDBITMAPS | >= 16 | 17 | - | `CMilSlaveGlyphCache::ProcessAddBitmaps(ptr, len)` | variable |
| 83 | 0x53 | GLYPHCACHE_REMOVEBITMAPS | >= 16 | 17 | - | `CMilSlaveGlyphCache::ProcessRemoveBitmaps(ptr, len)` | variable |
| 84 | 0x54 | GLYPHRUN_CREATE | >= 20 | (create if new) | 17 (glyph cache) | `CComposition::GlyphRun_Create(ptr, len)` | creates a type 20 resource if the handle is new |
| 85 | 0x55 | GLYPHRUN_ADDREALIZATION | = 16 | 20 (glyph run) | - | `CGlyphRunResource::ProcessAddRealization` | |
| 86 | 0x56 | GLYPHRUN_REMOVEREALIZATION | = 12 | 20 | - | `CGlyphRunResource::ProcessRemoveRealization` | |
| 87 | 0x57 | GDISPRITEBITMAP | = 24 | 56 (GDI sprite) | - | `vtbl+0x88` = `CMilGdiSpriteBitmap::ProcessUpdate` | |
| 88 | 0x58 | GDISPRITEBITMAP_UPDATEMARGINS | = 24 | 56 | - | `vtbl+0x90` = `CMilGdiSpriteBitmap::ProcessUpdateMargins` | |
| 89 | 0x59 | GDISPRITEBITMAP_UPDATESURFACE | = 12 | 56 | - | `vtbl+0x98` = `CMilGdiSpriteBitmap::ProcessUpdateSurface` | |
| 90 | 0x5A | GDISPRITEBITMAP_UNMAPSECTION | = 8 | 56 | - | `vtbl+0xA0` = `CMilGdiSpriteBitmap::ProcessUnmapSection` | |
| 91 | 0x5B | GDISPRITEBITMAP_NOTIFYDIRTY | = 20 | 56 | - | `vtbl+0xA8` = `CMilGdiSpriteBitmap::ProcessNotifyDirty` | |
| 92 | 0x5C | FLIPCHAIN_CREATE | = 20 | 55 (flip chain) | - | `CFlipChain::ProcessCreate` | `<= 2` run, else skip; for `CFlipChain` type 55 |
| 93 | 0x5D | FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS | = 64 | 55 | - | `CFlipChain::ProcessInitializeSharedDataObjects` | `> 2` error |
| 94 | 0x5E | FLIPCHAIN_REQUESTSHAREDHANDLE | = 28 | 55 | - | `CFlipChain::ProcessRequestSharedHandle` | `> 2` error |
| 95 | 0x5F | FLIPCHAIN_UPDATEMARGINS | = 24 | 55 | - | `CFlipChain::ProcessUpdateMargins` | `> 2` error |
| 96 | 0x60 | FLIPCHAIN_SETPRESENTPARAMETERS | = 64 | 55 | - | `CFlipChain::ProcessSetPresentParameters` | `> 2` error |
| 97 | 0x61 | FLIPCHAIN_GETCOMPOSITIONTIMINGINFO | = 24 | 55 | - | `CFlipChain::ProcessGetCompositionTimingInfo` | `> 2` error |
| 98 | 0x62 | FLIPCHAIN_MODIFYFRAMEDURATION | = 16 | 55 | - | `CFlipChain::ProcessModifyFrameDuration` | `> 2` error |
| 99 | 0x63 | FLIPCHAIN_RESETSOURCEFRAMECOUNTERS | = 8 | 55 | - | `CFlipChain::ProcessResetSourceFrameCounters` | `> 2` error |
| 100 | 0x64 | DXFLIPMODELSURFACE | = 16 | 57 (DX flip-model surface) | - | `CDxFlipModelSurface::ProcessUpdate` | `> 2` error |
| 101 | 0x65 | SPRITE_NOTIFYDIRTY | = 20 | (none) | - | `CComposition::Sprite_NotifyDirty` | |
| 102 | 0x66 | MESHGEOMETRY2D_SETCONSTANTOPACITY | = 12 | 12 (mesh 2D) | - | `CMilMeshGeometry2DDuce::ProcessSetConstantOpacity` | |
| 103 | 0x67 | CACHEDVISUALIMAGE_FREEZE | = 8 | 37 (cached visual image) | - | `CMilCachedVisualImageDuce::ProcessFreeze` | |
| 122 | 0x7A | SCENE3D | = 52 | 1 (Scene3D) | - | `CMilScene3DDuce::ProcessUpdate` | |
| 123 | 0x7B | MATRIXCAMERA | = 140 | 3 | - | `CMilMatrixCameraDuce::ProcessUpdate` | |
| 124 | 0x7C | MODEL3DGROUP | >= 16 | 5 | - | `CMilModel3DGroupDuce::ProcessUpdate(ptr, len)` | variable |
| 125 | 0x7D | AMBIENTLIGHT | = 32 | 7 | - | `CMilAmbientLightDuce::ProcessUpdate` | |
| 126 | 0x7E | GEOMETRYMODEL3D | = 20 | 8 | - | `CMilGeometryModel3DDuce::ProcessUpdate` | |
| 127 | 0x7F | MESHGEOMETRY3D | >= 24 | 10 | - | `CMilMeshGeometry3DDuce::ProcessUpdate(ptr, len)` | variable |
| 128 | 0x80 | MESHGEOMETRY2D | >= 24 | 12 | - | `CMilMeshGeometry2DDuce::ProcessUpdate(ptr, len)` | variable |
| 129 | 0x81 | GEOMETRY2DGROUP | >= 12 | 13 | - | `CMilGeometry2DGroupDuce::ProcessUpdate(ptr, len)` | variable |
| 130 | 0x82 | MATRIXTRANSFORM3D | = 72 | 16 | - | `CMilMatrixTransform3DDuce::ProcessUpdate` | |
| 131 | 0x83 | CACHEDVISUALIMAGE | = 84 | 37 | - | `CMilCachedVisualImageDuce::ProcessUpdate` | |
| 132 | 0x84 | TRANSFORMGROUP | >= 12 | 39 | - | `CMilTransformGroupDuce::ProcessUpdate(ptr, len)` | variable |
| 133 | 0x85 | TRANSLATETRANSFORM | = 32 | 40 | - | `CMilTranslateTransformDuce::ProcessUpdate` | |
| 134 | 0x86 | SCALETRANSFORM | = 56 | 41 | - | `CMilScaleTransformDuce::ProcessUpdate` | |
| 135 | 0x87 | MATRIXTRANSFORM (2x3) | = 60 | 42 | - | `CMilMatrixTransformDuce::ProcessUpdate` | |
| 136 | 0x88 | RECTANGLEGEOMETRY | = 44 | 44 | - | `CMilRectangleGeometryDuce::ProcessUpdate` | handled outside the switch; `!= 44` ends the batch with 0x88980403 (line 3614) |
| 137 | 0x89 | COMBINEDGEOMETRY | = 20 | 45 | - | `CMilCombinedGeometryDuce::ProcessUpdate` | |
| 138 | 0x8A | PATHGEOMETRY | >= 16 | 46 | - | `CMilPathGeometryDuce::ProcessUpdate(ptr, len)` | variable |
| 139 | 0x8B | SOLIDCOLORBRUSH | = 48 | 48 | - | `CMilSolidColorBrushDuce::ProcessUpdate` | |
| 140 | 0x8C | LINEARGRADIENTBRUSH | >= 84 | 50 | - | `CMilLinearGradientBrushDuce::ProcessUpdate(ptr, len)` | variable (stops follow the 84-byte struct) |
| 141 | 0x8D | IMAGEBRUSH | = 148 | 52 | - | `CMilImageBrushDuce::ProcessUpdate` | |

**OpenDWM's own commands** (`0x4F00`–`0x4FFF`, the same on every build; `../../docs/dcomp-plan.md` §5.3, §5.4 item 5):
what Windows 7 has no command for. Their trace lines are OpenDWM's, from 40000 (no original line exists).

| Op | Hex | Command | Size | Handle type | Optional +8 | Handler | Notes |
|---|---|---|---|---|---|---|---|
| 20224 | 0x4F00 | VISUAL_SETSIZE | = 24 | 18 | - | `CMilVisual::ProcessSetSize` | `{width, height}` doubles; 10240's 0x29 |
| 20225 | 0x4F01 | VISUAL_SETRELATIVEOFFSET | = 24 | 18 | - | `CMilVisual::ProcessSetRelativeOffset` | `{x, y}` doubles, fractions of the parent's layout size; 10240's 0x28 |
| 20226 | 0x4F02 | VISUAL_SETRELATIVESIZE | = 24 | 18 | - | `CMilVisual::ProcessSetRelativeSize` | `{width, height}` doubles, the same; 10240's 0x2A |
| 20227 | 0x4F03 | TRANSLATETRANSFORM3D | = 32 | 0x4F00 | - | `CMilTranslateTransform3DDuce::ProcessUpdate` | `{x, y, z}` doubles; 10240's 0xE7 |
| 20228 | 0x4F04 | ROTATETRANSFORM3D | = 64 | 0x4F01 | - | `CMilRotateTransform3DDuce::ProcessUpdate` | `{angle, axis x, y, z, center x, y, z}` doubles; 10240's 0xE9 |
| 20229 | 0x4F05 | TRANSFORM3DGROUP | >= 12 | 0x4F02 | - | `CMilTransform3DGroupDuce::ProcessUpdate(ptr, len)` | `{cbChildren}` + 3D transform handles; 10240's 0xEC (16-byte fixed part) |
| 20230 | 0x4F06 | EFFECTGROUP | = 24 | 0x4F03 | +0x14: 0x0E (3D transform) | `CMilEffectGroupDuce::ProcessUpdate` | `{opacity double, flags, hTransform3D}`; 10240's 0x97 |
| 20231 | 0x4F07 | VISUAL_SETEFFECT | = 12 | 18 | - | `CMilVisual::ProcessSetEffect` | `{hEffect}`: an effect group (0x4F03), a 3D transform (0x0E) or a filter effect (0x4F0A), which the handler checks (10240's `CEffect`, type 7); 10240's 0x2D |
| 20232 | 0x4F08 | SHAREDSECTION | = 20 | 0x4F04 | - | `CMilSharedSectionDuce::ProcessUpdate` | `{hSection (8), cbSection}`: a view is mapped, the handle stays the sender's; 10240's 0xFB |
| 20233 | 0x4F09 | PRIMITIVEGROUP_ADDPRIMITIVES | = 20 | 0x4F05 | 0x4F04 (shared section) | `CMilPrimitiveGroupDuce::ProcessAddPrimitives` | `{hSection, cbAllocation, ibAllocation}`; 10240's 0x9B |
| 20234 | 0x4F0A | PRIMITIVEGROUP_SETDIRTYRECT | >= 12 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessSetDirtyRect(ptr, len)` | `{cRects}` + `MilRectF`s; 10240's 0xA0 |
| 20235 | 0x4F0B | PRIMITIVEGROUP_SETBOUNDSRECT | = 24 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessSetBoundsRect` | `{left, top, right, bottom}` floats; 10240's 0xA1 |
| 20236 | 0x4F0C | COMPOSITIONSURFACEBITMAP | = 20 | 0x4F06 | - | `CMilCompositionSurfaceBitmapDuce::ProcessUpdate` | `{hSurface (8), flags}`: a composition surface (the platform's `DCompSurfaces`); 10240's 0x90 |
| 20237 | 0x4F0D | PRIMITIVEGROUP_ADDSURFACERESOURCES | >= 12 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessAddSurfaceResources(ptr, len)` | `{cSurfaces}` + composition-surface bitmap handles, appended; 10240's 0x9C |
| 20238 | 0x4F0E | PRIMITIVEGROUP_CLEARSURFACERESOURCES | = 8 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessClearSurfaceResources` | 10240's 0x9D |
| 20239 | 0x4F0F | WINDOWNODE_ATTACHDCOMPTARGET | = 20 | 19 | - | `CWindowNode::ProcessAttachDCompTarget` | dwmredir: `{fTopmost, hTarget (8)}`; dwmcore closes the handle |
| 20240 | 0x4F10 | WINDOWNODE_DETACHDCOMPTARGET | = 12 | 19 | - | `CWindowNode::ProcessDetachDCompTarget` | dwmredir: `{fTopmost}` |
| 20241 | 0x4F11 | WINDOWNODE_SETDCOMPTARGETCLIP | >= 16 | 19 | - | `CWindowNode::ProcessSetDCompTargetClip(ptr, len)` | dwmredir: `{fTopmost, fClip}` + `RGNDATA`: one target's clip, the client area's visible region in its space |
| 20242 | 0x4F12 | ANIMATION_ADDBINDING | = 16 | 0x4F21 | - | `CMilBaseAnimationDuce::ProcessAddBinding` | `{hTarget (any type), property}`, an animation's or a scalar's; 10240's 0x76 |
| 20243 | 0x4F13 | ANIMATION_REMOVEBINDING | = 16 | 0x4F21 | - | `CMilBaseAnimationDuce::ProcessRemoveBinding` | the same; 10240's 0x77 |
| 20244 | 0x4F14 | ANIMATION_SETBEGINTIME | = 16 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetBeginTime` | `{qpcBegin}`; 10240's 0x78 (24 bytes, a second QWORD always 0) |
| 20245 | 0x4F15 | ANIMATION_SETPRIMITIVES | = 20 | 0x4F08 | +0x08: 0x4F04 (shared section) | `CMilAnimationDuce::ProcessSetPrimitives` | `{hSection, cb, ib}`; 10240's 0x7A |
| 20246 | 0x4F16 | ANIMATION_SETHANDOFF | = 48 | 0x4F08 | +0x14: 0x4F08 (animation) | `CMilAnimationDuce::ProcessSetHandoff` | 10240's 0x7D, the same layout |
| 20247 | 0x4F17 | ANIMATION_SETPAUSED | = 12 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetPaused` | `{BOOL}`; 10240's 0x7E |
| 20248 | 0x4F18 | ANIMATION_SETSEEK | = 24 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetSeek` | `{offset, qpcReference}`; 10240's 0x7F |
| 20249 | 0x4F19 | ANIMATION_SETINSTANCE | = 8 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetInstance` | 10240's 0x80 |
| 20250 | 0x4F1A | MANIPULATIONTRANSFORM_SETCOMPONENTS | = 56 | 0x4F09 | - | `CMilManipulationTransformDuce::ProcessSetComponents` | `{translation, component 1, scale, center}` float vector3s; 10240's 0xB0 |
| 20251 | 0x4F1B | ANIMATION_SETCALLBACKID | = 12 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetCallbackId` (with the channel) | `{callbackId}`: the notifications go to it through the command's channel; 10240's 0x83 |
| 20252 | 0x4F1C | ANIMATION_ADDTIMEEVENTS | >= 8 | 0x4F08 | - | `CMilAnimationDuce::ProcessAddTimeEvents(ptr, len)` | `MilAnimationTimeEvent`s `{INT64 time, UINT[2]}` follow; 10240's 0x82 |
| 20253 | 0x4F1D | ANIMATION_CLEARTIMEEVENTS | = 8 | 0x4F08 | - | `CMilAnimationDuce::ProcessClearTimeEvents` | 10240's 0x81 |
| 20254 | 0x4F1E | VISUAL_SETMODES | = 36 | 18 | - | `CMilVisual::ProcessSetModes` | `{flags, interpolation, composite, opacity, backface, transform mode, border}`, 10240's flags and values (`MilVisualModeFlags`); 10240's 0x2F VISUAL_SETRENDEROPTIONS (D4; the border mode, flag 0x40, since D7c-edges: 32 bytes before) |
| 20255 | 0x4F1F | VISUAL_SETMODESTODEFAULT | = 8 | 18 | - | `CMilVisual::ProcessSetModesToDefault` | 10240's 0x3C (D4); hard borders since D7c-edges |
| 20256 | 0x4F20 | RECTANGLEGEOMETRY_SETRADII | = 40 | 0x2C | - | `CMilRectangleGeometryDuce::ProcessSetRadii` | `{x, y}` floats of the top left, top right, bottom left and bottom right corners; 10240's RECTANGLEGEOMETRY_SETRECTANGLE (0x5C) +0x18 (D4) |
| 20257 | 0x4F21 | FILTEREFFECT_SETINPUTS | >= 16 | 0x4F0A | - | `CMilFilterEffectDuce::ProcessSetInputs(ptr, len)` | `{reserved, cInputs}` + `MilFilterEffectInput`s `{index, hInput, RECT, flags}`; 10240's 0xB4 (D4) |
| 20258 | 0x4F22 | GAUSSIANBLUREFFECT | = 20 | 0x4F0B | - | `CMilFilterEffectDuce::ProcessGaussianBlur` | `{deviation, optimization, border mode}`; 10240's 0xD9 (D4) |
| 20259 | 0x4F23 | COLORMATRIXEFFECT | = 96 | 0x4F0C | - | `CMilFilterEffectDuce::ProcessColorMatrix` | `{5x4 matrix, alpha mode, clamp}`; 10240's 0xDB (D4) |
| 20260 | 0x4F24 | HUEROTATIONEFFECT | = 12 | 0x4F0D | - | `CMilFilterEffectDuce::ProcessHueRotation` | `{degrees}`; 10240's 0xDC (D4) |
| 20261 | 0x4F25 | SATURATIONEFFECT | = 12 | 0x4F0E | - | `CMilFilterEffectDuce::ProcessSaturation` | `{saturation}`; 10240's 0xDE (D4) |
| 20262 | 0x4F26 | VISUAL_ATTACHTOSHAREDVISUAL | = 16 | 18 | - | `CMilVisual::ProcessAttachToSharedVisual` | udwm: `{hShared (8)}`, a handle of this process to a visual an application shares with the DWM; the visual goes under it, above its children, once the decoder has made it (`SharedVisuals.h`); dwmcore closes the handle; nothing on a build without DirectComposition (D5a) |
| 20263 | 0x4F27 | VISUAL_DETACHFROMSHAREDVISUAL | = 8 | 18 | - | `CMilVisual::ProcessDetachFromSharedVisual` | udwm: the visual out of its shared visual (D5a) |
| 20264 | 0x4F28 | VISUAL_SETTRANSFORMPARENT | = 16 | 18 | +0x08: 18 (visual) or 0x4F29 (visual reference controller) | `CMilVisual::ProcessSetTransformParent` | `{hParent, fAllowNonAncestor}` (0: none): the visual is placed in its transform parent's space — ancestor-only when `fAllowNonAncestor` is 0 (10240's 0x2C, D5c) or any visual in the same tree when non-zero (19041's 0x1B1, `CMilVisual.md`, "OpenDWM's transform parent") |
| 20265 | 0x4F29 | SCALETRANSFORM3D | = 56 | 0x4F0F | - | `CMilScaleTransform3DDuce::ProcessUpdate` | `{scale x, y, z, center x, y, z}` doubles; 10240's 0xE8 |
| 20266 | 0x4F2A | ROTATETRANSFORM | = 32 | 0x4F10 | - | `CMilRotateTransformDuce::ProcessUpdate` | `{angle, center x, center y}` doubles; 10240's 0xF1 (D7a) |
| 20267 | 0x4F2B | SKEWTRANSFORM | = 40 | 0x4F11 | - | `CMilSkewTransformDuce::ProcessUpdate` | `{angle x, angle y, center x, center y}` doubles; 10240's 0xF2 (D7a) |
| 20268 | 0x4F2C | COMPONENTTRANSFORM3D | = 184 | 0x4F12 | - | `CMilComponentTransform3DDuce::ProcessUpdate` | `{center, orientation, axis, angle, scale}` doubles, a 4x4 of floats; 10240's 0xEB (D7a) |
| 20269 | 0x4F2D | GEOMETRY_SETTRANSFORM | = 56 | 0x2B | - | `CMilRectangleGeometryDuce::` or `CMilGeometryGroupDuce::ProcessSetTransform` | a clip's 3x2 matrix (doubles); another geometry fails (`ClipTransform.md`); 10240's 0x5B (D7a) |
| 20270 | 0x4F2E | GEOMETRYGROUP | >= 16 | 0x4F13 | - | `CMilGeometryGroupDuce::ProcessUpdate(ptr, len)` | `{cbChildren, fAppend}` + geometry handles; 10240's 0xF5 (D7a) |
| 20271 | 0x4F2F | VISUAL_SETOPACITY | = 12 | 18 | - | `CMilVisual::ProcessSetOpacity` | `{opacity}` float: the visual's alpha, as `VISUAL_SETALPHA`; 10240's 0x41 (D7b) |
| 20272 | 0x4F30 | VISUAL_SETOPTIONS | = 16 | 18 | - | `CMilVisual::ProcessSetOptions` | `{fTransparentForInput, fPixelSnapping}` (`CMilVisual.md`, "OpenDWM's options and diagnostics"); 10240's 0x30 (D7b) |
| 20273 | 0x4F31 | VISUAL_SETHEATMAPMODE | = 28 | 18 | - | `CMilVisual::ProcessSetHeatMapMode` | `{colour (4 floats, a D2D colour), fEnable}`; 10240's 0x3D (D7b) |
| 20274 | 0x4F32 | VISUAL_SETREDRAWREGIONMODE | = 12 | 18 | - | `CMilVisual::ProcessSetRedrawRegionMode` | `{fEnable}`; 10240's 0x3E (D7b) |
| 20275 | 0x4F33 | PRIMITIVECOLOR_SETVALUE | = 24 | 0x4F14 | - | `CMilPrimitiveColorDuce::ProcessSetValue` | `{colour}` (a D2D colour); 10240's 0x85 (D7c) |
| 20276 | 0x4F34 | PRIMITIVEGROUP_ADDCOLORRESOURCES | >= 12 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessAddColorResources(ptr, len)` | `{cColors}` + primitive-colour handles; 10240's 0x9E (D7c) |
| 20277 | 0x4F35 | PRIMITIVEGROUP_CLEARCOLORRESOURCES | = 8 | 0x4F05 | - | `CMilPrimitiveGroupDuce::ProcessClearColorResources` | 10240's 0x9F (D7c) |
| 20278 | 0x4F36 | PRIMITIVE_COLORSTATEUPDATE | = 24 | 0x4F15 | - | `CMilPrimitiveDuce::ProcessColorStateUpdate` | `{colour}`; 10240's 0xC5 (D7c) |
| 20279 | 0x4F37 | PRIMITIVE_SURFACESTATEUPDATE | = 104 | 0x4F15 | - | `CMilPrimitiveDuce::ProcessSurfaceStateUpdate` | `{ratio, stretch, surface, source rectangle, -, matrix (doubles), ratio}`; 10240's 0xC7 (D7c) |
| 20280 | 0x4F38 | BRIGHTNESSEFFECT | = 24 | 0x4F16 | - | `CMilFilterEffectDuce::ProcessBrightness` | `{white point, black point}` (x, y floats); 10240's 0xDA (D7d) |
| 20281 | 0x4F39 | SHADOWEFFECT | = 32 | 0x4F17 | - | `CMilFilterEffectDuce::ProcessShadow` | `{colour (not premultiplied), deviation, optimization}`; 10240's 0xDD (D7d) |
| 20282 | 0x4F3A | TURBULENCEEFFECT | = 48 | 0x4F18 | - | `CMilFilterEffectDuce::ProcessTurbulence` | `{offset, base frequency, size, octaves, seed, noise, stitchable}`; 10240's 0xDF (D7d) |
| 20283 | 0x4F3B | FLOODEFFECT | = 24 | 0x4F19 | - | `CMilFilterEffectDuce::ProcessFlood` | `{colour}` (not premultiplied); 10240's 0xE0 (D7d) |
| 20284 | 0x4F3C | ARITHMETICCOMPOSITEEFFECT | = 28 | 0x4F1A | - | `CMilFilterEffectDuce::ProcessArithmeticComposite` | `{C1-C4, clamp}`; 10240's 0xE1 (D7d) |
| 20285 | 0x4F3D | LINEARTRANSFEREFFECT | = 60 | 0x4F1B | - | `CMilFilterEffectDuce::ProcessLinearTransfer` | `{intercept, slope, disable}` red, green, blue, alpha, `{clamp}`; 10240's 0xE2 (D7d) |
| 20286 | 0x4F3E | TABLETRANSFEREFFECT | = 28 | 0x4F1C | - | `CMilFilterEffectDuce::ProcessTableTransfer` | `{disable}` red, green, blue, alpha, `{clamp}`; 10240's 0xE3 (D7d) |
| 20287 | 0x4F3F | TABLETRANSFEREFFECT_UPDATETABLE | >= 16 | 0x4F1C | - | `CMilFilterEffectDuce::ProcessUpdateTable(ptr, len)` | `{fAppend, channel}` + floats, a channel's table (replaced unless fAppend); 10240's 0xB8 (D7d) |
| 20288 | 0x4F40 | COMPOSITEEFFECT | = 12 | 0x4F1D | - | `CMilFilterEffectDuce::ProcessComposite` | `{D2D1_COMPOSITE_MODE}`; 10240's 0xE4 (D7d) |
| 20289 | 0x4F41 | BLENDEFFECT | = 12 | 0x4F1E | - | `CMilFilterEffectDuce::ProcessBlend` | `{D2D1_BLEND_MODE}`; 10240's 0xE5 (D7d) |
| 20290 | 0x4F42 | AFFINETRANSFORM2DEFFECT | = 44 | 0x4F1F | - | `CMilFilterEffectDuce::ProcessAffineTransform2D` | `{3x2 matrix, interpolation, border mode, sharpness}`; 10240's 0xE6 (D7d) |
| 20291 | 0x4F43 | METABITMAPRENDERTARGET_SETSLICER | = 32 | 35 (off-screen RT) | - | `CSlaveOffScreenRenderTarget::ProcessSetSlicer` | `{RECT source, slices, frames between}`; 10240's 111 (0x6F), from udwm (the magnifier's slicer, `../../docs/magnifier-plan.md` §8) |
| 20292 | 0x4F44 | WINDOWNODE_SETCOMPOSITIONSURFACE | = 16 | 19 | - | `CWindowNode::ProcessSetCompositionSurface` | `{hSurface (8)}`; 10240's 85, from dwmredir: a FlipEx swap chain's composition surface as the window's content (`../../docs/win10-plan.md` §4); dwmcore closes the handle; 0 unbinds |
| 20293 | 0x4F45 | HWNDBITMAP | = 16 | 0x4F20 | - | `CMilHwndBitmapDuce::ProcessUpdate` | `{hwnd (8)}`; 10240's 0x91: the window's node as a visual's content (`CMilHwndBitmapDuce.md`) |
| 20294 | 0x4F46 | SCALAR_SETVALUE | = 12 | 0x4F22 | - | `CMilScalarDuce::ProcessSetValue` | `{value}` float; 10240's 0x84 (D7e1) |
| 20295 | 0x4F47 | ANIMATION_SETTRIGGER | = 12 | 0x4F08 | - | `CMilAnimationDuce::ProcessSetTrigger` | `{hTrigger}`, an animation trigger (an unknown one fails); 10240's 0x7C (D7e1) |
| 20296 | 0x4F48 | ANIMATIONTRIGGER_TRIGGER | = 16 | 0x4F23 | - | `CMilAnimationTriggerDuce::ProcessTrigger` | `{QPC time (8)}`, 0: the frame's; 10240's 0xA2 (D7e1) |
| 20297 | 0x4F49 | PROPERTYBAG_SETSCALARPROPERTY | = 20 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | `{property, update (0 add, 1 change)}` + a float; 10240's 0xBE (D7e1) |
| 20298 | 0x4F4A | PROPERTYBAG_SETVECTOR2PROPERTY | = 24 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | the same + 2 floats; 10240's 0xBF (D7e1) |
| 20299 | 0x4F4B | PROPERTYBAG_SETVECTOR3PROPERTY | = 28 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | the same + 3 floats; 10240's 0xC0 (D7e1) |
| 20300 | 0x4F4C | PROPERTYBAG_SETVECTOR4PROPERTY | = 32 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | the same + 4 floats; 10240's 0xC1 (D7e1) |
| 20301 | 0x4F4D | PROPERTYBAG_SETMATRIX3X2PROPERTY | = 40 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | the same + 6 floats; 10240's 0xC2 (D7e1) |
| 20302 | 0x4F4E | PROPERTYBAG_SETMATRIX4X4PROPERTY | = 80 | 0x4F24 | - | `CMilPropertyBagDuce::ProcessSetProperty` | the same + 16 floats; 10240's 0xC3 (D7e1) |
| 20303 | 0x4F4F | CACHEDVISUALIMAGE_SNAPSHOT | = 8 | 37 (cached visual image) | - | `CMilCachedVisualImageDuce::ProcessSnapshot` | `{}`; from udwm: renders the image now and keeps it (a transition's snapshot, udwm `CTransitionScheduler.md`); 10240's 0x9A, whose rectangle only picks the display |
| 20304 | 0x4F50 | PARTITION_FORCERENDER | = 4 | - | - | `CComposition::Partition_ForceRender` | `{}`; from dwmredir (OpenDWM 1.5's `0x4F00001F`, 10240's #143 `DwmpEnableDDASupport`): the desktop target renders all of its next frame, as the DComp decoder's `PARTITION_FORCERENDER`; nothing without a desktop target; 10240's `Composition_ForceRender` |
| 20305 | 0x4F51 | BASEEXPRESSION_SETTARGET | = 32 | 0x4F26 | - | `CMilBaseExpressionDuce::ProcessSetTarget` | `{fHasTarget, hTarget, property, maskData (8), cMask (2), maskKind (2)}`: the target's property (any type of resource), and a mask of its floats; 10240's 0xA9 (D7e2) |
| 20306 | 0x4F52 | BASEEXPRESSION_SETBINDINGBROKEN | = 8 | 0x4F26 | - | `CMilBaseExpressionDuce::ProcessSetBindingBroken` | `{}`: no more values for the target, and the application told; 10240's 0xAA (D7e4) |
| 20307 | 0x4F53 | EXPRESSION_SETNODESINFO | = 52 | 0x4F27 | - | `CMilExpressionDuce::ProcessSetNodesInfo` | `{hNodeSection, cbNodes, ibNodes, maxStack, hCacheSection, cbCache, ibCache, fClearCache, cCacheEntries, fMustRecompute, outputType}`, once: the program and its cache in shared sections; 10240's 0xAC (D7e2) |
| 20308 | 0x4F54 | KEYFRAMEANIMATION_SETKEYFRAMEDATA | = 40 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetKeyframeData` | `{valueType, cKeyframes, hSection, ibKeyframes, cbKeyframes, delay, iterations, stopBehavior}`, once: 48-byte `MilKeyframe`s in a shared section; 10240's 0xAD (D7e3) |
| 20309 | 0x4F55 | KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES | >= 12 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessAddExpressionResources(ptr, len)` | `{cExpressions}` + base expression handles, appended; 10240's 0xAE (D7e3) |
| 20310 | 0x4F56 | KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE | = 24 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessUpdatePlaybackState` | `{state (0 stop, 1 play, 2 pause), qpcBegin (8), fNow}`; 10240's 0xAF (D7e3) |
| 20311 | 0x4F57 | NOTIFICATIONRESOURCE_SETCALLBACKID | = 12 | 0x4F25 | - | `CMilBaseExpressionDuce::ProcessSetCallbackId`, `CMilVisual::ProcessSetCallbackId` | `{callbackId}`: where the resource's notifications go, through the command's channel; 10240's 0xB2 (D7e4) |
| 20312 | 0x4F58 | VISUAL_SETPROPERTYCHANGEMASK | = 12 | 18 | - | `CMilVisual::ProcessSetPropertyChangeMask` | `{mask}`: bit n for property n's changes (the offset 24, the size 25); 10240's 0xB3 (D7e4) |
| 20313 | 0x4F59 | RESOURCE_SETSCALARPROPERTY | = 16 | any | - | `MilProperties::Set` | `{property, value}`; 19041's per-property float setters |
| 20314 | 0x4F5A | RESOURCE_SETVALUEPROPERTY | = 80 | any | - | `MilProperties::Set` | `{property, valueType, rgf[16]}`; 19041's per-property typed setters |
| 20315 | 0x4F5B | GEOMETRY_SETTRANSFORMRESOURCE | = 12 | 0x2B | - | `CMilGeometryGroupDuce::ProcessSetTransformResource` | `{hTransform}`; 19041's GEOMETRY_SETTRANSFORM (0xA2, transform handle) |
| 20316 | 0x4F5C | EFFECTGROUP_SETTRANSFORM3D | = 12 | 0x4F03 | - | `CMilEffectGroupDuce::ProcessSetTransform3D` | `{hTransform3D}`; 19041's EFFECTGROUP_SETTRANSFORM3D (0x20B) |
| 20317 | 0x4F5D | EFFECTGROUP_SETFLAGS | = 12 | 0x4F03 | - | `CMilEffectGroupDuce::ProcessSetFlags` | `{flags}`; 19041's EFFECTGROUP_SETFLAGS (0x20A) |
| 20318 | 0x4F5E | TRANSFORMGROUP_APPEND | >= 12 | 0x27 | - | `CMilTransformGroupDuce::ProcessAppend` | `{cbChildren}` + a list; 19041's TRANSFORMGROUP_APPENDCHILDREN (0x29D) |
| 20319 | 0x4F5F | TRANSFORM3DGROUP_APPEND | >= 12 | 0x4F02 | - | `CMilTransform3DGroupDuce::ProcessAppend` | `{cbChildren}` + a list; 19041's TRANSFORM3DGROUP_APPENDCHILDREN (0x29B) |
| 20320 | 0x4F60 | VISUAL_SETVISIBLE | = 12 | 18 | - | `CMilVisual::ProcessSetVisible` | `{fVisible}`; 19041's VISUAL_SETVISIBLE (0x1B2) |
| 20321 | 0x4F61 | RECTANGLEGEOMETRY_SETMODE | = 16 | 0x2C | - | `CMilRectangleGeometryDuce::ProcessSetMode` | `{fUseInset, fUseCornerRadius}`; 19041's RECTANGLEGEOMETRY_SETRECTANGLE inset/radius flags |
| 20322 | 0x4F62 | VISUALREFERENCECONTROLLER | = 12 | 0x4F29 | - | `CMilVisualReferenceControllerDuce::ProcessUpdate` | `{hVisual}`; 19041's VISUALREFERENCECONTROLLER (0x200) |
| 20323 | 0x4F63 | SPRITEVISUAL_SETBRUSH | = 12 | 18 | - | `CMilVisual::ProcessSetBrush` | `{hBrush}`; 19041's SPRITEVISUAL_SETBRUSH (0x17D) |
| 20324 | 0x4F64 | COLORBRUSH_SETCOLOR | = 24 | 0x4F2C | - | `CMilColorBrushDuce::ProcessSetColor` | `{color}`; 19041's COLORBRUSH_SETCOLOR (0x36) |
| 20325 | 0x4F65 | SURFACEBRUSH_SETSURFACE | = 28 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetSurface` | `{hSurface, rcSource[4]}`; 19041's SURFACEBRUSH_SETSURFACE (0x183) |
| 20326 | 0x4F66 | SURFACEBRUSH_SETSTRETCH | = 12 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetStretch` | `{stretch}`; 19041's SURFACEBRUSH_SETSTRETCH (0x182) |
| 20327 | 0x4F67 | SURFACEBRUSH_SETALIGNMENT | = 16 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetAlignment` | `{fVertical, ratio}`; 19041's SURFACEBRUSH_SET{HORIZONTAL,VERTICAL}ALIGNMENT |
| 20328 | 0x4F68 | SURFACEBRUSH_SETTRANSFORM | = 12 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetTransform` | `{hTransform}`; 19041's SURFACEBRUSH_SETTRANSFORM (0x184) |
| 20329 | 0x4F69 | SURFACEBRUSH_SETINTERPOLATION | = 12 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetInterpolation` | `{mode}`; 19041's SURFACEBRUSH_SETINTERPOLATIONMODE (0x180) |
| 20330 | 0x4F6A | NINEGRIDBRUSH_SETSOURCE | = 12 | 0x4F2E | - | `CMilNineGridBrushDuce::ProcessSetSource` | `{hSource}`; 19041's NINEGRIDBRUSH_SETSOURCE (0x114) |
| 20331 | 0x4F6B | NINEGRIDBRUSH_SETINSET | = 16 | 0x4F2E | - | `CMilNineGridBrushDuce::ProcessSetInset` | `{propId, value}`; 19041's NINEGRIDBRUSH_SETINSETPROPERTY (0x112) |
| 20332 | 0x4F6C | NINEGRIDBRUSH_SETHOLLOW | = 12 | 0x4F2E | - | `CMilNineGridBrushDuce::ProcessSetHollow` | `{fHollow}`; 19041's NINEGRIDBRUSH_SETISCENTERHOLLOW (0x113) |
| 20333 | 0x4F6D | MASKBRUSH_SETSOURCE | = 12 | 0x4F2F | - | `CMilMaskBrushDuce::ProcessSetSource` | `{hSource}`; 19041's MASKBRUSH_SETSOURCE (0x109) |
| 20334 | 0x4F6E | MASKBRUSH_SETMASK | = 12 | 0x4F2F | - | `CMilMaskBrushDuce::ProcessSetMask` | `{hMask}`; 19041's MASKBRUSH_SETMASK (0x108) |
| 20335 | 0x4F6F | EFFECTBRUSH_SETINPUT | = 16 | 0x4F31 | - | `CMilEffectBrushDuce::ProcessSetInput` | `{index, hBrush}`; 19041's EFFECTBRUSH_SETINPUT (0x8F) |
| 20336 | 0x4F70 | EFFECTBRUSH_SETPROPERTYSET | = 12 | 0x4F31 | - | `CMilEffectBrushDuce::ProcessSetPropertySet` | `{hPropertySet}`; 19041's EFFECTBRUSH_SETPROPERTYSET (0x90) |
| 20337 | 0x4F71 | REGIONGEOMETRY_SETRECTS | >= 12 | 0x4F32 | - | `CMilRegionGeometryDuce::ProcessSetRects` | `{fAppend}` + a list; 19041's REGIONGEOMETRY (0x1EE, 0x249, 0x24A) |
| 20338 | 0x4F72 | BASEEXPRESSION_SETTARGET19041 | = 40 | 0x4F26 | - | `CMilBaseExpressionDuce::ProcessSetTarget19041` | `{fHasTarget, hTarget, property, maskData, cMask, maskKind, outputType, outputKind}`; 19041's BASEEXPRESSION_SETTARGET (0x1A) |
| 20339 | 0x4F73 | EXPRESSION_SETREFERENCEINFO | >= 16 | 0x4F27 | - | `CMilExpressionDuce::ProcessSetReferenceInfo` | `{cRefs, cTotal}` + a list; 19041's EXPRESSION_SETREFERENCEINFO (0x95) |
| 20340 | 0x4F74 | EXPRESSION_SETSOURCES | >= 16 | 0x4F27 | - | `CMilExpressionDuce::ProcessSetSources` | `{cSources, cTotal}` + a list; 19041's EXPRESSION_SETSOURCES (0x96) |
| 20341 | 0x4F75 | EXPRESSION_SETNODESINFO19041 | = 44 | 0x4F27 | - | `CMilExpressionDuce::ProcessSetNodesInfo19041` | `{hNodeSection, cbNodes, ibNodes, hCacheSection, cbCache, ibCache, fClearCache, cCacheEntries, fMustRecompute}`; 19041's EXPRESSION_SETNODESINFO (0x94) |
| 20342 | 0x4F76 | KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 | = 52 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetKeyframeData19041` | `{cKeyframes, hSection, ibKeyframes, cbKeyframes, delay, iterationCount, direction, stopBehavior, colorSpace, hDriver, delayBehavior}`; 19041's KEYFRAMEANIMATION_SETKEYFRAMEDATA (0xE6) |
| 20343 | 0x4F77 | KEYFRAMEANIMATION_SETPLAYBACKRATE | = 12 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetPlaybackRate` | `{value}`; 19041's KEYFRAMEANIMATION_SETPLAYBACKRATE (0xE8) |
| 20344 | 0x4F78 | KEYFRAMEANIMATION_SETPROGRESS | = 12 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetProgress` | `{value}`; 19041's KEYFRAMEANIMATION_SETPROGRESS (0xE9) |
| 20345 | 0x4F79 | COMPOSITION_SETBACKDROPGLASS | = 52 | - | - | `CComposition::Composition_SetBackdropGlass` | `{glass colour, afterglow colour (scRGB), colour, afterglow and blur balances, fOpaqueBlend}`; from udwm (`CDesktopManager::UpdateBackdropGlass`, off Windows 7, after each change of theme or colorization): the glass DirectComposition's acrylic and backdrop brushes draw, as an accent's state 3 without its environment map (`../../docs/accent-plan.md` §9; `CDrawingContext::DrawBackdropBlur`). The composition keeps the last. Not 10240's or 19041's |
| 20346 | 0x4F7A | INTERACTION_SETINPUTSINK | = 32 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetInputSink` | `{hSink (8), hwnd (8), pointerQueues, pad}`: an input sink opened in this process (the decoder closes it after the command; the interaction keeps a duplicate), the window its mouse queue routes to, and which of touch and pen it has a queue for; 19041's 0xC9 (`CMilInteractionDuce.md`) |
| 20347 | 0x4F7B | INTERACTION_SETMOUSECONFIGURATION | = 12 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetMouseConfiguration` | `{flags}` (`MilInteractionMouse`, 0x100 drag); 19041's 0xCC, its one-group mouse form |
| 20348 | 0x4F7C | VISUAL_SETINTERACTION | = 12 | 18 | - | `CMilInteractionDuce::ProcessVisualSetInteraction` | `{hInteraction}`: an interaction (0x4F34), or 0 for none; 19041's 0x1A3 |
| 20349 | 0x4F7D | VISUAL_SETWINDOWBACKGROUNDTREATMENT | = 12 | 18 | - | `CMilVisual::ProcessSetWindowBackgroundTreatment` | `{hBrush}`: a composition brush (`TYPE_COMPOSITIONBRUSH`), or 0 for none; scopes descendant window-backdrop brushes to what lies under this visual (`../../docs/accent-plan.md` §10); 19041's 0x1B3 |
| 20350 | 0x4F7E | RESOURCE_SETUINT | = 16 | any | - | `CMilNode::ProcessSetUInt` | `{slot, value}`; a slot of the node (`CMilNode.md`) |
| 20351 | 0x4F7F | RESOURCE_SETREFERENCE | = 16 | any | - | `CMilNode::ProcessSetReference` | `{slot, hReference}`; a slot of the node (`CMilNode.md`) |
| 20352 | 0x4F80 | RESOURCE_SETARRAY | >= 20 | any | - | `CMilNode::ProcessSetArray` | `{slot, fAppend, cbArray}` + a list; a slot of the node (`CMilNode.md`) |
| 20353 | 0x4F81 | SURFACEBRUSH_SETSNAPTOPIXELS | = 12 | 0x4F2D | - | `CMilSurfaceBrushDuce::ProcessSetSnapToPixels` | `{fSnap, rgUnused[3]}`; 19041's SURFACEBRUSH_SETSNAPTOPIXELS (0x181) |
| 20354 | 0x4F82 | EFFECTTEMPLATE | = 20 | 0x4F48 | - | `CMilEffectTemplateDuce::ProcessUpdate` | `{hSection, ibDescription, cbDescription}`; 19041's COMPILEDEFFECTTEMPLATE (0x3B) |
| 20355 | 0x4F83 | EFFECTBRUSH_SETTEMPLATE | = 12 | 0x4F31 | - | `CMilEffectBrushDuce::ProcessSetTemplate` | `{hTemplate}`; 19041's EFFECTBRUSH_SETTEMPLATE (0x91) |
| 20356 | 0x4F84 | KEYFRAMEANIMATION_SETPATHDATA | >= 16 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetPathData` | `{fAppend, cPaths}` + a list; 19041's KEYFRAMEANIMATION_SETPATHDATA (0xE7) |
| 20357 | 0x4F85 | KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR | = 12 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetProgressBehavior` | `{fWithDelay}`; 19041's KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR (0xEA) |
| 20358 | 0x4F86 | KEYFRAMEANIMATION_SETSEEKSTATE | = 28 | 0x4F28 | - | `CMilKeyframeAnimationDuce::ProcessSetSeekState` | `{qpc, position, fNow}`; 19041's KEYFRAMEANIMATION_SETSEEKSTATE (0xEB) |
| 20359 | 0x4F87 | NATURALANIMATION_SETBOUNCEPARAMETERS | = 16 | 0x4F49 | - | `CMilNaturalAnimationDuce::ProcessSetBounceParameters` | `{rgParameters[2]}`; 19041's NATURALANIMATION_SETBOUNCEPARAMETERS (0x10C) |
| 20360 | 0x4F88 | NATURALANIMATION_SETCOMMONPARAMETERS | = 32 | 0x4F49 | - | `CMilNaturalAnimationDuce::ProcessSetCommonParameters` | `{delay, delayBehavior, stopBehavior, fNow, qpcBegin}`; 19041's NATURALANIMATION_SETCOMMONPARAMETERS (0x10D) |
| 20361 | 0x4F89 | NATURALANIMATION_SETSPRINGPARAMETERS | = 16 | 0x4F49 | - | `CMilNaturalAnimationDuce::ProcessSetSpringParameters` | 19041's NATURALANIMATION_SETSPRINGPARAMETERS (0x111) |
| 20362 | 0x4F8A | BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS | >= 12 | 0x4F26 | - | `CMilBaseExpressionDuce::ProcessAddInitialValueExpressions` | `{cExpressions}` + a list; 19041's BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS (0x17) |
| 20363 | 0x4F8B | BASEEXPRESSION_SETINITIALVALUEEXPRESSION | = 8 | 0x4F26 | - | `CMilBaseExpressionDuce::ProcessSetInitialValueExpression` | 19041's 0x19 (it is another one's initial value) |
| 20364 | 0x4F8C | INTERACTIONTRACKER_SETREQUESTEDPOSITION | = 28 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetRequestedPosition` | `{x, y, clamping, update, requestId}`; 19041's INTERACTIONTRACKER_SETREQUESTEDPOSITION (0xE0) |
| 20365 | 0x4F8D | INTERACTIONTRACKER_SETREQUESTEDDELTAPOSITION | = 28 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetRequestedDeltaPosition` | 19041's INTERACTIONTRACKER_SETREQUESTEDDELTAPOSITION (0xDF) |
| 20366 | 0x4F8E | INTERACTIONTRACKER_SETREQUESTEDSCALE | = 24 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetRequestedScale` | `{value, rgCenter[2], requestId}`; 19041's INTERACTIONTRACKER_SETREQUESTEDSCALE (0xE2) |
| 20367 | 0x4F8F | INTERACTIONTRACKER_SETPOSITIONANIMATION | = 32 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetRequestedPositionAnimation` | `{fNotify, hAnimation, rgCenter[2], requestId}`; 19041's INTERACTIONTRACKER_SETREQUESTEDPOSITIONANIMATION (0xE1) |
| 20368 | 0x4F90 | INTERACTIONTRACKER_SETSCALEANIMATION | = 32 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetRequestedScaleAnimation` | 19041's INTERACTIONTRACKER_SETREQUESTEDSCALEANIMATION (0xE3) |
| 20369 | 0x4F91 | INTERACTIONTRACKER_APPLYPOSITIONIMPULSE | = 20 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessApplyPositionImpulse` | `{x, y, requestId}`; 19041's INTERACTIONTRACKER_APPLYPOSITIONIMPULSE (0xCF) |
| 20370 | 0x4F92 | INTERACTIONTRACKER_APPLYSCALEIMPULSE | = 24 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessApplyScaleImpulse` | 19041's INTERACTIONTRACKER_APPLYSCALEIMPULSE (0xD1) |
| 20371 | 0x4F93 | INTERACTIONTRACKER_APPLYPOSITIONSHIFT | >= 12 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessApplyPositionShift` | `{cShifts}` + a list; 19041's INTERACTIONTRACKER_APPLYPOSITIONSHIFT (0xD0) |
| 20372 | 0x4F94 | INTERACTIONTRACKER_SETCALLBACKMASK | = 12 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetCallbackMask` | `{mask}`; 19041's INTERACTIONTRACKER_SETCALLBACKPROPERTYIDSET (0xD4) |
| 20373 | 0x4F95 | INTERACTIONTRACKER_SETDECAYRATES | = 20 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetDecayRates` | `{rgRates[3]}`; 19041's INTERACTIONTRACKER_SETINERTIADECAYRATES (0xD7) |
| 20374 | 0x4F96 | INTERACTIONTRACKER_SETINERTIAMODIFIERS | >= 20 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetInertiaModifiers` | `{modifier, hCondition, cbKinds}` + a list; 19041's INTERACTIONTRACKER_SETINERTIAMODIFIERANIMATIONS (0xD8) |
| 20375 | 0x4F97 | INTERACTIONTRACKER_SETCENTERPOINTX | = 12 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetInertiaCenterPoint` | `{hCondition}`; 19041's INTERACTIONTRACKER_SETINERTIACENTERPOINTX (0xD5) |
| 20376 | 0x4F98 | INTERACTIONTRACKER_SETCENTERPOINTY | = 12 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetInertiaCenterPoint` | 19041's INTERACTIONTRACKER_SETINERTIACENTERPOINTY (0xD6) |
| 20377 | 0x4F99 | INTERACTIONTRACKER_DWMSTARTED | = 24 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessDwmStarted` | `{fRestore, x, y, scale}`; 19041's INTERACTIONTRACKER_DWMSTARTED (0xD3) |
| 20378 | 0x4F9A | INTERACTIONTRACKER_DWMRESTARTCOMPLETED | = 8 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessDwmRestartCompleted` | 19041's INTERACTIONTRACKER_DWMRESTARTCOMPLETED (0xD2) |
| 20379 | 0x4F9B | CONDITIONALEXPRESSION_ADDCONDITIONS | >= 12 | 0x4F4D | - | `CMilConditionalExpressionDuce::ProcessAddConditions` | `{cConditions}` + a list; 19041's CONDITIONALEXPRESSION, conditions (0x77) |
| 20380 | 0x4F9C | CONDITIONALEXPRESSION_SETDEFAULT | = 12 | 0x4F4D | - | `CMilConditionalExpressionDuce::ProcessSetDefault` | `{hDefault}`; 19041's CONDITIONALEXPRESSION, the default (0x78) |
| 20381 | 0x4F9D | CONDITIONALEXPRESSION_SETSELECTION | = 12 | 0x4F4D | - | `CMilConditionalExpressionDuce::ProcessSetSelection` | `{selection}`; 19041's CONDITIONALEXPRESSION, the selection (0x79) |
| 20382 | 0x4F9E | INTERACTIONTRACKER_SETBINDING | = 16 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetBinding` | `{hOther, axes}`; 19041's INTERACTIONTRACKERBINDINGMANAGER_SETTRACKERBINDINGMODE (0xE4) |
| 20383 | 0x4F9F | INTERACTION_SETPROCESS | = 12 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetProcess` | `{processId}`; 19041's INTERACTION_CREATIONCOMMAND (0xCB) |
| 20384 | 0x4FA0 | INTERACTION_SETPOINTERCONFIGURATION | = 20 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetPointerConfiguration` | `{input, group, flags}`; 19041's INTERACTION_UPDATECONFIGURATION (0xCC), not mouse |
| 20385 | 0x4FA1 | INTERACTION_SETRAILS | = 16 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetRails` | `{rgfRails[2]}`; 19041's INTERACTION_UPDATERAILS (0xCE) |
| 20386 | 0x4FA2 | INTERACTION_CAPTURE | = 24 | 0x4F34 | - | `CMilInteractionDuce::ProcessCapture` | `{pointerId, time}`; 19041's INTERACTION_CAPTUREMANIPULATIONINCOMPOSITOR (0xC5) |
| 20387 | 0x4FA3 | INTERACTIONSOURCE_SETMODIFIERS | = 28 | 0x4F4F | - | `CMilInteractionSourceDuce::ProcessSetModifiers` | `{rghCenter[2], rghDelta[3]}`; 19041's MANIPULATION_SETSOURCEMODIFIERS (0x103) |
| 20388 | 0x4FA4 | INTERACTIONSOURCE_SETSETTINGS | = 32 | 0x4F4F | - | `CMilInteractionSourceDuce::ProcessSetSettings` | `{rgfInertia[3], rgChaining[3]}`; 19041's MANIPULATION_UPDATESETTINGS (0x105) |
| 20389 | 0x4FA5 | INTERACTIONTRACKER_SETSOURCES | >= 12 | 0x4F4E | - | `CMilInteractionTrackerDuce::ProcessSetSources` | `{cSources}` + a list; 19041's INTERACTIONTRACKER_SETMANIPULATIONS (0xDA) |
| 20390 | 0x4FA6 | INTERACTION_SETHOVERSOURCE | = 12 | 0x4F34 | - | `CMilInteractionDuce::ProcessSetHoverSource` | `{hSource}`; 19041's INTERACTION_SETHOVERSOURCE (0xC8) |

Not handled (error `0x88980403`, line 3792): 0, 0x68-0x79 (104-121), 0x8E-0x4EFF, and OpenDWM's range past its last
command.

**Resource types** (`CResourceFactory::Create`; full table with sizes in `CResourceFactory.md`): 0x01 Scene3D, 0x03 matrix camera,
0x05 Model3D group, 0x07 ambient light, 0x08 GeometryModel3D, 0x0A MeshGeometry3D, 0x0C MeshGeometry2D, 0x0D Geometry2D group,
0x10 MatrixTransform3D, 0x11 glyph cache, 0x12 visual, 0x13 window node, 0x14 glyph run, 0x15 render data, 0x18/0x19 HWND render
target, 0x1A/0x1B window render target, 0x1C–0x22 values (double, colour, point, rect, size, 3x2 matrix, colour transform), 0x23
off-screen render target, 0x25 cached visual image, 0x27 transform group, 0x28 translate, 0x29 scale, 0x2A matrix transform,
0x2C rectangle geometry, 0x2D combined geometry, 0x2E path geometry, 0x30 solid brush, 0x32 linear gradient brush, 0x34 image brush,
0x35 visual group, 0x36 bitmap, 0x37 flip chain, 0x38 GDI sprite bitmap, 0x39 DX flip-model surface. OpenDWM's own
(`0x4F00`–`0x4FFF`): 0x4F00 translate 3D, 0x4F01 rotate 3D, 0x4F02 3D transform group, 0x4F0F scale 3D, 0x4F12 3D
transform of components (all five 3D transforms, 0x0E), 0x4F10 rotate and 0x4F11 skew (2D transforms, 0x26), 0x4F13
clip group (a geometry, 0x2B), 0x4F03 effect group, 0x4F04 shared section, 0x4F05 primitive group, 0x4F06 composition-surface bitmap,
0x4F14 primitive colour, 0x4F15 primitive (Windows.UI.Composition's content, a DComp content), 0x4F08
animation, 0x4F09 manipulation transform (a 2D transform, 0x26), the filter effects (all `CMilFilterEffectDuce`,
`FilterEffects.md`): 0x4F0B Gaussian blur, 0x4F0C colour matrix, 0x4F0D hue rotation, 0x4F0E saturation, 0x4F16
brightness, 0x4F17 shadow, 0x4F18 turbulence, 0x4F19 flood, 0x4F1A arithmetic composite, 0x4F1B linear transfer, 0x4F1C
table transfer, 0x4F1D composite, 0x4F1E blend, 0x4F1F affine transform; 0x4F20 hwnd bitmap; 0x4F22 scalar, 0x4F23
animation trigger, 0x4F24 property bag (D7e1); 0x4F27 expression (D7e2), 0x4F28 keyframe animation (D7e3); 19041's
composition brushes 0x4F2C colour, 0x4F2D surface, 0x4F2E nine-grid, 0x4F2F mask, 0x4F30 backdrop, 0x4F31 effect (all
0x4F2B, abstract) and 0x4F33 window backdrop (a backdrop, 0x4F30; `../../docs/accent-plan.md` §10); 0x4F34
interaction (19041's drag interactions, `CMilInteractionDuce.md`); 0x4F35 proxy geometry (a clip group, 0x4F13,
`CMilProxyGeometryDuce.md`); 19041's state (nodes, `CMilNode.md`): 0x4F36 gradient stop, 0x4F38 linear and 0x4F39 radial
gradient (both 0x4F37, abstract), 0x4F3A ellipse, 0x4F3B line and 0x4F3C path geometry, 0x4F3E sprite and 0x4F3F container
shape (both 0x4F3D, abstract), 0x4F40 view box, 0x4F41 visual surface, 0x4F42 drop shadow, 0x4F44 ambient, 0x4F45 distant,
0x4F46 point and 0x4F47 spot light (all 0x4F43, abstract), 0x4F4A shadow caster, 0x4F4B receiver and 0x4F4C scene; 0x4F48 effect
template (`EffectGraph.md`), 0x4F49 natural animation, 0x4F4D conditional expression, 0x4F4E interaction tracker, 0x4F4F
interaction source (`CMilInteractionTrackerDuce.md`), 0x4F50 hover pointer source (`CMilInteractionDuce.md`); 0x4F07 (DComp content: a primitive group, a composition-surface bitmap, a
primitive or an hwnd bitmap), 0x4F0A (a filter effect), 0x4F21 (a base animation: an animation or a scalar,
`CMilBaseAnimationDuce.md`), 0x4F25 (a notification resource: a base expression or a visual) and 0x4F26 (a base
expression: an expression or a keyframe animation, `CMilBaseExpressionDuce.md`) are abstract. Other values fail with `0x88980403`.

## 6. Handles and the slave resource graph

- `CMilSlaveHandleTable` (one per server channel) embeds a `HANDLE_TABLE` of 16-byte entries `{type, CMilSlaveResource*}`
  (1024-slot growth, 2^26 cap). `CreateEmptyResource` (op 10) calls `CResourceFactory::Create`; `DuplicateHandle` (op 12) shares
  a resource with another channel; `ReleaseHandleTableEntries` runs at channel shutdown. `CMilCyclicResourceListEntry` breaks
  reference cycles between group resources.
- Every resource is `CMILCOMBase` + `CMilSlaveResource`:
  - `+0x10`: dependents, a `CPtrArrayBase`.
  - `+0x18`: flags. Bit 0 = cache dirty (transforms, geometries); bits 1–2 = re-entrancy counter used by `NotifyOnChanged`
    and the graph walks.
- **Notifier model.** `RegisterNotifier(dep, src)` adds `dep` to `src`'s dependents and AddRefs `src`. `NotifyOnChanged(src)`
  calls `src->OnChanged()` (vtable `+0x40`) and recurses into the dependents if it returns non-zero. Every `ProcessUpdate`
  ends with `NotifyOnChanged(this)`. Geometries and transforms set their dirty bit and return 1; visuals call
  `PropagateFlags` and return 0.
- **Sub-resource references in records** (render data and similar) are stored as indices into a per-object
  `DynArray<CMilSlaveResource*>` (`AddHandleToArrayAndReplace`; index 0 = NULL).
- **Values.** `TMilSlaveValue<T, CMD, type>` holds one value at `+0x20`. Consumers use
  `GetCurrentValue<T>(default, res, type, out)`: the default when unbound, `E_INVALIDARG` on a type mismatch.
- **Folded bodies.** Vtables share a few COMDAT-folded bodies whose PDB names belong to unrelated classes. Read them as:
  `0x7FF4E0B44A8` `return S_OK` (also export `MilConnection_RecordUCE`), `0x7FF4E0B44CC` void no-op (also export
  `MilCoreClientIsDwm`), `0x7FF4E146754` `return E_UNEXPECTED`, `0x7FF4E155628` `return E_NOTIMPL`.

## 7. Visual tree and render data

- `CMilVisual` (0xE8 bytes, type 0x12; `CMilVisual.md`): children, offset, transform (`+0x60`), clip (`+0x68`), opacity
  (`+0x70`), colour transform (`+0x58`), render options, render parameters, and content (`CMilSlaveRenderData`). It implements
  `IGraphNode` at `+0x20`; the walkers use the counter bits so that each node is entered once per walk.
- Flag bytes shared by the walkers (full table in dwmcore.md §19, to merge into `CMilVisual.md`): `+0x48` (self
  dirty, subtree needs visit, dirty-region root, culled, has transform/offset/clip, own content, subtree content, occluded),
  `+0x49`, `+0x4C` render options, `+0x50` "open in the drawing context", bounds at `+0x38`, occlusion id at `+0x98`.
- Visual virtuals used by the render pass: `+0x80 GetContentBounds`, `+0x88 CollectOcclusion`, `+0x90 RenderContent`,
  `+0x98 CollectAdditionalDirtyRegion`.
- **Render data** (op 25; `CMilSlaveRenderData.md`): a stream of `{DWORD cb; DWORD op; payload}` records, record ops 104–120:

  | Op | Instruction |
  |---|---|
  | 104 | draw bitmap |
  | 105 | draw glass |
  | 106 | draw mesh 2D |
  | 107 | occlusion rectangle (a no-op in SP1) |
  | 108 | draw visual |
  | 109 / 110 | rectangle |
  | 111 | geometry |
  | 112 / 113 | image |
  | 114 | glyph run |
  | 115 | scene 3D |
  | 116 | push clip |
  | 117 / 118 | push opacity |
  | 119 | push transform |
  | 120 | pop |

  `Draw(ctx)` replays the stream through the `IDrawingContext` virtuals, whose slot table is in the same doc.
- Visual groups (op 65, magnifier filter lists) attach a contextualized-opacity render parameter to each member visual.
  Cached visual images (ops 131 and 103) render a subtree offscreen, for thumbnails and live previews.
- 3D: `CMilScene3DDuce` (instruction 115) draws through `CDrawingContext::Begin3D/End3D`, using a camera, a model group,
  geometry models, meshes and an ambient light (§5 opcodes 122–127). Flip3D is the only user.

## 8. Redirected windows (contract with dwmredir)

- `CWindowNode` (0x2C8 bytes, type 0x13, also a visual) shows one redirected window. Keys: the 64-bit sprite key (`+0x118`,
  from dwmredir) and the host key (`+0x110`). `CWindowManager` (`composition +0xC0`) maps keys to nodes and render targets
  (RTL tables). The node holds a counted reference to its composition (`+0x120`).
- Content sources, in the order `RenderContent` tries them:
  - the GDI sprite (`CMilGdiSpriteBitmap`, `+0x1A8`)
  - the DX flip chain (`+0x238`), with a last-known-good copy at `+0x240`
  - the DX flip-model surface (`+0x250`)
  - logical surfaces A/B (`+0x1D0`/`+0x1D8`)

  Protected content paints black.
- DX updates: op 49 records a `PendingDxUpdate` under the present token (RTL table at `+0x160`).
  `CPresentHistory` / `CSurfaceManager` complete it in `ProcessPresentHistoryToken`, which adds dirty rectangles and releases
  the responses.
- GDI sprites: dwmredir draws into a shared section. `CMilGdiSpriteBitmap` maps it to a logical surface
  (`CLogicalSurfaceHandleMap`) and opens a DXGI shared handle on each device that draws it. `CBitmapOfDeviceBitmaps` keeps one
  `DeviceBitmapInfo` (96 bytes, valid region) per device copy; a write invalidates the other copies.
- `CMilSurfaceManager` (`IMilRedirectedGDISurfaceManager`) maps `HLSURF` to `CMilRedirectedGDISurface`. `CSurfaceManager`
  (`g_SfmSurfaceManager`) opens DX swap chains by shared handle (`SfmDxOpenSwapChain`) and tracks present-history tokens.
- Flip model: `CFlipChain` (a `CMilSlaveBitmap`, ops 92–99) holds client buffers as `CBitmapOfDeviceBitmaps`. It exchanges
  timing and shared handles with DWM through two MROW rows (`_DWM_TIMING_INFO_EX`, `SharedBufferDataFlipChain`) and completes
  buffers on present tokens.
- Kernel entry points used here (win32k/dxgkrnl, imported through user32/gdi32; most by ordinal, `Globals.md` §1.7): `SfmDx*`,
  `DwmHLSurf*`, `DwmGetRedirectionStyle`, `DwmGetNotificationTokens`, `DwmGetSurfaceData`, `DwmGetDxRgn`.

Verified behaviour on the real DWM (layer 10, `Plan.md`): `MAGN_UPDATE_TEXTURES_PARAM` carries `x, y, scaleX, scaleY, dx, dy`. The magnifier client's view is an
offscreen target rendered with that scale, so `CSlaveOffScreenRenderTarget` is on the normal desktop path as soon as a Magnification window exists.

## 9. Threads, partitions and the frame loop

Re-implemented in layer 6 (class docs: `CPartitionManager`, `Partition`, `CPartitionThread`, `CPartitionScheduler`,
`CPartitionVerticalBlankScheduler`, `CFrameInfo`, `FRAME_TIME_INFO`, `CRateInfo`, `CTuningParameters`, `CScheduleStatistics`,
`CDiagnosticFeedback`, `CCompositionTimeLimits`, `CCrossThreadComposition`, `CPresentHistory`, `CMrowReader`).

- **Threads.**
  - Client threads (udwm's UI thread, dwmredir) record commands and submit batches.
  - The receive path: the client's own thread (Windows 7 also had `CMilTsTransport::BackChannelThread` for remote sessions,
    removed by D8; §4).
  - One worker of `CPartitionManager` composes, presents and handles zombies for every partition. Cross-thread compositions process
    their batches on it; same-thread ones on the submitting thread (`CSameThreadComposition::SubmitBatch`).
  - PORT10, build 15063 and later: the Master Input Thread (`src/platform/MitInput.h`), win32k's hit tests for udwm's extended frames
    (`MilInput_Start`/`MilInput_Stop`/`MilInput_RequestCursorUpdate`, OpenDWM's exports @55-57). On 19041-19045 in the session DWM it
    also hosts the system input service (`ISM.dll`) and runs until the process ends (`../docs/win10-19041-plan.md` §8.5).
  - PORT10, drag regions (`src/platform/DragRegions.h`, 19041's `DCompositionAttachMouseDragToHwnd`): after each presented
    frame, or a change of an interaction (`CMilInteractionDuce`), the composition thread snapshots each top-level window
    node that holds the visual of an interaction that takes the mouse, front to back, as 19041's hit test passes over and
    hits it. udwm's MIT hit test asks `MilInput_HitTestMouse` (@58) as the mouse moves or a button goes down over that
    window: a point whose first content lies under an interaction that takes it goes to the interaction's sink, with its
    top-level window (`../../docs/win10-19041-plan.md` §6, 2026-12-19 and 2026-12-23). The composition thread also tells
    win32k each sink's transform that changed (`NtUpdateInputSinkTransforms`): the sink's window gets the pointer by it. For the wheel, touch and pen it asks `MilInput_HitTestInteraction` (@59), which names the interaction that
    takes the input by an id of ours; `InteractionInput` then hears it (`CMilInteractionTrackerDuce.md`). A wheel that goes
    to a sink's window with the mouse, and touch or pen that goes to one, have id 0. Every hit test also
    gives the interactions under the point their hover point (`DragRegions::HitTestHover`).
- **Start-up.** dwmredir creates the manager with `MilCompositionEngine_InitializePartitionManager(0, its DX event, Thread)`;
  dwm.exe then switches it to the vblank scheduler with `MilCompositionEngine_UpdateSchedulerSettings(priority, VerticalBlank)`, which
  stops the old worker and starts the new one (`Globals.md` §2.3).
- **Partitions** are the compositions' `Partition` sub-objects (`CComposition + 0x10`). The manager's lock guards their state flags
  (`Partition + 0x1C`, written only by `CPartitionManager::SetPartitionState`) and the active list, which holds a reference on each
  partition with work:

  | Bit | Meaning |
  |---|---|
  | 0x01 | batches pending |
  | 0x02 | composition pass |
  | 0x04 | render |
  | 0x08 | present |
  | 0x10 | in the active list |
  | 0x20 | busy (a worker has it) |
  | 0x40 | zombie (for good) |
  | 0x80 | zombie notification pending |

  `GetWork` takes the first partition that is not busy, preferring a zombie notification (work 3), then render (1), then present (2);
  0 stops the worker. With none it waits as the scheduler type says and then turns the batch and composition-pass flags into render
  work (`ActivateDeferredPartitions`). With dwmredir's DX event the wait also covers the DX events: one of them (or a timeout) gives
  every surface-notification partition a composition pass.
- **Scheduler types** (`MilScheduleType`, names guessed):
  - 1 `Thread`: `CPartitionThread`, renders when there is work.
  - 2 `Timer`: `CPartitionScheduler`, paced by a 1 ms periodic waitable timer.
  - 3 `VerticalBlank`: `CPartitionVerticalBlankScheduler` (0x5A40 bytes). The desktop uses this one.
- **Batch delivery.** A same-thread composition runs `ProcessPartitionCommand` inline. A cross-thread composition pushes the batch onto
  its lock-free SLIST (`ScheduleBatchProcessing` → `EnqueueBatch`, batches flag, event set); the frame's `OnBeginComposition` takes the
  list under the manager's lock, reverses it and processes the batches in submission order. A zombie refuses command batches (the channel
  gets `PartitionIsZombie`, the submitter's sync flush is released). Batch kinds: 1 commands, 2/3 attach/detach a channel, 4/5 surface
  notifications on/off.
- **A frame** (`CPartitionVerticalBlankScheduler::Run`, 0x7FF4E0B25DC; `CPartitionVerticalBlankScheduler.md`):
  1. `WaitForWork`, then until this refresh is a render time: `WaitForVBlank` (the desktop target's vblank wait and the next-vsync
     estimate; with no display the thread sleeps to the estimate, which paces it), `UpdateTimes` (the present statistics,
     `RetireFrames`, the vsync info), and `PresentFrame` of the previous frame once its render start has come.
  2. `ProcessFrame`: `ComputeFrameTime` (target refresh, frame number, display time, render start), the tuning's deadlines, `Render` →
     `Partition::Compose` → `CComposition::ProcessComposition`:
     - the display state (`CDisplayManager::UpdateDisplayState`; a changed display set releases the targets)
     - OpenDWM: the frame's time (`CComposition::SetFrameTime`: the frame record's display time, else now), the clock of
       OpenDWM's animations (`CMilAnimationDuce.md`)
     - `OnBeginComposition` (the cross-thread batches), `ProcessPresentHistory` (the DX present-history tokens)
     - `CheckDeviceState` → the rendering status (0 rendering, 1 not, 2 occluded; MMCSS joined and left accordingly)
     - `Render`: `CMilScheduleManager::Tick`, the flip chains' animation values (OpenDWM: then the animations, last
       registered first), `CRenderTargetManager::Render` (§10)
     - `OnEndComposition`: round trips, another pass while something waits (OpenDWM: or an animation runs), the window managers' dependent partitions, the memory use
  3. `RecordStatistics`, `PresentFrame` (`CRenderTargetManager::Present`, then the post-present responses: async flush and capture
     replies), `CTuningParameters::AdjustRate`, `CCompositionTimeLimits::CheckTimes`; the composed event (`DwmComposedEvent_<id>`) is
     pulsed, the unused present-history tokens are collected, and `UpdateDwmTimingInfo` publishes the timing.
  4. Presented frames retire when every display's present statistics confirm them (or after a second); retiring checks for a glitch,
     feeds `CDiagnosticFeedback` and confirms the frame's tokens to win32k (`SfmDxSetSwapChainStats`, `DwmHLsurfSetUpdatedId`).
- **Round trips and flushes.** `TRANSPORT_ROUNDTRIPREQUEST` is answered (`RoundTripReply`) once the frame after the current one is
  confirmed or skipped; a scheduler reset answers every waiting one. Sync flushes are answered after each frame (`FlushChannels`),
  except while a capture waits for presents. `TRANSPORT_ASYNCFLUSH` is answered (`AsyncFlushReply`) after the next present, once the
  DX updates outstanding at the flush have been presented (`CPresentHistory`, `ResponseItem`).
- **Timing publication.** The 316-byte `_DWM_TIMING_INFO_EX` (the public 292-byte `DWM_TIMING_INFO` plus 24 bytes) goes into a
  two-row lock-free MROW (`CLocalMrowWriter`): wrapper header `{WORD Read @+0x18; WORD Pending @+0x1A; LONG readers @+0x1C}`, rows at
  `+0x20` / `+0x15C`. The writer fills the row that is not Read and publishes it as Pending with one CAS; a sole reader promotes
  Pending to Read under the write lock. dwmredir reads it through `MilCompositionEngine_GetFeedbackReader` (the `CMrowReader` vtable).
- **Rate adaptation.** `CTuningParameters` (three schemes: default, `MoveSize`, `Video`, chosen by the client) compares the
  `CScheduleStatistics` windows with its thresholds after a settling period and renders every refresh more or fewer
  (`CRateInfo::AdjustComposeRate`). `CCompositionTimeLimits` sends `CompositionExceeded` when composing takes too much of the time.
- **MMCSS.** `CMmcssTask` holds the 144-byte `DWM_MMTASK` (opcode 6). The composition thread joins the task while rendering and leaves
  it when the output is occluded.
- **Zombies and shutdown.** A failed frame zombifies the partition (`ZombifyPartitionAndCompleteProcessing`: the status becomes the
  failure or `UCEERR_RENDERTHREADFAILURE`); the next `GetWork` hands it out for `HandleZombiePartition`, which releases its resources
  and tells every attached channel (`PartitionIsZombie`; retried while that fails). `ReleasePartitionManager` stops the worker
  (`StopWorkerThreads`: stop flag, event, wait) and releases the remaining partitions.
- **Diagnostics.** `PartitionManagerLog` keeps the last 1024 scheduling events in a ring (`Partition.md`); `CMediaControl` publishes the
  frame rate and the compose share for external tools when `EnableDebugControl` is set. The scheduler's ETW events are layer 11.
- **Tests:** `Scheduler_PartitionStateMachine`, `Scheduler_WorkerThreads` (a fake vblank source), `Scheduler_CrossThreadVBlankComposition`,
  `Scheduler_MrowNoTornRows`, `Scheduler_MmcssTask`, `Scheduler_PresentHistoryResponses`, and the `Diff_*` tests of the rate, tuning,
  statistics, diagnostics, time-limit and frame-math classes.

## 10. The render pass

(dwmcore.md §19; `CDrawingContext.md`)

1. `CDrawingContext::BeginFrame(rt, mode, matrix)`.
2. `CDrawingContext::Render`:
   - **PreCompute.** `CPreComputeContext` walks the visual tree (`CGraphIterator`). Per visual it updates the flags and
     bounds, pushes offset/transform/clip, and gets content bounds through a dry run (`CContentBounder` replays the render
     data into `CSwRenderTargetGetBounds`, a bounds-only target). Old and new bounds go into `CDirtyRegion2` (at most 8
     clusters, annotated per visual).
   - Then either one full `DrawVisualTree` (forced, or dirty regions disabled), or, per dirty rectangle:
     - optional occlusion (`COcclusionContext`: a reverse walk assigning z-ids, coverage in `CArrayBasedCoverageSet`)
     - the visible part (`GetOccludedDirtyRegion`)
     - copy-forward of unchanged pixels (`CopyFrontToBackBuffer`)
     - `DrawVisualTree` with the drawing context as the walk sink
   - The output dirty rectangles (up to 8) go to the target for present.
3. `EndFrame`.

- **Walk protocol** (all walkers): `EnterNode` → `PreSubgraph(&descend)` → children → `PostSubgraph` → `LeaveNode`.
- **Drawing state.** `CContextState` (matrix, aliased clip, lights) is synced lazily. A kind stack (clip, transform, layer,
  render options) keeps push/pop balanced.
- **Brushes.** `CBrushRealizer` family:
  - immediate (solid / null for bounds targets)
  - resource (`CMilBrushDuce`)
  - intermediate: viewport-aligned (cached in `CBrushIntermediateCache`) or device-aligned (uncached). Intermediates create
    a surface and a child drawing context.
- **Layers.** `PushLayer` creates an intermediate target through the target's `IRenderTargetCreator`. `PopLayer` composites
  it with a `CEffectList` (alpha scale, colour transform).
- **Glass.** `DrawGlass`: solid `DrawPath` when opaque, otherwise `BlurShapes` on the target (`CBlurEffect`, a D3D10
  separable blur with up to 8 taps per direction). With occlusion on, only the visible glass region is blurred. The colour
  comes from `CCapturedGlassColorizationParameters`.

## 11. Render targets, displays and presentation

(dwmcore.md §19; `CBaseRenderTarget.md` has the shared slot table)

- **Interfaces:**
  - `IMILRenderTarget`: the primary vtable. Drawing slots `+0x68..+0x98`, `GetType` at `+0xD0` (1024 real, 512 dummy,
    256 bounds-only).
  - `IRenderTargetCreator`: `+0x08`.
  - `IMILRenderTargetHWND`: desktop, `+0x40`.
  - `IRenderTargetHWNDInternal`: per display target, `+0x570`.
  - `IRenderTargetInternal`.
- **Hierarchy:**
  - Server resources: `CRenderTarget` → `CSlaveHWndRenderTarget` (types 0x18/0x19), `CWindowRenderTarget` (0x1A/0x1B),
    `CSlaveOffScreenRenderTarget` (0x23).
  - Drawing targets: `CBaseRenderTarget` → `CBaseSurfaceRenderTarget` (layer stack) → `CHwSurfaceRenderTarget` →
    `CHwTextureRenderTarget` / `CHwDisplayRenderTarget` (→ `CHwHWNDRenderTarget`, `CHwFullScreenRenderTarget`).
  - Per-display fan-out: `CMetaRenderTarget` → `CDesktopRenderTarget` (→ HWND / full-screen variants),
    `CMetaBitmapRenderTarget`. `CMetaIterator` replays every call per display with offset and clip.
- **Displays.** `CDisplayManager::UpdateDisplayState` runs once per frame. It rebuilds the `CDisplaySet` snapshot when the
  generations differ: `QueryDisplayConfig`, `EnumDisplayDevicesW`, `EnumDisplayMonitors`, DXGI adapters/outputs
  (`CDXGIEnumeration`), D3DKMT. It tries up to 5 times, with a `10*i*i` ms backoff. A mode change releases the targets; device
  loss (`MILERR_DISPLAYSTATEINVALID`, `MILERR_NO_HARDWARE_DEVICE`) rebuilds the desktop target.
- **Present chain:** `CSlaveHWndRenderTarget::Present` → `CDesktopRenderTarget::Present` (dirty rectangle per display) →
  `CHwDisplayRenderTarget::Present` (`ShouldPresent`) → `CD3DDeviceLevel1::Present` on a `CSwapChainBase`:
  `CStandardSwapChain` over `IDXGISwapChain`, or `CDWMSwapChain` over the private `IDXGISwapChainDWM`, created through
  `IDXGIFactoryDWM` (IID `713f394e-92ca-47e7-ab81-1159c2791e54`). Device-lost codes are recorded and suppressed so the frame
  continues. `DXGI_STATUS_OCCLUDED` is tracked per display in full screen.
- **Desktop Duplication** (OpenDWM, 10240 only; `src/platform/Duplication.h`). Since Windows 8 the kernel has no image of
  its own for `IDXGIOutput1::DuplicateOutput`: the DWM presents each frame to it. A full-screen display target owns a
  `DesktopDuplication`. At each present, while the kernel has a duplication of the display's output
  (`IDXGIOutputDWM::HasDDAClient`), the frame's invalid rectangles are copied from the back buffer into a one-buffer
  chain of `IDXGIFactoryDWM2::CreateSwapChainDDA`, and `PresentDWM` sends them, with the rectangles as dirty
  rectangles, to `D3DKMTOutputDuplPresent`. A new client gets the whole frame. 10240's dwmcore renders the desktop a
  second time into that chain instead (`CHwndRenderTargetDDA`); the clients see the same. The kernel's
  `PARTITION_FORCERENDER` (opcode 5, sent when a client arrives) makes the desktop render all of its next frame
  (`DComp10240.inl`).
- **Swap chain descriptor** (`CDisplay::CalcSwapChainParameters`):
  - format `B8G8R8A8_UNORM`
  - usage `0x20`, or `0x70` with newer drivers
  - 1 or 2 buffers
  - DISCARD or SEQUENTIAL
  - `NONPREROTATED` for rotated displays
- `CHwSurfaceRenderTargetSharedData` (embedded in each device at `+0x18`) holds what all targets on a device share: brush
  pool and cache, destination-texture pool, solid colour sources, blur and diffuse shaders, and the shaders created from the
  precompiled blobs.
- **Magnifier.** `CSlaveOffScreenRenderTarget` (ops 75–80) renders a visual group into a `CMetaBitmapRenderTarget` (one
  texture per display). Captures reply through a file mapping (`CCaptureBitmap`).
- **Per-display registry settings:** `Software\Microsoft\Avalon.Graphics\<display>`. `PixelStructure` and `GammaLevel` are
  read from HKLM; `ClearTypeLevel` and `TextContrastLevel` from HKCU. Gamma ramps are 512-byte tables per level (0–12), from
  `CGammaHandler`.

## 12. The D3D device layer and HW pipeline

(dwmcore.md §19; `CD3DDeviceLevel1.md`, `CHwTVertexBuffer.md`, `CHwShaderPipeline.md`)

- **Device chain:**
  - `CD3DModuleLoader` (singleton) loads `d3d10_1.dll` and creates `CDXGIEnumeration`.
  - `CD3DDeviceManager` (singleton) finds or creates a device per (flags, adapter LUID), with 40-byte records.
  - `CD3DDeviceTable` keeps one `ID3D10Device1` per adapter. It probes feature levels 10.1 down to 9.1 with creation flags
    `0x99` (`SINGLETHREADED | PREVENT_INTERNAL_THREADING_OPTIMIZATIONS | ALLOW_NULL_FROM_MAP |
    PREVENT_ALTERING_LAYER_SETTINGS_FROM_REGISTRY`). Driver gating: `CheckForBadDx10Drivers` (NVIDIA UMD threshold
    `0x0007000F000B18E1`); level 10.0 is capped to 9.3 on WDDM 1.0 unless `Force10OnWDDM1_0` is set.
- `CD3DDeviceLevel1` (5,600 bytes) is the device wrapper, and a `CMILPoolResource`. Fields:

  | Offset | Content |
  |---|---|
  | `+0x18` | `CHwSurfaceRenderTargetSharedData` (with the cache index) |
  | `+0xB10` | sampler table |
  | `+0xF50` | solid-colour texture pool |
  | `+0xF98` | `CHwRenderStateManager` |
  | `+0x1368` / `+0x1408` | `CHwTVertexBuffer` V2 / V8 |
  | `+0x14A8` / `+0x14B0` | dynamic IB / VB |
  | `+0x14C0` | `CD3DResourceManager` |
  | `+0x1540` | glyph bank |

  Every D3D call runs between `Enter` and `Leave`.
- **Device loss:**
  - `MILERR_NO_HARDWARE_DEVICE` (`0x8898008D`) marks a device unusable. `MarkUnusable` removes it from the table and
    destroys its resources.
  - `DXGI_ERROR_DRIVER_INTERNAL_ERROR` is counted per adapter in `CD3DRegistryDatabase`; 5 errors disable the adapter.
  - `CheckDeviceState(device, swapChain)` is the per-frame test.
- **Video memory.** `CD3DResourceManager` keeps four intrusive lists (non-evictable, previous-frame LRU, current-frame LRU,
  use context) and a pending-release SLIST. Each D3D creation retries through `FreeSomeVideoMemory` on `E_OUTOFMEMORY`.
- **Vertex path.** `CHwTVertexBuffer<V2/V8>::Builder` takes triangles, strips and lines from the tessellators (staging
  vertices `x, y, coverage`) and expands them:
  - formats: XYZDUV2 (32 bytes) or XYZDUV8 (80 bytes)
  - `z = 0.5f`
  - diffuse = constant colour × coverage
  - UVs from the colour sources' texture matrices

  Drawing goes through `DrawPrimitiveUP` from ring buffers: VB 640,032 bytes, IB 120,006 bytes; `WRITE_NO_OVERWRITE`
  until the wrap, then `WRITE_DISCARD`. The input layouts are `g_rgVertexTypeInputLayouts`.
- **Shader pipeline:**
  - `CHwPipelineBuilder` / `CHwShaderPipelineBuilder` turn colour sources and effects into 56-byte items (stage, sampler, source,
    the 8-DWORD `ShaderFunctionDefinition`, the source's vertex attribute) and allocate constant registers.
  - `CHwShaderPipeline` realizes the sources and sends their state.
  - `CHwShaderCache` (a four-root trie keyed by items, per device) returns the `CHwPipelineShader`.
  - `DerivePipelineShader` (`0x7FF4E0FADE8`) hashes the items' parameter blocks and scans the precompiled row tables for
    N = 2, 3, 4 items (42 / 330 / 492 rows of `{vs, ps, hash[N]}`, `src/PipelineTables.inc`). The **last** match wins.
- **Shader blobs.** 328 DXBC blobs in `.rsrc` `RT_RCDATA`: VS 1000–1045, PS 2000–2281 (`src/ShaderEntryTable.inc`).
  We do not recompile them: the build extracts them from the original DLL into our resource script (Plan.md, L0).
- **Render state.** `CHwRenderStateManager` caches every state object and both constant buffers (VS 208 bytes, PS 176 bytes),
  and skips redundant calls.
- **Blur.** `CHwBlurShader` inflates dirty rectangles by 7 texels. It uses a linear-sampled Gaussian:
  `CHw1DConvolutionFilterSampleCalculator` pairs adjacent taps into `R+1` hardware samples and normalizes them. Sigma comes
  from `m_flBlurSigma` (3.0 by default). `CBlurEffect` runs the horizontal pass from a destination texture into an accumulation
  texture a quarter as wide (`BlurFirstStageIntoIntermediate`); the shape is then drawn from it with vertically offset coordinates
  (`CHwShader::DrawHwVertexBuffer`). The caller restores the render target between the two passes.
- **Tiers.** `GraphicsAccelerationTier::GetTier` (`g_rgTierRequirements`) returns 0, `0x10000` or `0x20000`; op 9
  (`CHANNEL_REQUESTTIER`) reports it to the client.

## 13. Imaging, colour sources, brushes, glyphs

(dwmcore.md §19)
- `CBitmap` (0x100 bytes) is the abstract bitmap.
  - Secondary views: IMILBitmap `+0x10`, IDWMPixelFormat `+0x20`, IWICBitmap `+0x28`, IMILResourceCache `+0x30`,
    `CMTALock` `+0x70`. Methods reached through a view without a thunk receive the view pointer.
  - Locking: `CBitmapLockState`, one int (0 free, reader count, `0x80000000` writer). Read locks spin, write locks fail at
    once. A write lock bumps the content serial.
  - Dirty rectangles: up to 5, tracked only while some device has realized the bitmap.
- Bitmap kinds:
  - `CSystemMemoryBitmap` / `CClientMemoryBitmap`: memory
  - `CDemandBitmap`: banded on-demand fetch
  - `CSourceBitmap`: wrapper
  - `CCompressedSourceBitmap`: lazy WIC decode
  - `CFormatConverter`, `CBitmapColorKey`, `CHalftone`, `CColorReduceMC`, `CPalette`: conversion. Pixel loops are in
    `Globals.md` §4.
- **Realization.** `CHwBitmapCache` exists per bitmap and per device. Its key is the DXGI format, then a 60-byte
  size/layout key; it keeps a last-used fast path. `CHwBitmapColorSource` is the realized texture; `CHwDeviceBitmapColorSource`
  samples an existing device texture (window surfaces). Sampling constants per source: `(1/W, 1/H, (W-2)/W, (H-2)/H)`.
- **Colour sources.** Source types (`GetSourceType`): 1 constant, 2 texture, 4 component, 8 colour transform.
  - Constant sources (alpha, alpha-scalable, MilColorF)
  - Linear gradient: a 1-D texture of at most 1024 texels from `CGradientTextureGenerator`, sampled at `(v + 0.5)/n`
  - Textured bitmap sources
- **Brushes** (`CHwBrushPool`): kind 1 solid, 2 pooled gradient (`CHwBrushPoolManager`), 3 bitmap (`CHwBitmapBrush`).
- **Glyphs.** `CGlyphRunResource` / `CGlyphRunStorage` hold the glyph run. `CGlyphRunMaker` rasterises coverage. Atlases:
  `CD3DGlyphBank` holds `CD3DGlyphTank` pages, shelf-packed. `CD3DGlyphRunPainter` draws half-texel-inset quads. A run's alpha map
  is cut into overlapping `CD3DSubGlyph` tiles; a run drawn for the first time on a device gives its tank space back after drawing,
  from the second draw on (`0x20`, persistent) it stays in the shared tanks. The bank also owns the painters' `CGlyphPainterMemory`.
- **Pixel formats.** `MilPixelFormat` values are named from the pixel-format info table's WIC GUIDs (Plan.md, L1). DXGI formats
  are used on the device side.

## 14. Geometry and scan conversion

(Re-implemented and differentially tested in layer 2; the class docs hold the details.)
- **Figures.** `CFigureData` is a point array plus segment type bytes (flags at `+0xC0`). `PathFigureData` / `PathGeometryData`
  are read-only views over the MIL wire format: segment type 1 = one point, 5 = poly; only lines are produced.
  `CRectangleFigure` (17 points rounded, 4 square) and `CParallelogramFigure` are fixed figures.
- **Shapes.** `CShapeBase` (abstract), `CShape` (first figure embedded at `+0x40`), `CCompoundShapeNoRef`.
- **Sweep.** `Populate` → (`CStripClipper`) → `CScanner`. `AddLine` snaps to an integer grid:
  `floor((v - c) * 2^26 / extent + 0.5)`. Figures become y-monotone chains (`CChainList`) and are swept with two max-heaps.
  The workspace transform is computed in double. Closed figures arrive with an explicit closing line (`CFigureData::Close`).
  Outputs: `CTessellator` (fill triangles to `IGeometrySink::AddTriangle`), `COutline` (figures through `CShape::AddNewFigure`
  and `IFigureBuilder`), `CBoolean` (COutline with a classifier per combine mode: operand bit 0 per chain, 0x2000 drop,
  0x1000 flip). `CShapeBase::Combine` builds the CBoolean on its stack; `ClipWithRect` chains `CPopulationSinkAdapter` and two
  `CAxisAlignedStripClipper`s into a `CShape`.
- **Regions.** `CArrayBasedCoverageSet` (occlusion: rectangles in drawing order, visible remainders) and `CDirtyRegion2`
  (up to 8 clusters merged by wasted area, with per-visual `CDirtyRegionAnnotation`s).
- **Exact predicates.** `RobustIntersections`: a double filter guarded by `|x| <= 2^26`, then outward-rounded interval
  arithmetic beyond 2^53, then `CZ64/128/192` big integers (32-bit digits, sign-magnitude).
- **Triangles** go to `CHwTVertexBuffer` (the HW vertex builder) directly, or through up to four chained `TriangleWaffler`s
  that cut them at the integer levels of a linear function (`ITriangleSink<PointXYA>`).
- **Matrices.** Row-vector convention `p' = p * M`, row-major, translation in the last row (`CBaseMatrix`, `MILMatrix3x2`).
- **Constants:**
  - `1 - kappa = 0.4477152501692065`: rounded corners
  - tolerance floor 1e-12
  - coverage thresholds 0.7 / 0.1
  - TMemBlock 4088-byte blocks

## 15. Error codes

Names from the SDK `winerror.h` (MIL facility, `0x8898xxxx`):

| HRESULT | Name | Typical use |
|---|---|---|
| `0x88980003` | `MILERR_WIN32ERROR` | Win32 call failed without an error code |
| `0x88980004` | `MILERR_SCANNER_FAILED` | scanner: no intersection located |
| `0x88980005` | `MILERR_SCREENACCESSDENIED` | window errors |
| `0x88980006` | `MILERR_DISPLAYSTATEINVALID` | display changed / lost |
| `0x88980007` | `MILERR_NONINVERTIBLEMATRIX` | |
| `0x8898000A` | `MILERR_BADNUMBER` | non-finite values |
| `0x88980084` | `MILERR_DISPLAYFORMATNOTSUPPORTED` | ignored by `HandleWindowErrors` |
| `0x88980085` | `MILERR_INVALIDCALL` | |
| `0x8898008B` | `MILERR_GENERIC_IGNORE` | ignored by `HandleWindowErrors` |
| `0x8898008D` | `MILERR_NO_HARDWARE_DEVICE` | device lost / no device |
| `0x8898008E` | `MILERR_NEED_RECREATE_AND_PRESENT` | |
| `0x88980097` | `MILERR_MROW_READLOCK_FAILED` | |
| `0x88980403` | `UCEERR_MALFORMEDPACKET` | every protocol check |
| `0x88980406` | `UCEERR_RENDERTHREADFAILURE` | |
| `0x88980415` | `UCEERR_UNSUPPORTEDTRANSPORTVERSION` | expected transport failure |
| `0x88980416` | `UCEERR_TRANSPORTUNAVAILABLE` | expected transport failure |
| `0x88980418` | `UCEERR_COMMANDTRANSPORTDENIED` | marshal-type gate |
| `0x88982F05` | `WINCODEC_ERR_VALUEOUTOFRANGE` | |
| `0x88982F0B` | `WINCODEC_ERR_UNSUPPORTEDVERSION` | version check, DWMAPI "OS too old" |
| `0x88982F0C` | `WINCODEC_ERR_NOTINITIALIZED` | DWMAPI not loaded |
| `0x88982F48` | `WINCODEC_ERR_INTERNALERROR` | |
| `0x08980002` | (success code) | "nothing to fill" (`CShapeBase::SetupFillTessellator`) |
| `0x087A0001` | `DXGI_STATUS_OCCLUDED` | present not visible |
| `0x80070216` | `HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)` | safe-math overflow |
| `0x8898001B`, `0x88980040` | (not in the SDK) | keep the numbers |

## 16. Known bugs and oddities in the original

To verify in the asm when the class is implemented. Confirmed bugs are fixed in `/src` with `// BUG FIX (dwmcore.md §16.n)`;
oddities that clients may depend on are kept.
1. `~CMilVisual` does not unregister the colour transform (`+0x58`): a dangling notifier and a leaked reference.
2. `CMILResourceCache`: the early return on the "refuse" bit (`0x40000000`) leaks a reader count (`0x7FF4E0BBCC8`,
   `0x7FF4E0DDCC0`). Confirmed in the asm and fixed in layer 1 (nothing in dwmcore sets the bit, so no client can see it).
3. `CD3DDeviceLevel1::Init` ignores a failed `CMILResourceIndex::AcquireIndex` (more than 31 devices).
4. `CDemandBitmap`: a later `Lock` frees the bands a new, larger band covers (`HrInsertCacheEntry`, 0x7FF4E1663BC), although
   an earlier lock (read locks overlap) still points into them. Confirmed in layer 3 (the test
   `CDemandBitmap_OverlappingLocks` sees lock A's rows overwritten with the original behaviour) and fixed: covered bands
   go to a retired list (`m_pRetired`, an extra field at +0x128) while any lock is outstanding, freed by the next `Lock`
   that finds the bitmap unlocked or by the destructor.
5. Not a bug (checked in layer 8): `CDesktopRenderTarget::Init`'s extra reference on each display child belongs to the entry's +0x00 pointer, which `~CMetaRenderTarget` releases.
6. Oddity, keep: the tessellator's orientation test uses plain doubles; products can exceed 2^53.
7. Oddity, keep: several flag-only visual commands (render parameters, contextualized opacity, render-for-capture) do
   not call `PropagateFlags`.
8. Oddity, keep: `CMilVisual::ProcessRemoveRenderParameter` returns 1 when the parameter is absent. Harmless: the dispatcher
   does not stop on positive results (§5).
9. `CD3DDeviceLevel1::ReadTexture` (`0x7FF4E156690`) has an unconditional `int 3` between `Map` and `Unmap`. It is reachable
   only with the debug global `g_LockAndReadCopyOfTexture`: drop the trap.
10. Oddity, keep: `CD3DDeviceLevel1::TestRenderTargetFormat` always passes (`bts ecx,14`); `CD3DTexture::InitResource`
    over-counts mip memory; `CD3DTexture::GetD3DSurfaceLevel` ignores its level argument.
11. `CMilChannel::BeginCommand` (0x7FF4E0D9FD0): a second `BeginCommand` while a command is open leaves the send lock it did not
    enter (line 408), and a failed `AddItemData` still sets the command-open flag after closing the item and leaving the lock. Fixed:
    the first path does not leave the lock, the second does not set the flag.
12. `CMilConnection::SubmitBatch` (0x7FF4E0D9E04) leaks the packed packet when `PostPacket` fails. Fixed.
13. `CMilServerChannel::Create` (0x7FF4E0FF3BC): when the handle table cannot be allocated the channel is deleted but stays in
    `*ppChannel`, and `CConnectionContext::OpenChannel` releases it again. Fixed (`*ppChannel` is cleared).
14. `CConnectionContext::HandleSFMEvent` (0x7FF4E0FFC50) leaks its batch when the composition is not found or refuses it. Fixed.
15. `CMilTsTransport::TranslateMetaRTCaptureReply` (0x7FF4E142AA4) copies all the decoded 32bpp pixels into a section sized from the
    header's format, which overruns it for formats under 32 bits per pixel (remote data). Was fixed (the copy clamped to the
    section); the class is gone since `../../docs/rdp-plan.md` D8.
16. Oddity, keep (to check on the VM): `MilResource_SendCommandBitmapSource`'s BITMAP_SECTION path leaves the client's section handle
    open; the record carries a duplicate (`CMilChannel::SendHandleRecord`) that the server owns.
17. Oddity, keep: `CConnectionContext::SendPacketToConnection` answers a type-4 packet (shut down all channels) with
    `UCEERR_MALFORMEDPACKET` after doing it (the switch falls into the default case).
18. `CMilPathGeometryDuce::RegisterCollectionNotifiers` (0x7FF4E0D97C0) reads the `MilPathGeometry` flags before it checks the
    data size, through a NULL `m_pPathData` when `PATHGEOMETRY` carries no data (`cbPathData` 0). Fixed: the size is checked
    first (the result, `UCEERR_MALFORMEDPACKET` at line 117, is the same).
19. `CMilMeshGeometry3DDuce::Realize` (0x7FF4E0ECEC0) leaks the new `CMILMesh3D` when one of the copies into it fails. Fixed.
20. `CComposition::GlyphRun_Create` (0x7FF4E0F3660) releases the creation reference of a new glyph run only when
    `ProcessCreate` succeeds, leaking the run otherwise (the handle table keeps its own reference). Fixed.
21. Oddity, keep: `CGlyphRunResource::AddRealization` (0x7FF4E0F3C5C) overwrites (without freeing) a realization already at the
    index and counts it again. udwm never re-adds an index.
22. Oddity, keep: `TRANSPORT_DESTROYRESOURCESONCHANNEL` ignores its channel id: `CleanupOnShutdown(false)` releases every
    attached channel's resources and the render targets (its only sender, `CConnectionContext::CloseChannelForced`, closes the
    connection's channels).
23. Oddity, keep: `CComposition::HwndTarget_Create` writes window 1 into the (const) command of a `0x1B` window render target
    before passing it on.
24. `CPartitionManager::ScheduleLogicalSurfaceUpdateAndRender` (0x7FF4E0C3DD8) copies every attached DX event into a stack array of
    16 slots, after the composition and DX events: more than 16 attached events overrun the stack. Fixed: the copy is clamped to 16 (the
    wait cannot take more than 64 handles anyway).
25. Oddity, keep: `CTuningParameters::ReadRegistry` reads `SettlingPeriod` (seconds) into the low DWORD of the 64-bit quotient
    `m_settlingPeriod / 10^7`, keeping its high DWORD. With the defaults (30 s) the high DWORD is 0, so the value is right.
26. Oddity, keep: `CMmcssTask::UnloadRuntime` (0x7FF4E119C30) clears the task index instead of the handle after leaving the task.
    Harmless: the task copy is freed right after.
27. Oddity, keep: `CPartitionVerticalBlankScheduler::RetireFrame` (0x7FF4E0C3A50) converts the QPC delay between a frame's present and
    its confirmation with `QPCToUTCTime`, which treats it as an absolute time, so `CDiagnosticFeedback::RetireFrame` gets the clock
    offset plus the delay rather than the delay. Only the diagnostics' "late" count sees it.
28. Oddity, keep: `CPartitionManager::UpdateSchedulerSettings` (0x7FF4E0FEF08) compares the priority with `m_priority` but never
    stores it, so every call (dwm.exe makes one) replaces the worker thread.
29. Oddity, keep: `CCrossThreadComposition::ProcessRoundTripRequest` (0x7FF4E0C1570) does not step back after removing the record at
    index 0, so the record that moves into slot 0 is looked at one frame later.
30. Oddity, keep: `CPartitionManager::StopWorkerThreads` (0x7FF4E0FF628) only waits for the worker thread when there is exactly one
    (the only case in this binary); with more it would set the event and return without waiting.
31. Bug, fixed: `CBlurEffect::SendSampleWeightsAndBlendColorToDevice` (0x7FF4E0CA1CC) and `CHwTexturedColorSource::SendShaderData`
    use an uninitialized pointer when the colour space is neither 1 nor 2 (never reached in practice). Ours uses the sRGB colours /
    keeps the colour.
32. Oddity, keep: `CHw3DGeometryRenderer::PrepareIndexed` (0x7FF4E0EA38C) sizes its index chunks with the vertex size (32) on the
    index buffer's locator, so chunks are much smaller than the buffer allows. Harmless.
33. Oddity, keep: `CHw3DGeometryRenderer::CopyVerticesIntoBuffer` (0x7FF4E0E9F20) leaves the diffuse unwritten without blend colours,
    while the expanded path writes the default colour.
34. Oddity, keep: `CHwSurfaceRenderTargetSharedData::DeriveHWShader` (0x7FF4E0EB5F0) leaks the HW brush's reference when
    `CHwDiffuseShader::Create` fails (the shader takes the reference over only on success).
35. Oddity, keep: `CD3DGlyphBank::RectFillAlpha` (0x7FF4E0F2640) zeroes rows up to the alpha box's top without clipping to the tile's
    bottom. Tiles lie within the padded box, so it never overruns.
36. Oddity, keep: `CMILBrushBitmap::Create` (0x7FF4E0E5490) ignores its bitmap argument, and `CHwBitmapColorSource::PrepareToPush`
    compares its system-memory copy's size with 0.
37. Bug, fixed: `CScheduleStatistics::TraceGlitch` (0x7FF4E0F7314) fills 128 bytes of its stack but the `SCHEDULE_GLITCH` event sends 2048
    (`Template_xxxxxxxxxxqN16` has a fixed size and ignores its count argument), so the event carries whatever follows on the stack. Ours sends
    the same size, with zeros after the real data.
38. Bug, fixed: `CSurfaceManager::ProcessPresentHistoryTokenInternal` (0x7FF4E0B4BE0) passes `16 * count` as the item size of the rectangle arrays
    of the `SCHEDULE_PRESENTHISTORYTOKEN_GDI` and `_BLT` events, so `16 * count * count` bytes leave the token. Ours passes 16.
39. Oddity, keep: `Template_qdffff` (0x7FF4E149B50) overwrites its second field with 0. The one caller passes 0.
40. Bug, fixed: `g_pBlendModes[3]` (0x7FF4E18F650 + 3 x 68), the state of `MilCompositingMode::SourceAdd`
    (`BlendModeType::CopyAdd`: ONE, ONE), has blending off, so SourceAdd draws as a copy. No Windows 7 sender sets a
    compositing mode. Ours turns blending on when `CHwSurfaceRenderTargetSharedData::InitStateObjects` creates the state
    (the generated table stays the original's). D4's blur added its copies with it; since D7d no sender uses it.
41. Bug, fixed: `PathFigureData::GetRectangleCorners` is the empty function (0x7FF4E0B44CC), so `CFigureBase::UpdateBounds` gives
    a rectangle figure of a path geometry the bounds the stack held. The original gets by because such geometries come with their
    bounds. Ours gives points 0 and 2, as the other figures do; the blur's pieces need it (`CHwBlurShader.md`).
42. Bug, fixed (2026-12-24, build 217): a new window could stay invisible, on screen and in its thumbnail, until its region
    changed. The clip of a window with a region (uxtheme gives one to the frames it draws) comes empty and is filled with
    win32k's visible region when a token arrives, or by `CWindowNode::ProcessSetSpriteClip` (0x7FF4E0E08D0) for a token that
    came before the clip. The original asks there for the current sprite image only, and a new window's first image is still
    pending (`m_spriteImages`) until the next frame. Ours asks for the pending images that have their token too. Microsoft's
    DWM shows it too on Windows 7 (1 of 14 rounds of 8 windows). `Redirection_FirstSpriteClipAfterTheToken`.
43. Bug, fixed (2026-12-25, build 222): on Windows 10 the pointer was invisible while a window was moved or resized. win32k
    makes it a sprite then, and the first token of its surface comes without a dirty region: `CMilGdiSpriteBitmap::NotifyDirty`
    (0x7FF4E0B4F50) added nothing and told no window node, so the image stayed pending. Ours takes what was drawn so far (the
    visible region, id 0) when a sprite's first token has no dirty region. After Windows 7, `CWindowNode::SetSpriteImage` also
    asks for it when it gets a system-memory surface (build 223), as 19041's `RegisterForSignaling` (0x180033848) does with
    `DirtyFromAccum` (0x180031BE8): the token comes a frame later. `Redirection_FirstTokenWithoutDirtyRegion`,
    `Redirection_DrawnSurfaceShowsWhenBound`; `../../docs/win10-19041-plan.md` §6, 2026-12-25.

## 17. Coverage

Every function of the binary is re-implemented or generated by the compiler (`tools/check_coverage.py`: 0 missing). The regions the first pass
only summarised were read in full with their layers. Named only in the first-pass notes, and read as part of their callers rather than recorded
anywhere else: the dithers `ErrorDiffusion` (0x7FF4E167C00), `StandardDither8x8` (0x7FF4E167A8C), `Ordered16Dither` (0x7FF4E1678AC) and
`NearestColor` (0x7FF4E167B5C).

## 18. Corrections to the udwm docs

`../udwm/docs/udwm.md` §5 was written from the sender side. The dispatcher shows:
- Op 17 is `BITMAP_SECTION` (56 bytes, `CMilSlaveBitmap::ProcessSection`), not a double; 18 is the double.
- Op 19 is a colour (type 0x1D, 24 bytes), not a point; 20 is the point.
- Op 22 is a size (type 0x20), not a point.
- Resource type 0x19 is also `CSlaveHWndRenderTarget` (udwm.md has no class for it).
- `MilCombineMode` is `Union 0, Intersect 1, Xor 2, Exclude 3` (confirmed by the `CBoolean` classifier in layer 2; udwm's
  `milcore.h` comment marks it as a guess).

## 19. First-pass cross-class notes

What the eight first-pass notes said about more than one class and no other section tells so fully. It was written before the
re-implementation: the class docs and `/src` win where they differ. The rest of those notes (per-class facts and open questions) went
into the class docs as each class was implemented, and the files were then deleted (layer 11). Their numbered open questions were
settled per class, or live on in that class's own "Open questions"; they were not re-checked one by one at deletion, except that every
function address they named was confirmed to appear in the class docs, or is listed in section 17.

### Frame render pipeline (order of work)

Driven by the composition frame code (group 2). Render thread only; no locks in group 4.

1. `CDrawingContext::BeginFrame(rt, mode, matrix)` (0x7FF4E0B70AC): queries `IRenderTargetInternal`, sets the target
   (obj+0x328), the frame base matrix (obj+0x3F0 = identity x matrix), `m_interpMode = 1`, `m_nearestFlag = (mode == 0)`.
2. `CDrawingContext::Render(root, rt, clear, rect, force, dirtyCount, dirtyRects, outFlag, ..., occlusion, copy, scratch, prev)`
   (0x7FF4E0B6800):
   a. `PreCompute` (0x7FF4E0B6DC0): lazily creates `CPreComputeContext` (obj+0x618) and calls its `PreCompute`
      (0x7FF4E0B6E70): `CDirtyRegion2::Initialize`, adds the caller's dirty rects, pushes the base matrix, walks the
      visual tree with `CGraphIterator::Walk` (CGraphWalker.md) using the pre-compute context as the sink.
      Per visual, `PreSubgraph` (0x7FF4E0B611C) and `PostSubgraph` (0x7FF4E0B61E0) update the visual flag bytes and
      bounds (inner to outer), push offset/transform/clip, query `GetContentBounds` (vt+0x80, CContentBounder dry run),
      and add old/new bounds to the dirty region (`AddToDirtyRegion`, annotated with the visual).
   b. If `force` or dirty region disabled: one `DrawVisualTree` over the whole rect.
   c. Otherwise for each dirty rect of CDirtyRegion2 (`GetDirtyRegion`): optional occlusion pass
      (`CalculateOcclusion` -> `COcclusionContext::Compute`, 0x7FF4E0B9200), `GetOccludedDirtyRegion` (visible part),
      copy-forward of unchanged pixels (`CopyFrontToBackBuffer`), `DrawVisualTree`, output rect list (obj+0x628).
   d. `EndFrame` (0x7FF4E0B71F8): clears the stacks and releases layers; `rt->vt[24]` when not kept.
3. `DrawVisualTree` (0x7FF4E0BE990): pushes the base transform and the clip rect, optional clear (`rt->vt[9]`),
   walks the tree with the drawing context itself as the sink (obj+0x28), then pops.

Walk protocol shared by all group-4 walkers (CGraphIterator, CModelIterator, COcclusionContext, CDrawingContext):
`EnterNode` (node+0x18 counter, first entry only) -> `PreSubgraph(&descend)` -> children (if descend) ->
`PostSubgraph` -> `LeaveNode` -> sibling / parent. A visual reached twice in one walk is entered once.

#### 2. Per-visual state and the visual flag protocol (CMilVisual, group 3)

Facts used by group 4 (CMilVisual owns the declaration; these are the bits group 4 reads or writes):
| Offset | Use |
|--------|-----|
| +0x18 dword | walk state: bits 1-2 = enter counter (EnterNode/LeaveNode/CanEnterNode, vt+0x10/+0x18/+0x20 of the IGraphNode sub-object at +0x20) |
| +0x20 | IGraphNode sub-object: vt+0x00 GetChildrenCount, +0x08 GetChildAt, +0x10 EnterNode, +0x18 LeaveNode, +0x20 CanEnterNode |
| +0x38 | bounds MilRectF (inner before PostSubgraph, outer after) |
| +0x48 byte | 0x01 self dirty/needs bounds; 0x02 subtree needs visit; 0x04 dirty-region root (isolates subtree); 0x08 culled (drawing); 0x10 has transform/offset/clip; 0x20 own content non-empty; 0x40 subtree has content; 0x80 culled by occlusion |
| +0x49 byte | 0x01 visited in precompute (in-region); 0x02 subtree-visit bit copied into the drawing/occlusion contexts; 0x04 effective-alpha stack selector |
| +0x4C dword | render options: bits 0-6 presence flags; 7-8 = opts[3] (+152 when bit0); 9-11 interpolation (bit4); 12-15 opts[2] (bit5) |
| +0x50 byte | 1 while the drawing context has the visual open (PreSubgraph..end of PreSubgraph) |
| +0x58 | effect list (HasEffects, PushEffects) |
| +0x60 | CMilTransformDuce* (GetMatrix) |
| +0x68 | CMilGeometryDuce* clip (GetBoundsSafe, GetShapeData) |
| +0x70 double | opacity (clamped to [0,1] by GetEffectiveAlpha) |
| +0x90 / +0x94 floats | offset x, y |
| +0x98 dword | occlusion id / z-order (set by COcclusionContext via vt+0x70 SetOcclusionId; read by CDirtyRegion2 and the coverage sets) |
| +0xC0 / +0xA8 | render-parameter array (40-byte MilVisualRenderParameter items) pushed per visual |
Virtual slots used: vt+0x80 GetContentBounds(CContentBounder*, MilRectF*, bool*); vt+0x88 CollectOcclusion(COcclusionContext*);
vt+0x90 RenderContent(CDrawingContext*); vt+0x98 CollectAdditionalDirtyRegion(CDirtyRegion2*, matrix, interp, clip);
vt+0x70 SetOcclusionId (inferred, see open question 4).

### Threading and lifetime

- All classes are used on the composition (render) thread only. CDrawingContext, CPreComputeContext, COcclusionContext
  and CContentBounder hold their helper objects for the lifetime of the composition; per-draw objects (realizers,
  intermediates, layers) are created and released within one draw call.
- CRenderDataDrawFrame and CRenderTargetLayerStack hold AddRef'd objects and release them on pop (interlocked count
  only in CRenderDataDrawFrame).

### Architecture of the group

#### 1.1 Interface layers
Three interfaces carry the group, all of them implemented by the same objects through sub-objects:

- **`IMILRenderTarget`** (primary vtable, offset 0 of every render target). Slot table is in `CBaseRenderTarget.md`, the shared contract. Slots 0x00-0x10 are QI/AddRef/Release from the concrete class; 0x18-0x38 format/colour/custom-colour; 0x40-0x60 bounds, Clear, Begin3D/End3D, device transform; 0x68-0x98 drawing (DrawBitmap, DrawMesh3D, DrawPath, DrawInfinitePath, BlurShapes, DrawMesh2D, DrawGlyphs); 0xA0 DrawVideo (display family only); 0xA8 ColorKey; 0xB0-0xC0 layers; 0xC8 GetBits; 0xD0 GetType (1024 for real targets, 512 for `CDummyRenderTarget`); 0xD8 GetRealizationCacheIndex; 0xE0 GetNumQueuedPresents; 0xF0 GetDisplayId; 0xF8 ReadTexture; 0x100 deleting dtor; 0x108-0x110 BeginLayerInternal/EndLayerInternal (HW surface family only); 0x118 IsValid (HW family); 0x120 Init (display family).
- **`IRenderTargetCreator`** (sub-object at +0x08 of every render target): one slot, `CreateRenderTargetBitmap`. Implemented by `CHwSurfaceRenderTarget`, `CMetaRenderTarget`, `CDesktopRenderTarget`, `CDummyRenderTarget`.
- **`IMILRenderTargetHWND`** (sub-object at +0x40 of the desktop target, adjustor 64; the full-screen desktop also has a sub-object at +0x80). Desktop-level present, invalidation, vblank, statistics, per-display fan-out (see `CDesktopRenderTarget.md`).
- **`IRenderTargetHWNDInternal`** (sub-object at +0x570 of every `CHwDisplayRenderTarget` and its children, vtable 0x7FF4E1781F0 / 0x7FF4E176670 / 0x7FF4E1766F0). Slots: +0x10 Present, +0x20 InvalidateRect, +0x28 ClearInvalidatedRects, +0x30 CheckPresentationState, +0x38 Resize (HWND) or GetInvalidRegions stub, +0x40 GetBitmapSharedHandleInternal, +0x48 AdvanceFrame, +0x50 WaitForVBlank, +0x58/+0x60 GetLastPresentCount / GetPresentStatistics (full screen), +0x68 IsPrimary (full screen), +0x70 ReadTexture (thunk). Desktop code calls these through the entries' `+0x38` pointer.
- **`IRenderTargetInternal`** (IID accepted by `CBaseRenderTarget::HrFindInterface`): used by `CMetaIterator` and `CMetaBitmapRenderTarget::CanReuseForThisFrame`.
- The **slave** side (server-side targets owned by the composition) uses `CRenderTarget`'s command-handler slots (`ProcessSetRoot` at +0x60, `ProcessSetFlags` etc.) and `CMilSlaveResource`'s draw interface (`Render`, `Present`, `NotifyInvalidDisplaySet`, `ReleaseTargetForDisplayChange`, `InvalidateRect`, capture hooks).

#### 1.2 Object hierarchy (concrete classes)
```
CMILCOMBase / CMILRefCountBase
 +- CMilSlaveResource -> CRenderTarget -> CSlaveHWndRenderTarget (window target, MILCMD 66-73)
 |                                     -> CWindowRenderTarget (redirected window, WindowManager)
 |                                     -> CSlaveOffScreenRenderTarget (magnifier, MILCMD 74-80)
 |  (CMilSlaveBitmap -> CFlipChain, CMilGdiSpriteBitmap)
 +- CBaseRenderTarget (IMILRenderTarget, size, device transform, invalid list)
     +- CBaseSurfaceRenderTarget<CHwRenderTargetLayerData> (layer stack, 0x530)
         +- CHwSurfaceRenderTarget (D3D surface, device, drawing; 0x570)
             +- CHwTextureRenderTarget (video-memory texture; 1440)
             +- CHwDisplayRenderTarget (swap chain, IRenderTargetHWNDInternal; 1528)
                 +- CHwHWNDRenderTarget (windowed)
                 +- CHwFullScreenRenderTarget (exclusive)
 +- CMetaRenderTarget (per-display fan-out, CMetaIterator, 104-byte entries)
     +- CDesktopRenderTarget (desktop: per-display CHwDisplayRenderTarget children)
     |   +- CDesktopHWNDRenderTarget (160; windowed desktop, SetPosition, layered window)
     |   +- CDesktopFullScreenRenderTarget (136; occlusion tracking)
     +- CMetaBitmapRenderTarget (magnifier bitmap; children are CHwTextureRenderTarget)
 +- CDummyRenderTarget (static null target, not derived; separate vtables)
```
Display objects (`CDisplaySet`, `CDisplay`, `CDisplayManager`, `CDXGIEnumeration`, `CDXGIAdapterLimited`) and swap chains (`CSwapChainBase` -> `CStandardSwapChain`, `CDWMSwapChain`) are not render targets; they sit under the HW display targets.

#### 1.3 Display and desktop creation (priority b)
1. `CComposition` (frame or display change) calls `CDisplayManager::UpdateDisplayState(scheduleUpdate, &changed, &cmp)`.
   - `UpdateDisplayState` gets the current `CDisplaySet` (`GetCurrentDisplaySet`). If `IsUpToDate` fails (generations differ: `CD3DModuleLoader::GetDisplayUniqueness/GetAdaptersUniqueness`, `dword_7FF4E1890A8` (bumped by `ScheduleUpdate`), `dword_7FF4E1890AC`), it calls `DeriveCurrentDisplaySet`.
   - `DeriveCurrentDisplaySet` runs up to 5 attempts (backoff `10*i*i` ms), creates the DXGI enumeration if needed, builds a new set (`CreateNewDisplaySet` -> `CDisplaySet::Init`) and keeps the old one when `IsEquivalentTo`.
   - `cmp` = `DisplayStateComparison`: 1 = set replaced (composition releases targets), 2 = enumeration recreated (`ProcessRenderingStatus(1)`).
2. `CDisplaySet::Init` order: `QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS)`, `EnumDisplayDevicesW` (`EnumerateDevices`: a `CDisplay` per attached device, `D3DKMTOpenAdapterFromGdiDisplayName` + `D3DKMTQueryAdapterInfo` types 13 and 1), `EnumDisplayMonitors` (`MonitorEnumProc` sets HMONITOR and rect), `ArrangeDXAdapters` (binds displays to DXGI outputs by HMONITOR and LUID), `ReadDisplayModes` (`CDisplay::ReadMode` from the display config), `ComputeDisplayBounds`, `ReadDefaultDisplaySettings` (SPI), `ReadIndividualDisplaySettings` (registry), `ReadGraphicsAccelerationCaps`.
3. Desktop creation: `CDesktopRenderTarget::Create` (flags 0x10 -> `CDesktopFullScreenRenderTarget`, else `CDesktopHWNDRenderTarget`), then `Init` loops the displays: `CHwDisplayRenderTarget::Create` per display. That function gets a device for the display's adapter LUID (`CD3DDeviceManager::GetD3DDeviceCreationParams`), derives the swap-chain description (`CDisplay::CalcSwapChainParameters`), checks the format, and builds `CHwFullScreenRenderTarget` (flag 0x10) or `CHwHWNDRenderTarget` (1528 bytes), then calls the `Init` slot (+0x120).
4. A window target (`CSlaveHWndRenderTarget::EnsureRenderTargetInternal`) gets its desktop target from `CMILFactory::CreateDesktopRenderTarget`, sets the monitor rotation (`SetupMonitorRotation`, `CalculateMonitorRotationTransform`) and the UCE flags.
5. Multi-monitor: the desktop target draws the same content into every display child with `CMetaIterator` (per-display origin and clip). Queries answer from the first active child. `CMetaBitmapRenderTarget` is the same pattern into one texture per display (magnifier).

#### 1.4 Mode changes and device loss (priority b)
- Mode or topology change: `DeriveCurrentDisplaySet` marks the set changed; `CComposition` calls `CRenderTargetManager::ReleaseTargetsForDisplayChange` -> each `CSlaveHWndRenderTarget::ReleaseTargetForDisplayChange` (drops swap-chain resources). `NotifyInvalidDisplaySet` is the stronger form (`ReleaseResources`), used after `0x88980006`/`0x8898008D` from `UpdateDisplayState`.
- Present errors: `CHwDisplayRenderTarget::Present` stores DEVICE_LOST-class codes (`0x88980006`, `0x8898008D`) in `m_lastError` (+0x5DC) and clears `m_valid`. `CDesktopRenderTarget::Present` sets the desktop state to 4 (display lost). `CDesktopHWNDRenderTarget::Present` then calls `SetPosition(empty)`. `CRenderTargetManager::HandleRenderErrors/HandlePresentErrors` suppress these codes so the frame continues.
- Window errors: `CSlaveHWndRenderTarget::HandleWindowErrors` maps HRESULTs to actions (ReleaseResources, SetScreenAccessDenied (0x88980005), invalidate the window, WinSQM record on 0x8898008E). Full-screen occlusion: `DXGI_STATUS_OCCLUDED` (0x087A0001) is tracked per display in `CDesktopFullScreenRenderTarget` (entry +9) and repainted when visible again.
- Device lost inside the HW layer: `CD3DDeviceLevel1::CheckDeviceState(device, swapChain)` is the test (`CHwDisplayRenderTarget::CheckPresentationState`); `CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources` / `TryReleaseNonResidentVideoMemoryResources` trim memory per display and per target.

#### 1.5 Present and flip (priority c)
Present chain for a window target (windowed desktop):
`CComposition` -> `CRenderTargetManager::Present` (per HWND target, `IsOfType(0x18)`) -> `CSlaveHWndRenderTarget::Present` -> `CDesktopRenderTarget::Present(NULL)` (dirty rectangle per display: `IntersectRect`, `OffsetRect`) -> `IRenderTargetHWNDInternal::Present` on each `CHwDisplayRenderTarget` -> `ShouldPresent` (the base decision, `CBaseRenderTarget.md`) -> `CD3DDeviceLevel1::Present(device, swapChain, dirty rects, region data, hwnd, sync, flags, ...)` (device layer) -> `ClearInvalidatedRects`.

Swap chain objects: `CSwapChainBase` holds a copy of the `DXGI_SWAP_CHAIN_DESC` (+0x50) and the back-buffer `CD3DSurface` list (+0x98, count at +0xB0). `CStandardSwapChain` wraps `IDXGISwapChain`: `Present` = slot 8, `GetBuffer` = slot 9 (with `IID_ID3D10Texture2D`), `GetFrameStatistics` = slot 16, `GetLastPresentCount` = slot 17. `CDWMSwapChain` wraps the DWM-private `IDXGISwapChainDWM` (`GetFrameStatistics` returns `DXGI_ERROR_INVALID_CALL` before the first present; dwmcore maps that to `DXGI_STATUS_OCCLUDED`).

Flip model (client DX surfaces): `CFlipChain` (MILCMD_FLIPCHAIN_* family, udwm opcodes 87-100) holds the buffers as `CBitmapOfDeviceBitmaps` (one per buffer), a 128-byte buffer record array (state, present token, timing), and the present history. Each `MarkBufferComplete` uses the present token to mark the buffer complete and walks back over earlier pending buffers. Timing comes from the composition's `_DWM_TIMING_INFO_EX` (`CComposition+488`) and is written to the DWM row with `WriteCompositionTimingInfo`; the flip's shared handles and per-display surface indices go to the DWM row with `WriteSharedDataToDwm` (`SharedBufferDataFlipChain`, 0x60-byte header + 88-byte entries). `ReadSharedDataFromDwm` reads the DWM's counters back.

Present timing: `CDesktopRenderTarget::WaitForVBlank` waits on the first active display (`CHwDisplayRenderTarget::WaitForVBlank` -> `CD3DDeviceLevel1::WaitForVBlank`); `AdvanceFrame(frame)` is passed to every display. `GetPresentStatistics` / `GetLastPresentCount` return the per-display values (DXGI_FRAME_STATISTICS, PresentCount).

#### 1.6 Redirected GDI windows shared with D3D (priority d)
- A redirected window is a `CMilGdiSpriteBitmap` (slave bitmap). dwmredir draws it with GDI into a shared section; the sprite maps the section to a logical surface (`CLogicalSurfaceHandleMap::CreateLogicalSurfaceEntry`) and opens a DXGI shared handle on each device that draws it (`EnsureTextures`, `CreateDxSharedEntry` unless flag 0x08).
- Its device copies are `CBitmapOfDeviceBitmaps`. Each copy is a `DeviceBitmapInfo` (96 bytes: surface id, display id, shared handle, `CHwDeviceBitmapColorSource`, valid rectangle and HRGN, restriction byte). `AddUpdateRect(writerHandle, rect)` makes the writer's copy valid and invalidates the rectangle on all other copies. `GetSingleContributorToRealizationAreaNoRef` picks a copy that already covers the draw area. `Lock` first copies valid device pixels back to the system buffer.
- Presentation of a flip or sprite on a second adapter: `HasContributorFromDifferentAdapter(LUID)` tells the draw path that a read-back is needed.
- Per display, `CHwDisplayRenderTarget::GetBitmapSharedHandleInternal` gives a bitmap a shared handle for that device (`CHwBitmapCache::GetCache`, `CreateSharedColorSource`, `GetSharedHandle`) and registers it with `SetDeviceBitmapColorSource`.

#### 1.7 Capture and magnifier
Magnifier path (udwm `CFullScreenMagnifier`): `CSlaveOffScreenRenderTarget` (commands 75-80) renders a visual group into a `CMetaBitmapRenderTarget` (one `CHwTextureRenderTarget` per display), then `CompleteCaptureResponse` (MILCMD 74) reads the pixels and returns them. OpenDWM's slicer (`0x4F43`, 10240's; `../../docs/magnifier-plan.md` §8): after each presented frame `CRenderTargetManager::Present` calls the off-screen targets' `Present`, and a running slicer copies a rectangle of the screen into the next cell of its textures on the GPU (`CMetaBitmapRenderTarget::SliceFrom`, `CHwSurfaceRenderTarget::CopyRectTo`). Window capture (`CSlaveHWndRenderTarget::CompleteCaptureResponse`) creates a `CCaptureBitmap` (file mapping shared with the client, `CreateFileMappingW`/`MapViewOfFile`, monitor rotation applied) and calls `IRenderTargetInternal::GetBits` (vtable +0xC8).

#### 1.8 Layers (priority a detail)
`CBaseSurfaceRenderTarget` keeps a stack of 0x48-byte layer records at +0x90 (16 inline at +0xB0). `BeginLayer` saves the surface rectangle and creates the layer (or an empty one); `CHwSurfaceRenderTarget::BeginLayerInternal` gets a destination texture from the pool (`GetHwDestinationTexture`), restricting the copy to the rectangles outside the clip (`GetPartialLayerCaptureRects`); `EndLayerInternal` composites that texture with the layer opacity through a `CEffectList` and `CHwTexturedColorSourceBrush`.

#### 2. Registry values, DXGI and D3D calls used by the group (priority e)

#### 2.1 Registry
| Root / key | Value | Type | Read by |
|---|---|---|---|
| HKLM `Software\Microsoft\Avalon.Graphics\<display key tail>` | `PixelStructure` | DWORD | `CDisplaySet::ReadIndividualDisplaySettings` (only when display bpp >= 16 and not flagged 8) |
| HKLM (same) | `GammaLevel` | DWORD | same (default 1000 when not read) |
| HKCU (same) | `ClearTypeLevel` | DWORD | same (default 100 from SPI) |
| HKCU (same) | `TextContrastLevel` | DWORD (clamped to 6) | same (default 1) |
| HKLM `<CDisplay device key path>` (`DeviceKey` from char 18, e.g. `System\CurrentControlSet\Control\Video\{guid}\0000`) | `HardwareInformation.MemorySize` | DWORD | `CDisplay` ctor |
| HKLM (same) | `InstalledDisplayDrivers` | REG_SZ / REG_MULTI_SZ, 0x208 bytes | `CDisplay` ctor |
Key opening: `RegOpenKeyExW(…, KEY_QUERY_VALUE)`; `CDisplayRegKey(root, path)` opens `root\Software\Microsoft\Avalon.Graphics` then the last path component.

#### 2.2 SystemParametersInfoW (font smoothing)
`SPI_GETFONTSMOOTHING` (0x004A), `SPI_GETFONTSMOOTHINGTYPE` (0x200A; `FE_FONTSMOOTHINGCLEARTYPE` = 2), `SPI_GETFONTSMOOTHINGORIENTATION` (0x2012; 1 = RGB). Feeds the default `PixelStructure`.

#### 2.3 Other USER32/GDI/KERNEL calls
`EnumDisplayDevicesW(NULL, i, &dd, 2)` (`EDD_GET_DEVICE_INTERFACE_NAME`); `EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm)` (orientation for flag 0x800); `EnumDisplayMonitors`, `GetMonitorInfoW`; `QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS = 2)`; `SetLayeredWindowAttributes(hwnd, colourKey, alpha, LWA_ALPHA=2 | LWA_COLORKEY=1)`; `PostMessageW(hwnd, WM_USER 0x400, 0x7B, 456)` (perf marker, flag 2 of `g_uMilPerfInstrumentationFlags`); `IsWindow`, `GetClientRect`, `InvalidateRect(hwnd, NULL, FALSE)`; `CreateRectRgnIndirect`, `CombineRgn`, `GetRgnBox`, `RectInRegion`, `SetRectRgn`, `CreateRgn`(desktop regions), `GetLastError`/`SetLastError` around them; `CreateFileMappingW`/`MapViewOfFile`/`UnmapViewOfFile` (capture); `Sleep` (display-state backoff, 10*i*i ms).

#### 2.4 D3DKMT (gdi32 display adapters)
`D3DKMTOpenAdapterFromGdiDisplayName`, `D3DKMTQueryAdapterInfo` (type 13 = driver version, `_QAI_DRIVERVERSION`, 4-byte output; type 1 = UMD version, `_KMTUMDVERSION`, 524-byte buffer), `D3DKMTCloseAdapter`. The adapter LUID is taken from the opened adapter.

#### 2.5 DXGI (dxgi.dll)
- `CreateDXGIFactory(IID_IDXGIFactory 7b7166ec-21c7-44ae-b21a-c9ae321ae369)`; `E_NOTIMPL` mapped to `0x8898008D`.
- `QueryInterface(713f394e-92ca-47e7-ab81-1159c2791e54)` on the factory: DWM-private factory (name `(guess)`: IDXGIFactoryDWM).
- `IDXGIFactory::EnumAdapters` (slot 7); `IDXGIAdapter::GetDesc` (slot 8), `EnumOutputs` (slot 7); `IDXGIOutput::GetDesc` (slot 8, DXGI_OUTPUT_DESC 96 bytes, Monitor at +88); `DXGI_ERROR_NOT_FOUND` 0x887A0002 ends the enumeration.
- Swap chain: `IDXGISwapChain` slots 8 Present, 9 GetBuffer, 12 GetDesc, 16 GetFrameStatistics, 17 GetLastPresentCount; `IDXGIResource` (IID 035f3ab4-482e-4e50-b41f-8a7f8bd8960b) slot 9 (GetUsage, `(guess)`). `ID3D10Texture2D` IID 9b7e4c04-342c-4106-a19f-4f2704f689f0. Present flags: `DXGI_PRESENT_TEST` (1) from `CheckPresentState`.
- Swap chain descriptor built by `CDisplay::CalcSwapChainParameters`: BufferUsage 0x20 (`DXGI_USAGE_RENDER_TARGET_OUTPUT`) or 0x70 (driver flags >= 0xA000 `(guess)`), BufferCount 1 or 2 (flag 0x400), SwapEffect 0 (DISCARD) or 1 (SEQUENTIAL; flags 0x400 or 0x8), Flags 1 (`NONPREROTATED`, flag 0x800), SampleDesc 1/0, format 87 (`B8G8R8A8_UNORM`) for >= 32 bpp.
- DWM swap chain (`IDXGISwapChainDWM`, slots `(guess)`): GetDesc 10, GetBuffer 9, GetFrameStatistics 14, GetLastPresentCount 15, AddRef slot 1. `DXGI_ERROR_INVALID_CALL` (0x887A0001) from GetFrameStatistics mapped to `DXGI_STATUS_OCCLUDED` (0x087A0001).

#### 2.6 D3D device layer calls (other group; how this group uses them)
`CD3DDeviceLevel1::Enter/Leave` (critical section, every HW call), `CD3DUseContextGuard`, `SetRenderTarget`, `SetClipRect`, `Clear`, `DrawPrimitiveUP`, `Present(...)`, `CheckDeviceState`, `CheckRenderTargetFormat`, `CreateSwapChain`, `CopySurfaceRect`, `ReadTexture`, `WaitForVBlank`, `AdvanceFrame`, `Set3DTransforms`, `CreateVertexShader/CreatePixelShader`, `DestroyReleasedVideoMemoryResources`, `TryReleaseNonResidentVideoMemoryResources`, `GetSupportedTextureFormat`. Device object fields used by this group: +0x18 (`CHwSurfaceRenderTargetSharedData`), +0x560 (in the RT), 2896/2912/2920 (rasteriser states), 3992 (`CHwRenderStateManager`), +0x18 DWORD realisation index.

#### 2.7 Debug and tracing switches (globals)
`g_LockAndReadLayer`, `g_LockAndReadSharedSurfaceTexture`, `g_LockAndReadCopyOfSwapChainBuffers` (force read-back of textures; debug). `dword_7FF4E189488` (present the primary display with the vsync flag when set; name `(guess)`). `g_uMilPerfInstrumentationFlags` (bit 2 -> perf message). `g_pMediaControl` (per-frame counters: `UpdatePerFrameCounters`, `GetDataPtr`; `_InterlockedAdd` on counters at +80, +84, +100 of its data). ETW: `Template_ffff`/`TemplateEventDescriptor` with `EVTDESC_ETWGUID_DRAWEVENT`, `..._LAYER_Start/Stop`, `..._FLIPCHAIN_*`, `..._METABITMAPRENDERTARGET_CAPTUREBITS_*`, `..._PROCESS_GDISPRITE_LOGICALSURFACE_ASSOCIATION`.

### Verified cross-class facts

#### Device creation and loss
- `CD3DModuleLoader` (singleton `CD3DModuleLoaderInternal`) loads `d3d10_1.dll`; `CDXGIEnumeration` is created there. `CD3DDeviceManager` is the process singleton: it finds or creates a device per (flags, adapter LUID). `CD3DDeviceTable` keeps one `ID3D10Device1` per adapter, trying feature levels 10.1, 10.0, 9.3, 9.2, 9.1 (creation flags `0x99`, SDK version `0x20`).
- Driver gating: `CheckForBadDx10Drivers` (NVIDIA `0x10DE` UMD threshold `0x0007000F000B18E1`), and 10.0 is capped to 9.3 on WDDM 1.0 unless `CCommonRegistryData::m_fForce10OnWDDM1_0` is set.
- Lost device: `0x8898008D` is the device-unusable code. `CD3DDeviceLevel1::MarkUnusable` removes the device from the table and destroys its resources. `DXGI_ERROR_DRIVER_INTERNAL_ERROR` (`0x887A0020`) goes to `CD3DRegistryDatabase::HandleAdapterUnexpectedError`, which counts errors per adapter; 5 disables the adapter.
- Video memory: `CD3DResourceManager` keeps four intrusive lists (non-evictable, previous-frame LRU, current-frame LRU, use context) and a pending SLIST. Every D3D call retries through `FreeSomeVideoMemory` on `E_OUTOFMEMORY`.

#### Vertex path
- Three staging vertex forms share the stride: V2 32 bytes (XYZDUV2: position, diffuse at +12, UV0 at +16, UV1 at +24), V8 80 bytes (diffuse at +12, UV0..UV7 at +16..+79).
- Expansion (`CHwTVertexBuffer::Builder`): z = 0.5f default; diffuse = constant colour x coverage alpha `A` (`A == 0` gives 0, `A == 1` the constant); UVs are texture matrices applied to the **transformed** position in the general path, and to the **staged** position in the fast path (which never applies the position transform).
- Drawing: dynamic VB (640,032 bytes) and IB (120,006 bytes) are ring buffers (`CHwD3DBufferSpaceLocator`, WRITE_NO_OVERWRITE until wrap, then WRITE_DISCARD). Strips draw from their second vertex.

#### Shader blobs and selection
- Vertex blobs are DXBC in `.rsrc` as `RT_RCDATA` 1000..1045 (46). Pixel blobs are 2000..2281 (282). Every ShaderEntry dword count matches its resource size / 4 (checked for all 328).
- `g_rgVertexShaders` (`0x7FF4E18A160`) and `g_rgPixelShaders` (`0x7FF4E18A440`) are inline 16-byte tables; the pointer at +8 is filled at load time (`Load_g_rgVertexShaders` `0x7FF4E106168`, `Load_g_rgPixelShaders` `0x7FF4E1075E8`, `LockResource` on `FindResourceW`).
- Selection: `DerivePipelineShader` (`0x7FF4E0FADE8`) hashes the N items, scans the table for N (`g_oPipelineEntryTable_2_Elements` `0x7FF4E18D800`, 42 rows; `_3_` `0x7FF4E18DAA0`, 330 rows; `_4_` `0x7FF4E1923E0`, 492 rows). Rows are `{vs, ps, hash[N]}`; the **last** match wins (no break).
- Input layouts pair with VS entries 4..7 (`g_rgVertexTypeInputLayoutShaderEntries` `0x7FF4E18F9A0`).

#### Pipeline
- `CHwPipelineBuilder` maps the colour source and effect list to items (56 bytes: id, kind, source, 8-DWORD parameter block, flag); register allocation per parameter: type 0..3 = 1 register, 4 = 2, >= 5 = 4.
- `CHwShaderPipeline` implements the base's pure slots (`RealizeColorSourcesAndSendState` +0x10, `InitializeForRendering` +0x18, `SendDeviceStates` +0x20). `CHwShaderCache` is a four-root trie keyed by the items; the leaf keeps the shader and the last failure.

#### Blur
- `CHwBlurShader` inflates dirty rectangles by `ceil(6.8999996f) = 7` texels. The kernel is a linear-sampled Gaussian: `CHw1DConvolutionFilterSampleCalculator` pairs adjacent taps into `R+1` hardware samples (weight `w1+w2`, offset `(a-R) + w2/(w1+w2)`), then normalises by the sum.

#### Constants
- `g_fTranslucent_Draw_Scale` = 0.5f (`0x7FF4E18CF58`).
- Tier table `g_rgTierRequirements` (`0x7FF4E18D6A0`): results `0`, `0x10000`, `0x20000` (`GetTier`). Not the same numbers as the device's own tier field (`+0x1218`: 2, 4, 5).

### Architecture
- **MIL refcount families.** `CMILRefCountBase` (plain DWORD refcount, no QI) underlies composition objects and `CMILPoolResource`. `CMILCOMBase` (COM refcount with a -1 "freed" marker; `InternalQueryInterface` answers IID_IUnknown and calls the virtual `HrFindInterface` at vtable slot 4) underlies bitmaps, palettes, brushes, `CMILFactory`.
- **Factory.** `MILCreateFactory(CMILFactory **out, int version)` requires version `0x1042EA27`, otherwise returns `0x88982F0B`. `CMILFactory` (80 bytes) holds a critical section (+0x18, initialized byte at +0x40), a WIC imaging factory (+0x48, `WICCreateImagingFactory_Proxy_0(0x236, ...)`) and a reference on the `CD3DDeviceManager` singleton. The IMILCoreFactory primary vtable has 4 slots.
- **Pool resources.** `CMILPoolResource::Release` hands the last reference to the pool (`IMILPoolManager` slot 0 with the object) when one is set, otherwise deletes it. `CD3DDeviceLevel1` is itself a `CMILPoolResource` (primary base); `CD3DResource`, `CHwDestinationTexture`, `CHwCacheablePoolBrush` and `CHwLinearGradientBrush` (at +0x08) are pool resources too. Idle-object pools: `CHwBrushPoolManager` (intrusive SList of unused cacheable brushes, refcount in the manager, notifications `UnusedNotification`/`UnusableNotification`), `CHwDestinationTexturePool` (keeps at most 4 idle textures), `CHwSolidColorTextureSourcePool` (bump allocator per frame, `m_used` at +0x28).
- **Cacheable resources.** `CMILResourceCache` is a growable slot array of `IMILCacheableResource*` with a reader/writer word at +0x38 (writer 0x80000000, refuse bit 0x40000000). Protocol: `CacheAddRef` (HRESULT) on insert, `CacheRelease` on removal, `IsValid` (bool) on read. `GetResource` swaps the sentinel `g_MILCacheableResourceDummy` into the slot while probing (AddRef/Release no-ops, CacheAddRef returns E_POINTER, IsValid false). `CBitmap` embeds one at +0x30; the device side keys its per-bitmap caches by the device cache index (`CD3DDeviceLevel1+0x18`).
- **Index allocator.** `CMILResourceCacheIndexManager` is a process singleton (`g_ResourceCacheIndexManager` @ 0x7FF4E189280) with a 32-bit bitmap guarded by a critical section; bit 0 reserved, so 31 usable indices. `CCriticalSection::Init` sets the byte at CS+0x28 to 1 on success; the manager's flag at 0x7FF4E1892A8 is that byte. `CMILResourceIndex` is its RAII holder (first DWORD, -1 = none); `CHwSurfaceRenderTargetSharedData` embeds one at `CD3DDeviceLevel1+0x18`. `CD3DDeviceLevel1::Init` ignores the result of `AcquireIndex` (`CD3DDeviceLevel1.c:1717`).

#### Bitmap object model (`CBitmap` family)
- `CBitmap` (0x100 bytes) is the abstract base of all MIL bitmaps. Its secondary views: IMILBitmap/IMILBitmapSource at +0x10, IDWMCBitmapThis at +0x18, IDWMPixelFormat at +0x20 (CSystemMemoryBitmap's table), IWICBitmap/IWICBitmapSource at +0x28 (CClientMemoryBitmap's table), IMILResourceCache at +0x30, CMTALock at +0x70. Size +0xB8, height +0xBC, dpi floats +0xC0/+0xC4, DXGI format +0xC8, premultiplied +0xCC, colour space +0xD0, palette +0xD8, lock state +0xE0, dirty-rect list +0xE8..+0xFC, content serial +0xA8.
- **View convention.** Methods reached through a secondary vtable without a `[thunk]` entry receive the view pointer; decompiled offsets are relative to it. Every doc converts to real-object offsets.
- **Lock protocol.** `CBitmapLockState` (one int: 0 free, reader count, 0x80000000 writer). `LockRead` spins while a writer holds it (no back-off); `LockWrite` fails at once. `CBitmap::HrLock` takes the state, allocates a `CBitmapLock` (160 bytes), holds a reference on the bitmap, and bumps the content serial on a write lock. Misaligned requests use `CBitmapLockUnaligned` (184 bytes): an aligned temporary is filled (read) or written back (write) through `ReadUnalignedScanline`/`WriteUnalignedScanline`.
- **Dirty rectangles.** `AddDirtyRect` only tracks rectangles while the bitmap's resource cache count (`CBitmap+0x50`) is non-zero (i.e. some device realized it). Rectangles are kept in a list of up to 5 and merged; `GetDirtyRects` returns the list if the caller's serial matches.
- **Demand bitmaps.** `CDemandBitmap` fetches bands of `height/96` rows from its `IMILBitmapSource` on lock, keeping a sorted list of row bands (`BitmapEntry`, 32 bytes) that are merged on insert.
- **Source bitmaps.** `CSourceBitmap` wraps an `IMILBitmapSource` (no copy); `CCompressedSourceBitmap` decodes an encoded WIC stream lazily on the first pixel request (decoder vendor GUID `{f0e749ca-...}`) and can drop the decoded copy again.

#### HW colour sources and brushes
- `CHwTexturedColorSource` (CMILRefCountBase-derived) is the base for texture-sampling sources. It owns the filter code (+0x18: 1 nearest-like, 2, 3 for the 4/5 modes), address modes (+0x1C/+0x20), the shader registers for a 3x2 coordinate matrix (+0x28) and a 2-float vector (+0x2C), and the 3x2 texture matrix (+0x38).
- `SendVertexMapping` of a bitmap source emits texel-clamp constants `(1/W, 1/H, (W-2)/W, (H-2)/H)` with sampler flags `1`/`3` (+4 for wrap mode 3). `SendDeviceStates` selects a sampler state from a device table (device+0xB10) by filter and address mode and binds the realized texture with `CD3DDeviceLevel1::SetTexture`.
- `CHwBitmapColorSource` (312 bytes) is a realized bitmap texture (`BindFlags` shader resource, plus render target when needed). `DeriveFromBitmapAndContext` returns a solid texture source for a device bitmap without valid content, or computes the realization parameters, asks `CHwBitmapCache::GetBitmapColorSource` for a shared source and binds the transform.
- `CHwBitmapCache` (per bitmap, per device): format key → `FormatCacheEntry` (336 bytes), size/layout key (60 bytes) → `CacheEntryList` record (72 bytes) holding the source. A "last used" source with its parameters is kept at +0x1C8/+0x1D0.
- `CHwDeviceBitmapColorSource` (336 bytes) samples an existing device texture (window surface, shared handle or shared texture) with a valid rectangle and display id.
- Brushes: `CHwBrushPool` dispatches by brush kind (1 solid, 2 pooled gradient via `CHwBrushPoolManager`, 3 bitmap via `CHwBitmapBrush`). `CHwLinearGradientBrush` (128 bytes) is a cacheable pool brush that owns a `CHwLinearGradientColorSource`, regenerated when the MIL gradient serial changes.
- Constant sources (`CHwConstantColorSource` base: colour at +0x28, child texture at +0x18, register at +0x20; subclasses: alpha, alpha-scalable with parent, MIL colour, colour transform (source type 8), component (type 4)). Source types from `GetSourceType`: 1 constant, 2 texture child, 4 component, 8 colour transform.

#### Gradients
- `CGradientTextureGenerator` builds a 1-D texture of at most 1024 texels (power of two). Clamp mode uses one border texel at each end; reflect halves the span; repeat is plain. Texels are `B8G8R8A8` with a half-texel sample offset `(v + 0.5)/n` (`g_fTranslucent_Draw_Scale` = 0.5, misnamed) and linear blend between neighbouring stops. Stops are `{float pos, D3DCOLORVALUE}` (20 bytes). Interpolation mode 1 converts stops scRGB to sRGB.
- `CGradientColorData` holds the colour and position lists (16 and 4 byte elements).

#### Glyphs
- `CGlyphRunStorage` copies `MILCMD_GLYPHRUN_CREATE`: glyph count (1..0xFFFF), flags, `n-1` float advances, `n` 16-bit glyph indices; coordinates are limited to |x| <= 5368709.11875.
- `CGlyphRunMaker::MakeBitmap` rasterises the run into a coverage bitmap (request, glyph bitmaps, positions, box, compose, optional embolden, alpha box with `width/2 - 1` / `height/2 + 1` margins for the ClearType filter).
- Atlas: `CD3DGlyphBank` owns `CD3DGlyphTank` pages (D3D surfaces). Tanks use shelf packing (left to right, new shelf below); out-of-order frees are only counted. Banks grow tanks by doubling up to a cap, destroying the oldest. Each `CD3DSubGlyph` keeps its tank and rectangle; `CD3DGlyphRunPainter::Paint` draws the glyph quads inset by half a texel and frees alpha maps unless the run keeps them (flag 0x20).
- `CGlyphPainterMemory::CleanHuge` releases a scratch block above 16 KiB.

#### Pixel formats (group 7 side)
- `CFormatConverter` wraps a source and converts on demand (`CopyPixels`); accepted MIL source formats 1..17, 20..23, 25..27; `HrConvertBitmapNoHalftone` returns the source unchanged when the DXGI formats already match.
- `CBitmapColorKey` makes a colour range transparent (accepted DXGI formats 2, 10, 28, 87, 88).
- `CPalette` (1120 bytes): 256 DWORD entries, type and count; predefined types 2..12.
- `CHalftone`: nearest-colour cube table (default 2x2x2 cube), error diffusion and ordered dither.
- `CColorReduceMC`: median cut over a 32x32x32 histogram (5 bits per channel), up to N+1 unique colours recorded exactly.
- `CFloat16`: round-to-nearest half conversion (normal branch formula to verify).

### Window nodes, sprites and the window manager (contract with dwmredir)

- `CWindowNode` (712 bytes) is a visual that shows one redirected window. Its keys: the **sprite key** `+0x118` (64-bit, from dwmredir; `CWindowManager` maps it to the node through an RTL table), the **host key** `+0x110` (1 = hosting node), and the composition's `CWindowManager` (`comp+0xC0`) which keeps one association entry per host key.
- Content sources, in the order `RenderContent` tries them: the GDI sprite (`CMilGdiSpriteBitmap`, +0x1A8, type 56), the DX flip chain (+0x238, type 55) with a last-known-good copy (+0x240), the DX flip-model surface (+0x250, type 57), logical surfaces A/B (+0x1D0/+0x1D8, type 56). Protected content (`PROTECTCONTENT`) paints black.
- DX completion: `NOTIFYDXUPDATE` (49) records a `PendingDxUpdate` (0x58 bytes) under a `TokenToUpdateListRecord` keyed by the present token (RTL table at +0x160). `CPresentHistory` (group 2) signals completion through `ProcessPresentHistoryToken`, which adds local dirty rectangles and releases the responses.
- GDI side: `CMilSurfaceManager` (`IMilRedirectedGDISurfaceManager`) maps an `HLSURF` to a `CMilRedirectedGDISurface`; `CLogicalSurfaceHandleMap` maps logical surface handles (and DX shared handles) to sprites.
- DX side: `CSurfaceManager` opens swap chains by shared handle (`SfmDxOpenSwapChain`), owns the flip-model surface list and the present-history tokens (types 1, 2, 3, 5, 6). `CDxFlipModelSurface` (opcode 100, 16-byte payload: shared handle) is the back-buffer set; `Reset`/`ReleaseBinding` close it when the application goes away, and `CWindowNode::DiscardOutdatedDxFlipModelSurfaces` drops the older ones.
- Cached visual images (`CMilCachedVisualImageDuce`, opcode 131 + freeze 103) render a visual subtree into an offscreen target for live previews and thumbnails; after freeze they are bitmap sources.

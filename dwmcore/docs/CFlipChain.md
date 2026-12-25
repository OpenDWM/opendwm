# CFlipChain

**Base:** `CMilSlaveBitmap` (slave bitmap base; the vtable also carries `CMilSlaveResource` and `CMilGdiSpriteBitmap{for IDWMPixelFormat}` sub-objects) · **Implements:** `CMilSlaveResource` (primary), `IDWMPixelFormat` (sub-object), the bitmap-source/draw interface of `CMilSlaveBitmap` · **Size:** not recovered from the ctor (fields used up to +0x3A0 at least; buffer array at +0x150 of `this[42]`, see Field layout; allocation site in `_global.c`/`CResourceFactory`, not confirmed)
**Source:** export/classes/CFlipChain.c (54 functions) and SharedBufferDataFlipChain.c (4 functions). Summary depth: the state machine and timing code were read at the level needed to describe the protocol; line-by-line detail of `UpdateBufferState` (240 lines) and the `ProcessSetPresentParameters` branches is listed as open questions.

## Purpose
The server side of a **DX flip-model surface** (redirected flip chain). A client (udwm / the application through dwmredir) creates a flip chain with `MILCMD_FLIPCHAIN_CREATE`, supplies `DWM_PRESENT_PARAMETERS` and an array of buffers, and presents by putting the flip chain's visual content into a section. dwmcore keeps the buffers as `CBitmapOfDeviceBitmaps` (one per buffer, a D3D texture per device/display), tracks each buffer's state (pending, complete, displayed, retired), computes the frame timing from the DWM composition timing (display frame deltas, source frame times from durations or rates), and exchanges timing and shared data with DWM (uDWM / dwm.exe) through two shared-memory rows (`CMrowReader`/`CMrowWriter`). It is a resource (`IsOfType` = 0x37, 0x36 or 0x24) drawn by `CFlipChain::Draw` through the bitmap-draw path of `CMilSlaveBitmap`.

Threading: composition thread. Buffer completion is reported back to the client through the present history token (`ProcessPresentHistoryToken`).

## Field layout (selected, byte offsets)
Offsets come from the pseudocode index forms: `*((_DWORD*)this + n)` = byte `4n`, `*((_QWORD*)this + n)` = byte `8n`. Only fields confirmed by at least one access are named.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x2F | `CMilSlaveBitmap` base | | see its doc |
| +0x28 | `DWORD` | m_width | `ProcessCreate` from cmd+8 |
| +0x2C | `DWORD` | m_height | `ProcessCreate` from cmd+12 |
| +0x38 | `DWORD` | m_format | DXGI_FORMAT from `ProcessCreate` cmd+16 |
| +0x3C | `BYTE` | m_hasAlpha | `HasAlphaChannel(format)` |
| +0x40 | `DWORD` | m_formatClass | 2 for float formats (2, 10), 1 for 8/10-bit formats (11, 24, 28, 61, 87, 88); else error (Constants). Same classification as `CHwDisplayRenderTarget::Create`. |
| +0x108 | `DWORD` | m_pendingCount | `MarkBufferComplete` tests and decrements it (`this[66]` in the pseudocode) `(guess name)` |
| +0xE4 / +0xE8 | `DWORD` | m_readRow1 / m_readRow2 | written by `ReadSharedDataFromDwm` from DWM row elements 12 and 8 |
| +0xF0 | `DWORD` | m_currentIndex | index of the buffer in use (`this[60]`, `(guess)`) |
| +0x128 | `QWORD` | m_sharedTimestamp | `ReadSharedDataFromDwm` (DWM row element 0) |
| +0x130 | `QWORD` | m_completedCount | incremented by `MarkBufferComplete` (`(guess)`) |
| +0x150 | `DynArrayImpl<0>` (0x20) | m_buffers | data pointer = `CFlipChain::Buffer *` array (`this[42]` QWORD); inline storage +0x158, capacity +0x164, count +0x168 (`this[90]` DWORD) |
| +0x188 | `DWORD` | m_lastTokenFrame | compared with the present token in `MarkBufferComplete` (`this[98]`) `(guess)` |
| +0x1B0 | `DWORD` | m_tokenId | ctor: `CFlipChain::s_ulTokenIdCounter++` (`this[108]`) |
| +0x1B8 | `CMrowWriter<SharedBufferDataFlipChain> *` | m_pSharedWriter | `WriteSharedDataToDwm` (`this[55]` QWORD) |
| +0x1C0 | `CMrowReader<SharedBufferDataFlipChain> *` | m_pSharedReader | `ReadSharedDataFromDwm` (`this[56]` QWORD) |
| +0x1C8 | `CMrowWriter<_DWM_TIMING_INFO_EX> *` | m_pTimingWriter | `WriteCompositionTimingInfo` (`this[57]` QWORD) |
| +0x1D0 | `DynArrayImpl<0>` (0x20) | m_sharedSurfaces | array of 88-byte `SharedSurfaceEntry`; `AddSharedSurfaceEntry` appends (`this[58]`) |
| +0x1F0 | `LUID` | m_adapterLuid | `WriteSharedDataToDwm` passes it to the shared data ctor (`this+496`) |
| +0x1F8 | `HMONITOR` | m_monitor | `this[63]` QWORD; key for `SurfaceIndexFromDisplayIds` (line 1192 compares it) |
| +0x200 .. +0x33B | `_DWM_TIMING_INFO_EX` image (0x13C bytes) | m_timingInfo | copied from `CComposition+488` by `WriteCompositionTimingInfo`, then filled with the flip-chain fields and written to the timing row |
| +0x358 | `BYTE` | m_flags | bit 0 = present-parameter flag, bit 1 = blocked (the shared data ctor takes both) |
| +0x381 | `BYTE` | m_initialized | `Initialize` tests `this+897` |

Fields used by the timing code but not yet named: `this[13]` (composition pointer at +0x34? see `CMilSlaveBitmap`), `this[20]`, `this[21]` (QWORD rates), `this[38]`, `this[39]`, `this[40]`, `this[41]` (QWORD timestamps), `this[48]`, `this[50]`, `this[52]`, `this[59]`, `this[61]`, `this[92]`, `this[94]`, `this[102]`, `this[104]`, `this[105]`, `this[106]` (QWORD pointer to the composition's timing record at `composition+488`).

Buffer record (`CFlipChain::Buffer`, 128 bytes, address `buffers + (index << 7)`), offsets as used by `MarkBufferComplete`, `WriteCompositionTimingInfo` and `TraceBuffer`:
| Offset | Notes |
|---|---|
| +0x00 | `CBitmapOfDeviceBitmaps *` (the buffer bitmap; `AddUpdateRect` target) |
| +0x08 | `DWORD` present token (compared with the token argument of `MarkBufferComplete`) |
| +0x28 | `QWORD` source frame time (read as `rec+40`) |
| +0x40 | `QWORD` display-side time (read as `rec+64`) |
| +0x48 | `int` frame duration (added to the frame time in `WriteCompositionTimingInfo`, `rec+72`) |
| +0x7C | `DWORD` pending/complete flag (`== 1` tested in `MarkBufferComplete` and `MarkBufferPending`) |

Other buffer-record fields (state, rates, serial numbers) are not yet named; `UpdateBufferState` writes them.

## Vtable
`CFlipChain::vftable` (0x7FF4E180A80) primary, and the CMilSlaveResource sub-object `CFlipChain::vftable{for CMilSlaveResource}` at 0x7FF4E177B40:

| Slot | Method | Address |
|---|---|---|
| +00 | `CFlipChain::ReleaseDeviceResources` (primary) | 0x7FF4E1141F0 |
| +08 | `CFlipChain` `vector deleting destructor` adjustor 96 | 0x7FF4E15125C |

CMilSlaveResource sub-object (0x7FF4E177B40): QI (0x7FF4E0B5748), AddRef (0x7FF4E0B10A8), Release (0x7FF4E0B2C70 folded), deleting destructor (0x7FF4E11479C), `CMilImageSource::HrFindInterface` (0x7FF4E14B810), `Initialize` (0x7FF4E115620), `IsOfType` (0x7FF4E112958), `UpdatePresentProperties` stub, `OnChanged` (stub), `HasContent` (CMilSlaveBitmap, 0x7FF4E0EF500), `IsAlphaScalable` (0x7FF4E0BA48C), `Draw(CDrawingContext *, MilBitmapWrapMode)` (0x7FF4E151100), `GetBounds` (0x7FF4E113250), `GetResolution` (CMilSlaveBitmap), `GetBitmapSource` (0x7FF4E1132BC), `IsAlphaScalable` again, `ProcessSection(CMilSlaveHandleTable *, MILCMD_BITMAP_SECTION const *)` (0x7FF4E155628, E_NOTIMPL stub), `IsAnimate(bool *)` (0x7FF4E15070C), `UpdateAnimateValues(FRAME_TIME_INFO *)` (0x7FF4E150CA0).

## Command handlers (MILCMD_FLIPCHAIN_*; udwm opcodes 87-100 range)
| Handler | Address | Behaviour (summary) |
|---|---|---|
| `ProcessCreate` | 0x7FF4E114C98 | `Reset()`; stores width/height (+0x28/+0x2C) and format (+0x38, `HasAlphaChannel` -> +0x3C); format class to +0x40 (2 or 1); unsupported format -> `0x88982F48` (line 266, `DoStackCapture(hr, 266)`) |
| `ProcessInitializeSharedDataObjects` | 0x7FF4E115220 | creates the shared rows, `CacheSharedHandlesForRect` for the rectangle |
| `ProcessRequestSharedHandle` | 0x7FF4E116B9C | `CacheSharedHandle(LUID, HMONITOR, ...)` and returns the handle |
| `ProcessSetPresentParameters` | 0x7FF4E1501A0 | validates a `DWM_PRESENT_PARAMETERS` copy at cmd+8 and rebuilds the buffers only when the parameters changed (see checks below); otherwise updates the source rate |
| `ProcessGetCompositionTimingInfo` | 0x7FF4E150538 | copies the timing row back to the client |
| `ProcessModifyFrameDuration` | 0x7FF4E150608 | changes the frame duration of a buffer (`TraceBuffer` on error) |
| `ProcessResetSourceFrameCounters` | 0x7FF4E1506C8 | `ResetSourceFrameCounters` |
| `ProcessUpdateMargins` | 0x7FF4E1130C0 | stores the margins (`MILCMD_FLIPCHAIN_UPDATEMARGINS`) |
| `ProcessPresentHistoryToken` | 0x7FF4E113600 | marks the buffer for the token complete (`MarkBufferComplete`), then writes shared data and timing |
| `ProcessSection` | 0x7FF4E155628 | `E_NOTIMPL` (0x80004001) stub; flip-chain sections are not used through this slot |

`ProcessSetPresentParameters` checks (returns `0x88980093` at 581/591 for wrong device/state, `E_INVALIDARG` 0x80070057 at 599, 606, 611, 619 and the buffer-count minimum `< 2` at 619): the device state must be `2`, the flip chain state `3`, the width/height (or ratio) must be non-zero, `BufferCount >= 2`. If the buffer count, size or ratio changed, `InitializeBuffers(params)` (line 692) is called; otherwise only the source frame rate and duration change.

`CreateBuffers(count)` (0x7FF4E14FCC4) allocates `count` `CBitmapOfDeviceBitmaps` through `CreateBitmap` and `AddBuffer`; `InitializeBuffers` (0x7FF4E14FDD4) registers animation (`CComposition::RegisterAnimateResource`), computes the primary VBlank rate (`GetPrimaryVBlankRateAndPeriod`), resets serial counters and sets each buffer's state.

## Buffer state machine (summary)
`UpdateBufferState(index, state, timestamp)` (240 lines) is the single writer of a buffer's state. Observed state values passed by callers: `0`, `1`, `2` (complete, from `MarkBufferComplete` when the token's buffer had a non-zero rect), `7`, `8` (`MarkBufferComplete` passes `2` or `8`). `MarkBufferComplete(token, bitmap, dirtyRect, state)` adds the dirty rectangle to the buffer's bitmap (`CBitmapOfDeviceBitmaps::AddUpdateRect`), walks back through earlier buffers that were still pending (their state is `1` in `+0x7C`) and completes them too (`UpdateBufferState` loop), then completes the matching buffer. `MarkBufferPending(token, count)` and `UpdatePending` do the reverse for the pending count. `RetireFrames` releases buffers whose display time has passed (`UpdateBufferState`). `TraceBuffer(index, bool)` writes an ETW event (`EVTDESC_ETWGUID_FLIPCHAIN_BUFFER`); `TraceGlitch` writes `FLIPCHAIN_GLITCH`; `TraceBuffer` also emits `FLIPCHAIN_Pending`, `FLIPCHAIN_DURATION`, `FLIPCHAIN_Complete`, `FLIPCHAIN_Dirty`, `FLIPCHAIN_SETPRESENTPARAMETERS` (ETW names from the global table).

## Timing
- `UpdateTimingInfo()` (0x7FF4E1132FC): the per-frame driver. Reads the DWM row (`ReadSharedDataFromDwm`), updates buffer states (`UpdateBufferState`), increments the frames-displayed counter, and writes the timing row and the shared row (`WriteCompositionTimingInfo`, `WriteSharedDataToDwm`).
- `WriteCompositionTimingInfo()` (0x7FF4E112C00): copies `CComposition+488` (the composition timing record, 0x13C bytes) into the timing row and fills the flip-chain fields: available complete buffers (`GetAvailableCompleteBuffers`), source frame times (`buffer+0x40 + buffer+0x48`), refresh rate deltas, and `(frame index + m_writeCounter - m_readCounter) % n` for the current buffer.
- Every division by the client's source rate goes through `DivideRates` (`CRateInfo.h`), in 64 bits. The original multiplies in 32: a source denominator of `0x40000000` at 60 Hz makes the denominator 0, and the division ends the DWM.
- Display frame delta: `GetDisplayFrameDelta` picks `ComputeDisplayFrameDeltaBasedOnRates` (rate mode) or `FindDisplayFrameDeltaBasedOnDurations` (duration mode). Source frame times: `ComputeSourceFrameTimesBasedOnRates` and `ComputeSourceFrameTimesBasedOnDurations`.
- `UpdateAnimateValues(FRAME_TIME_INFO *)` (0x7FF4E150CA0) advances the animation for the frame: `AdvanceFrame`, `RetireFrames`, `GetDisplayFrameDelta`, `TraceGlitch` on a missed frame.
- `IsAnimate(bool *)` reports whether buffers are still pending (`GetAvailableCompleteBuffers` and `GetUnconfirmedBuffers`).

## Shared data with DWM (SharedBufferDataFlipChain)
`WriteSharedDataToDwm` (0x7FF4E112CB4) builds a `SharedBufferDataFlipChain` on the stack (ctor at 0x7FF4E112C30, arguments: token id (+0x1B0 of this, `this[108]`), `this[90]` (present count), `this[55]`, `this[61]`, `this[66]`, the 8-byte timestamp `this+376`, the device's `(composition+472)`, `this`, the two flags from `this+856` (bit 0 and bit 1 of +856), the LUID (+496) and the HMONITOR (+504)), then `CMrowWriter::UpdateData(row, &data)` (line 1860 = 0x754 on failure). The data is a header (0x60 bytes: token, sizes, LUID, HMONITOR, flags) followed by `count` entries of 88 bytes (`SharedSurfaceEntry`), copied with `Copy` (0x7FF4E112F38, 88 bytes per entry, buffer grows via the process heap, line 127 on failure). Entries carry the shared handle of each buffer's surface per display (`CacheSharedHandle` fills them).

`ReadSharedDataFromDwm` (0x7FF4E112B80) reads `row->Read(1)` (CMrowReader::GetData) and copies two DWORDs (+8, +12) and a QWORD (+0) into `this[57..58]`, `this[37]`. Failure line 1901 (0x76D) and release line 1911 (0x777).

## Surface indices and shared handles
- `SurfaceIndexFromDisplayIds(LUID, HMONITOR, bool, uint *)` (0x7FF4E114ABC) maps an adapter LUID and monitor to a surface index: `CDisplaySet::GetDisplayIndexFromAdapterLUID` / `GetDisplayIndexFromMonitor` (see CDisplaySet), creating an entry with `CreateSurfaceIndexForDisplayIds` (0x7FF4E150EC8) if none exists (`AddSharedSurfaceEntry`).
- `CacheSharedHandle(LUID, HMONITOR, bool, uint)` (0x7FF4E114890): obtains the render interface of the device (`CDeviceDependentResource::GetRenderInterface`), the buffer's bitmap (`CreateBitmap`/`AddBuffer`), and caches the DXGI shared handle for the display (line 1192: `-2147024809` E_INVALIDARG when the monitor does not match).
- `CacheSharedHandlesForRect(TMILFlags<SharedDisplaySurface>, RECT const *)` (0x7FF4E115350): for every display of the set (`CDisplaySet::Display`) whose rectangle intersects the request, `CacheSharedHandle`.

## Constants
| Value | Meaning |
|---|---|
| 0x37 (55), 0x36 (54), 0x24 (36) | `IsOfType` values (0x36 = TYPE_BITMAPSOURCE, 0x24 = TYPE_IMAGESOURCE; 0x37 is the flip-chain type, not listed in udwm's `milcore.h`) |
| 2, 10 | DXGI_FORMAT float formats -> format class 2 (R32G32B32A32_FLOAT, R16G16B16A16_FLOAT) |
| 11, 24, 28, 61, 87, 88 | DXGI_FORMAT 8/10-bit -> class 1 (R16G16B16A16_UNORM, R10G10B10A2_UNORM, R8G8B8A8_UNORM, R8_UNORM, B8G8R8A8_UNORM, B8G8R8X8_UNORM) |
| 0x88982F48 | unsupported format (`ProcessCreate`, line 266) |
| 0x88980093 (-2003304301) | flip chain state error in `ProcessSetPresentParameters` (lines 581, 591) |
| 0x80070057 | `E_INVALIDARG` (lines 599, 606, 611, 619, 1192) |
| 0x80004001 | `E_NOTIMPL` (`ProcessSection`) |
| 0x88980085 / 0x88980007 / 0x8898000A | not used directly here |
| 88 bytes | `SharedSurfaceEntry` size |
| 0x60 bytes | `SharedBufferDataFlipChain` header |
| 0x13C bytes | `_DWM_TIMING_INFO_EX` copy |
| 128 (0x80) | buffer record stride |
| ETW | `EVTDESC_ETWGUID_FLIPCHAIN_Complete / Pending / DURATION / BUFFER / GLITCH / SETPRESENTPARAMETERS / Dirty` |

## Relationships
- Base: `CMilSlaveBitmap`. Uses: `CBitmapOfDeviceBitmaps` (buffers, `AddUpdateRect`), `CDisplaySet` (display lookup), `CDeviceDependentResource` (render interface), `CComposition` (timing record at +488, `RegisterAnimateResource`, `UnregisterAnimateResource`, `NotifyOnChanged`), `CMrowReader/CMrowWriter` (shared rows), `SharedBufferDataFlipChain`, `CMilSlaveHandleTable` (command input), `CMilGdiSpriteBitmap`-style `IDWMPixelFormat`.
- Drawn by `CMilSlaveBitmap::Draw` (inherited) from `CFlipChain::Draw` (0x7FF4E151100), which calls `UpdateTimingInfo` first.
- Used by: `CWindowRenderTarget` and `CSlaveHWndRenderTarget` through `ProcessSection` (slot routing, `CFlipChain::ProcessSection` is the target-side handler).
- Client: udwm (`CDrawGlassInstruction`, flip-model windows) and dwmredir through opcodes 87-100 (see `docs/dwmcore.md`).

## Open questions
1. **Buffer state values**: the enum names (`CFlipChain::BufferState`) are not recovered. Observed values: 0, 1, 2, 7, 8. Read `UpdateBufferState` (0x7FF4E113738, 240 lines) and `MarkBufferPending` (0x7FF4E113C1C) to assign names.
2. **Record offsets in the 128-byte buffer**: only a few offsets are confirmed (+0x00 bitmap, +0x08 token, +0x18 state, +0x40/+0x48 timing, +0x7C pending flag). The rest need a field pass over `TraceBuffer` (0x7FF4E113E9C) and `UpdateBufferState`.
3. `ProcessSetPresentParameters` branches (lines 581-692): the `DWM_PRESENT_PARAMETERS` field names (`Windowed`, `BufferCount`, `Width/Height` or `Ratio`) need the struct layout (copy at cmd+8). Confirm against udwm's client code (`CDrawGlassInstruction` or the flip-model sender in udwm, if present).
4. The shared-row CMrow reader/writer layout (`CMrowReader<SharedBufferDataFlipChain>`, `_DWM_TIMING_INFO_EX`) belongs to another group; the field positions used here (+8, +12 for the reader) should be cross-checked with that class.
5. Allocation size and the exact `this[...]` member names for +0x150..+0x1F8 were not confirmed.
6. The DXGI shared-handle exchange (`CacheSharedHandle`, `ProcessRequestSharedHandle`) returns handles that dwm.exe/uDWM open; document the handle format in `docs/dwmcore.md` section for the protocol (not in this class's doc).

## Re-implementation (layer 10)

`src/CFlipChain.{h,cpp}`: 0x388 bytes, complete. `IFlipChainClientRow` is our abstract form of the client row.

Buffer states: 0 free, 1 pending, 2 complete, 3 display pending, 4 displayed, 5 skipped, 6 leaving, 7 retired, 8 complete with no frame in progress (times come from the
clock). `+0x140` is `m_cFramesMissed` and `+0x148` `m_cFramesDropped`. `DWM_PRESENT_PARAMETERS_DWM` is packed at `+0x359`; `UsesPresentParameters()` reads `fQueue` at `+0x35D`.

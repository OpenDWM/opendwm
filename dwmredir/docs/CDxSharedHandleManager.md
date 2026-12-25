# CDxSharedHandleManager

The shared surface ring of one window with windowed DX content: Windows 7's blit-model redirection, not the flip model (`dwmredir.md` §7).
A D3D runtime in the client asks for a surface to render into (`0x80000001`), renders, and says it is done (`0x80000003`); dwmredir hands
out the shared handles that dwmcore's `CFlipChain` made, one per buffer and per adapter and monitor, and tells the window node about each
present. The two sides publish to each other through two MROW rows, so neither waits for the other. 16 functions, 865 lines of pseudocode.
`src/CDxSharedHandleManager.h`, `.cpp`.

Layer 7 has the ring: 13 functions. Layer 8 adds the other three: `UpdateRedirBltSurfaceValid` (`0x7FF71993B50`), the blt model's update;
`GetCompositionTimingInfo` (`0x7FF71993C24`), a window's timing; `ModifyFrameDuration` (`0x7FF71993E60`).

## Object

240 bytes, from `WPF::g_pProcessHeap->Alloc`, **not zeroed**. No base class, no vtable. Owned by the window (`CMilWindowContext` `+0x1B8`),
which makes it in `EnsureSharedHandleManager` and ends it in `DestroySharedHandleManager`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | pointer | `m_pFlipChainReader` | dwmcore's reader of the flip chain's row, from `InitializeSharedHandleDataObjects`. Deleted through slot 0 |
| `+0x08` | `CLocalMrowWriter<SharedBufferDataDwm>*` | `m_pWriter` | The row this side publishes. Its reader went to dwmcore in the same command |
| `+0x10` | `SharedBufferDataDwm` | `m_dwmData` | What was last published, below |
| `+0x28` | `SharedBufferDataFlipChain` | `m_flipChainData` | The flip chain's row as last read (`SharedBufferDataFlipChain.md`), with a heap copy of its entries |
| `+0x90` | handle | `m_hFlipChain` | A reference |
| `+0x94` | handle | `m_hNode` | The window node, a reference |
| `+0x98` | `UINT64` | `m_uRefusedUpdate` | The update count at the last refusal |
| `+0xA0` | `LUID` | `m_luidShared` | The adapter of the last surface handed out. **Uninitialised until the first share** |
| `+0xA8` | `UINT` | `m_cRefusals` | Refusals of the same update count; or, while a reset is pending, refusals towards it |
| `+0xAC` | `bool` | `m_fResetPending` | The update count's low half wrapped |
| `+0xB0` | pointer | `m_hSharedSurface` | The last surface handed out; cleared by each update |
| `+0xB8` | `DXGI_FORMAT` | `m_formatShared` | Its format. Uninitialised until the first share |
| `+0xC0` | pointer | `m_pTimingReader` | dwmcore's reader of the flip chain's timing row (`_DWM_TIMING_INFO_EX`), asked for by the first `GetCompositionTimingInfo` and kept. Deleted through slot 0 |
| `+0xC8` | `UINT` | | Zeroed by `Create`, read by nothing |
| `+0xD0` | `DynArray<FrameInFlight>` | `m_rgFramesInFlight` | Count at `+0xE8`, oldest first. Kept only with more than one buffer; read by `GetCompositionTimingInfo`, the newest changed by `ModifyFrameDuration` |

`FrameInFlight` is 16 bytes: the token (8), the frame's duration in refreshes (4, `-1` for unknown), and 4 bytes of stack padding from
`UpdateFramesInFlight`'s frame.

`Create` sets `+0x00`, `+0x08`, `+0x90`, `+0x94`, `+0xC0`, `+0xC8`, the array and the flip chain row's entries; `Initialize` zeroes `+0x10`
to `+0x90` and sets `+0x98`, `+0xA8`, `+0xAC`, `+0xB0`. So `+0xA0` and `+0xB8` hold whatever the heap held until a share writes them. Only an
update reads them, and an update needs an outstanding surface, which needs a share, so this cannot be seen through the messages; the
protocol model's update step waits for a share for this reason. Ours zeroes the whole block.

### `SharedBufferDataDwm` at `+0x10`

dwmcore's `FLIPCHAIN_CLIENT_DATA` (`../dwmcore/src/CFlipChain.h`), which reads the first 16 bytes. Names from dwmcore's fields that it fills
in `ProcessInitializeSharedDataObjects`.

| Offset | Name | Meaning |
|---|---|---|
| `+0x00` | `token` | The update count. **Only its low half moves**: `add dword [+0x10], 1`, and a reset writes 1 to the low half |
| `+0x08` | `iRead` | The buffer the flip chain is to show: the one just written (dwmcore's `m_iClientRead`) |
| `+0x0C` | `iNextWrite` | The buffer the client writes next (dwmcore's `m_iNextWrite`) |
| `+0x10` | `tokenLast` | The token of the last update. dwmcore does not read it, but its init writes `m_tokenComplete` here |

dwmcore writes the whole record during the flush of `InitializeSharedHandleDataObjects` (the command carries a pointer to it): token =
the flip chain's pending token plus one in the low half, `tokenLast` its completed token, and its two indices.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF7198B130` | `Create(channel, flags, rect, hFlipChain, hNode, &p)` | Null channel or flip chain: `E_INVALIDARG` (lines `0x30`, `0x31`). Allocation (`0x35`), `Initialize` (`0x3B`); on failure `Destroy` (the original: the destructor and `Free`, which keeps the references `Initialize` took) |
| `0x7FF7198B230` | `Initialize` | Zeroes the two rows. `AddRefResource` of the flip chain (`0x59`) and of the node (`0x5C`); `CLocalMrowWriter::Create` (`0x64`); its `GetReader` (`0x69`); `InitializeSharedHandleDataObjects(flip chain, flags, rect, reader, &m_dwmData, &m_pFlipChainReader)` (`0x73`). Then refusals and the reset flag cleared, the row published, no surface. On failure `Create` destroys the object; the reader handed to dwmcore is not deleted here |
| `0x7FF71989D8C` | Destructor | Deletes the writer, dwmcore's reader and the timing reader through slot 0, frees the array and the entries. No handle is released |
| `0x7FF71989D20` | `Destroy(channel)` | Releases the flip chain (`0x97`) and the node (`0x98`), runs the destructor and frees itself, **whatever the releases returned**, and returns the second release's result. `dwmredir.md` §11, item 13 |
| `0x7FF71989E78` | `GetUpdatedFlipChainData` | `GetReadPointer(1)` on dwmcore's reader (`0x1CE`; the original copies even then, through a null pointer, and ours keeps the row it has), `Copy` into `+0x28` (its result not looked at), `ReleaseReadPointer` (`0x1D6`), `RetireFramesInFlight`. Returns the release's result |
| `0x7FF71989EE4` | `RetireFramesInFlight` | With more than one buffer: drops the leading frames whose token's **low half** is at most the flip chain's pending token's low half (`DynArray` remove, inlined; its range check at `0x214` cannot fail) |
| `0x7FF71989F0C` | `SendUpdatedDwmData` | `UpdateData` of `m_dwmData` (`0x23E`, only without a wrapper) |
| `0x7FF7198A5EC` | `UpdateFramesInFlight(token, duration)` | With more than one buffer: retire, then append (`DynArray::Add`, inlined: lines `0xB0`, `0xBB`) |
| `0x7FF7198AD20` | `ShareSurfEntryIndexFromLuidAndMonitor` | The first entry with that monitor, adapter and monitor-specific flag. None: `E_INVALIDARG`, line `0x263`, list `0x7FF71998DE0` |
| `0x7FF7198ADD8` | `GetAvailableEmptyBuffers(fStrict)` | One buffer: 1 when not strict, or when nothing is pending, the frame is not older than the last completion (`qpcFrame >= qpcComplete`), and the completed token is `tokenLast`; else 0. More: `(n + iRetire - iNextWrite) % n`. None: 0 |
| `0x7FF7198AD8C` | `GetIndexOfBufferToShare(fWait, &i)` | Strict when waiting is asked for or the ring has several buffers, unless the same update count has had more than 60 refusals. With a buffer: `iNextWrite`. Without: `0x88980095` if strict ("try again"), else `0x88980091`; line `0x209`, list `0x7FF71997C70` |
| `0x7FF7198AB94` | `GetSharedHandle` | Below |
| `0x7FF7198A4F4` | `MarkSharedHandleBltPending(channel, unused, token, flags, rect, pid, duration)` | Below |
| `0x7FF71993B50` | `UpdateRedirBltSurfaceValid(channel, hDxImage, luid, surface, token, flags, rect, pid, duration)` | Layer 8, below |
| `0x7FF71993C24` | `GetCompositionTimingInfo(channel, &info, parameters)` | Layer 8, below |
| `0x7FF71993E60` | `ModifyFrameDuration(fRelative, duration)` | Layer 8. The newest frame in flight, if any: its duration set, or moved by the value with `fRelative`. ETW `RedirModifyFrameDuration`: the frame's token, high half then low, `fRelative`, the value, the new duration. No frame: nothing, not even the event |

### `GetSharedHandle(channel, luid, monitor, fWait, flags, &h, &format, &update)`

The outputs are zeroed first. Every check uses list `0x7FF71997C58` (`E_INVALIDARG`, `0x88980095`, `0x88980091`, `0x8898009A`,
`0x8898009E`).

1. `GetUpdatedFlipChainData` (`0xC1`). Flip chain flag 1, device lost: `0x8898009A` (`0xC7`). Flag 2, wrong monitor: `0x88980091` (`0xCC`).
2. A reset pending: one more refusal; it stays pending while there have been at most 60 and the flip chain has completed something
   (completed token's low half not `0xFFFFFFFF`), and the client is told `0x88980095` (`0xE1`). Otherwise the reset: `FlushDxUpdates` on the
   node if something was completed (`0xEB`), `tokenLast`'s and the update count's low halves to 0 and 1, refusals to 0,
   `FlipChain_ResetSourceFrameCounters` (`0xF3`), `MilComposition_SyncFlush` (`0xF4`), publish.
3. `GetIndexOfBufferToShare` (`0xFB`). With a buffer, the entry for the adapter, monitor and flag bit 3 (`0x104`): its handle for that buffer,
   its format, and the update count are the outputs, and the surface and format are kept. No entry: `0x8898009E` if the adapter is the flip
   chain's own (`0x10E`), `E_INVALIDARG` if the monitor is its own (`0x113`); both end here.
4. A surface: the adapter is kept. **None**, which includes a refused buffer and an entry without a handle for it: the flip chain is asked to
   make one, `RequestSharedHandle` (`0x12F`, not returned), and a commit (`0x130`), and the client is told `0x88980095` (`0x135`).
5. Any failure but `E_INVALIDARG` and `0x8898009E` is a refusal: counted per update count (`+0x98`, `+0xA8`).
6. ETW `RedirGetSharedHandle`: the update count's high and low halves, `GetAvailableEmptyBuffers(true)`, the buffer index, the flip chain's
   retire index, the surface.

### `MarkSharedHandleBltPending`

`WindowNode_NotifyDxUpdate(node, flip chain, token, the kept adapter, the kept surface, pid, flags, rect, duration)` (`0x170`). On success:
`GetUpdatedFlipChainData` (result not looked at); the update count's low half plus one, and a wrap sets the reset flag; `iRead` =
`iNextWrite`, `tokenLast` = token, `iNextWrite` = `(iNextWrite + n + 1) % n` with `n` the flip chain's buffer count (a division by zero for
0 buffers, which cannot follow a share; ours leaves `iNextWrite` alone then, `AdvanceRing`); `UpdateFramesInFlight`; publish; ETW `RedirUpdateSharedSurface` (the token's halves, available
buffers, `iRead`, retire index, surface). In every case the kept surface is cleared. The third parameter is the window's outstanding
surface, which is not read.

### `UpdateRedirBltSurfaceValid` (layer 8)

`0x80000004` with flag `0x20`, the blt model: the client's own redirection surface holds a frame. `WindowNode_NotifyDxImmediateUpdate(node,
the window's DX image, the update count, luid, surface, pid, flags, rect)` (`0x1AA`): the image passed is the window's `+0x90`, not the
ring's flip chain (the same unless a recreation is pending), and the "token" the node gets is the **update count**, not the client's
token. On success the ring moves on exactly as `MarkSharedHandleBltPending` moves it, with the client's token as `tokenLast`, and
publishes. No ETW event. Nothing is kept or cleared about a shared surface: this path has none.

### `GetCompositionTimingInfo` (layer 8)

1. Without a timing reader: `FlipChain_GetCompositionTimingInfo(flip chain, &m_pTimingReader)`, a sync command that hands back a reader of
   the flip chain's timing row (`0x28E`). Every check here uses list `0x7FF71998DE8`: `0x8000000A`, `0x88982F0C`, `0x88980092`, `0x88980094`.
2. `GetUpdatedFlipChainData` (`0x292`).
3. `GetReadPointer(0)` on the timing reader (`0x294`).
4. Frames in flight: `tokenLast` minus the flip chain's pending token, in low halves, when it is larger, else 0.
5. The row is copied (316 bytes). Then the three extended fields: `+0x124` the update count, `+0x12C` `tokenLast`, `+0x134` the flip chain's
   completed token; `cBuffersEmpty` (`+0x11C`) is `GetAvailableEmptyBuffers(false)`, zero-extended.
6. With frames in flight and present parameters: with a source rate, `(rate.num * src.den * n) / (rate.den * src.num)` in **single
   precision**, each product an unsigned 32-bit number that may wrap, converted through a signed 64-bit integer (`cvtsi2ss rax`), divided
   with `divss`, truncated by `cvttss2si rdx` and kept as 32 bits. A zero denominator gives infinity or NaN, whose conversion is
   `0x8000000000000000`, so 0. Without a source rate, the durations of the newest `n` frames in flight are summed, **without checking that
   there are `n`** (`dwmredir.md` §11, item 2: fixed). Without parameters, `n` itself. The result is added to `cRefreshNextPresented`
   (`+0xEC`) as a 64-bit number.
7. `ReleaseReadPointer` (result not looked at). ETW `RedirGetCompositionTimingInfo`: the flip chain row's `m_tokenId` (zero-extended) and
   the 316 bytes.

The window's `GetCompositionTimingInfo` passes its stored present parameters, or null.

## Constants

| Value | Meaning here |
|---|---|
| `0x88980095` | No buffer free yet, a reset pending, or a surface requested: "try again" |
| `0x88980091` | No buffer, and the client did not ask to wait; or the flip chain is on the wrong monitor |
| `0x8898009A` | The flip chain's device is lost |
| `0x8898009E` | No entry for this adapter, and it is the flip chain's own |
| 60 | Refusals of one update count before the ring stops waiting for a free buffer, or gives up waiting for a reset |
| `0x88980094` | (layer 8) In the timing check list; the fake flip chain refuses a timing reader with it |

## Relationships

`CMilWindowContext` owns it (`EnsureSharedHandleManager`, `DestroySharedHandleManager`, `InternalGetSharedSurfaceHandle`,
`UpdateSharedSurface`; in layer 8 `GetCompositionTimingInfo`, `ModifyFrameDuration`, `UpdateRedirBltSurface`). dwmcore's `CFlipChain`
is the other end of both rows (`../dwmcore/docs/CFlipChain.md`). `CMrowReader.md` has the rows.

## Tests

No host test reaches the ring now: it was tested against the original with a fake flip chain that answered `InitializeSharedHandleDataObjects` as dwmcore does, kept a row for dwmredir to read, and moved as a stepped compositor. Until 2026-12-09 the host tests compared this class with the original; those comparisons found nothing during the Windows 10 port and were removed (`../../CLAUDE.md`, "Internals are not pinned"). `plan.md` records what they covered. Every check line of the class was reached by them but these: `0x30`, `0x31` (the window passes neither null), `0x1CE` (a reader with `fWait` fails only without rows), `0x214`, `0xB0` (cannot fail), `0x23E` (only without a wrapper).

## Open questions

- What a real flip chain does when its buffer count changes under an outstanding surface: the fake changes it freely, and both sides agree,
  but whether dwmcore ever publishes such a row was not traced.

# CaptureBitsResponse

**Base:** `ResponseItem` → `CMILRefCountBase` · **Size:** 0x50 · **Source:** `export/classes/CaptureBitsResponse.c` · **Re-implementation:**
`src/CaptureBitsResponse.h/.cpp` (layer 6; its creator `CComposition::Target_CaptureBits` and the target's capture are layer 8)

## Purpose
The reply to `MILCMD_TARGET_CAPTUREBITS`: the desktop target's bits in a rectangle, sent once the outstanding DX updates are presented
(`CPresentHistory::AddCaptureBitsResponse`). Only one capture waits at a time; while it does, sync flushes are not answered
(`CComposition::FlushChannels`), and after 8 frames the present history abandons it.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | ResponseItem | | |
| +0x20 | CSlaveHWndRenderTarget * | m_pTarget | a reference |
| +0x28 | IMilServerChannel * | m_pChannel | a reference (batch device) |
| +0x30 | MilPointAndSizeL | m_rect | |
| +0x40 | DXGI_FORMAT | m_format | |
| +0x48 | UINT64 | m_hSection | the client's section; with one, `CSurfaceManager` also holds the response |

## Vtable
`CaptureBitsResponse::vftable` 0x7FF4E175700: +0x18 `PresentComplete`, +0x20 `SendFailure`.

## Methods
- **0x7FF4E10ECF0 constructor** (references the target and the channel), **0x7FF4E10D480 destructor** (releases them).
- **0x7FF4E10C67C `PresentComplete()`**: `m_pTarget->CompleteCaptureResponse(channel, rect, format, &hrCapture)` (91, layer 8); a failed
  capture is sent as the first failure (95, 100). Then `m_cCaptureFrames = 0` in the present history, so the next capture can be queued.
- **0x7FF4E14A584 `SendFailure(hr)`**: clears the capture count too; `m_pTarget->CaptureResponseFailure(channel, 0, hr)`.

## Relationships
`CPresentHistory`, `CSurfaceManager` (`SetCaptureBitsResponse`, `FlushCaptureResponse`), `CSlaveHWndRenderTarget` (layer 8).

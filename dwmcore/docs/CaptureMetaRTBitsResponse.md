# CaptureMetaRTBitsResponse

**Base:** `ResponseItem` → `CMILRefCountBase` · **Size:** 0x38 · **Source:** `export/classes/CaptureMetaRTBitsResponse.c` ·
**Re-implementation:** `src/CaptureMetaRTBitsResponse.h/.cpp` (layer 6; its creator and the capture itself are layer 8)

## Purpose
The reply to `MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS` (`CComposition::MetaBitmapRenderTarget_CaptureBits`, 0x7FF4E1477B0): the
off-screen target's bits after the next present. The creator sets its DX surface count to 0 (`ResponseItem::AdjustCaptureRef`) and queues
it directly, so it does not wait for DX surfaces.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | ResponseItem | | |
| +0x20 | CSlaveOffScreenRenderTarget * | m_pTarget | a reference |
| +0x28 | IMilServerChannel * | m_pChannel | a reference (batch device) |
| +0x30 | UINT64 | m_hSection | the client's section (guess: meaning) |

## Vtable
`CaptureMetaRTBitsResponse::vftable` 0x7FF4E175728: +0x18 `PresentComplete`, +0x20 `SendFailure`.

## Methods
- **0x7FF4E14A5A8 constructor**, **0x7FF4E14A650 destructor**: reference and release the target and the channel.
- **0x7FF4E14A6A8 `PresentComplete()`**: `m_pTarget->CompleteCaptureResponse(channel, section, &hrCapture)` (failure returned, 215); a
  failed capture is sent as the first failure (95, 224).
- **0x7FF4E14A730 `SendFailure(hr)`**: `m_pTarget->CaptureResponseFailure(channel, section, hr)`.

## Relationships
`CPresentHistory`, `CSlaveOffScreenRenderTarget` (layer 8).

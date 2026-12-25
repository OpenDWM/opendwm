# _DWM_TIMING_INFO_EX

**Kind:** struct, packed (`#pragma pack(1)`, like the public `DWM_TIMING_INFO`) · **Size:** 316 (0x13C) · **Embedded in:**
`CPartitionVerticalBlankScheduler` at `+0x4778` (`m_timingInfo`) · **Re-implementation:** `src/milcore.h` (layer 6)

## Purpose
The composition timing the vblank scheduler publishes after each frame through the MROW buffer (`CMrowReader.md`). dwmredir reads it with
`MilCompositionEngine_GetFeedbackReader` and answers `DwmGetCompositionTimingInfo` from it (guess: the dwmapi path, not traced here).
`CCrossThreadComposition` reads the scheduler's copy directly (through `FRAME_TIME_INFO::m_pTimingInfo`) for round trips.

## Layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000 | DWM_TIMING_INFO | info | the public structure (`dwmapi.h`, 292 bytes; `cbSize` is not set by the scheduler) |
| +0x124 | UINT64 | cDXPresentConfirmedLast | `info.cDXPresentConfirmed` of this frame (guess: name) |
| +0x12C | UINT64 | cDXPresentConfirmedPrevious | the same of the previous frame (guess: name) |
| +0x134 | UINT64 | reserved | not written |

## Fields written (`CPartitionVerticalBlankScheduler::UpdateDwmTimingInfo`, 0x7FF4E0B2418)
From the current frame (`CFrameInfo`): `qpcCompose` (its start), `qpcVBlank`, `cRefresh`, `cDXPresent` and `cDXRefresh` (the first display),
`cRefreshFrame`, `cFrame`; from `CRateInfo`: `rateRefresh`, `qpcRefreshPeriod`, `rateCompose`; `cFramesLate` = `CScheduleStatistics::
m_cGlitches`; `cFramesOutstanding` = the presented but not retired frames; from the last presented frame `cFrameSubmitted`,
`cDXPresentSubmitted`; from the last retired frame `cFrameConfirmed`, `cRefreshConfirmed`; `cDXPresentConfirmed` /
`cDXRefreshConfirmed` from the current frame's first `DXGI_FRAME_STATISTICS`. Then the two extra fields shift and
`WriteSharedTimingInfo` publishes the copy. The other public fields stay 0.

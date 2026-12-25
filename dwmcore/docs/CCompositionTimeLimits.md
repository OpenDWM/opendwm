# CCompositionTimeLimits

**Base:** none · **Embedded in:** `CPartitionVerticalBlankScheduler` at `+0x58B0` · **Size:** 0x68 · **Source:**
`export/classes/CCompositionTimeLimits.c` (3 functions) · **Re-implementation:** `src/CCompositionTimeLimits.h/.cpp` (layer 6)

## Purpose
Watches the share of time the composition spends rendering. Per check interval, the interval counts as exceeded when the render time is
both above a per-frame threshold times the frames and above a share of the interval; more exceeded intervals than allowed in the window set
`m_fExceeded`. The scheduler hands the flag to the next frame (`FRAME_TIME_INFO::m_fTimeLimitExceeded`) and clears it; the composition
then sends the `CompositionTimeExceeded` notification to its channels. The registry value names exist but every read passes
`fRead = false`, so the settings are always the defaults.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | UINT64 | m_totalRenderTime | sum of the render durations below 30 s |
| +0x08 | UINT64 | m_nextCheck | |
| +0x10 | UINT64 | m_cFramesAtCheck | presented-frame count at the last check (0: no check yet) |
| +0x18 | UINT64 | m_renderTimeAtCheck | |
| +0x20 | CBitRecord | m_exceeded | the window of exceeded intervals |
| +0x40 | bool | m_fExceeded | |
| +0x48 | UINT64 | m_checkInterval | `CompositionExceeded_TimeCheckInterval`, 15000 ms (15 s) |
| +0x50 | UINT64 | m_composeTimeThreshold | `CompositionExceeded_ComposeTimeThreshold`, 100 ms per frame |
| +0x58 | UINT | m_cTotalPeriods | `CompositionExceeded_TotalPeriods`, 8: the window |
| +0x5C | UINT | m_cMaxExceededPeriods | `CompositionExceeded_MaxExceededPeriods`, 3 |
| +0x60 | float | m_percentThreshold | `CompositionExceeded_PercentCompositionTimeThreshold`, 0.35 (range 0.005..1.0) |

## Methods

**0x7FF4E101C58 `CCompositionTimeLimits()`**: everything 0.

**0x7FF4E0E38E0 `Initialize(start)`** (scheduler `Reset`; `start` is the start time plus the settling period): the counters cleared,
the defaults above (ms values times 10000), `m_nextCheck = start`, the window sized `m_cTotalPeriods` (rounded up by `CBitRecord`).

**0x7FF4E0B23A0 `CheckTimes(now, renderDuration, cFrames)`** (`ProcessFrame`, with the render end, duration and the presented count):
adds a duration below 30 s. Past `m_nextCheck`, and after a first check: `renderTime` since the last check; exceeded when
`renderTime > (cFrames - m_cFramesAtCheck) * m_composeTimeThreshold` and `(float)renderTime > (float)(m_checkInterval - m_nextCheck + now)
* m_percentThreshold` (unsigned-64 to float as the original, `UInt64ToFloatLegacy`). More than `m_cMaxExceededPeriods` exceeded intervals
in the window set the flag and restart the window. Then the counts are taken and `m_nextCheck = now + m_checkInterval`.

## Relationships
- `CPartitionVerticalBlankScheduler`: `Reset`, `ProcessFrame`, `UpdateFrameTimeInfo` (hands over and clears `m_fExceeded`).
- `CComposition` (`ProcessComposition` sends the notification when the frame info says so).
- `CBitRecord`.

## Tests
`Diff_CCompositionTimeLimits` runs the same sequences of `CheckTimes` on ours and the original's and compares the objects.

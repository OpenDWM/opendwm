# CScheduleStatistics

**Base:** none · **Embedded in:** `CPartitionVerticalBlankScheduler` at `+0x5118` · **Size:** 0x418 · **Source:**
`export/classes/CScheduleStatistics.c` (9 functions) · **Re-implementation:** `src/CScheduleStatistics.h/.cpp` (layer 6)

## Purpose
The vblank scheduler's sliding windows over the composed and retired frames: four `CBitRecord` windows (`CBitRecord.md`) say which frames
finished early, over budget, late or glitched, and seven `CStatistics<unsigned __int64>` windows (`Globals.md` §3) keep the frame times.
`CTuningParameters::AdjustRate` reads the set counts of the bit windows and restarts them after a rate change.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | UINT | m_cWindow | the window size (the tuning's `SampleCount`, rounded up to whole DWORDs by `CBitRecord::Initialize`) |
| +0x08 | UINT64 | m_cSamples | frames recorded since the last `Reset` (`SamplesBeforeSpeedup` is compared with it) |
| +0x10 | CBitRecord | m_early | render end before the early deadline |
| +0x30 | CBitRecord | m_overBudget | render end after the budget deadline |
| +0x50 | CBitRecord | m_late | render end after the late deadline |
| +0x70 | CBitRecord | m_glitch | displayed later than planned (`CheckAndRecordGlitch`) |
| +0x90 | UINT64 | m_cGlitches | never reset; published as `cFramesLate` of the timing info. Not set by the constructor (the scheduler is allocated zeroed) |
| +0x098 | CStatistics | m_renderDuration | |
| +0x118 | CStatistics | m_displayDelay | |
| +0x198 | CStatistics | m_vblankDelta | |
| +0x218 | CStatistics | m_startLateness | |
| +0x298 | CStatistics | m_pastEarly | how far past the early deadline (0 when not) |
| +0x318 | CStatistics | m_pastBudget | |
| +0x398 | CStatistics | m_pastLate | |

## Methods

**0x7FF4E1019A8 `CScheduleStatistics()`** (window and sample count 0), **0x7FF4E11A3B8 `~CScheduleStatistics()`**.

**0x7FF4E0E3BCC `Initialize(cSamples)`**: sample count 0, `m_cWindow = cSamples`; the four bit windows take `&m_cWindow` and round it up
(lines 39-42), then the seven statistics are sized with the rounded value (44-50).

**0x7FF4E146B9C `Reset()`**: the bit windows (67-70), the sample count, the statistics.

**0x7FF4E0C6B34 `RecordSample(frame)`** (each composed frame): with `end` = the frame's render end: early `end < early deadline` (159),
over budget `end > budget deadline` (160), late `end > late deadline` (161); `m_cSamples++`; the render duration, display delay, start
lateness and vblank delta (165-169); the distances past the three deadlines, 0 when not past (176, 183, 190).

**0x7FF4E0C3990 `CheckAndRecordGlitch(frame, current, qpcFrequency, qpcRefreshPeriod, &fGlitch)`** (each retired frame): a glitch when the
first display confirmed the frame more than half a refresh period after its planned QPC time, or another display (up to the current
frame's display count, at most `CFrameInfo::c_cMaxDisplays`) confirmed it at a later refresh than planned. Records it (128); a glitch is
traced (`TraceGlitch`) and counted.

**0x7FF4E146C80 `Trace()`** (`EVTDESC_SCHEDULE_STATISTICS`), **0x7FF4E0F7314 `TraceGlitch`** (`EVTDESC_SCHEDULE_GLITCH`, the frame's times
and per-display refresh counts), **0x7FF4E0F72D0 `TraceGlitchRecoveryAttempt(refresh)`**
(`EVTDESC_SCHEDULE_GLITCH_RECOVERY_ATTEMPT`): ETW, layer 11; empty in `/src`.

## Relationships
- `CPartitionVerticalBlankScheduler`: `Reset` → `Initialize(m_pTuning->m_cSamples)`; `ProcessFrame` → `RecordSample`; `RetireFrame` →
  `CheckAndRecordGlitch` (a glitch sets `m_fGlitchRecoveryPending`); `UpdateDwmTimingInfo` publishes `m_cGlitches`.
- `CTuningParameters::AdjustRate` reads the windows and calls `Trace` / `Reset`.

## Tests
`Diff_CScheduleStatistics` records the same frames into ours and the original's and compares the windows and the glitch results.

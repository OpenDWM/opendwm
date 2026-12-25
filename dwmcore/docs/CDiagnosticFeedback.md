# CDiagnosticFeedback

**Base:** none · **Embedded in:** `CPartitionVerticalBlankScheduler` at `+0x5530` · **Size:** 0x380 · **Source:**
`export/classes/CDiagnosticFeedback.c` · **Re-implementation:** `src/CDiagnosticFeedback.h/.cpp` (layer 6)

## Purpose
The vblank scheduler's diagnostics for the Diagnostics ETW provider (`Microsoft-Windows-DesktopWindowManager-Diag`): a histogram of the
render times, how far frames missed their late deadline (weighted into a "CPU glitch index"), how many presents were outstanding when a
frame retired (the "GPU glitch index"), periodic `DiagStats` events and `DWMResponsiveness` events when an index passes its threshold.
The registry value names exist, but every read passes `fRead = false`, so the settings are always the defaults. The events are layer 11; in
layer 6 the counting runs and the trace functions are empty.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000 | UINT | m_cLate | refreshes the last retired frame was late, or the presents still outstanding (`UpdateLateCount`); consumed by the next `RecordStatistics` |
| +0x004 | UINT | m_lastRetiredFrame | |
| +0x008 | _DIAGSTATS | m_stats | below |
| +0x090 | UINT64 | m_flushInterval | `DiagStatsTimeCheckInterval`, 21600 s (6 h) |
| +0x098 | UINT64 | m_nextFlush | |
| +0x0A0 | UINT64 | m_cMinFrames | `DiagStatsMinFrames`, 10000: fewer frames are not reported |
| +0x0A8 | CRecord<UINT>[13] | m_glitchRecords | windows of `m_glitchCounts`: 10 CPU, 3 GPU |
| +0x318 | UINT[13] | m_glitchCounts | this sample: [0..9] by how far past the late deadline, [10..12] 1, 2, 3+ late |
| +0x34C | UINT | m_cpuThreshold | `CPUGlitchIndexThreshold`, 2000 |
| +0x350 | UINT | m_gpuThreshold | `GPUGlitchIndexThreshold`, 1000 |
| +0x354 | UINT | m_cpuIntervalThreshold | `CPUGlitchIndexThresholdInterval`, 1000 |
| +0x358 | UINT | m_gpuIntervalThreshold | `GPUGlitchIndexThresholdInterval`, 500 |
| +0x360 | UINT64 | m_nextCheck | |
| +0x368 | UINT64 | m_nextTrace | |
| +0x370 | UINT64 | m_throttleInterval | `DiagDWMResponsivenessThrottleInterval`, 3600 s |
| +0x378 | UINT | m_cGlitchSamples | `DiagGlitchSampleCount`, 10: the windows' size |
| +0x37C | UINT | m_glitchSampleDuration | `DiagGlitchSampleDuration`, 10 s |

`_DIAGSTATS` (0x88 bytes, what `DiagStats` reports): `+0x00 UINT64 renderTimeHistogram[11]`, `+0x58 renderTimeOverflow`,
`+0x60 cLateFrames`, `+0x68 UINT reserved`, `+0x6C UINT cResponsivenessEvents`, `+0x70 UINT maxMemoryPercent`, `+0x74 UINT maxValue0`
(the two `DIAG_MEM_STATS` fields, `Partition.md`), `+0x78 UINT64 cFrames`, `+0x80 UINT64 duration`.

## Tables (`.rdata`, 100 ns units)
- 0x7FF4E17DF80, render time buckets: 4, 8, 16, 32, 50, 100, 500 ms, 1, 2, 5, 10 s.
- 0x7FF4E17F670, past-late buckets: 16 ms doubling to 4.096 s (9 entries; above them is bucket 9).
- 0x7FF4E17E1F0 `c_cpuDiagWeight[10]` = 1, 2, 10, 20, 50, 100, 250, 400, 1000, 2000; 0x7FF4E17E218 `c_gpuDiagWeight[3]` = 1, 2, 5.

## Methods

**0x7FF4E101CC4 `CDiagnosticFeedback()`**: everything 0; the `CRecord`s are zeroed with `memset` after their construction (as the
original).

**0x7FF4E0E4020 `Initialize(now, start)`** (scheduler `Reset`; `start` is the start time plus the settling period): `Flush(now)`, the
defaults above, `m_nextFlush = m_flushInterval`, `m_nextCheck = m_nextTrace = start`, the counters cleared and each record sized
`m_cGlitchSamples`.

**0x7FF4E0C3A44 `UpdateLateCount(n)`**: `m_cLate = n` (`RetireFrames`, with the outstanding present count).

**0x7FF4E0C3CA0 `RetireFrame(frame, period, delay)`**: for a newer frame whose delay exceeds the compose period, `m_cLate = delay / period`.
The scheduler passes the QPC delay through `QPCToUTCTime` as if it were an absolute time (§16.27), so in practice the "delay" is the
clock offset plus the delay.

**0x7FF4E0C6EE0 `RecordStatistics(frame, memStats)`** (each composed frame): the render duration goes into the first bucket it fits (else
the overflow); a render end past the late deadline counts in `m_glitchCounts[0..9]`; a pending `m_cLate` counts a late frame and
`[10]`/`[11]`/`[12]` for 1/2/3+, then clears. The maxima of the two memory values, `cFrames++`. Then `Flush` when past `m_nextFlush` and
`CheckResponsiveness` when past `m_nextCheck` (both with the render end).

**0x7FF4E0D6CF8 `CheckResponsiveness(now)`**: each count enters its window; the weighted sums of this sample and of the windows, CPU and
GPU. A sample over an interval threshold gives reason 2 (interval), else windows over the accumulated thresholds give reason 1; the
diagnosis is CPU 1, GPU 2, both 3. When there is one: `TraceDWMResponsiveness` if `now > m_nextTrace` (then `m_nextTrace +=` the throttle
interval), `cResponsivenessEvents++`, every window restarts. Always `m_nextCheck = now + m_glitchSampleDuration`.

**0x7FF4E0E37A0 `Flush(now)`**: with more than `m_cMinFrames` frames: `duration = now + interval - m_nextFlush`, `TraceDiagStats`, the
counters cleared. `m_nextFlush += interval`.

**0x7FF4E146EEC `TraceDiagStats(stats)`** (`DesktopWindowManager_DiagStats`, the counters as rates) and **0x7FF4E147168
`TraceDWMResponsiveness(reason, diagnosis)`**: ETW, layer 11.

## Relationships
- `CPartitionVerticalBlankScheduler`: `Reset` → `Initialize`; `RecordStatistics` (scheduler) → `RecordStatistics` with
  `Partition::GetDesktopStats` (`CComposition +0x1F0`); `RetireFrame` → `RetireFrame`; `RetireFrames` → `UpdateLateCount`.
- `CRecord<UINT>` (sliding sum window).

## Tests
`Diff_CDiagnosticFeedback` feeds the same frames to ours and the original's and compares the objects.

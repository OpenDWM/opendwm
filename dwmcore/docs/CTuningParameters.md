# CTuningParameters

**Base:** none · **Embedded in:** `CPartitionVerticalBlankScheduler`, three schemes at `+0x48D8` (`m_tuning[3]`, the current one
at `+0x48D0`) · **Size:** 0x2C0, packed (`#pragma pack(1)`: the rates sit at odd offsets) · **Source:**
`export/classes/CTuningParameters.c` (7 functions) · **Re-implementation:** `src/CTuningParameters.h/.cpp`, defaults in
`src/TuningSchemes.inc` (layer 6)

## Purpose
One tuning scheme of the vblank scheduler: the render budget and early deadline of a frame, the rate limits, and the thresholds
`AdjustRate` compares `CScheduleStatistics`' sample windows against to slow the composition down (one more refresh per frame) or speed it
up again. The client picks the scheme (`MILCMD_PARTITION_SETTUNINGSCHEME`, `CComposition::Partition_SetTuningScheme`;
`CPartitionVerticalBlankScheduler::RequestTuningSchemeChange`). Each tunable is followed by a flag that lets the registry override it.

## Schemes and defaults
The scheduler copies the original's table (0x7FF4E180080, three blocks of 0x2C0; generated into `TuningSchemes.inc` by
`tools/gen_tuning_table.py`).

| | 0 (default) | 1 `MoveSize` | 2 `Video` |
|---|---|---|---|
| SampleCount | 160 | 160 | 160 |
| BudgetPercent | 0.6 | 0.5 | 0.75 |
| EarlyDeadlineFactor | 0.9 | 0.9 | 0.9 |
| FrameRateMax / Min | 0 (refresh) / 24 | 0 / 30 | 0 / 60 |
| GlitchThresholdPercent | 0.1 | 0.1 | 0.1 |
| BudgetThresholdPercent | 0.6 | 0.5 | 0.6 |
| EarlyThresholdPercent | 0.9 | 0.9 | 0.9 |
| LateAllowedPercent | 0.2 | 0.05 | 0.05 |
| GlitchAllowedPercent | 0.1 | 0.1 | 0.1 |
| SettlingPeriod | 30 s | 30 s | 30 s |
| OutstandingFlipLimit | 1 | 0 | 0 |
| SamplesBeforeSpeedup | 120 | 0 | 0 |

In the defaults only `FrameRateMin`'s registry flag is set, and `m_fReadRegistry` is 1.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000 | UINT | m_scheme | `TUNING_SCHEME` |
| +0x004 | WCHAR[260] | m_szName | registry subkey of the scheme (empty for scheme 0) |
| +0x20C | UINT, bool | m_cSamples, m_fRegSamples | `SampleCount`: the statistics window |
| +0x218 | UINT64 | m_lateDeadlineMargin | 0 in every scheme |
| +0x220 | float, bool | m_budgetPercent, flag | `BudgetPercent` of the compose period |
| +0x228 | UINT64 | m_budget | the render budget (100 ns, `ComputeThresholds`) |
| +0x230 | float, bool | m_earlyDeadlineFactor, flag | `EarlyDeadlineFactor` |
| +0x238 | float | m_earlyFactor | the early deadline as a share of the budget |
| +0x23D | UNSIGNED_RATIO, bool | m_rateMax, flag | `FrameRateMax` (numerator 0: the refresh rate) |
| +0x246 | UNSIGNED_RATIO, bool | m_rateMin, flag | `FrameRateMin` |
| +0x250 / +0x258 | float, bool / UINT | m_glitchThresholdPercent / m_cGlitchThreshold | more glitches or late frames slow down |
| +0x25C / +0x264 | float, bool / UINT | m_budgetThresholdPercent / m_cBudgetThreshold | more frames over budget slow down |
| +0x268 / +0x270 | float, bool / UINT | m_earlyThresholdPercent / m_cEarlyThreshold | at least this many early frames may speed up |
| +0x274 / +0x27C | float, bool / UINT | m_lateAllowedPercent / m_cLateAllowed | ... with at most this many over budget |
| +0x280 / +0x288 | float, bool / UINT | m_glitchAllowedPercent / m_cGlitchAllowed | ... and at most this many glitches |
| +0x290 | UINT64, bool | m_settlingPeriod, flag | 100 ns (seconds in the registry): no rate change before it |
| +0x29C | UINT, bool | m_cOutstandingFlipLimit, flag | read from the registry, used nowhere in this binary |
| +0x2A4 | UINT, bool | m_cSamplesBeforeSpeedup, flag | |
| +0x2A9 | UNSIGNED_RATIO | m_rateMaxEffective | `Initialize` |
| +0x2B1 | UNSIGNED_RATIO | m_rateMinEffective | |
| +0x2B9 | bool | m_fReadRegistry | cleared by the first `Initialize` |

## Methods

**0x7FF4E0E3830 `Initialize(rateInfo)`**: `ReadRegistry` the first time. The effective limits are `m_rateMax` / `m_rateMin`, or the
refresh rate when the numerator is 0; a minimum above the maximum (compared as floats) becomes the maximum.

**0x7FF4E0FA130 `ReadRegistry()`**: opens `HKLM\Software\Microsoft\Windows\DWM\Schedule` (`KEY_READ`; nothing without it) and the
scheme's subkey when it has a name, which then replaces the key. `ReadAndClampRegUINT` / `ReadAndClampRegFloat` read only the values whose
flag is set:

| Value | Range |
|---|---|
| `SampleCount` | 32..1000 |
| `BudgetPercent`, `EarlyDeadlineFactor`, `GlitchThresholdPercent`, `BudgetThresholdPercent` | 0.05..1.0 |
| `GlitchAllowedPercent`, `LateAllowedPercent` | 0.0..1.0 |
| `EarlyThresholdPercent` | 0.1..1.0 |
| `FrameRateMax`, `FrameRateMin` | 0..200 (a changed value becomes `n/1`) |
| `OutstandingFlipLimit` | 0..16 |
| `SamplesBeforeSpeedup` | 0..SampleCount |
| `SettlingPeriod` | 10..3000 seconds |

`SettlingPeriod` is read into the low DWORD of the 64-bit quotient `m_settlingPeriod / 10^7` and multiplied back (§16.25).

**0x7FF4E0E3F30 `ComputeThresholds(rateInfo)`**: with `n` refreshes per frame and `S = (float)m_cSamples`:
`m_earlyFactor = (n - 1) * EarlyDeadlineFactor / n`; each count is `(UINT)(__int64)(S * percent)`;
`m_budget = composePeriod * BudgetPercent` through the original's unsigned-64 / float conversions (`UInt64ToFloatLegacy`,
`FloatToUInt64Legacy`).

**0x7FF4E0B3444 `ComputeFrameDeadlines(frame)`**: from the frame's start: budget deadline `start + m_budget`, early deadline
`start + m_budget * m_earlyFactor`, late deadline `start + frame.displayDelay - m_lateDeadlineMargin` (`CFrameInfo` fields).

**0x7FF4E0C31B0 `AdjustRate(now, statistics, rateInfo)`** (from `ProcessFrame` for a valid frame): only when `now > m_settlingPeriod`.
`glitches = max(glitch set count, late set count)`. More than `m_cGlitchThreshold` glitches, or more than `m_cBudgetThreshold` frames over
budget, step `+1`. Otherwise, with at least `m_cEarlyThreshold` early frames, at least `m_cSamplesBeforeSpeedup` samples, at most
`m_cLateAllowed` over budget and at most `m_cGlitchAllowed` glitches, step `-1`. `rateInfo->AdjustComposeRate(step, this)`; on a change
`ComputeThresholds`, `Trace`, `statistics->Trace()` and `statistics->Reset()`. Returns whether the rate changed.

**0x7FF4E14739C `IsLegalRate(rate)`**: `min <= rate <= max` on the effective limits, as floats.

**0x7FF4E101790 `Trace()`**: `EVTDESC_SCHEDULE_TUNINGPARAMS` (ETW, layer 11; empty in `/src`).

## Relationships
- `CPartitionVerticalBlankScheduler`: `Reset` calls `Initialize`, `SetHighestLegalRate` and `ComputeThresholds`, and seeds
  `CDiagnosticFeedback` / `CCompositionTimeLimits` with the settling period and `CScheduleStatistics` with the sample count;
  `UpdateTuningScheme` switches `m_pTuning`; `ProcessFrame` calls `ComputeFrameDeadlines` and `AdjustRate`.
- `CRateInfo` (`AdjustComposeRate`, `SetHighestLegalRate`), `CScheduleStatistics` (the windows).

## Tests
`Diff_CTuningParameters` runs `Initialize` and `ComputeThresholds` against the original for each scheme and a range of rates.

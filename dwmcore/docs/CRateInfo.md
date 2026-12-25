# CRateInfo

**Base:** none · **Embedded in:** `CPartitionVerticalBlankScheduler` at `+0x78` · **Size:** 0x48 · **Source:**
`export/classes/CRateInfo.c` (7 functions) · **Re-implementation:** `src/CRateInfo.h/.cpp` (layer 6)

## Purpose
The primary display's refresh rate and the composition rate derived from it: the scheduler renders every
`m_refreshesPerFrame` refreshes (1 normally, more when a tuning scheme or `AdjustComposeRate` slows it down). The refresh
period is refined from the DXGI present statistics (`AdjustPeriods`). Source file `d:\w7rtm\windows\dwm\core\uce\rateinfo.cpp`.
Periods are in 100 ns units unless the name says QPC.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | UNSIGNED_RATIO | m_rateRefresh | the refresh rate (`{UINT uiNumerator; UINT uiDenominator}`, 8 bytes) |
| +0x08 | UINT64 | m_refreshPeriod | 100 ns; `AdjustPeriods` refines it |
| +0x10 | UINT64 | m_refreshPeriodInitial | from `GetPrimaryVBlankRateAndPeriod` |
| +0x18 | UINT64 | m_qpcRefreshPeriod | the refresh period in QPC ticks |
| +0x20 | UINT | m_refreshesPerFrame | |
| +0x24 | UNSIGNED_RATIO | m_rateCompose | `m_rateRefresh / m_refreshesPerFrame` (the denominator is multiplied) |
| +0x30 | UINT64 | m_composePeriod | `m_refreshPeriod * m_refreshesPerFrame` |
| +0x38 | UINT64 | m_refreshPeriodCopy | set by `Initialize`, never read |
| +0x40 | UINT64 | m_qpcFrequency | |

## Methods

**0x7FF4E101738 `CRateInfo()`**: frequency 1, both rates `0/1`, the periods and the refresh count 0.

**0x7FF4E0E3720 `Initialize(qpcFrequency)`**: `GetPrimaryVBlankRateAndPeriod(&m_rateRefresh, &m_refreshPeriodInitial)` (failure: line
43, returned). Then one refresh per frame, the compose rate is the refresh rate, all periods are the initial one and
`m_qpcRefreshPeriod = ConvertTime(period, 10000000, qpcFrequency)`.

**0x7FF4E0B3D60 `AdjustPeriods(previous, current)`** (two `DXGI_FRAME_STATISTICS`): nothing unless `0 < previous.SyncQPCTime <
current.SyncQPCTime`. The refresh delta `cDelta` handles a 32-bit wrap of `SyncRefreshCount` (`0xFFFFFFFF - prev + cur + 1`); a zero
delta asserts (`cDelta > 0`, line 0xA6). The delta is raised to the rounded number of QPC periods in the elapsed time,
`(elapsed + period/2) / period`, and `measured = elapsed / cDelta`. When `|measured - m_qpcRefreshPeriod| < 2 * m_qpcRefreshPeriod / 100`
(integer), the QPC period becomes `measured`, `m_refreshPeriod = ConvertTime(measured, frequency, 10000000)`, and the compose period
follows.

**0x7FF4E0C6AE8 `AdjustComposeRate(delta, tuning)`**: `n = m_refreshesPerFrame + delta`; when `n` differs and is not 0, the rate
`refresh.num / (n * refresh.den)` is taken if there is no tuning object or `tuning->IsLegalRate(rate)`: trace, `m_rateCompose = rate`,
`SetRefreshesPerFrame(n)`. Returns whether the refresh count changed.

**0x7FF4E0E3B48 `SetHighestLegalRate(tuning)`**: `SetRefreshesPerFrame(ceilf((float)(refresh.num * max.den) / (float)(refresh.den *
max.num)))`, with `max` the tuning's effective maximum rate (`CTuningParameters` `+0x2A9`): the fewest refreshes per frame that keep the
frame rate at or below it. The products are 32-bit.

**0x7FF4E0E3BB4 `SetRefreshesPerFrame(n)`**: when it changes: stores it, `m_rateCompose = m_rateRefresh` with the denominator times `n`,
the compose period, trace.

**0x7FF4E10176C `Trace()`**: `EVTDESC_SCHEDULE_RATEINFO` (ETW, layer 11; empty in `/src`).

## The primary display's rate (free functions, `Globals.md` §6)
Source file `d:\w7rtm\windows\dwm\common\shared\utils.cpp`.
- **0x7FF4E0E4440 `GetPrimaryVBlankRateAndPeriod(rate, period)`**: 60/1 by default; the current display settings, else the registry
  settings (`0x7FF4E0E44DC`). Asserts a non-zero denominator (line 0xA4). A rate outside 20..300 Hz (integer `num / den`) fails with
  `0x8898009C` (line 172; not in the SDK's `winerror.h`, guess: an invalid refresh rate). `*period = 10000000 * den / num`.
- **0x7FF4E0E44DC** (unnamed, `GetDisplayRefreshRate` in `/src`, guess): `EnumDisplaySettingsW(NULL, mode)` into a zeroed `DEVMODEW`;
  usable when `DM_DISPLAYFREQUENCY` is set and the frequency is at least 10. The frequency goes through
  `MapIntegerToRationalRefreshRate`, and `DM_INTERLACED` doubles the numerator.
- **0x7FF4E0E45A8 `MapIntegerToRationalRefreshRate(hz, rate)`**: `hz/1`, except the NTSC rates of the table at 0x7FF4E17EDA0: 23, 29,
  47, 59, 71, 119 Hz become `24000/1001`, `30000/1001`, `48000/1001`, `60000/1001`, `72000/1001`, `120000/1001`.

## Relationships
- `CPartitionVerticalBlankScheduler` embeds it at `+0x78` (`Reset` initializes it, `GetDisplayRates` / `UpdateTuningScheme` set the
  rate, `RetireFrame` passes the compose period to `CDiagnosticFeedback`, the frame math uses the QPC period).
- `CTuningParameters`: `IsLegalRate` and the effective maximum rate.

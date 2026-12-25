# CPerformanceCounter

**Base:** none · **Size:** 0x18: `+0x00` minimum period in ms, `+0x08` the QPC value at the last sample, `+0x10` events
since then (the callers add to it), `+0x14` the last rate. The only instance is the global `g_addedRectStatistics`
(`0x7FF4E1891D0`, constructed with 1000 by `sub_7FF4E1073CC`); LTCG made the constructor and `GetCurrentRate` address it
directly, which is why the pseudocode shows globals. · **Source:** `export/classes/CPerformanceCounter.c` (3 functions, 32 lines)

## Purpose
A rate counter: call sites add to `dword_7FF4E1891E0` (the accumulator); `GetCurrentRate` returns the accumulated count per second over
the last sampling window, sampled with `QueryPerformanceCounter`. It is used for per-frame statistics (e.g. the rate of added
rectangles, which is why the threshold global is named `g_addedRectStatistics`). Falls back to the last computed rate when QPC is not
available.

## Static state (globals)

| Name | Type | Notes |
|---|---|---|
| `CPerformanceCounter::s_qpcSupported` | BOOL | `QueryPerformanceFrequency` succeeded (set by `Initialize`) |
| `CPerformanceCounter::s_qpcFrequency` | LARGE_INTEGER | QPC frequency |
| `g_addedRectStatistics` | DWORD | minimum window in milliseconds before a new rate is published; set to **1000** by the ctor (so a rate is published at most once per second) |
| `PerformanceCount` (global) | LARGE_INTEGER | the QPC value at the last sample |
| `dword_7FF4E1891E0` | DWORD | accumulated count since the last sample |
| `dword_7FF4E1891E4` | DWORD | last computed rate (returned when no new sample is due) |

## Methods

**0x7FF4E1073E0 `CPerformanceCounter()`**: `g_addedRectStatistics = 1000`; if QPC is supported, `PerformanceCount = QPC()`; both
accumulator and rate are zeroed. Returns the address of the globals (the "object").

**0x7FF4E154A38 `Initialize()`**: `s_qpcSupported = QueryPerformanceFrequency(&s_qpcFrequency)`.

**0x7FF4E154A5C `GetCurrentRate()`**: if QPC is not supported, returns the last rate. Else samples QPC; `ms = 1000 * (now - PerformanceCount) / freq`;
if `ms <= g_addedRectStatistics` returns the last rate (not yet due). Otherwise `PerformanceCount = now`, `rate = (1000 * accumulator) / ms`,
accumulator reset to 0, last rate = rate, return rate.

## Relationships
Used by the frame statistics code (`CPresentHistory`, `CCompositionTimeLimits`, `CMilScheduleManager`, group 1/3 callers of the
accumulator). The accumulator is incremented by the callers directly (no method).

## Open questions
1. Find the writers of `dword_7FF4E1891E0` (the accumulator) to name the statistic.

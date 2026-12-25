# CPartitionScheduler

**Base:** `CPartitionThread` · **Derived:** `CPartitionVerticalBlankScheduler` · **Size:** 0x68 (`MilScheduleType::Timer`;
`CreateWorkerThread` sets `m_schedulerType` 2) · **Source:** `export/classes/CPartitionScheduler.c` (9 functions) ·
**Re-implementation:** `src/CPartitionScheduler.h/.cpp` (layer 6)

## Purpose
The clock of the timed schedulers: QPC samples converted to a 100 ns time ("UTC" in the code) since the scheduler started. As a
worker of its own (the timer type) it runs `CPartitionThread::Run`; the manager's wait adds a 1 ms waitable timer.

## Field layout (after CPartitionThread)

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x20 | UINT64 | m_utcStart | the clock's origin (`Initialize`, `ResetStartTime`) |
| +0x28 | UINT64 | m_utcNow | at the last `UpdateTimes` |
| +0x30 | UINT64 | m_elapsed | `m_utcNow - m_utcStart` |
| +0x38 | UINT64 | m_cPresented | frames presented (the vblank scheduler) |
| +0x40 | UINT64 | m_qpcStart | |
| +0x48 | UINT64 | m_qpcNow | the last good sample |
| +0x50 | UINT64 | m_qpcPrevious | |
| +0x58 | UINT64 | m_qpcFrequency | 1 until `Initialize` |
| +0x60 | UINT | m_schedulerType | 1 (constructor), 2 or 3; `FRAME_TIME_INFO::m_schedulerType` |
| +0x64 | UINT | m_cQpcWentBackward | |

## Methods
The QPC failures go through `MilInstrumentationCheckHR` with the ignore list `{ MILERR_QPC_TIME_WENT_BACKWARD }` (0x7FF4E1823DC).

**0x7FF4E1016EC `CPartitionScheduler(manager, priority)`**: `m_qpcFrequency = 1`, `m_schedulerType = 1`. **0x7FF4E11A540** destructor.
**0x7FF4E101E38 `Initialize()`**: zeroes the clock, `QueryPerformanceFrequency` (66), `QueryPerformanceCounter(&m_qpcStart)` (68),
`GetAbsoluteTime(&m_utcNow)` (72), `m_utcStart = m_utcNow`.
**0x7FF4E0B2010 `GetQPCTime(p)`**: `*p = m_qpcNow`; a counter below `m_qpcNow` counts and fails with `MILERR_QPC_TIME_WENT_BACKWARD`
(201); else shifts the samples.
**0x7FF4E0B2890 `GetAbsoluteTime(p)`**: `GetQPCTime` (95), then `QPCToUTCTime(&m_qpcNow)` even after a failure.
**0x7FF4E0B28E0 `QPCToUTCTime`**: `m_utcStart + ConvertTime(qpc - m_qpcStart, freq, 10^7)`; **0x7FF4E0B3990 `UTCToQPCTime`** the inverse.
**0x7FF4E0B2848 `UpdateTimes()`** (vtable +0x30): `m_utcNow`, `m_elapsed` (142). **0x7FF4E144028 `ResetStartTime()`** (+0x38): a new
origin (164).

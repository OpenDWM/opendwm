# CPartitionThread

**Base:** none · **Derived:** `CPartitionScheduler`, `CPartitionVerticalBlankScheduler` · **Size:** 0x20 (allocated zeroed by
`CPartitionManager::CreateWorkerThread` for `MilScheduleType::Thread`) · **Source:** `export/classes/CPartitionThread.c`
(8 functions) · **Re-implementation:** `src/CPartitionThread.h/.cpp` (layer 6)

## Purpose
A worker of `CPartitionManager`: a thread that takes work from `GetWork` and composes, presents or notifies the partition.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CPartitionThread::vftable` 0x7FF4E17A900 |
| +0x08 | HANDLE | m_hThread | closed by `CPartitionManager::StopWorkerThreads` |
| +0x10 | DWORD | m_threadId | |
| +0x14 | int | m_priority | `SetThreadPriority` |
| +0x18 | CPartitionManager * | m_pManager | |

## Vtable

| Slot | Method |
|---|---|
| +0x00 | `Initialize()` → S_OK (0x7FF4E0B44A8) |
| +0x08 | deleting destructor (0x7FF4E0FF810) |
| +0x10 | `GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **)` → `UCEERR_FEEDBACK_UNSUPPORTED` (0x7FF4E141D00) |
| +0x18 | `RequestTuningSchemeChange(TUNING_SCHEME, bool)`: nothing (0x7FF4E0B44CC) |
| +0x20 | `GetComposedEventId(UINT *)` → S_OK without a value (0x7FF4E0B44A8) |
| +0x28 | `Run()` (0x7FF4E0FF4D0) |

`CPartitionScheduler` adds +0x30 `UpdateTimes` and +0x38 `ResetStartTime`; the vblank scheduler +0x40 `UpdateTuningScheme` and
+0x48 `ProcessFrame`.

## Methods
**0x7FF4E0FEA40 `CPartitionThread(manager, priority)`**, **0x7FF4E0FF734 `~CPartitionThread()`**.

**0x7FF4E0FF0B0 `StartThread()`**: `CreateThread(ThreadMain)` (failure: `E_OUTOFMEMORY`, line 105), `SetThreadPriority`.
**0x7FF4E0FF110 `ThreadMain(pv)`**: `Run()`, then `CPartitionManager::ThreadStopped` (which deletes the object).

**0x7FF4E0FF4D0 `Run()`**: until `GetWork` returns 0: render work → `RenderPartition`, present → `PresentPartition`, zombie →
`HandleZombiePartition`. (`EVTDESC_SCHEDULE_WORK_LOOP_Start/Stop`.)

**0x7FF4E0FF55C `RenderPartition(p)`**: `p->Compose(&fPresent, NULL)` (no frame timing); a failure zombifies (line 129); with
something to present, `SchedulePresentAndCompleteProcessing`; else `FlushChannels(false)` and `CompleteProcessing`.
**0x7FF4E143F7C `PresentPartition(p)`**: `p->Present(manager, NULL)`; success: `FlushChannels(false)`, `CompleteProcessing`; failure
zombifies (176).

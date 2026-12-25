# CPartitionManager

**Base:** none (no vtable) · **Size:** 0xE0 bytes (`WPF::g_pProcessHeap->Alloc(224)` in `Create`, not zeroed) · **Source:**
`export/classes/CPartitionManager.c` (31 functions) · **Re-implementation:** `src/CPartitionManager.h/.cpp` (layer 6)

## Purpose
The process's partition scheduler (`g_pPartitionManager`, 0x7FF4E189130). A *partition* is a composition seen through its
`Partition` base (`Partition.md`): the manager keeps the partitions that have work in an active list, changes their state
flags under its lock (`SetPartitionState`, the only writer), and hands work to its worker: one `CPartitionThread` (or a
derived scheduler) that loops on `GetWork`. The worker kind is the `MilScheduleType`:

| Type | Worker | Waits in GetWork |
|---|---|---|
| 1 `Thread` | `CPartitionThread` (32 bytes) | batches: none; composition pass: `ScheduleLogicalSurfaceUpdateAndRender(16)`; else `(INFINITE)` |
| 2 `Timer` | `CPartitionScheduler` (104 bytes, `m_schedulerType` 2) | `WaitForMultipleObjects(all)` on the event and a 1 ms periodic waitable timer |
| 3 `VerticalBlank` | `CPartitionVerticalBlankScheduler` (0x5A40 bytes; must be the only worker) | nothing when batches or passes are pending, else `ScheduleLogicalSurfaceUpdateAndRender(INFINITE)` |

dwmredir creates the manager (`MilCompositionEngine_InitializePartitionManager(0, its DX event, Thread)`), dwm.exe switches it to
the vblank scheduler (`MilCompositionEngine_UpdateSchedulerSettings(DwmGetThreadPriority(), VerticalBlank)`). The names of the
types are guesses (`milcore.h`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | LIST_ENTRY | m_activePartitions | through `Partition::m_link`; a reference on each linked partition |
| +0x10 | CCriticalSection | m_lock | (flag +0x38); recursive use (ScheduleBatchProcessing calls SetPartitionState) |
| +0x40 | bool | m_fStopping | set by `StopWorkerThreads`; `GetWork` returns `WorkType_None` |
| +0x48 | DynArray<CPartitionThread *> | m_threads | the worker(s); `ThreadStopped` removes and deletes |
| +0x68 | DynArray<Partition *> | m_surfacePartitions | batch kind 4 (`RegisterPartitionForSurfaceNotification`); a reference on each |
| +0x88 | DynArray<HANDLE> | m_dxgEvents | `AttachDxgEvent` duplicates; closed by `ResetDxgEventArray` |
| +0xA8 | HANDLE | m_hTimer | the timer scheduler's waitable timer |
| +0xB0 | HANDLE | m_hCompositionEvent | auto-reset; `SetEvent` when work is scheduled; `GetWork` resets it first |
| +0xB8 | HANDLE | m_hDxEvent | duplicate of dwmredir's event (`Initialize`), closed by `Shutdown` |
| +0xC0 | HANDLE[2] | m_rgWaitHandles | the composition event, then the timer |
| +0xD0 | UINT | m_cWaitHandles | |
| +0xD4 | int | m_priority | 0x7FFFFFFF; never written again (see `UpdateSchedulerSettings`) |
| +0xD8 | MilScheduleType | m_scheduleType | |

## Partition states and work
`PartitionState` (Partition +0x1C): 0x01 batches pending, 0x02 composition pass, 0x04 render, 0x08 present, 0x10 in the
active list, 0x20 busy (a worker has it), 0x40 zombie (for good), 0x80 zombie notification pending. A partition is linked
while any of 0xAF is set. `GetWork` returns `WorkType` 1 render, 2 present, 3 zombie, 0 stop.

## Methods
**0x7FF4E0FFE8C `CPartitionManager()`**: clears the lock flag and the handles, self-links the list, `m_priority = 0x7FFFFFFF`;
logs 0x10000000. **0x7FF4E119DCC `~CPartitionManager()`**: logs 0x20000000, `ReleaseSchedulerResources`, `ResetDxgEventArray`, the
arrays, `m_lock.DeInit`.

**0x7FF4E1008D0 `Create(priority, hDxEvent, type, ppManager)`**: allocates (line 145), `Initialize` (147); stores into
`g_pPartitionManager` (the binary ignores `ppManager`: its only caller passes that).

**0x7FF4E100968 `Initialize(priority, hDxEvent, type)`**: `g_pMediaControl = NULL`; with Avalon.Graphics `EnableDebugControl`:
`CPerformanceCounter::Initialize` and `CMediaControl::Create("DwmCore-<pid>")` (278 / 282); `m_lock.Init` (285); duplicates the DX
event (306); `UpdateSchedulerSettings(priority, type)` (309).

**0x7FF4E0FEF08 `UpdateSchedulerSettings(priority, type)`** (under `g_csCompositionEngine`): when the priority or the type differ,
`UpdateSchedulerType(type)` (1526) and `CreateWorkerThread(priority)` (1530). `m_priority` is never stored, so every call replaces
the worker (§16.28).

**0x7FF4E0FE8B0 `UpdateSchedulerType(type)`**: logs 0x30000000; with an event already, `StopWorkerThreads` and
`ReleaseSchedulerResources`; creates the auto-reset event (356) as wait handle 0; the timer type adds a waitable timer
(`SetWaitableTimer(due 10, period 10 ms)`, 378); other types than 1-3: `E_UNEXPECTED` (401).

**0x7FF4E0FEFA0 `CreateWorkerThread(priority)`** (under the lock, nothing while stopping): allocates the worker zeroed for the type
(the vblank scheduler only when there is no worker: `UCEERR_NO_MULTIPLE_WORKER_THREADS`, 480; unknown type `E_UNEXPECTED`, 486; no
memory 489), `Initialize` (491), `StartThread` (493), appends to `m_threads` (495; on failure the running thread's object is deleted,
as the original). **0x7FF4E0FF628 `StopWorkerThreads()`**: sets the stop flag, takes the thread handle when there is exactly one
worker, `SetEvent`, waits for it and closes it, clears the flag (§16.30). **0x7FF4E0FF6AC `ThreadStopped(t)`**: removes and deletes the
worker (from its thread, after `Run`). **0x7FF4E0FF5E0 `ReleaseSchedulerResources()`**: closes the timer and the event, no wait handles.

**0x7FF4E0B11B8 `SetPartitionState(p, clear, set)`** (under the lock, with a temporary reference): clears and sets the flags; links
the partition at the tail (a reference, flag 0x10, log 0x70000000) when it gains work, unlinks it (release, log 0x80000000) when it has
none; logs 0x60000000 with the new state.

**0x7FF4E0B1294 `GetWork(ppPartition)`**: resets the event; until stopped: under the lock scans the list for partitions that are not
busy, classifying each by its first flag in the order present, render, batches, composition pass, zombie notification. A zombie wins
(busy, work 3), then render (clears 0x07, busy, work 1), then present (clears 0x08, busy, work 2). With none it waits as the type says
(table above; the timer type's wait skips the timer with `g_uMilPerfInstrumentationFlags & 1`, and the event when batches are
pending), then `ActivateDeferredPartitions` with the flags the wait was for (thread: batches, or the composition pass after the wait;
others: both) and scans again. **0x7FF4E0B17C0 `ActivateDeferredPartitions(flags)`**: every partition that is not busy and has one of
the flags gets the render flag.

**0x7FF4E0C3DD8 `ScheduleLogicalSurfaceUpdateAndRender(ms)`**: without a DX event, waits for the composition event (`ms` ignored).
With it, waits (any, `ms`) for the composition event, the DX event and the attached DX events; on anything but the composition event
(a timeout included) every surface-notification partition gets a composition pass. The original copies all attached events into 16
stack slots (§16.24, clamped in `/src`).

**OpenDWM, `WaitForWork`**: every wait without a time limit goes through it, and it returns the memory drawing left
behind meanwhile (`CD3DDeviceManager::TrimMemory`). The first pass is due 5 seconds after the first work since the last
trim, in a pause of at least 150 ms, so a blinking caret does not put it off and an animation does. While a texture still
waits for its next user (`TrimMemory` true) it tries again 5 seconds later; then 4 passes, 150 ms apart, get the memory
back from the driver, and the thread waits without a time limit: a desktop at rest has no periodic wakeup.
`m_cTrimPasses` (+0xDC) are the passes to come, `m_dwTrimDue` (+0xE0) the tick count of the first; the object is 0xE8 bytes.

**0x7FF4E0DA150 `ScheduleBatchProcessing(p, batch)`** (manager lock): a zombie refuses command batches (returns false; the caller
frees them); otherwise `p->EnqueueBatch(batch)`, the batches flag, `SetEvent` (only for the first pending batch:
`GetWork` does not wait while an idle partition has one; the original sets it for each). **0x7FF4E0B1950 `RetrievePendingBatches(p)`** (lock):
`p->ActivatePendingBatches()`, clears the batches flag.

**0x7FF4E0B19A4 `CompleteProcessing(p)`**: clears busy. **0x7FF4E0B3D24 `ScheduleCompositionPass(p)`** / **0x7FF4E141BEC
`ScheduleRenderingPass(p)`**: sets 0x02 / 0x04 and the event. **0x7FF4E141C1C `SchedulePresentAndCompleteProcessing(p)`**: busy off,
present on.

**0x7FF4E141C34 `ZombifyPartitionAndCompleteProcessing(p, hr)`**: `p->m_hrStatus` = `E_OUTOFMEMORY`, an OOM code (`IsOOM`) or
`MILERR_QPC_TIME_WENT_BACKWARD` as they are, anything else `UCEERR_RENDERTHREADFAILURE` after `MilUnexpectedError(hr, "The render
thread failed unexpectedly.")`; clears 0x2F and sets 0xC0. **0x7FF4E141CB8 `HandleZombiePartition(p)`**: `p->NotifyPartitionIsZombie()`;
success clears 0xAF (the zombie flag stays), failure only busy (the notification is retried).

**0x7FF4E0FF880 `RegisterPartitionForSurfaceNotification(p)`** (adds with a reference, 1469) and **0x7FF4E11A940
`UnRegister...`** (removes and releases): not locked, called on the partition's thread. **0x7FF4E0FD1F8 `AttachDxgEvent(h)`**:
duplicates (1440) and appends (1442). **0x7FF4E0FB780 `ResetDxgEventArray()`**: closes them, last first.

**0x7FF4E0E45DC `RequestTuningSchemeChange(scheme, fEnable)`**, **0x7FF4E0FB3AC `GetFeedbackReader(pp)`** (lock;
`WINCODEC_ERR_NOTINITIALIZED` without a worker, 180; 176) and **0x7FF4E112B14 `GetComposedEventId(pId)`** (209 / 205): forward to
`m_threads[0]` (these use `g_pPartitionManager`, not `this`).

**0x7FF4E119E30 `Shutdown()`**: `StopWorkerThreads`, `ReleasePartitions`, closes the DX event, deletes `g_pMediaControl`.
**0x7FF4E119E80 `ReleasePartitions()`**: unlinks and releases every active partition, then every surface partition (lines 381 /
929 on a bad index).

## Relationships
`Partition` / `CComposition` (the work), `CPartitionThread` and its schedulers, `CCrossThreadComposition` (batches),
`CMediaControl`, the composition engine globals (`Globals.md` 2.3). `PartitionManagerLog` (`Partition.md`) records every step.

## Open questions
1. The names of the schedule types and of the 0x40/0x80 flags are guesses.

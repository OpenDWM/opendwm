# CCrossThreadComposition

**Base:** `CComposition` (`CComposition.md`) · **Size:** 0x360 (allocated zeroed, `HeapNewClear`) · **Source:**
`export/classes/CCrossThreadComposition.c` (23 functions) · **Re-implementation:** `src/CCrossThreadComposition.h/.cpp` (layer 6)

## Purpose
The composition of a connection whose batches are processed on the partition's thread (`MilMarshalType::CrossThread`, and the remote
transports). The submitting threads push batches onto a lock-free list (`SubmitBatch` → `CPartitionManager::ScheduleBatchProcessing` →
`EnqueueBatch`); the frame takes them in submission order at its start (`OnBeginComposition`). After the frame it answers round trips,
schedules another frame while something still waits, updates the window managers' dependent partitions and reports the memory use. It
also reports a composition that is too slow (`CompositionExceeded`) and keeps the `CMediaControl` performance counters.

## Field layout (after `CComposition`, which ends at 0x310)

The original's offsets; OpenDWM's are higher, because its `CComposition` is larger, and no code depends on them. OpenDWM
adds `UINT64 m_sequence` (the last batch's number) and `HRESULT m_hrOrdered` (a failure of a batch processed in the
kernel's order; PORT10, "The kernel's order" below).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x310 | SLIST_HEADER | m_queue | batches from the client threads (`InterlockedPushEntrySList` on `CMilCommandBatch::m_link`) |
| +0x320 | SLIST_ENTRY * | m_pPending | the batches taken from the queue, oldest first |
| +0x328 | UINT | m_lastMemoryPercent | the last `MemoryUsage` notification's |
| +0x330 | UINT64 | m_utcLastMemoryCheck | every 5 s |
| +0x338 | UINT64 | m_utcLastVideoMemoryRelease | every 900 s |
| +0x340 | UINT | m_cDbgFrames | with `CMediaControl`: frames since the last report |
| +0x348 | LARGE_INTEGER | m_qpcDbgLastReport | |
| +0x350 | LARGE_INTEGER | m_qpcDbgFrameStart | |
| +0x358 | LONGLONG | m_dbgComposeTime | ms composing since the last report |

`CComposition` fields it uses: `m_marshalType` +0x198, `m_fQpcSupported` +0x1C0, `m_qpcFrequency` +0x1C8, `m_utcFrameStart` +0x1D0,
`m_qpcFrameStart` +0x1D8, `m_schedulerType` +0x1E0, `m_renderingStatus` +0x1E4, `m_pFrame` +0x1E8 (`FRAME_TIME_INFO`), `m_memoryStats`
+0x1F0, `m_roundTrips` +0x248, `m_fSurfaceNotification` +0x268.

## Vtables
- `{for CMILRefCountBase}` 0x7FF4E176100: +0x18 `ScheduleCompositionPass`, +0x20 `OnBeginComposition`, +0x28 `OnEndComposition`,
  +0x30 `OnShutdownComposition`, +0x38 `OnZombieComposition`, +0x40 `ProcessPresentHistory`.
- `{for Partition}` 0x7FF4E176150: +0x78 `EnqueueBatch`, +0x90 `Reset`, +0x98 `ActivatePendingBatches`.
- `IMilBatchDevice` 0x7FF4E17E798: `SubmitBatch`.

## Methods

**0x7FF4E101174 `Create(...)`** (94, 96), **0x7FF4E101378 constructor** (`InitializeSListHead`, `DbgInitialize`), **0x7FF4E119A00
destructor** (`ReleasePendingBatches`).

**0x7FF4E0DA7F0 `SubmitBatch(&batch)`**: logs `0xD0000000`; `ScheduleBatchProcessing`. A zombie partition refuses command batches: the
batch's channel gets `PartitionIsZombie {m_hrStatus}` (160) and its sync flush is released with the status, then the batch is freed. The
submitter never owns the batch afterwards (`*ppBatch = NULL`).

**0x7FF4E0DA874 `EnqueueBatch(batch)`** (under the manager's lock): push, log `0x90000000`. OpenDWM numbers the batch first
(`m_sequence`), and submits the number of an ordered one to the kernel (PORT10, below).
**0x7FF4E0B1A44 `ActivatePendingBatches()`** (`RetrievePendingBatches`, under the lock): `m_pPending = InterlockedFlushSList` (newest first),
log `0xC0000000` / `0xB0000000` (empty). OpenDWM reverses the queue here and appends it to the batches still pending, which the
original replaces (they are none, except after a failure).
**0x7FF4E0B1C80 `GetPendingBatches()`**: `RetrievePendingBatches(this)` and `ReverseSList` (oldest first; OpenDWM: reversed by
`ActivatePendingBatches`).
**0x7FF4E0B1D28 `ProcessBatches(fProcess)`**: pops each pending batch (log `0xF0000000`) into `ProcessPartitionCommand(batch, fProcess)`;
stops at the first failure (591). With `fProcess` false the command batches are dropped (attach and detach still run).
**0x7FF4E1195A0 `ReleasePendingBatches()`**: drops the pending list, takes the queue and drops it too.

**0x7FF4E0F6FF0 `ScheduleCompositionPass()`**: `g_pPartitionManager->ScheduleCompositionPass(this)`.

**0x7FF4E0B1CD8 `OnBeginComposition()`**: `TryReleaseNonResidentVideoMemoryResources`, `CheckCompositionTimeExceeded`, the frame's QPC with
`CMediaControl`, then `GetPendingBatches` and `ProcessBatches(true)` (315). PORT10: the kernel's DirectComposition frame
first (`BeginKernelFrame`, `platform/KernelFrame.h`), then a failure of a batch it processed in order (44140).

**0x7FF4E0C1720 `OnEndComposition()`**: `ProcessRoundTripRequest`; another composition pass when the schedule manager has an activity timeout
(not `INFINITE`), animations need updates, `AreDxUpdatesOutstanding` or round trips still wait. `UpdateDependentPartitions` of the window
manager (370) and the host window manager (378), `ProcessMemoryUsage` (381); always `DbgEndPerformanceDataCollection`.

**0x7FF4E144EE0 `OnShutdownComposition()`**: `ReleasePendingBatches`. **0x7FF4E144EEC `OnZombieComposition()`**: drops the pending batches
(430).

**0x7FF4E0B1A10 `ProcessPresentHistory()`**: only with `m_fSurfaceNotification` (batch kind 4), `CPresentHistory::ProcessPresentHistory`
(453).

**0x7FF4E0E3280 `Reset()`** (the scheduler reset): every waiting round trip (state 1 or 2) is answered with `RoundTripReply {id}` through
`NotifyHelper`; the list is emptied and shrunk.

**0x7FF4E0C1570 `ProcessRoundTripRequest()`**: `ROUNDTRIP_RECORD` (0x10): `+0 requestId`, `+4 state` (1 new, 2 waiting), `+8 frame`.
`Transport_RoundTripRequest` adds them in state 1. A new record waits for the frame after the current one: `cFrameConfirmed + 1` of the
published timing while the rendering status is 1, else `cFrameSubmitted + 1` (no frame info: frame 0). A waiting record is answered once
`cFrameConfirmed >= frame`, or the frame was skipped (`cFrame > frame` and `cFrameSubmitted < frame`), or there is no frame info or the
scheduler is not the vblank one; the reply is `RoundTripReply {id}` and the record is removed. After removing the record at index 0 the loop
does not step back, so the record that moved into slot 0 is looked at a frame later (§16.29, kept). Returns whether some still wait.

**0x7FF4E0B1A84 `TryReleaseNonResidentVideoMemoryResources()`**: with the vblank scheduler, every 900 s of frame time (the interval is a
lazily set static at 0x7FF4E1891A8 in the original), `CRenderTargetManager::TryReleaseNonResidentVideoMemoryResources`.

**0x7FF4E0B1ADC `CheckCompositionTimeExceeded()`**: with frame info: when `FRAME_TIME_INFO::m_fTimeLimitExceeded` (`CCompositionTimeLimits`)
and the rendering status is 0, `CompositionExceeded` to every channel. Then the frame's start times and the scheduler type are copied into
the composition.

**0x7FF4E0C15D0 `ProcessMemoryUsage()`**: only for the vblank scheduler and a cross-thread connection (the DWM's own composition), every 5 s
of frame time: the working set (`GetProcessMemoryInfoInternal`; failure 833) as a percentage of `GetTotalSysmemAvailable()` (floats, the
original's unsigned-64 conversion) goes into `m_memoryStats.memoryPercent`; a change of more than 2 points sends
`MemoryUsage {percent, cbTotal}`.

**0x7FF4E0C68F8 `GetProcessMemoryInfoInternal(process, &cb)`**: `NtQueryInformationProcess(ProcessVmCounters)` into 0x60 bytes,
`WorkingSetSize` at +0x20; a NULL output is `STATUS_INVALID_PARAMETER`; failures set the last error from the NTSTATUS.

**0x7FF4E1013D4 `DbgInitialize()`**, **0x7FF4E0C17D4 `DbgEndPerformanceDataCollection(qpcStart)`**: with `CMediaControl` and QPC: counts
frames and composing time; once more than a second has passed, publishes `dwFrameRate` and `dwComposeTimePercent`. Always
`CDirtyRegion2::UpdatePerFrameStatistics`.

## The kernel's order (OpenDWM, PORT10)
10240's dwmcore submits every batch of its own channels through the kernel (`CChannel::Commit` 0x18006C444,
`NtDCompositionSubmitDWMBatch`), so each frame processes them among the applications' DirectComposition batches in the
order they were submitted (`../../docs/dcomp-plan.md` §2.5). Ours come through this queue, which the frame processes after
the kernel's list: a batch udwm submitted before an application's ran after it. For most commands that does not matter.
For a transition's snapshot it does: the Action Center empties its tree within a frame of its close's tag, and the
snapshot rendered empty (2026-12-11, udwm `CTransitionScheduler.md`).
- A batch that holds a command whose order matters is ordered (`CMilCommandBatch::m_fOrdered`, set by
  `CMilChannel::BeginCommand`; only `CACHEDVISUALIMAGE_SNAPSHOT` so far).
- `EnqueueBatch` numbers every batch and submits an ordered one's number on our kernel DWM channel
  (`KernelFrame::SubmitOrder`, `DCompTargets::SubmitOrder`: a DWM batch whose value is the number; win32kbase
  `NtDCompositionSubmitDWMBatch` 0x1C0026320 keeps it as the batch's 8 bytes).
- The frame's list carries it back as a DWM batch header whose data field is the value (10240's
  `CComposition::ProcessPartitionCommand` 0x18004FFA0 reads its batch object there). `KernelFrame` calls
  `ProcessBatchesThrough(number)` there: the pending batches up to that number run at once, in order. The rest wait for
  `ProcessBatches`, after the list, as before. A failure is kept in `m_hrOrdered` and fails the frame
  (`OnBeginComposition`, 44140), as `ProcessBatches`' would.
- A number whose header comes in a later frame (submitted after the frame took its list) finds its batch already
  processed at the end of this one: still after every kernel batch of that list, which is the submission order.
- Without the kernel frame (Windows 7, hosted mode, a build without the bindings) nothing is submitted and every batch
  runs as in the original.

## Relationships
- `CPartitionManager` (`ScheduleBatchProcessing`, `RetrievePendingBatches`, `ScheduleCompositionPass`), the scheduler that runs
  `CComposition::Compose` on it.
- `CPresentHistory`, `CMilScheduleManager`, `CWindowManager::UpdateDependentPartitions` (layer 10), `CRenderTargetManager`, `CMediaControl`.

## Tests

`Scheduler_OrderedBatches` (numbering, processing up to a number, the rest kept in order; a channel's batch with a snapshot
is ordered, another is not) and `Platform_10240_OrderedBatches` (`SubmitOrder` only while the frame runs; the list's DWM
headers call back with their values, in order; a target's reference does not).
`Scheduler_CrossThreadVBlankComposition` (`tests/SchedulerTests.cpp`): a cross-thread connection composed by the vblank scheduler (no
desktop target, so the scheduler paces itself): batches arrive in submission order, round trips are answered after frames, sync flushes,
the composed event, then a zombie partition that tells its channel and refuses batches, and the shutdown.

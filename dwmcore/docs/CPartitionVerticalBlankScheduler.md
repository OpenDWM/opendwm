# CPartitionVerticalBlankScheduler

**Base:** `CPartitionScheduler` · **Size:** 0x5A40 (allocated zeroed by `CPartitionManager::CreateWorkerThread` for
`MilScheduleType::VerticalBlank`; it must be the only worker) · **Source:** `export/classes/CPartitionVerticalBlankScheduler.c`
(36 functions, read in full; `d:\w7rtm\windows\dwm\core\uce\schedvblank.cpp`) · **Re-implementation:**
`src/CPartitionVerticalBlankScheduler.h/.cpp` (layer 6) · **Tests:** `Scheduler_WorkerThreads`, `Scheduler_CrossThreadVBlankComposition`,
`Diff_VBlankFrameMath` (bit-exact with the original)

## Purpose
The DWM's frame loop. Per work item it waits for vblanks, presenting the previous frame once its render-start time comes, until the
refresh is a render time; then it plans the next frame (target refresh, display time, deadlines), composes it, records statistics,
adapts the compose rate, pulses the composed event and publishes the timing (`_DWM_TIMING_INFO_EX`, through an MROW that
dwmredir reads). Frames are a 16-entry ring of `CFrameInfo`; a presented frame is retired once every display's present
statistics confirm it, which confirms its present-history tokens to win32k.

Times named "utc" are `CPartitionScheduler`'s 100 ns clock, "qpc" the performance counter; refresh counts are vblanks.

## Field layout (after CPartitionScheduler)

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x68 | | | (not used) |
| +0x70 | Partition * | m_pPartition | the partition of the current work (`WaitForWork`) |
| +0x78 | CRateInfo | m_rateInfo | (`CRateInfo.md`) |
| +0xC0 | CFrameInfo[16] | m_frames | 0x468 each |
| +0x4740 | bool | m_fGlitchRecoveryPending | a retired frame glitched |
| +0x4744 | UINT | m_iCurrent | the frame being prepared |
| +0x4748 | UINT | m_iPrevious | 15 at first |
| +0x474C | UINT | m_iPresented | the last presented frame, or 0xFFFFFFFF |
| +0x4750 | UINT | m_iRetired | the last retired frame, or 0xFFFFFFFF |
| +0x4758 | CFrameInfo * | m_pCurrent | |
| +0x4760 | CFrameInfo * | m_pPrevious | |
| +0x4768 | UINT64 | m_cRefreshBase | the refresh the frame numbering restarted at |
| +0x4770 | UINT64 | m_cFrameBase | the frame number it restarted with |
| +0x4778 | _DWM_TIMING_INFO_EX | m_timingInfo | 0x13C bytes (`milcore.h`) |
| +0x48B8 | CLocalMrowWriter<_DWM_TIMING_INFO_EX> * | m_pTimingWriter | created by the first `GetFeedbackReader` |
| +0x48C0 | bool | m_fDirty | a reset or a new scheme is wanted; `FRAME_TIME_INFO::m_fNewScheme` |
| +0x48C1 | bool | m_fResetPending | the next `UpdateTimes` resets |
| +0x48C2 | bool | m_fReset | a reset happened (`FRAME_TIME_INFO::m_fReset`) |
| +0x48C8 | HANDLE | m_hComposedEvent | `DwmComposedEvent_<id>`, pulsed after each frame |
| +0x48D0 | CTuningParameters * | m_pTuning | `&m_tuning[m_scheme]` |
| +0x48D8 | CTuningParameters[3] | m_tuning | copied from the original's .rdata (0x7FF4E180080, `TuningSchemes.inc`) |
| +0x5118 | CScheduleStatistics | m_statistics | |
| +0x5530 | CDiagnosticFeedback | m_diagnostics | |
| +0x58B0 | CCompositionTimeLimits | m_timeLimits | |
| +0x5918 | bool | | cleared by the constructor and `Initialize`, not read |
| +0x5919 | bool | m_fFirstInitialize | |
| +0x591C | UINT | m_scheme | the scheme in use |
| +0x5920 | UINT | m_schemeRequested | |
| +0x5924 | bool[3] | m_rgfSchemeWanted | [0] always |
| +0x5928 | UINT | m_cMissedRenderTimes | refreshes `IsRenderTime` refused |
| +0x592C | HRESULT | m_hrUpdateTimes | the last clock update |
| +0x5930 | UINT | m_cDisplays | of the display set (`GetDisplayRates`) |
| +0x5938 | UINT64[16] | m_qpcDisplayPeriods | QPC ticks per refresh of each display |
| +0x59B8 | UNSIGNED_RATIO[16] | m_qpcPerRefresh | `{ denominator * QPC frequency, numerator }` of each display's rate |
| +0x5A38 | UINT | m_cOutstandingPresents | presented, not retired (`cFramesOutstanding`) |

## Vtable (0x7FF4E177E00)
+0x00 `Initialize`, +0x08 destructor, +0x10 `GetFeedbackReader`, +0x18 `RequestTuningSchemeChange`, +0x20 `GetComposedEventId`,
+0x28 `Run`, +0x30 `UpdateTimes`, +0x38 `ResetStartTime` (CPartitionScheduler's), +0x40 `UpdateTuningScheme`, +0x48 `ProcessFrame`.

## The frame loop
**0x7FF4E0B25DC `Run()`**: sets `m_fDirty`. Per `WaitForWork` (render or present work):
1. repeat: `WaitForVBlank` (323), `UpdateTimes` (326), `PresentFrame(previous, IsRenderTime())` (331), while the previous frame is
   composed and not presented, or (render work) this refresh is not a render time;
2. `ProcessFrame` (338), `UpdateTuningScheme`, and `UpdateFrameIndices` when the current frame was composed (or renumbered);
3. a composition pass when frames are outstanding; `UCEERR_PARTITION_ZOMBIED` drops the partition (the zombify completed it);
   a QPC that went backwards presents the previous frame (388), then zombifies after more than 10 (or 2 within the first hour,
   with `MilShipAssert(86017, GetChipSetInfo())`) or resets (416); otherwise `CompleteProcessing`.
Zombie work is `HandleZombiePartition`. The checks use the ignore list `{ UCEERR_PARTITION_ZOMBIED, MILERR_QPC_TIME_WENT_BACKWARD }`
(0x7FF4E1808C0); an error ends the loop with `AssertW(... schedvblank.cpp, 0x1BC)`.
PORT10 (OpenDWM): the loop starts and stops the applications' messages (`AppMessages::Start`, `Stop`;
`../src/platform/AppMessages.h`), whose CoreMessaging session 10240 creates at the start of this loop
(`CPartitionVerticalBlankScheduler::Run` 0x180093840) and ours on a thread of its own. Nothing on Windows 7.

**0x7FF4E0B3570 `WaitForVBlank()`**: the partition's wait (203; ignore list `{ MILERR_NO_HARDWARE_DEVICE,
MILERR_QPC_TIME_WENT_BACKWARD }`), `EstimateNextVSync`, the clock (218). When a failed wait ends more than
0.5 ms before the estimate, or a successful one more than half a period before it (no target), the thread sleeps until the
estimate (or the next multiple of the period), which paces a partition without a display. `// BUG FIX`: the original sleeps
after every wait 0.5 ms early. In a virtual machine the estimate is often 0.5-1.5 ms late, `Sleep(1)` took a whole timer
tick, and such a frame two refreshes. `m_fResetPending = m_fDirty && success`; the frame's `m_fWaitFailed`.
**0x7FF4E0B3690 `EstimateNextVSync(p)`**: the previous frame's vblank plus whole periods past now (from 0 when it has none).

**0x7FF4E0B36D8 `UpdateTimes()`** (vtable +0x30): a pending reset (922), clears the current frame, its refreshes per frame,
`GetPresentStatistics`, the clock (938), the frame's start times, `RetireFrames(false)` (943), `ComputeVSyncInfo`, the present count
(previous + 1) and the start lateness.

**0x7FF4E0B37D0 `ComputeVSyncInfo()`**: from new DX statistics (`ComputeVSyncInfoFromDXStatistics`, 0x7FF4E0B4074: the last vsync
before the start, from the display's sync QPC time and refresh count, rounded to the nearest period) or extrapolated from the previous
frame's (`ComputeVSyncInfoFromPreviousFrame`, 0x7FF4E0F7570); a vsync after the start is the start; the vsync delta and the refresh
count.

**0x7FF4E0B2960 `ProcessFrame()`** (vtable +0x48), at a render time: `ComputeFrameTime`, the tuning's `ComputeFrameDeadlines`,
`Render` (705), the clock (723), the render end and duration, the frame's tokens taken from the `FRAME_TIME_INFO`,
`RecordStatistics` (740), `PresentFrame(current, force when the clock failed)` (744), `AdjustRate` (a change renumbers the frames),
`CCompositionTimeLimits::CheckTimes`; then the composed event is pulsed, `ProcessPostCompose`, the unused tokens move to the frame
(795 on failure); another pass when the frame is composed and not presented; `UpdateDwmTimingInfo`.

**0x7FF4E0B387C `ComputeFrameTime()`**: target refresh = refresh + refreshes per frame (after a glitch at full rate: the partition
is `Reset` and the target is one later); frame number = (target - base) / refreshes per frame + frame base; display delay =
compose period + vblank - start; display time; its QPC; the render start = display time - period - period/2 (unless smaller than
half a period); `UpdateDwmTimingInfo`.

**0x7FF4E0B32B0 `IsRenderTime()`**: from the previous frame's target (less the decrease of the refreshes per frame), every
refreshes-per-frame-th refresh; after more than 10 refusals, any. **0x7FF4E0B2148 `Render(ft)`**: `UsePresentHistory(true)`,
`Compose(&frame->m_fValid, ft)` (865); the frame-time's `m_fNewScheme` joins `m_fDirty` and arms a reset when the device state is 0; a
failure zombifies (`UCEERR_PARTITION_ZOMBIED`, 883); nothing composed or already presented: `FlushChannels(false)`.

**0x7FF4E0B20E4 `PresentFrame(f, index, fForce)`**: a composed, unpresented frame whose render start came (or forced): `Present`
(504) with a `FRAME_TIME_INFO`, the result and the device state in the frame; a failure zombifies (555); `DXGI_STATUS_OCCLUDED`
leaves it unpresented; a present: outstanding count, `GetPresentCount`, the presented index and QPC, `FlushChannels(false)`, the
present count.

**0x7FF4E0B3324 `RetireFrames(fFlush)`**: from `FindFirstOutstandingFrameIndex` (0x7FF4E0B279C) while frames retire (1506); then the
diagnostics' late count. **0x7FF4E0C3A50 `RetireFrame(f, index, pfRetired, fFlush)`**: per display, confirmed when the display's
present count reached the frame's or the frame is a second old; the confirmation QPC and refresh. All confirmed (or flushing): retired,
outstanding count, the glitch check (frames after the base; 1734), the diagnostics (with the delay converted as an absolute time,
§16.27) and, unless flushing, `ConfirmTokens`. **0x7FF4E0C3CC4 `ConfirmTokens(tokens, unused, refresh, qpc)`**:
`SfmDxSetSwapChainStats` for the desktop (handle 0, 1556), each used swap-chain token (1573) and each unused one (1611, the unused flag
set), `DwmHLsurfSetUpdatedId` for GDI tokens (1579 / 1617). **0x7FF4E0C3058 `UpdateFrameIndices()`**: advances the ring (indices that
pointed at the new current frame are dropped) and clears the new frame.

**0x7FF4E0B3158 `GetPresentStatistics()`**: the previous frame's statistics as a start, then the desktop's (up to 16 displays) and
`CRateInfo::AdjustPeriods`. **0x7FF4E0C30D4 `GetPresentCount(f)`** and **0x7FF4E0C3154 `EstimateDXRefreshCounts(f)`**: the present
counts per display, and the refresh each other display shows the frame at. **0x7FF4E0E3410 `GetDisplayRates()`**: each display's rate
from the current display set (`CDisplay` +0x2E4 / +0x2E8); STUB (layer 8) in `/src`.

**0x7FF4E0B2418 `UpdateDwmTimingInfo()`** and **0x7FF4E0B25B0 `WriteSharedTimingInfo()`**: the published fields (`milcore.h`):
qpcCompose, qpcVBlank, cRefresh, cDXPresent, cDXRefresh, cRefreshFrame, cFrame, the two rates and the QPC period, cFramesLate (the
glitch count), cFramesOutstanding, the last presented frame's cFrameSubmitted / cDXPresentSubmitted, the last retired one's
cFrameConfirmed / cRefreshConfirmed, the current DX statistics' present and refresh counts, and the last two DX present counts in the
extension; then `CMrowWriter::UpdateData`.

## Set-up and the rest
**0x7FF4E101AB4 constructor**: the members, `m_schedulerType` 3, the ring cleared (`m_pPrevious` = frame 15), the three schemes from
the .rdata table, scheme 0 wanted. **0x7FF4E11A494 destructor**: deletes the writer, releases a waiter on the composed event and closes it.
**0x7FF4E0E3DBC `Initialize()`** (also the second half of `Reset`): the clock restarts the first time or after a QPC failure; the frame
numbering continues from the previous frame; `CRateInfo::Initialize` (123); the tuning; the diagnostics, the time limits and the
statistics (141) from the settling period; the highest legal rate and the thresholds; the timing published.
**0x7FF4E0E42F0 `Reset()`**: `RetireFrames(true)` (1961), the partition's `Reset` (round trips answered), `Initialize`, `m_fReset`.
**0x7FF4E0E4610 `RequestTuningSchemeChange(scheme, fEnable)`**: schemes 1 and 2; the highest wanted is requested.
**0x7FF4E0B2300 `UpdateTuningScheme()`** applies it (and sets `m_fDirty`). **0x7FF4E0FB420 `GetFeedbackReader`** (1089 / 1092),
**0x7FF4E112A6C `GetComposedEventId`** (`DwmQueryCompositionId`, `OpenComposedEvent`, 1114). **0x7FF4E0B2248 `RecordStatistics()`**
(after the settling period, the composed and unpresented frame; 1061), **0x7FF4E0B2330 `ProcessPostCompose`**, **0x7FF4E0B3250
`UpdateFrameTimeInfo`** (hands over the time-limit flag), **0x7FF4E0B2090 `WaitForWork`**, **0x7FF4E0B22E0 `TraceTime`**.

## Open questions
1. `+0x5918` is cleared but never read.

# CComposition

**Base:** `CMILRefCountBase` (primary), `Partition` (secondary interface at `+0x10`), `IMilBatchDevice` (secondary at
`+0x30`) · **Implements:** `IMilBatchDevice` (command batches), the `Partition` interface (frame driver, see Methods), and
`IMilServerChannel` callers through attached channels · **Size:** 0x310 (784; `CSameThreadComposition::Create` allocates
784 bytes, `CCrossThreadComposition::Create` 0x360 for its queue) · **Source:** `export/classes/CComposition.c` (60 functions, 5,650 lines)

## Purpose
The composition engine of one partition: it owns the server-side ("slave") state of one desktop composition. It
receives command batches from the channels attached to it (`ProcessCommandBatch`, the opcode table in
dwmcore.md §19), drives the frame (`Compose` -> `ProcessComposition` -> `Render` -> `Present`), keeps the
present history (`CPresentHistory` at `+0xF8`), the render target manager (`CRenderTargetManager` at `+0xB0`), the
partition's MMCSS task (`CMmcssTask` at `+0xD0`), the schedule manager (`CMilScheduleManager` at `+0x98`), and the
handle tables of its attached channels.

Created from `CDesktopManager`-side / `CPartitionManager` code with a `MilMarshalType` (`CSameThreadComposition` passes
SameThread, `CCrossThreadComposition` passes CrossThread; see those docs). Lives until `~CComposition`, which runs after
`CleanupOnShutdown`. Threads: commands are processed on the thread that owns the partition's channel (for the
cross-thread case, the partition thread; `CPartitionThread`), frames are driven from the partition thread through the
`Partition` vtable by `CPartitionManager`.

**Two `this` pointers.** Methods reached through the `Partition` interface (`Compose`, `Present`, `WaitForVBlank`,
`CheckDeviceState`, ...) receive `this = primary + 0x10`; their pseudocode uses `this - 16` to reach the primary. Offsets
below are primary-object offsets. Methods called directly on the primary (`ProcessCommandBatch`, `ProcessComposition`,
`Render`, `Channel_*`, `Transport_*`) use the primary directly.

## Field layout (primary object)

Offsets are from the primary `CComposition`. `a1[n]` in the ctor is `+8n` (8-byte slots). A DynArray
(`DynArrayImpl<n>`) is `{ data ptr +0x00, capacity DWORD +0x14, count DWORD +0x18 }` (inferred from the `this[n+...]`
uses; 0x20 bytes).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | CMILRefCountBase vtable | |
| +0x08 | DWORD | refcount | `CMILRefCountBase` layout (guess) |
| +0x10 | vptr | Partition vtable | secondary interface; `this` passed to Partition methods is `primary + 0x10` |
| +0x18 | LIST_ENTRY | `Partition::m_link` | partition `+0x08`: `CPartitionManager`'s active list (`Partition.md`) |
| +0x28 | HRESULT | `Partition::m_hrStatus` | partition `+0x18`: the failure of a zombie; what `FlushChannels` signals to the flushing channels |
| +0x2C | DWORD | `Partition::m_state` | partition `+0x1C`: the `PartitionState` flags (`Partition.md`) |
| +0x30 | vptr | IMilBatchDevice vtable | |
| +0x38 | RTL_GENERIC_TABLE | sprite table | `CGenericTableMap<unsigned __int64, CWindowManager::SPRITEENTRY>`, `RtlInitializeGenericTable` |
| +0x80 | LIST_ENTRY | list head | self-linked in the ctor; no use found up to layer 6 |
| +0x90 | CMILFactory * | factory | created by `Initialize` (`this[18]`); `NotifyTierChange` / `Channel_RequestTier` call its `QueryCurrentGraphicsAccelerationCaps` (vtable +0x18) |
| +0x98 | CMilScheduleManager | schedule manager | `Tick` runs in `Render`; dtor `~CMilScheduleManager` |
| +0xB0 | CRenderTargetManager * | render target manager | `CRenderTargetManager::Create(this, this+0xB0)`; `this[22]` in pseudocode |
| +0xB8 | IMilRedirectedGDISurfaceManager * | ctor arg 2 | AddRef'ed in ctor, released in dtor (`this[23]`) |
| +0xC0 | CWindowManager * | ctor arg 3 | hosting window manager (`this[24]`), AddRef'ed; `SetDesktopTarget`, `GetDesktopTargetNoAddRef` read it |
| +0xC8 | CWindowManager * | ctor arg 4 | second window manager (`this[25]`), AddRef'ed |
| +0xD0 | CMmcssTask | MMCSS task | `Apply` / `Revert` in `ProcessRenderingStatus`, `Set` in `Partition_SetCurrentMmTask` |
| +0xF8 | CPresentHistory | present history | 0xA0 bytes (`CPresentHistory.md`); `Initialize` sets its back-pointer. Its `m_cCaptureFrames` is at +0x190: while a capture waits, `FlushChannels(false)` does nothing. (The first pass read the partition methods' `this[50]` / `this[63]` as primary offsets: they are partition-relative, i.e. the attached channels `+0x1A0` and the flush list `+0x208`.) |
| +0x198 | DWORD | `m_marshalType` | `MilMarshalType::Enum` from ctor arg 1 (`a1[51].LowPart`). Dispatcher gates, dwmcore.md §19 1.2 |
| +0x1A0 | DynArray | attached channels | `this[52]`: `IMilServerChannel *` indexed by channel id (`< 0x10000`); count `+0x1B8` (`this[110]`); `AttachChannel` / `DetachChannel` / `GetAttachedChannel` |
| +0x1C0 | DWORD | QPC supported | `QueryPerformanceFrequency` result (BOOL); `Present` reads it for tracing |
| +0x1C8 | LARGE_INTEGER | QPC frequency | `QueryPerformanceFrequency(this+0x1C8)` |
| +0x1D0 | UINT64 | `m_utcFrameStart` | the last composed frame's start (`CCrossThreadComposition::CheckCompositionTimeExceeded`) |
| +0x1D8 | UINT64 | `m_qpcFrameStart` | |
| +0x1E0 | UINT | `m_schedulerType` | the frame's `MilScheduleType`; 1 in the ctor (`a1[60].LowPart`) until a frame sets it |
| +0x1E4 | DWORD | `m_renderingStatus` | `RENDERING_STATUS`; initialised to 1 (`a1[60].HighPart`); read by `ProcessRenderingStatus` (`this[121]`) |
| +0x1E8 | FRAME_TIME_INFO * | current frame | set by `Compose` / `Present` (`this[61]`) for their duration, read by `ProcessComposition`, `UpdateAnimateResources` and the cross-thread hooks (`FRAME_TIME_INFO.md`) |
| +0x1F0 | DIAG_MEM_STATS | desktop stats | `GetDesktopStats` returns `this+0x1F0` for `CDiagnosticFeedback`; `memoryPercent` from `CCrossThreadComposition::ProcessMemoryUsage` |
| +0x1F8 | UINT64 | `m_totalSysmem` | `GetTotalSysmemAvailable`'s cache |
| +0x200 | BYTE | memory priority | `Partition_SetMemoryPriority`: `!= 0` |
| +0x208 | DynArray | channels to flush | `this[65]`; `Transport_SyncFlush` appends AddRef'ed channels; released in `FlushChannels` |
| +0x228 | DynArray | notification sinks | `this[69]`; count `+0x240` (`this[144]`); `RegisterForNotifications`, `NotifyHelper`, `ReleaseNotificationChannels` |
| +0x248 | DynArray (16-byte items) | round-trip records | `this[73]`; count `+0x260`; `Transport_RoundTripRequest` appends `{ id, state 1, time 0 }` (`ROUNDTRIP_RECORD`); `CCrossThreadComposition::Reset` answers states 1 and 2 with MIL_MESSAGE 8 |
| +0x268 | BYTE | surface notification | set by batch kind 4, cleared by kind 5 |
| +0x270 | DynArray | animate resources | `this[78]`; count `+0x288` (`this[162]`); `CFlipChain *` entries |
| +0x290 | 4 x CWatermarkStack | matrix stacks | `CWatermarkStack<CBaseMatrix,8,2,8>`, 32-byte stride, constructed in ctor; destructed from `+0x310` down |
| +0x310 | UINT64 | `m_qpcFrameTime` | OpenDWM (not in the original): the frame's time, the clock of OpenDWM's animations (10240's CComposition +472); set by `ProcessComposition` before `OnBeginComposition`: the frame record's `m_qpcFrameTime`, else `QueryPerformanceCounter` |
| +0x318 | DynArray | `m_animations` | OpenDWM: the animations and scalars that run (`CMilBaseAnimationDuce *`, no references; 10240 keeps them in its animate resources with the flip chains) |
| +0x338 | UINT64 | `m_qpcRedrawRegionFrame` | OpenDWM: the frame time `CurrentRedrawRegionColor` last took a colour for (10240's +1144) |
| +0x340 | UINT | `m_iRedrawRegionColor` | OpenDWM: that colour, 0..3 (10240's +1136) |
| +0x348 | `CMilExpressionManager` (0x70 bytes) | `m_expressionManager` | OpenDWM (D7e2): the expressions and keyframe animations with a target, their state changes, the count of those that play (`CMilExpressionManager.md`; 10240's `CExpressionManager`) |
| +0x3B8 | `MILCMD_COMPOSITION_SETBACKDROPGLASS *` | `m_pBackdropGlass` | OpenDWM (`../../docs/accent-plan.md` §9): udwm's last `COMPOSITION_SETBACKDROPGLASS` (`0x4F79`), on the process heap from the first command on; `nullptr` until then. `GetBackdropGlass`; freed by the dtor |

| +0x3C0 | DynArray | `m_transformParentVisuals` | OpenDWM: the visuals with a transform parent, no references (19041's `CComposition` +0x360, `ManageTransformParentChildList`): `CPreComputeContext` dirties them when their parent's chain moves |
| +0x3E0 | `CMilProjectedShadowSceneDuce *` | `m_pShadowScenes` | OpenDWM (`ProjectedShadow.md`): all of them, no references |
| +0x3E8 | `CMilInteractionTrackerDuce *` | `m_pTrackers` | OpenDWM (`CMilInteractionTrackerDuce.md`): all of them, no references |

**OpenDWM's size is 0x3F0**; the cross-thread composition's own fields are 0xE0 higher than the original's (its
16-byte-aligned queue starts at 0x3F0).

The dtor and the ctor write through a base that Hex-Rays lost in places (`v9` is uninitialised in the ctor); the
slots above come from the `a1[n]` / `this[n]` uses. Verify with the asm before relying on a single slot.

## Vtable

Primary (`CComposition::vftable{for CMILRefCountBase}`, `0x7FF4E176200`): slots `+0x00` AddRef (folded with
`CD3DVidMemOnlyTexture::AddRef`), `+0x08` Release (folded), `+0x10` deleting dtor, then six pure slots the compositions
implement: `+0x18 ScheduleCompositionPass`, `+0x20 OnBeginComposition`, `+0x28 OnEndComposition`, `+0x30
OnShutdownComposition`, `+0x38 OnZombieComposition`, `+0x40 ProcessPresentHistory` (names from
`CCrossThreadComposition`'s table 0x7FF4E176100; `CSameThreadComposition`'s, 0x7FF4E176000, has the folded no-ops).
`ProcessRenderingStatus(2)` calls `+0x18`, `CleanupOnShutdown` calls `+0x30`.

`Partition` interface (`0x7FF4E176250`), entry point of the frame driver:

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | 0x7FF4E0B117C | thunk `CCrossThreadComposition::AddRef` (adjustor 16) |
| 1 | +0x08 | 0x7FF4E0B11A0 | thunk Release (adjustor 16) |
| 2 | +0x10 | 0x7FF4E148020 | deleting dtor (adjustor 16) |
| 3 | +0x18 | 0x7FF4E0B13FC | `Compose(bool *, FRAME_TIME_INFO *)` |
| 4 | +0x20 | 0x7FF4E0B3ACC | `WaitForVBlank()` |
| 5 | +0x28 | 0x7FF4E0B1724 | `ForceNewDisplayState()` (returns bool) |
| 6 | +0x30 | 0x7FF4E0B1E40 | `CheckDeviceState()` |
| 7 | +0x38 | 0x7FF4E0C2A78 | `Present(CPartitionManager *, FRAME_TIME_INFO *)` |
| 8 | +0x40 | 0x7FF4E0B1D9C | `FlushChannels(bool)` |
| 9 | +0x48 | 0x7FF4E0B39D0 | `GetDesktopPresentStatistics(uint *, DXGI_FRAME_STATISTICS *)` |
| 10 | +0x50 | 0x7FF4E0C347C | `GetDesktopLastPresentCount(uint *, uint *)` |
| 11 | +0x58 | 0x7FF4E147D98 | `GetDesktopNumberOfDisplays(uint *)` |
| 12 | +0x60 | 0x7FF4E0C6EC0 | `GetDesktopStats(DIAG_MEM_STATS **)` |
| 13 | +0x68 | 0x7FF4E0B3430 | `UsePresentHistory(bool)` (calls `[this+0xA8]` vtable +0x28) |
| 14 | +0x70 | 0x7FF4E147CB8 | `NotifyPartitionIsZombie()` |
| 15 | +0x78 | 0x7FF4E174594 | `_purecall_0` |
| 16 | +0x80 | 0x7FF4E0B2C80 | `GetCompositionDeviceState()` (returns `this+0x1D4` of the partition base, i.e. `m_renderingStatus`-like, guess) |
| 17 | +0x88 | 0x7FF4E0C3270 | `ProcessPostPresent()` |
| 18 | +0x90 | 0x7FF4E0B44CC | `CHwHWNDRenderTarget::UpdatePresentProperties` (folded into this slot) |
| 19 | +0x98 | 0x7FF4E174594 | `_purecall_0` |
| 20 | +0xA0 | 0x7FF4E0B27F8 | `ProcessPostCompose(_LIST_ENTRY *)` |

`IMilBatchDevice` (`0x7FF4E17FB50`): slots 0-1 AddRef/Release thunks (adjustor 48), slot 2 `_purecall_0`.

## Methods

### Frame driver (Partition interface)
Called by the scheduler threads (`CPartitionThread`, `CPartitionScheduler`, `CPartitionVerticalBlankScheduler`, `dwmcore.md` §9).

**0x7FF4E0B13FC `Compose(&fPresent, frameTime)`**: logs `0xE0000000`; `m_pFrame = frameTime` for the duration. With frame info, its
`m_fNewScheme` (`FRAME_TIME_INFO +0x25`, a scheduler reset request) is set while the rendering status is 1. A zombie only drains its
batches (`OnZombieComposition`, 892); otherwise `ProcessComposition` (884). Positive results (`DXGI_STATUS_OCCLUDED`) become S_OK.

**0x7FF4E0B14A4 `ProcessComposition(&fPresent)`**:
1. `UpdateDisplayState(ForceNewDisplayState(), &tierChanged, &comparison)` on `g_DisplayManager` (602; the result is kept). A tier change
   sends `TierChange` (`NotifyTierChange`). Comparison `Changed` (or a forced state) releases the targets
   (`CRenderTargetManager::ReleaseTargetsForDisplayChange`, 656); `Invalid` requests rendering status 1.
2. `OnBeginComposition` (662: the cross-thread composition's batches), `ProcessPresentHistory` (667).
3. `CheckDeviceState`; occluded: done. A display result `MILERR_DISPLAYSTATEINVALID` / `MILERR_NO_HARDWARE_DEVICE`:
   `NotifyInvalidDisplaySet` (704), done. Another display failure is returned (711). (Other device-check failures are not reported here,
   as the original.)
4. `Render` (737), `OnEndComposition` (742); the render result is returned.
5. When nothing is to be presented: `CPresentHistory::ProcessPostPresentResponse` (764; its failure is returned if nothing failed before),
   and on an occluded output `DestroyReleasedVideoMemoryResources`.

**0x7FF4E0C1824 `Render(&fPresent)`**: `CMilScheduleManager::Tick`, `UpdateAnimateResources`, `CRenderTargetManager::Render` (945).

**0x7FF4E0C1644 `AreAnimateUpdatesRequired()`**: any registered flip chain's `IsAnimate`. **0x7FF4E0C1948 `UpdateAnimateResources()`**: with
frame info, `CFlipChain::UpdateAnimateValues(m_pFrame)` on each; returns how many changed (layer 10 fills them in).

**0x7FF4E0C2A78 `Present(manager, frameTime)`**: `m_pFrame` for the duration; status 2 (occluded) returns `DXGI_STATUS_OCCLUDED`; else
`CRenderTargetManager::Present` (1119) and `ProcessPostPresent` (1121). `EVTDESC_MILEVENT_MEDIA_UCE_PRESENTEVENT` with QPC times: layer 11.
**0x7FF4E0C3270 `ProcessPostPresent()`**: `CPresentHistory::ProcessPostPresentResponse` (1165).

**0x7FF4E0B3ACC `WaitForVBlank()`**, **0x7FF4E0B1724 `ForceNewDisplayState()`**: the render target manager's.
**0x7FF4E0B1E40 `CheckDeviceState()`**: `CRenderTargetManager::CheckDeviceState`, then `ProcessRenderingStatus(RenderingStatusFromHr(hr))`;
returns the device result.

**0x7FF4E0B27F8 `ProcessPostCompose(&unusedTokens)`**: `CSurfaceManager::SignalDxBltEvents` and `GetUnusedTokens` (for the vblank scheduler's
`ConfirmTokens`).

**0x7FF4E0B1D9C `FlushChannels(fAll)`**: while a capture waits (`CPresentHistory::m_cCaptureFrames`, +0x190) only `fAll` answers. Each
channel waiting on a sync flush gets `SignalFinishedFlush(m_hrStatus)` and loses its reference; the list is emptied and shrunk. With `fAll`
every attached channel is signalled too.

**0x7FF4E0B39D0 `GetDesktopPresentStatistics(&cDisplays, stats)`**, **0x7FF4E0C347C `GetDesktopLastPresentCount(&cDisplays, counts)`**,
**0x7FF4E147D98 `GetDesktopNumberOfDisplays(&cDisplays)`**: the desktop `CSlaveHWndRenderTarget`'s (`GetDesktopRenderTarget`, released
after); `MILERR_NO_HARDWARE_DEVICE` without one (not traced; lines 2826, 2857, 2887).
**0x7FF4E0C6EC0 `GetDesktopStats(&p)`**: `&m_memoryStats` (+0x1F0).
**0x7FF4E0B3430 `UsePresentHistory(f)`**: `IMilRedirectedGDISurfaceManager::UsePresentHistory(f)`.
**0x7FF4E0B2C80 `GetCompositionDeviceState()`**: `m_renderingStatus`.
**0x7FF4E147CB8 `NotifyPartitionIsZombie()`**: `CleanupOnShutdown(true)`, `FlushChannels(true)`, then `PartitionIsZombie {m_hrStatus}` to
every attached channel; fails when a channel could not be told (the manager then keeps the notification pending).

### Rendering status

`m_renderingStatus` (+0x1E4): 0 rendering, 1 not rendering (an invalid display set or a device failure; the initial value), 2 occluded.

**0x7FF4E0B1B40 `RenderingStatusFromHr(hr)`**: `MILERR_DISPLAYSTATEINVALID` / `MILERR_NO_HARDWARE_DEVICE` → 1; S_OK → 3; `DXGI_STATUS_OCCLUDED`
→ 2; anything else → 1.

**0x7FF4E0B1EB0 `ProcessRenderingStatus(request)`**: request 0 or 1 → status 1 (MMCSS joined again when coming from 2, line 2714);
request 2 → status 2, a composition pass is scheduled, MMCSS left when coming from 0; request 3 → status 0 (MMCSS joined unless coming from
2, 2691; from status 1 the device bitmaps and flip-model surfaces are recreated, layer 10, lines 2699 / 2700). A change requests a
scheduler reset when the new status is 1 and sends `RenderStatusChange {old, new}` to the notification channels; status 2 with round trips
waiting also requests a reset.

**0x7FF4E0E35A4 `NotifyHelper(message)`**: posts to every notification channel (2795); returns the first failure.
**0x7FF4E0F7D80 `NotifyTierChange()`**: `TierChange` with the factory's `QueryCurrentGraphicsAccelerationCaps(true, &tier, caps)`.
**0x7FF4E147730 `NotifyRenderStatus(hr)`**: `RenderStatus {hr}` (1048).

### Batch processing

**0x7FF4E0DAA3C `ProcessPartitionCommand(CMilCommandBatch *, bool process)`**: the batch's *kind* is the DWORD at batch
`+0x40` (`*((DWORD*)batch + 16)`), minus 1:
- kind 1: `ProcessCommandBatch(batch)` if `process`, else free (`FreeBatch`); the batch is destroyed in both cases.
- kind 2: `AttachChannel(batch+0x80 id, batch+0x48 channel)`.
- kind 3: `DetachChannel(batch+0x80 id)`.
- kind 4 / 5: `CPartitionManager::Register/UnRegisterPartitionForSurfaceNotification(g_pPartitionManager, partition)`
  and set/clear `this+0x268`.

**0x7FF4E0DAA88 `ProcessCommandBatch(CMilCommandBatch *)`**: sets the channel's handle table's composition (`table+0x30`),
links the batch's current block and walks the items; `dwmcore.md` §5 has the framing, the order of the checks, the gates,
the error handling and the opcode table. The re-implementation is table-driven: `c_rgDispatch` in `src/CComposition.cpp`
(one `MilDispatchEntry` per opcode: size, secondary handle, gate, handle type and the five lines, read from the original's
switch) and `CallHandler`. Tests reach the table through `GetDispatchTable` and observe batches with the test-only hook
`s_pfnBatchObserver` (not in the original).

### Channel-scoped handlers (called from the dispatcher; signature `(IMilServerChannel *, CMilSlaveHandleTable *, cmd *)`)

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0DB944 | `Channel_DeleteResource` | Type fix-up (see notes op 0x0B), `GetResource(h, type)`; `CRenderTargetManager::RemoveRenderTarget(this[22], rt)` for types 24/35 (also `SetDesktopTarget(0)` for 25); `CWindowRenderTarget::Detach` for type 27; then `ReleaseResource(table, h, res, false)`. Errors 1529, 1566, 1572. |
| 0x7FF4E0DBA34 | `ReleaseResource(table, handle, res, bool detach)` | If `detach`: `CWindowRenderTarget::Detach` (types 27/26) or `CWindowNode::Detach` (type 19), lines 3066/3080. Then if type 20: `CGlyphRunResource::Disable`. Then `CMilSlaveHandleTable::DeleteHandle`, line 3110. |
| 0x7FF4E0DC46C | `Channel_CreateResource` | Refused for type 20 (glyph run, created by `GlyphRun_Create`); else `CMilSlaveHandleTable::CreateEmptyResource(table, this, channel, cmd, &res)`, error 0x662. |
| 0x7FF4E0E1988 | `Channel_DuplicateHandle` | `GetAttachedChannel(this, cmd->targetChannel)` (fails with `E_INVALIDARG` `0x80070057`, line 1671), then `CMilSlaveHandleTable::DuplicateHandle(table, channel, h, dstChannel, flags)` (the destination channel is found from the command's channel id). |
| 0x7FF4E0FD584 | `Channel_RequestTier` | MIL_MESSAGE 4 (TierChange) to the requesting channel (`PostMessageToChannel`): `+0x08` the command's flag, `+0x0C` the tier and `+0x10` the 36-byte caps from `CMILFactory::QueryCurrentGraphicsAccelerationCaps(flag != 0, ...)`, `+0x34` / `+0x38` WinSAT `VideoMemoryBandwidth` / `VideoMemorySize` (`HKLM\Software\Microsoft\Windows NT\CurrentVersion\WinSAT`, 0 when absent); error 0x6E3. |
| 0x7FF4E0E4664 | `Partition_SetTuningScheme` | `if (scheme < 3) CPartitionManager::RequestTuningSchemeChange(...)` (the command field `+4`). Returns 0. |
| 0x7FF4E0FE5C8 | `Partition_RegisterForNotifications` | Non-zero `enable`: add the channel (AddRef'ed) to the notification list `this[69]` if absent, then `NotifyHelper` with MIL_MESSAGE 5 `(old=this[121], new=this[121])`. Zero: remove it (Release). Errors 0x4C3, 176, 187. |
| 0x7FF4E0E6928 | `Transport_RoundTripRequest` | Appends `{ id = cmd.id, 1 }` (16 bytes) to the round-trip array `this+0x248`; grows via `DynArrayImpl<0>::AddMultipleAndSet`; error 0x59D. The `Template_qqx` ETW event `SCHEDULE_ROUNDTRIPREQUEST_STATE` is emitted when enabled. |
| 0x7FF4E10BFB4 | `Transport_SyncFlush` | Appends the channel (AddRef'ed) to `this+0x208` (flush list), grows with `AddMultipleAndSet`. Returns 0. Error 0x571. |
| 0x7FF4E11C220 | `Transport_AsyncFlush` | `CPresentHistory::AddAsyncFlushResponse(this+0xF8, channel, cmd+4 flush id, cmd+8)`: an `AsyncFlushResponse` answered with MIL_MESSAGE 13 `{ +8 id, +0xC hr }` (`AsyncFlushCompletion`) once the DX updates it waits for are presented (`CPresentHistory.md`). |
| 0x7FF4E147790 | `Transport_DestroyResourcesOnChannel` | `CleanupOnShutdown(this, false)`. Returns 0. |
| 0x7FF4E101F40 | `Partition_SetMemoryPriority` | `this+0x200 = (cmd.value != 0)`. Returns 0. |
| (ours) | `Composition_SetBackdropGlass` | PORT10, OpenDWM's `0x4F79` (udwm's `CDesktopManager::UpdateBackdropGlass`, `../../docs/accent-plan.md` §9): allocates `m_pBackdropGlass` once (line 44604) and keeps the command. |
| (ours) | `Partition_ForceRender` | PORT10, OpenDWM's `0x4F50` (dwmredir's `RenderDesktopForDDA`, 10240's #143): `GetDesktopTargetNoAddRef()->m_fNeedsFullRender = true` when there is a desktop target, the flag the DComp decoder's `PARTITION_FORCERENDER` sets. Returns `S_OK`. |
| 0x7FF4E1109E0 | `Partition_SetCurrentMmTask` | Copies 144 bytes of the command (`DWM_MMTASK`) and calls `CMmcssTask::Set(this+0xD0, &task)`. Error 0x4FC. |
| 0x7FF4E147ED0 | `Partition_VariablePayload` | Allocates 4096 bytes (`WPF::HrAlloc`), fills with `0xFE`, sends it as MIL_MESSAGE type 16 to the channel (`channel->vtbl[0]`), frees. On failure sends a zero-length reply. Errors 3169, 3179. (Purpose: transport payload test; guess.) |
| 0x7FF4E0F3660 | `GlyphRun_Create` | If the handle already exists (`GetObjectType != 0`) it must be a glyph run (type 20), else `CreateEmptyResource(type 20)` first; then `CGlyphRunResource::ProcessCreate(run, table, cmd, data, len)`. Errors 2007, 2012, 2025, 2034. The creation reference leaks when `ProcessCreate` fails (`dwmcore.md` §16.20, fixed). |
| 0x7FF4E0F7D80 | `NotifyTierChange` | `CMILFactory::QueryCurrentGraphicsAccelerationCaps(true, ...)` on `this[18]` (the factory), then `NotifyHelper` with MIL_MESSAGE 4 (flag 0). |
| 0x7FF4E102358 | `HwndTarget_Create` | Object type 24 (HWND target) or 25 (desktop target): `CSlaveHWndRenderTarget::ProcessCreate`, `SetDesktopTarget` for 25, `CRenderTargetManager::AddRenderTarget(this[22], rt)`. Object type 26 / 27: `CWindowRenderTarget::ProcessCreate`. Else `0x88980403`. Errors 2083-2148. |
| 0x7FF4E10EA60 | `Target_CaptureBits` | Resolves the target (type 27 uses `GetDesktopTargetNoAddRef`, else type 24 handle), allocates an 80-byte `CaptureBitsResponse` from `WPF::g_pProcessHeap` (`+8` = alloc), queues it with `CPresentHistory::AddCaptureBitsResponse(this+0xF8, ...)`. Failure replies with `E_FAIL` (`0x80004005`, the `-2147467259` written into the reply). Errors 1829, 1841, 1843, 0x733. |
| 0x7FF4E1477B0 | `MetaBitmapRenderTarget_CaptureBits` | Target must be type 35; `ProcessUpdateParams(target, cmd+0x20)`; adds a render parameter (type 3) to the off-screen target (`AddRndrParam`, flag bit `cmd+0x18 & 1` selects the value); allocates a 56-byte `CaptureMetaRTBitsResponse`, `AdjustCaptureRef(response, 0)`, `CPresentHistory::QueuePostPresentResponse(this+0xF8, response)`. On error replies `MIL_MESSAGE 17` with the HRESULT. ETW `METABITMAPRENDERTARGET_CAPTUREBITS_Start` when enabled. Errors 1894-1927, 0x7A4. |
| 0x7FF4E147A80 | `MetaBitmapRenderTarget_Create` | Looks up type 35, `CSlaveOffScreenRenderTarget::ProcessCreate`, `CRenderTargetManager::AddRenderTarget(this[22], rt)`. Errors 2186-2195. |
| 0x7FF4E147B20 | `Sprite_NotifyDirty` | `CWindowManager::FindHostedWindowManager(this[24], &wm)`; then `wm->DirtySprite(this, table, cmd.x, cmd.y)`. Returns 0 (no error) when no hosted manager. Error 0x8B8. |

### Internal helpers

**0x7FF4E0E35A4 `NotifyHelper(MIL_MESSAGE *)`**: calls `vtbl[0](sink, msg)` on each registered notification sink (`this[69]`,
count `this[144]`); the first failure is returned, every failure is traced (`DoStackCapture(hr, 0xAEB)`).
**0x7FF4E0FF760 `AttachChannel(id, channel)`**: `id < 0x10000`; grows the channel table (`this[52]`, `AddMultiple`
of `id - count + 1` zeroed slots, line 0xE0) if needed; refuses an occupied slot with `0x80070057`... (`-2147024809`
= `E_INVALIDARG`, line 2283); stores the channel (AddRef'ed at `+8`). Error 2296.
**0x7FF4E1187A4 `DetachChannel(id)`**: `GetAttachedChannel`; removes the channel from the notification list
(`this[69]`) if present (releasing that list's reference), releases it twice (the lookup AddRef and the attach reference),
clears the slot and removes the trailing NULL slots, then `ShrinkToSize`. Errors 2328, 2362, 0x17D.
**0x7FF4E1195D0 `ReleaseNotificationChannels()`**: releases every notification sink, count = 0, `ShrinkToSize`.
**0x7FF4E0E1734 `GetAttachedChannel(id, IMilServerChannel **)`**: returns the AddRef'ed channel for `id`, or
`E_INVALIDARG`-class `-2147024809` (`0x80070057`) with trace line 0x961 when the slot is empty or out of range.
**0x7FF4E0DB550 `GetDesktopTargetNoAddRef()`**: `this[24]` (`+0xC0`, hosting `CWindowManager`) then `[+0xA0]` (desktop
target), falling back to `this[25]` (`+0xC8`) if that is NULL. Returns a raw pointer.
**0x7FF4E0FE7F4 `SetDesktopTarget(CSlaveHWndRenderTarget *)`**: `CWindowManager::SetDesktopTarget(this[24], rt)`.

### Initialization and teardown

**0x7FF4E101400 `CComposition(MilMarshalType::Enum, IMilRedirectedGDISurfaceManager *, CWindowManager *, CWindowManager *)`**
(ctor): `CMILRefCountBase` init; vptrs (primary, Partition at `+0x10`, IMilBatchDevice at `+0x30`); RTL generic table at
`+0x38`; LIST head `+0x80`; constructs `CMilScheduleManager` (`+0x98`), `CMmcssTask` (`+0xD0`), `CPresentHistory`
(`+0xF8`); stores marshal type at `+0x198`; DynArrays at `+0x1A0`, `+0x208`, `+0x228`, `+0x248`, `+0x270`; four
`CWatermarkStack<CBaseMatrix,8,2,8>` at `+0x290`; `+0x1E0 = 1`, `+0x1E4 = 1`; stores the three interface pointers (`+0xB8`,
`+0xC0`, `+0xC8`, each AddRef'ed); `QueryPerformanceFrequency(+0x1C8)`; `AddRef` on itself.
**0x7FF4E101220 `Initialize()`**: `CMILFactory::Create`, `CRenderTargetManager::Create(this, this+0xB0)` (errors 145, 151);
sets `this[31] = this` (the present history's back-pointer, `+0xF8`) and `this[18] = factory` (`+0x90`).
**0x7FF4E119A40 `~CComposition()`**: resets vptrs to primary; releases channels in `this[52]` (`IUnknown::Release` at +8 of
each); `ReleaseNotificationChannels`; releases `+0xB8`, `+0xC0`, `+0xC8`, `this[18]`, `this[22]`; `CSurfaceManager::CleanupUnclaimedTokens(g_SfmSurfaceManager)`; destroys the watermark stacks and DynArrays; `~CPresentHistory`, `~CMmcssTask`, `~CMilScheduleManager`; then pops the animate list.
**0x7FF4E147E28 `CleanupOnShutdown(bool detachDesktop)`** (primary): `[vtbl+0x30]` on the primary (open question 6); `CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources()`; `ReleaseNotificationChannels`; `CRenderTargetManager::ReleaseTargets(this[22])`; if `detachDesktop`, `SetDesktopTarget(0)`; for each attached channel call `channel->vtbl+0x10` (`GetTable`) and `CMilSlaveHandleTable::ReleaseHandleTableEntries(table, this)`.
**0x7FF4E147CB8 `NotifyPartitionIsZombie()`** (partition `this`): `CleanupOnShutdown(primary, true)`; primary vtable slot `+0x40` with `1`; then for each channel in `this[50]` (count `this[106]`) sends a `MIL_MESSAGE` type 6 (`{ 6 }`) and counts failures; returns `-2003303418` (`0x88980406`) if any remained. Error 0xA65 / 0xA4A.
**0x7FF4E147730 `NotifyRenderStatus(int status)`**: `MIL_MESSAGE` type 14 `{ status }` through `NotifyHelper` (line 0x418).
**0x7FF4E147BA0 / 0x7FF4E147C28 `RegisterAnimateResource` / `UnregisterAnimateResource(CFlipChain *)`**: add/remove the flip chain in `this+0x270` (count `this+0x288`); unregister errors with `E_INVALIDARG` (line 0x9DE); grow errors 0x9C6.
**0x7FF4E0C67F4 `GetTotalSysmemAvailable`**: cached `NtQuerySystemInformation(SystemBasicInformation)` product, see field table.

### OpenDWM's animations (`../../docs/dcomp-plan.md` D3; `CMilAnimationDuce.md`)
- `GetFrameTime`, `SetFrameTime`: `m_qpcFrameTime` (10240's +472, set in `CCrossThreadComposition::OnBeginComposition`
  0x1800219F0 from the frame record's display time).
- `RegisterAnimation`, `UnregisterAnimation` (10240's `RegisterAnimateResource` 0x18004BE80, `UnregisterAnimateResource`
  0x18004BD78; trace lines 40301, 40302).
- `UpdateAnimations`: each base animation's `UpdateAnimateValues` (`CMilBaseAnimationDuce.md`: an animation, or a
  scalar that sets its value once), last registered first, as 10240's `PreRender` (0x1800212F0); every index is checked
  against the count again, since an animation may leave the list meanwhile.
  `UpdateAnimateResources` calls it after the flip chains; `AreAnimateUpdatesRequired` also asks each animation's
  `IsAnimate` (10240's 0x18000D6D0).
- `GetExpressionManager`: `m_expressionManager` (D7e2-D7e4). `UpdateAnimateResources` runs its pass (`Update`) after
  `UpdateAnimations`, as 10240's `PreRender` does; `AreAnimateUpdatesRequired` is also true while a keyframe animation
  plays (`IsPlaying`, 10240's `CExpressionManager` +0x60).
- The dispatcher sends `NOTIFICATIONRESOURCE_SETCALLBACKID` (0x4F57) to the visual (`CMilVisual::ProcessSetCallbackId`)
  or the base expression (`CMilBaseExpressionDuce::ProcessSetCallbackId`) the handle names, with the command's channel.

### OpenDWM's redraw regions (`../../docs/dcomp-plan.md` D7b; `CDrawingContext.md`)
- `CurrentRedrawRegionColor` (10240: 0x1800E2FE8): the colour the redraw regions of the frame being drawn take, D2D's
  blue, yellow, green and purple at alpha 0.4 (sRGB, not premultiplied), in turn: when the frame time
  (`m_qpcFrameTime`) is not the one `m_qpcRedrawRegionFrame` holds, it is stored and `m_iRedrawRegionColor` moves to the
  next. (10240 keys it by its frame counter at +352 and keeps the four colours at +1072.)

### Other
**0x7FF4E0B1B70 `GetSfmSurfaceManager()`**: returns the global `g_SfmSurfaceManager` (singleton, `CSurfaceManager`), it is not per-composition.
**0x7FF4E0C1644 `AreAnimateUpdatesRequired()`**: calls the animate resources' vtable `+0x88` (slot 17) with a `bool *`
until one sets it, up to `this[162]` entries; returns that bool.

## Constants
- `RENDERING_STATUS` values 0..3 (`src` names them `RenderingStatus0..3`; the meanings above are guesses): 1 is the initial
  status and what `RenderingStatusFromHr` gives for an invalid display state or no device, 2 for an occluded output, 3 for
  `S_OK`; `ProcessRenderingStatus(3)` sets 0.
- `DisplayStateComparison`: 1 = forced new state, 2 = state changed while rendering.
- HRESULTs: `0x087A0001` DXGI_STATUS_OCCLUDED; `0x88980006` and `0x8898008D` (display state changed / invalid, treated as
  "re-query"); `0x88980403`, `0x88980418`, `0x88980003`; `0x80070057`, `0x80004005`, `0x8007000E`, `0x80070216`.
- Registry: `HKLM\Software\Microsoft\Windows NT\CurrentVersion\WinSAT` values `VideoMemoryBandwidth` and
  `VideoMemorySize` (DWORD, read by `Channel_RequestTier`).
- ETW events: `EVTDESC_MILEVENT_MEDIA_UCE_PROCESSQUEUEEVENT`, `..._CHECKDEVICESTATE_Start/Stop`, `..._PRESENTEVENT_Start/Stop`,
  `EVTDESC_SCHEDULE_ROUNDTRIPREQUEST_STATE`, `EVTDESC_ETWGUID_METABITMAPRENDERTARGET_CAPTUREBITS_Start`.
- Globals: `g_DisplayManager` (`CDisplayManager`), `g_pPartitionManager`, `g_SfmSurfaceManager`, `WPF::g_pProcessHeap`,
  `dword_7FF4E17F9D8` (instrumentation id for `MilInstrumentationCheckHR`).

## Relationships
- **Uses:** `CRenderTargetManager` (`+0xB0`), `CPresentHistory` (`+0xF8`), `CMmcssTask` (`+0xD0`), `CMilScheduleManager`
  (`+0x98`), `CMilSlaveHandleTable` (per channel), `CWindowManager` (`+0xC0`, `+0xC8`, `Sprite_NotifyDirty`,
  `SetDesktopTarget`), `CWindowNode` / `CMilVisual` / `CFlipChain` / `CMilSlaveBitmap` / `CGlyphRunResource` /
  `CSlaveOffScreenRenderTarget` / `CSlaveHWndRenderTarget` / `CWindowRenderTarget` (via `ProcessX`), `CSurfaceManager`
  (`g_SfmSurfaceManager`), `CDisplayManager` (`g_DisplayManager`), `CPartitionManager`, `CD3DDeviceTable`, `CMILFactory`,
  `WPF::g_pProcessHeap`, `DynArrayImpl<n>`, `CGenericTableMap`, `CWatermarkStack`, `CaptureBitsResponse`,
  `CaptureMetaRTBitsResponse`, `AsyncFlushResponse`, `ResponseItem`, `DoStackCapture`, `MilUnexpectedError`.
- **Used by:** `CPartitionManager` / `CPartitionThread` (drive `Partition` vtable), `CCrossThreadComposition` and
  `CSameThreadComposition` (derive from it), `CMilTsTransport` / `CMilChannel` via `IMilServerChannel` (batch delivery).

## Open questions
1. RESOLVED (second pass, slot names in layer 5): `CComposition` is abstract. The primary vtable slots `+0x18..+0x40` that `vtables.txt` lists as
   `_purecall_0` (`0x7FF4E176200`) are implemented by the derived classes (`CCrossThreadComposition`: `OnBeginComposition`,
   `OnEndComposition`, `OnShutdownComposition`, `OnZombieComposition`, see that doc; `CSameThreadComposition` inherits the
   base behaviour). The object's first vptr is the derived class's table, not `0x7FF4E176200`. Map the exact slot numbers in the
   derived vtables (`vtables.txt`). Addresses: `ProcessComposition` asm `0x7FF4E0B153A` (`call [rax+20h]`), `0x7FF4E0B1554` (`+40h`);
   `ProcessRenderingStatus` `0x7FF4E0B1EB0` case 2.
2. RESOLVED (layer 6): `ProcessComposition` and the other primary methods take the primary `this`.
3. RESOLVED (layer 5): there is no stop-batch code; a positive handler result is overwritten by the next
   `GetNextItemSafe` (`dwmcore.md` §5).
4. RESOLVED (layer 6): status 0 comes from request 3, which `RenderingStatusFromHr` returns for a successful device check (see
   Rendering status).
5. RESOLVED (layer 5): 0x310; the same-thread composition is 784 bytes, the cross-thread one 0x360.
6. RESOLVED (layer 5): `sub_7FF4E0B113C(code, value)` appends `code | (value & 0x0FFFFFFF)` to the 1024-entry ring
   `g_PartitionManagerLog` (`g_PartitionManagerLogIndex`), a debugging log of the scheduler (implemented in layer 6, `Partition.md`).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`Target_CaptureBits` and `MetaBitmapRenderTarget_CaptureBits` are implemented. Handle type 0x1B on a capture means "the desktop target".
The four watermark stacks at +0x290 are `CWatermarkStack<MilVisualRenderParameter *, 8, 2, 4>`, indexed by render parameter type
(`GetRenderParameterStack`), not matrices. The MAGN and capture commands are now defined in `milcore.h`.

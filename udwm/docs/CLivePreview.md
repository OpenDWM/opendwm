# CLivePreview

**Base:** `CVisual` · **Implements:** none (overrides `CVisual`'s `Initialize`, `ValidateVisual`, `ValidateVisualPostSubgraph`, `OnGlobalTimeUpdated`, `~`) · **Size:** 0x1A0 bytes (416), allocated in `CDesktopManager` (`CDesktopManager.c` line 1733, ctor at line 1736). Stored at `CDesktopManager+0x2C8` (`s_pDesktopManagerInstance[89]`)
**Source:** `../shared/dll/udwm/export/classes/CLivePreview.c` (34 functions decompiled, plus `OnNotifyRoundTripReply` with no decompilation)

## Purpose
Aero Peek ("live preview"): hovering a taskbar thumbnail or pressing Win+Space fades every other window to glass and shows the hovered window (and its owned windows) at full opacity over the desktop. `CLivePreview` owns the visual tree that does this. It has three per-window arrays and one per-monitor array, a fade timeline, and two resources that carry the cross-fade opacity to the composition engine. It is a child of the desktop visual tree: while active it is inserted just below the target window's top-level visual.

The object is created once per desktop by `CDesktopManager`. Its public entry points are `Activate` (enter/leave peek), `OnWindowShowHide` (a window appeared or disappeared), `OnAlphaChange`, `OnWindowTitleChange`, and `_IsInLivePreview` (used by `CWindowArrangementTransition::ShouldShowTransition`).

## Field layout
Offsets are bytes. CVisual base is at +0x00..+0xDF (not documented here). Fields below use the offsets as written in the pseudocode (`this + N` with 8-byte or 4-byte stride).

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | | `CLivePreview::vftable` @ 0x7FF72FE2C80 |
| +0x0E0 | BYTE | m_bActive | 1 between an enter (`Activate(true)`) and an exit that completes (`_FadeInToNormal` success). Tested by `Activate`, `OnWindowShowHide`, `ShouldShowTransition` |
| +0x0E4 | DWORD | m_activateFlags | `a6` of `Activate` (stored on enter) |
| +0x0E8 | DynArray | m_arrA | 40-byte entries (struct A below). Count at +0x100 |
| +0x100 | DWORD | m_countA | |
| +0x108 | DynArray | m_arrB | 48-byte entries (struct B below). Count at +0x120 |
| +0x120 | DWORD | m_countB | |
| +0x128 | DynArray | m_arrC | 136-byte entries (`LivePreviewResource`, struct C below). Count at +0x140 |
| +0x140 | DWORD | m_countC | |
| +0x148 | CLivePreviewTimeline* | m_pTimeline | 80-byte fade timeline (`CLivePreviewTimeline.md`) |
| +0x150 | CResource* | m_pOpacityA | Type 0x1C resource. Receives `opacity` every frame |
| +0x158 | CResource* | m_pOpacityB | Type 0x1C resource. Receives `1 - opacity` every frame |
| +0x160 | CResource* | m_pEnvironmentBrush | environment-map image brush that fills the glass regions (created in the per-monitor setup) |
| +0x168 | CResource* | m_pEnvironmentViewport | viewport of that brush (the virtual screen); released in the dtor |
| +0x170 | CVisual* | m_pCloneContainerA | Child container for clone-A visuals. Also target of region/ instructions |
| +0x178 | CVisual* | m_pCloneContainerB | Child container for clone-B visuals; gets `ClearInstructions` and the per-monitor instructions |
| +0x180 | CTopLevelWindow* | m_pTargetTopLevel | Top-level of the window being peeked. Used as the sibling for inserts |
| +0x188 | DWORD | m_frameCounter | Frames since last quiescent point (used for first-frame reporting) |
| +0x18C | DWORD | m_windowCount | Live-preview windows counted (cap 30 = 0x1E) |
| +0x190 | DWORD | m_cloneCount | Clone-A count (cap 10). Once reached, further windows set flag 0x2 instead |
| +0x194 | DWORD | m_stopRoundTripId | Round-trip id for `UdwmLivePreviewAnimation_Stop` (init -1) |
| +0x198 | DWORD | m_firstFrameRoundTripId | Round-trip id for `PerfTrack_..._FirstFrameFinished` (init -1) |
| +0x19C | DWORD | m_state | 3 = fading to glass, 4 = fading back to normal (see State machine) |
| +0x1A0 | | | end (416 bytes) |

### Per-window array A (`m_arrA`, entry 0x28 bytes)
| Offset | Type | Notes |
|--------|------|-------|
| +0x00 | CWindowData* | The window. Searched by `_IsInLivePreview` and `_SetupOwneePreview` |
| +0x08 | CVisual* | Clone-A visual (owned: released in `_ClearAnimatedVisuals`) |
| +0x10 | CVisual* | Clone-B visual (owned) |
| +0x18 | BYTE | `IsTrulyMaximized` at insertion time |
| +0x20 | HMONITOR | Monitor the window is on (`MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)`) |

New entries are inserted at index 0 (front), so iteration "last to first" is oldest first.

### Live-preview visual array B (`m_arrB`, entry 0x30 bytes)
| Offset | Type | Notes |
|--------|------|-------|
| +0x00 | CTopLevelWindow* | Live-preview visual inserted into the desktop container (non-owning raw pointer, from `CTopLevelWindow::GetLivePreviewVisual` out-param 1). Used as `CTopLevelWindow` by `StopLivePreviewAnimation`, `UpdateTitle`, `UpdateOpacity` |
| +0x08 | CWindowData* | Window (`CWindowData`, `wd`) |
| +0x10 | CWindowIconic* | Owned ref (`GetLivePreviewVisual` out-param 2), released in `_ClearAnimationOpaqueVisuals` and on removal |
| +0x18 | HWND | `wd->hwnd` (`wd+0x28`) |
| +0x20 | HWND | Target hwnd passed to `_SetupWindowPreview` (the window or its MDI owner) |
| +0x28 | DWORD | Per-entry animation state: 0 = normal, 1 = fading to glass (see `_StartAnimateOpaqueVisuals`) |

### Per-monitor resources array C (`m_arrC`, entry 0x88 = `LivePreviewResource`)
| Offset | Type | Notes |
|--------|------|-------|
| +0x00 | RECT | Union of window rects for group A (non-excluded windows; `rcA`) |
| +0x10 | CResource* | Rounded-rect geometry for A (`ResourceHelper::CreateRectangleGeometry`) |
| +0x18 | CResource* | Type 0x25 resource (rect-geometry source) for A |
| +0x20 | CResource* | `CCachedVisualImageBrushResource` (type 52) for A |
| +0x28 | RECT | Union of window rects for group B (`rcB`) |
| +0x38 | CResource* | Rounded-rect geometry for B |
| +0x40 | CResource* | Type 0x25 resource for B |
| +0x48 | CResource* | `CCachedVisualImageBrushResource` for B |
| +0x50 | RECT | Accumulated "clip" rect `rcC` (grown by helper; not sent) |
| +0x60 | HRGN | Accumulated region (rounded corners of visible windows, combined with RGN_OR) |
| +0x68 | CResource* | Geometry from `+0x60` via `CreateGeometryFromHRGN` (B path only) |
| +0x70 | RECT | Monitor rect (read by the helper as the clip rect; not written in visible pseudocode, see Open questions) |
| +0x80 | BYTE | `hasA` = `rcA` not empty |
| +0x81 | BYTE | `hasB` = `rcB` not empty |

Element size 0x88 (136).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FC04E4 | `CLivePreview::`scalar deleting destructor'` |
| 1 | +0x08 | 0x7FF72FB8A10 | `CLivePreview::Initialize(MIL_CHANNEL*)` |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` |
| 3 | +0x18 | 0x7FF72FC0DDC | `CLivePreview::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FD0DF4 | `CLivePreview::ValidateVisualPostSubgraph` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` |
| 12 | +0x60 | 0x7FF72FC0BE8 | `CLivePreview::OnGlobalTimeUpdated` (sets dirty 0x2000) |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |

Other slots are `CVisual` defaults (see the vtable dump for the complete list).

## Methods

### Constructor and destructor
`CLivePreview::CLivePreview()` (0x7FF72FB66C4): `CVisual::CVisual(this)`; vptr; three `DynArrayImpl<0>` at +0xE8, +0x108, +0x128 (empty); `m_stopRoundTripId = -1` (+0x194), `m_firstFrameRoundTripId = -1` (+0x198).

`CLivePreview::~CLivePreview()` (0x7FF72FC0524): vptr; `_ClearAnimationOpaqueVisuals`; release +0x160, +0x168, +0x150, +0x158, +0x170, +0x178, +0x148 (each if non-null, not nulled); `_ReleasePerMonitorResources`; destroy arrays C, B, A; `CVisual::~CVisual`.

### `HRESULT CLivePreview::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FB8A10 (virtual slot +0x08)
1. `CVisual::Initialize(this, ch)`; error `117`.
2. `m_pTimeline = HeapAlloc(80)`; `CLivePreviewTimeline::CLivePreviewTimeline(obj)`; if null → E_OUTOFMEMORY, error `0x78`.
3. `_EnsureResources()`; error `122`.
4. `CVisual::DisableZBuffer(this)`.

### `HRESULT CLivePreview::_EnsureResources()` — 0x7FF72FB6754
`CResource::Create(0x1C, device, &m_pOpacityA)` (device = `*(this+0x10)+0x10` channel), `CResource::Create(0x1C, ..., &m_pOpacityB)`, `CVisual::Create(ch, &m_pCloneContainerA)`, `CVisual::Create(ch, &m_pCloneContainerB)`. Errors `0x4AD`, `0x4AE`, `0x4B0`, `0x4B1`.

### `HRESULT CLivePreview::Activate(bool enter, HWND hwndA, HWND hwndB, bool a5, DWORD a6)` — 0x7FF72FB6220
Enter (`enter` true):
1. `wd = FindWindowDataByHwnd(hwndA)` (or tab data). If found and `wd+0x1D4 & 2`, treat as not peekable (`enter = false`).
2. If still entering and `wd` exists and is minimised (`wd+0x64` style has `WS_MINIMIZE` `0x20000000`), and not an MDI child, and not `wd+0x130`: call `GetWindowPlacement` (failure: error `663`). If `!(wndpl.flags & WPF_RESTORETOMAXIMIZED)`: compare the restored size (`rcNormalPosition`) with the window's non-client frame (`AdjustWindowRectEx(style, exstyle)`); if the restored size is not larger than the frame in either dimension, do not peek.
3. If not entering (or cancelled in step 2):
   - If `m_bActive == 0` return S_OK.
   - If `m_countA != 0`: ETW `UdwmLivePreviewAnimation_Start` (if enabled), `NotifyWinEvent(0x22 /*peek end, private event*/, desktop+0x348 hwnd, 0, 0)`.
   - `EnableLivePreviewInputHooks(0, 0)` (error `725`).
   - `_FadeInToNormal()` (error `727`); on success `m_bActive = 0` and return.
   - Error path: loop `_ClearAnimationOpaqueVisuals()` until success, then `_ClearAnimatedVisuals()`.
4. Entering:
   - If `wd+0x1D0 & 4` return S_OK (the window is excluded).
   - `target = FindWindowDataByHwnd(hwndB)`; if found `m_pTargetTopLevel = target->+0x120`.
   - If `m_bActive` already: skip to step 5.
   - If `m_countA != 0` or `_CollectWindows()` succeeds: `EnableLivePreviewInputHooks(1, !a5)` (error `695`); `m_activateFlags = a6`; `m_bActive = 1`; `_FadeOutToGlass(wd)` (error `700`); if `m_countA`: ETW `UdwmLivePreviewAnimation_Start` and `NotifyWinEvent(0x21 /*peek start, private event*/, ...)`.
   - Step 5: `_AnimateOpaqueVisuals(true, wd)` (error `710`).
   - `_CollectWindows` failure: error `692`.
   - Failure at any step: same cleanup as step 3.

### `void CLivePreview::OnWindowTitleChange(CWindowData *wd)` — 0x7FF72FA6478
Finds the B entry whose `+0x08 == wd` and calls `CTopLevelWindow::UpdateTitle(entry+0, wd->title)` (`wd+0x10`).

### `HRESULT CLivePreview::OnWindowShowHide(CWindowData *wd, bool *pShown, bool hidden)` — 0x7FF72FA2718
Called when a window is shown (`hidden` false) or hidden (`hidden` true). Output `*pShown` = whether the window is now in the live preview list.
1. If both arrays are empty: return S_OK (`*pShown` untouched).
2. Hide path (`hidden` true, or the window is not eligible):
   - Remove from array B: find entry `+0x08 == wd`, `StopLivePreviewAnimation(entry+0)`, `RemoveChild(desk+0x60, entry+0)`, release `entry+0x10`, memmove the rest down, `m_countB--`.
   - Remove from array A: find entry `+0x00 == wd`, `RemoveChild(+0x170, entry+8)` and `RemoveChild(+0x178, entry+0x10)`, release both, `StopLivePreviewAnimation(wd+0x120)`, memmove, `m_countA--`.
   - Trace ids on failure: 1458, 1461, 1473, 1479, 1488 (decimal, as assigned in the pseudocode).
3. Show path (not hidden, eligible; `m_bActive` and not already in the list, not `SysShadow` class):
   - `RenderRecursive(wd+0x120)` (error `1514`).
   - `mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)`; `trulyMax = _IsTrulyMaximized(wd)`.
   - If `trulyMax`: for each A entry on the same monitor that is also truly maximised, remove its clone visuals (as above) and set `wd'+0x1D3 |= 3` for those windows.
   - Insert a new A entry at index 0: `{wd, 0, 0, trulyMax, mon}` (`DynArrayImpl::AddMultiple` and shift).
   - `*pShown = true`.
   - If `m_windowCount < 30`:
     - `wd+0x1D3` bit 0 = `(wd+0x100 != 0)`;
     - bit 1: if `m_cloneCount >= 10` set it, else increment `m_cloneCount`;
     - if either bit is clear: if bit 1 clear, `clone A = CloneVisualTreeForLivePreview(top, 0, 1)`, `RenderRecursive`, `InsertChildBefore(+0x170, clone, NULL)`, store in entry+8; if bit 0 clear, `clone B = CloneVisualTreeForLivePreview(top, 1, 0)`, `RenderRecursive`, `InsertChildBefore(+0x178, clone, NULL)`, store in entry+0x10; `m_windowCount++`.
     - `_UpdateResources()` (error `1606`).
   - Else (`m_windowCount >= 30`): `wd+0x1D3 |= 3`.
4. `*pShown` written back.

Note the bit names: `wd+0x1D3` bit 0 = "no clone B" (also set by `_CollectWindows` for captionless windows) and bit 1 = "no clone A / over the limit". This is an inference from the uses; see Open questions.

### `HRESULT CLivePreview::OnAlphaChange(CWindowData *wd, BYTE alpha)` — 0x7FF72FBC5D4
`opacity = alpha / 255.0`. For the matching B entry, `CVisual::SetOpacity(entry+0, opacity)`. For the matching A entry, `CVisual::SetOpacity(entry+0x08, opacity)`.

### `BOOL CLivePreview::_IsEligibleForLivePreview(CWindowData *wd)` — 0x7FF72FC0B50
Returns 1 only when all hold:
1. `(signed char)(wd+0x1D2) >= 0` (bit 7 of byte +0x1D2 clear: not hidden/ destroyed).
2. `wd+0x120` (top-level) is non-null.
3. `wd+0x1D0` has bit 0x01 set and bit 0x04 clear.
4. `wd+0x64` (style) does not have `WS_MINIMIZE` (0x20000000).
5. `wd+0x28` (hwnd) is non-null and not the desktop window, not `desk+0x348`, not `desk+0x340`.
6. `CTopLevelWindow::GetLivePreviewWindowRect(top, &rc1, 1)` intersects the desktop bounds (`desk+0x280`, 16 bytes) and has positive width and height.

### `HRESULT CLivePreview::_HideExistingVisuals(bool glass)` — 0x7FF72FC0B94
For each A entry: `CTopLevelWindow::StartLivePreviewAnimation(entry->wd->top, mode)` with `mode = 2 - (glass ? 1 : 0)`, so `glass == true` gives mode 1, `false` gives mode 2. Stops on the first error (`0x2F1`).

### `HRESULT CLivePreview::OnGlobalTimeUpdated()` — 0x7FF72FC0BE8 (vslot +0x60)
`SetDirtyFlags(0x2000)` (the visual's dirty word at +0x50). Returns 0.

### `HRESULT CLivePreview::ValidateVisual()` — 0x7FF72FC0DDC (vslot +0x18)
`CVisual::ValidateVisual(this)` first (error `0x4FB`). Then, if dirty bit 0x2000 is set:
1. First-frame reporting: if `m_frameCounter == 0 && m_state == 3 && EtwEventEnabled(PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished) && !GetSystemMetrics(SM_REMOTECONTROL /*0x2001*/)`: `CDesktopManager::SendRoundTripRequest(desk, &m_firstFrameRoundTripId)`.
2. If `CLivePreviewTimeline::IsFinished(timeline)`:
   - If `m_countA != 0` and ETW `UdwmLivePreviewAnimation_Stop` enabled: `SendRoundTripRequest(desk, &m_stopRoundTripId)`.
   - If `m_state == 4`: teardown: `_ClearAnimatedVisuals()`, `_CleanupClonedVisualTree()` (error `0x512`), `_ClearAnimationOpaqueVisuals()` (error `0x513`), `_ReleasePerMonitorResources()`, `CVisual::ClearInstructions(this)` (error `0x51A`).
   - `CTopLevelWindow3D::SetHighSchedulerPriority(0)`; `m_frameCounter = 0`; `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`.
3. Else `m_frameCounter++`.
4. `opacity = CLivePreviewTimeline::GetCurrentOpacity(timeline)`.
5. Send to `m_pOpacityA` (+0x150): payload `{DWORD 18, DWORD 0, double opacity}` (16 bytes) via `CResource::Send` (error `0x52D`).
6. Send to `m_pOpacityB` (+0x158): same payload with `1.0 - opacity` (error `0x530`).
7. Clear dirty 0x2000.

### `void CLivePreview::_StartAnimateOpaqueVisuals(CWindowData *wd, bool snap)` — 0x7FF72FC1250
Let `hwnd = wd->hwnd`, `owner = MDI owner hwnd` (or -1).
For each B entry from last to first:
- If `snap` (the caller says the first window should appear without animating): `entry->top->UpdateOpacity()` (vslot +0x80; error `0x203`).
- Else if `entry+0x18 == hwnd || entry+0x18 == owner || entry+0x20 == hwnd || entry+0x20 == owner` (this is the target window or its owner/MDI relation):
  - if `entry+0x28 == 1` (was fading to glass): `StartLivePreviewAnimation(top, 4)` (fade back to normal; error `0x20F`) and set `entry+0x28 = 0`.
- Else if `entry+0x28 == 0`: `StartLivePreviewAnimation(top, 3)` (fade to glass; error `0x218`) and set `entry+0x28 = 1`.

### `HRESULT CLivePreview::_AnimateOpaqueVisuals(bool peek, CWindowData *wd)` — 0x7FF72FC148C
Core of "show this window": places the target's live-preview visual in the desktop tree.
1. `found = (wd->hwnd matches an existing B entry)`; `hadEntries = (m_countB != 0)`.
2. If `wd` is an MDI child (`wd+0x1D1 & 2`): `owner = GetMDIOwner(wd)`. If owner exists: if not `found`, `_SetupWindowPreview(owner, owner->hwnd, peek=1, state=hadEntries, a6 = m_pTargetTopLevel, a7 = 1)` (error `0x249`). Then `LivePreviewWindow = _FindLivePreviewWindow(owner->hwnd)` and `UpdateTitle(LivePreviewWindow, wd->title)`.
3. If `found`, go to step 5.
4. `sibling` = the MDI owner's live-preview visual if step 2 found one, else `m_pTargetTopLevel`; `_SetupWindowPreview(wd, wd->hwnd, peek=0, state=hadEntries, sibling, insertBefore = (no MDI owner visual found))` (error `0x257`).
5. `OnWindowTitleChange(wd)`; `snap = !found && !hadEntries`; `_StartAnimateOpaqueVisuals(wd, snap)` (error `0x25C`).

### `HRESULT CLivePreview::_SetupWindowPreview(CWindowData *wd, HWND hwnd, bool skipIfPresent, LivePreviewWindowState::Enum state, CTopLevelWindow *sibling, bool insertBefore)` — 0x7FF72FC15B4
1. If `skipIfPresent && _FindLivePreviewWindow(hwnd) != NULL`: return S_OK.
2. `CTopLevelWindow::GetLivePreviewVisual(wd, &vis, &owned)` (error `442`).
3. `desk+0x60` container: if `insertBefore`: `InsertChildBefore(desk60, vis, sibling)` (error `446`); else `InsertChildAfter(desk60, vis, sibling)` (error `450`).
4. Append B entry `{vis, wd, owned, wd->hwnd, hwnd, state}` (`AddMultipleAndSet`, or memcpy into free slot if capacity allows) (error `0x1CF`).
5. `_SetupOwneePreview(this, wd, hwnd, state)` (error `465`).
6. Release `owned` on failure; release `vis` (local ref) on all paths.

### `HRESULT CLivePreview::_SetupOwneePreview(CWindowData *wd, HWND hwnd, LivePreviewWindowState::Enum state)` — 0x7FF72FC1720
For each owned window in `wd+0x1B0` (array of pointers, count `wd+0x1C8`): if `(owned+0x1D2 >= 0)` and (`owned+0x1D0 & 1` or `owned+0x130 != 0`): `_SetupWindowPreview(owned, hwnd, skipIfPresent=1, state, sibling = m_pTargetTopLevel (this+0x180), insertBefore=1)`. Errors `0x1A1`.

### `void CLivePreview::_ClearAnimatedVisuals()` — 0x7FF72FC1BD0
For each A entry (last to first): release clone-A (+8) and clone-B (+0x10) (nulling them), `StopLivePreviewAnimation(entry.wd->top)`. Then `m_countA = 0`; `ShrinkToSize(A, 0x28)`.

### `HRESULT CLivePreview::_FadeInToNormal()` — 0x7FF72FC1C20
1. `m_state = 4`.
2. `CLivePreviewTimeline::RestartTimeline(timeline, 4, GetAnimationDuration(1))` (the kind argument and the duration are both not visible in the decompile; kind 4 is the only consistent value).
3. `UnregisterForGlobalTimeChangeNotification(this)`; `RegisterForGlobalTimeChangeNotification(this)` (re-subscribe so the first tick is immediate).
4. `_HideExistingVisuals(false)` (mode 2 for all A windows; error `0x48F`).
5. On success `CTopLevelWindow3D::SetHighSchedulerPriority(1)`.

### `HRESULT CLivePreview::_CleanupClonedVisualTree()` — 0x7FF72FC1C88
`RemoveAllChildren(m_pCloneContainerA)` (error `0x55C`); `RemoveAllChildren(m_pCloneContainerB)` (error `0x55D`); `ClearInstructions(m_pCloneContainerB)` (error `0x55E`). Note that container A's instructions are not cleared here.

### `BOOL CLivePreview::_CollectWindows()` — 0x7FF72FC2260
Rebuilds the whole list from the window list (`CDesktopManager+0x2A0` is a `CWindowList*`, its sentinel at +0x8; the windows are linked through `wd+0x08`).
1. `m_windowCount = 0`; `m_cloneCount = 0`.
2. For each window `i` that passes `_IsEligibleForLivePreview`:
   - clear `wd+0x1D3 & 3` (bits 0 and 1);
   - `trulyMax = _IsTrulyMaximized(i)`; `mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL)`;
   - if `m_windowCount >= 30`: set `wd+0x1D3 |= 3` and go to append.
   - If not `trulyMax`: if the window class is one of three special classes (`off_7FF72FE4560[0..2]`) set `|= 3`. Then if bit 0 is clear and (`wd+0x100 != 0` or `wd+0x68 & WS_EX_TOOLWINDOW` or `wd+0x64 & WS_CAPTION` != WS_CAPTION) set bit 0.
   - If `trulyMax`: if `mon` and some A entry on `mon` is truly maximised, `|= 3`; else `|= 3`.
   - If bit 1 or bit 0 is clear: `m_windowCount++`; if bit 1 clear: if `m_cloneCount >= 10` set bit 1; else `m_cloneCount++` and, if any already-listed A entry with bit 1 clear has a rect that contains this window's rect (`IntersectRect` and `EqualRect`), decrement `m_cloneCount` and set bit 1 (occluded).
   - Append `{i, 0, 0, trulyMax, mon}` at the end of A (or at index `count` via memcpy if capacity allows).
3. Return S_OK.

WS_CAPTION is `0xC00000`; WS_EX_TOOLWINDOW is `0x80`. The rect of a window used for occlusion is `wd+0x30` (RECT).

### `HRESULT CLivePreview::_FadeOutToGlass(CWindowData *target)` — 0x7FF72FC238C
Ordered steps:
1. `_HideExistingVisuals(true)` (mode 1 for all A windows; error `0x43F`).
2. If `m_pCloneContainerA` has no children (`*(DWORD*)(container+0x48) == 0`): `InsertChildBefore(desk+0x60, this, m_pTargetTopLevel)` (error `0x443`): the whole live-preview visual goes in just below the target.
3. For each A entry (oldest first; last index to 0):
   - If `(wd+0x1D3 & 2) == 0` and `wd.hwnd != target.hwnd`: `clone = CloneVisualTreeForLivePreview(wd->top, 0, 1)` (error `0x44E`); `AddChild(+0x170, clone, 1)` (error `0x44F`); store in entry+8.
   - If `(wd+0x1D3 & 1) == 0` and `!entry.trulyMax`: `clone = CloneVisualTreeForLivePreview(wd->top, 1, 0)` (error `0x458`); `AddChild(+0x178, clone, 1)` (error `0x459`); store in entry+0x10.
4. `_UpdateResources()` (error `0x45F`).
5. `_UpdateInstructions()` (error `0x460`).
6. `RenderRecursive(+0x178)` (error `0x462`), `RenderRecursive(+0x170)` (error `0x463`).
7. `SetHighSchedulerPriority(1)`; `m_state = 3`; `RestartTimeline(timeline, 3, GetAnimationDuration(0))`; re-subscribe to global time.

The two clone calls create the two images of a window: clone A, `CloneVisualTreeForLivePreview(false, true)`, is the whole window (frame, content, buttons) with a glass instruction on fresh colorization resources; clone B, `(true, false)`, is only the frame mesh drawn as a glass sheet (the unclipped highlight, the frame border and, when not maximized, the shadow; see `CTopLevelMesh2DVisual.md`). Note that the window whose hwnd equals the target does not get a clone A, and maximised windows do not get a clone B.

### `HRESULT CLivePreview::_UpdateInstructions()` — 0x7FF72FC24AC
1. `ClearInstructions(this)` (error `0x2FE`); `ClearInstructions(m_pCloneContainerB)` (error `0x2FF`).
2. For each C entry `i` (0..m_countC-1), with `e` the 136-byte element:
   - If `e.hasA` (+0x80): `inst = CDrawGeometryInstruction::Create(e.brushA (+0x20), e.geomA (+0x10))`; `AddInstruction(this, inst)` (error `0x30A`); release `inst`.
   - If `e.hasB` (+0x81): `inst = Create(e.brushB (+0x48), e.geomB (+0x38))`; `AddInstruction(this, inst)` (error `0x315`); release. Then `inst = Create(m_pEnvironmentBrush (+0x160), e.region (+0x68))`; `AddInstruction(m_pCloneContainerB, inst)` (error `0x31C`); release.

### `HRESULT CLivePreview::_UpdateResources()` — 0x7FF72FC2558
1. If `m_countC != 0`: for each C entry call `_UpdateResourcesForMonitor(e)` (trace id 1057); stop on error.
2. Else (no monitors enumerated yet): `CBitmapSource::CreateOrUpdateImageBrush(CTopLevelWindow::s_pbsEnvironmentMap, &m_pEnvironmentBrush, &m_pEnvironmentViewport, 0, 1)` (trace id 1034). Then `Send(+0x168, payload {DWORD 21, zeros, double x, double y, double cx, double cy} of desk+0x280, 0x28)` (trace id 1045).
3. `EnumDisplayMonitors(NULL, NULL, s_UpdateResourcesForMonitor, this)` (trace id 1051).

### `static BOOL CLivePreview::s_UpdateResourcesForMonitor(HMONITOR, HDC, RECT *monitorRect, LPARAM lp)` — 0x7FF72FC2690
Builds a temporary `LivePreviewResource` (0x88 zeroed bytes) for this monitor, calls `_UpdateResourcesForMonitor(temp)` (error `1016`), then appends it to C (`memcpy` into a free slot or `AddMultipleAndSet`, error `187`). Returns TRUE on success. The monitor rect is copied to a local (`rcDst`) but the visible pseudocode never writes it into the element (see Open questions).

### `HRESULT CLivePreview::_UpdateResourcesForMonitor(LivePreviewResource *e)` — 0x7FF72FC2754
1. `SetRectEmpty` on e.rcA (+0x00), e.rcB (+0x28), e.rcC (+0x50); `e.region (+0x60) = CreateRectRgn(0,0,0,0)`.
2. For each A entry: `_UpdateResourcesForMonitorHelper(this, wd->top, e)` (error `0x374` on failure).
3. `hasA = !IsRectEmpty(rcA)`; `hasB = !IsRectEmpty(rcB)`.
4. If `hasA` (block A):
   - `ResourceHelper::CreateRectangleGeometry(rcA, &e.geomA)` (error `0x389`).
   - If `e.src (+0x18)` null: `CResource::Create(0x25, ch, &e.src)` (error `0x38D`).
   - `Send(e.src, {DWORD 131 (0x83), 80 bytes: double x, y, cx, cy from rcA, DWORD handle = m_pCloneContainerA->+0x10->+0x18}, 0x54)` (error `0x396`). The handle is the MIL resource id of the container's resource.
   - `Send(e.src, {DWORD 103 (0x67), DWORD 0}, 8)` (error `0x39B`).
   - If `e.brushA (+0x20)` null: `CCachedVisualImageBrushResource::Create(52, ch, &e.brushA)` (error `0x3A0`).
   - `Send(e.brushA, {DWORD 141 (0x8D), 0x90 bytes: four 1.0 doubles, handle of m_pOpacityA (+0x150->+0x18), handle of e.src (+0x18)->+0x18, two ints 1, 1 ...}, 0x94)` (error `0x3AC`).
5. If `hasB` (block B): the same sequence with rcB, `e.geomB (+0x38)`, `e.src2 (+0x40)`, `e.brushB (+0x48)`, the container B resource (`m_pCloneContainerB->+0x10->+0x18`), and `m_pOpacityB` (+0x158) (errors `0x3BA`, `0x3BE`, `0x3C7`, `0x3CC`, `0x3D1`, `0x3DD`).
   - Then `CreateGeometryFromHRGN(e.region (+0x60), &e.regionGeom (+0x68))` (error `0x3E2`).
6. `DeleteObject(e.region)`; null it.

### `HRESULT CLivePreview::_UpdateResourcesForMonitorHelper(CTopLevelWindow *top, LivePreviewResource *e)` — 0x7FF72FD0A74
For one window's top-level `top` (with `wd = top+0x2C8`):
1. `r = GetLivePreviewWindowRect(top, &rcDst, 1)`; `inside = IntersectRect(rcDst, rcDst, e.monitorRect (+0x70))`.
2. If `inside` and `!(wd+0x1D3 & 2)`: `UnionRect(e.rcA, rcDst)`.
3. If `!(wd+0x1D3 & 1)`:
   - if `inside`: `UnionRect(e.rcB, rcDst)`.
   - `rcDst = GetLivePreviewWindowRect(top, &rc1, 0)`; `IntersectRect(rcSrc2, rcDst, e.monitorRect)`.
   - If non-empty and `UnionRect(rc1, e.rcC, rcSrc2)` changes `rc1`: `e.rcC = UnionRect(e.rcC, rcSrc2)`; `h = 2 * CTopLevelWindow::GetCornerRadius(top)`; `RoundRectRgn = CreateRoundRectRgn(rcDst.left, rcDst.top, rcDst.right+1, rcDst.bottom+1, h, h)` (rounded window shape); if `UnionRect(rc1, rcSrc2, rcDst)` changes `rc1` too: `RectRgn = CreateRectRgn(rcSrc2)`; `CombineRgn(RoundRectRgn, RoundRectRgn, RectRgn, RGN_AND=1)`; delete `RectRgn`. Then `CombineRgn(e.region, e.region, RoundRectRgn, RGN_OR=2)`; delete `RoundRectRgn`.
   - Failure ids: `0x34C` (CreateRoundRectRgn), `0x352` (CreateRectRgn), `851` and `856` (the two CombineRgn calls).

Effect: `rcA` is the bounding box of visible window rects (non-excluded windows); `rcB` the bounding box of the windows with clone B; `region` the union of the rounded windows (cut to the monitor) used as the glass hole.

### `CLivePreview::_FindLivePreviewWindow(HWND hwnd)` — 0x7FF72FD0A20
Scans array B from the last entry to the first for `entry+0x18 == hwnd`; returns `entry+0` (the live-preview visual) or NULL.

### `HRESULT CLivePreview::ValidateVisualPostSubgraph()` — 0x7FF72FD0DF4 (vslot +0x20)
If dirty bit 4 is set: call vslot +0x10 (`UpdateRenderData`) and clear bit 4 on success. Error `0x540`.

### `BOOL CLivePreview::_IsTrulyMaximized(CWindowData *wd)` — 0x7FF72FD0E4C
Returns 1 only if `wd+0x1D1 & 8` is set (the window is maximised, flag bit 3), and the window's rect (`wd+0x30`) is at least as wide and as tall as the work area of its monitor (`GetMonitorInfoW`, `rcWork`). Otherwise 0.

### `BOOL CLivePreview::_IsInLivePreview(CWindowData *wd)` — 0x7FF72FD0EF8
Returns 1 if any A entry has `entry+0 == wd`, else 0. Called from `ShouldShowTransition` (only when `this+0xE0` is set) and `OnWindowShowHide`.

### `CLivePreview::GetAnimationDuration(enum LivePreviewAnimationDuration)` — 0x7FF72FC097C (static, returns float)
Recovered from the asm (`nullsub_1` is just a shared `retn`; the result is already in `xmm0`):
```c
static float GetAnimationDuration(LivePreviewAnimationDuration::Enum e) {
    if (!desk->m_fAnimationsEnabled /* +0x1A */) return 0.001f;   // __real@3a83126f
    switch (e) {
    case 0: case 1: return ms_animationDuration_NormalToGlass;               // 0.2f
    case 2: case 3: return ms_animationDuration_InspectorWindow_NormalToGlass; // 0.15f
    default:        return 0.001f;
    }
}
```
`_FadeOutToGlass` passes 0 and `_FadeInToNormal` passes 1.

### `CLivePreview::OnNotifyRoundTripReply(uint)` — 0x7FF72FAB960
Recovered from the asm (Hex-Rays produced nothing). Returns whether `id` was one of ours:
```c
bool OnNotifyRoundTripReply(UINT id) {
    if (id == m_idStopRoundTrip /* +0x194 */) {
        ETW(UdwmLivePreviewAnimation_Stop);              // if provider enabled, keywords 0x8000000000000001
        m_idStopRoundTrip = (UINT)-1;
        return true;
    }
    if (id == m_idFirstFrameRoundTrip /* +0x198 */) {
        if (!GetSystemMetrics(SM_REMOTECONTROL /*0x2001*/))
            ETW(PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info, m_state /* +0xE4 */);  // keywords 0x8001000000000001
        m_idFirstFrameRoundTrip = (UINT)-1;
        return true;
    }
    return false;
}
```

### `StartLivePreviewAnimation` modes (defined in CTopLevelWindow, not this file)
Modes passed by `CLivePreview` to `CTopLevelWindow::StartLivePreviewAnimation(top, mode)`: `1` (hide existing, glass state), `2` (hide existing, normal state), `3` (fade a non-target window to glass), `4` (bring the target window back to normal). `CTopLevelWindow::StopLivePreviewAnimation(top)` stops whatever is running.

## State machine

States are the value of `m_state` (+0x19C) plus `m_bActive` (+0x0E0) and the timeline's kind.

| State | `m_bActive` | `m_state` | Timeline | Visuals |
|-------|-------------|-----------|----------|---------|
| S0 Idle | 0 | 0 (initial; other values not seen) | none | Arrays empty, nothing in desk+0x60 |
| S1 Preparing | 1 (set in Activate) | 0 | none | A list built, clones inserted; `_FadeOutToGlass` in progress |
| S3 To-glass | 1 | 3 | kind 3 (fade out), running | Target at full opacity; other windows fading out; glass sheet fading in |
| S3g Glass | 1 | 3 | kind 3, finished | Other windows at 0, glass visible; per-frame update still called |
| S4 To-normal | 0 | 4 | kind 4, running | Windows fading back in; glass fading out |
| S0' Cleanup | 0 | 4 | finished | Teardown runs once (see ValidateVisual step 2) and returns to S0 |

Transitions:
- `Activate(enter)` from S0: `_CollectWindows` (if `m_countA == 0`), `m_bActive = 1`, `_FadeOutToGlass` → S3.
- `Activate(enter)` from S4 (before cleanup finished): `m_bActive` is 0 so the same entry code runs; `RestartTimeline(3, ...)` reverses the running fade (`CLivePreviewTimeline` uses the carry base) → S3.
- `Activate(enter)` while already active (S3/S3g): skip fading; only `_AnimateOpaqueVisuals(true, wd)` runs, which adds the new target (switches the peeked window) and re-targets `_StartAnimateOpaqueVisuals`.
- `Activate(exit)` from S3/S3g: `_FadeInToNormal` → S4 (`m_bActive = 0`).
- S4 finished: `ValidateVisual` runs the teardown and resets the frame counter → S0'/S0.
- `OnWindowShowHide` changes arrays in any state; a window that becomes hidden is removed from A and B immediately.

The per-window state is separate: each B entry's `+0x28` is 0 (normal) or 1 (fading to glass), toggled by `_StartAnimateOpaqueVisuals` using `StartLivePreviewAnimation` modes 3 and 4.

## Constants, strings, registry values, messages
- Window limits: 30 live windows (`0x1E`), 10 clones (`0xA`).
- `255.0` (alpha to opacity).
- `2.0 * corner radius` for `CreateRoundRectRgn` ellipse width and height.
- `RGN_AND = 1`, `RGN_OR = 2` (MS API values).
- Window style bits: `WS_MINIMIZE 0x20000000`, `WS_CAPTION 0xC00000`, `WS_EX_TOOLWINDOW 0x80`, `WPF_RESTORETOMAXIMIZED 2`.
- `GetSystemMetrics(0x2001)` (SM_REMOTECONTROL, guess from the constant).
- `NotifyWinEvent(0x21, ...)` and `NotifyWinEvent(0x22, ...)`: private peek start/end events (no SDK names, see open questions).
- `ms_animationDuration_NormalToGlass` (float, `.rdata` 0x7FF72FE434C) = **0.2f** and `ms_animationDuration_InspectorWindow_NormalToGlass` (float, `.rdata` 0x7FF72FE4350) = **0.15f** (read from the DLL's bytes).
- `ms_opacityGlassSheet` (float, `.rdata` 0x7FF72FE2888) = **1.0f**. Probably a pooled `1.0f` literal that the linker named after this symbol: many unrelated classes read it as a plain 1.0.
- `off_7FF72FE4560`: array of three class-name pointers used to exclude special windows in `_CollectWindows`: `L"#32768"` (menus), `L"SysShadow"` (drop shadows), `L"tooltips_class32"`.
- ETW provider `Microsoft_Windows_Dwm_UdwmHandle`; events `UdwmLivePreviewAnimation_Start`, `UdwmLivePreviewAnimation_Stop`, `PerfTrack_UdwmLivePreviewAnimation_FirstFrameFinished_Info`.
- Trace IDs (`MilInstrumentationCheckHR` line arguments) cover the whole file (e.g. `0x17D`, `0x2E0`, `0x512`); use them to correlate with the pseudocode.
- Strings: `L"SysShadow"` (class name excluded from live preview in `OnWindowShowHide`).

## Relationships
- Owned by `CDesktopManager` (`+0x2C8`). Created in `CDesktopManager` (line 1733-1736). Its `OnGlobalTimeUpdated` is registered via `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)`.
- Calls into `CTopLevelWindow` (`GetLivePreviewVisual`, `GetLivePreviewWindowRect`, `StartLivePreviewAnimation`, `StopLivePreviewAnimation`, `CloneVisualTreeForLivePreview`, `UpdateTitle`, `GetCornerRadius`, `UpdateOpacity`), `CWindowData` (`GetMDIOwner`, fields), `CWindowList` (window list at `CDesktopManager+0x2A0`), `CVisual` (Insert/Remove/AddChild, RenderRecursive, SetOpacity, ClearInstructions, RemoveAllChildren), `CTopLevelWindow3D::SetHighSchedulerPriority`, `CLivePreviewTimeline`, `CResource`/`CCachedVisualImageBrushResource`/`CDrawGeometryInstruction`, `ResourceHelper::CreateRectangleGeometry`/`CreateGeometryFromHRGN`, `CBitmapSource::CreateOrUpdateImageBrush`, `EnableLivePreviewInputHooks`, `SendRoundTripRequest`.
- Read by `CWindowArrangementTransition::ShouldShowTransition` (`+0xE0`, `_IsInLivePreview`).
- Opacity from `CLivePreviewTimeline` goes to `m_pOpacityA` / `m_pOpacityB` every frame.

## Re-implementation notes
- The visual tree is the key output: container A (`+0x170`) and container B (`+0x178`) are children of `CLivePreview`, which is inserted into `desk+0x60`. Keep the parent/child orders (`InsertChildBefore`/`After` with the target as sibling).
- Per-window arrays are plain DynArrays of fixed-size structs. Keep the element sizes (0x28, 0x30, 0x88) and the `memcpy` shift semantics; the DWORD counters at +0x100, +0x120, +0x140 are read by other classes.
- `_CollectWindows` and `OnWindowShowHide` must stay in sync on the flag bits `wd+0x1D3` (bits 0-1) and `wd+0x1D3` bit 2 is not used here.
- `ValidateVisual`'s teardown runs only when the timeline finishes in state 4. Do not run it in state 3.
- The opacity payload `{18, 0, double}` is 16 bytes; the 1-opacity payload uses the same opcode.
- Use the ETW and round-trip hooks exactly where they are; the perf tooling expects `SendRoundTripRequest` with the stored ids.

## OpenDWM: cloaked windows and the peek's target (PORT10)
`Activate`'s original code is kept: the peek goes right under the visual of the window explorer names (`hwndB`), so the
windows above it (the taskbar, its thumbnail window) stay above the peek. On Windows 10 that window can be cloaked:
- **What 10240's explorer names.** For a thumbnail's peek, `CTaskListThumbnailWnd::_ShowLivePreview`
  (10240 explorer.exe `0x140186A2C`) first raises the taskbar and its thumbnail window into a higher z-order band
  (`_RaiseWindowForLivePreviewIfNeeded` `0x140185A04` → `ImmersiveTray::RaiseWindow` `0x1400177F4`, through
  `ITrustedComponentForegroundControl`). Then `CTaskListWnd::ShowLivePreview` (`0x140003AF0`) names the lowest visible
  topmost window its `EnumWindows` finds (`EnumFunc` `0x1401739B0`): a cloaked `Windows.UI.Core.CoreWindow` under the
  taskbar (VM traces: `A0366`, then `40172`).
- **Why that works.** As on 10240, a shown, cloaked window keeps its visual at its place in the z-order, hidden
  (`CWindowList::CloakChange`, `CWindowList.md`), so the peek goes under it, and the taskbar moving between bands stays
  above it. Before this model (cloaked = hidden in dwmredir), a window cloaked since it was shown had no visual,
  `m_pTargetTopLevel` was NULL and the peek covered the taskbar and the thumbnail window.
- **`_IsEligibleForLivePreview`** leaves a cloaked window out (`CWindowData::IsCloaked`), as 10240's (`0x180069E18`).
- Host tests: `FeatureTests` `CLivePreview_PeekStaysUnderTaskbar`, `CWindowList_Cloaked`.

## OpenDWM: windows seen through glass (BUG FIX)
`_CollectWindows` leaves out the fading clone (A) of a window that one in front of it covers. The original compares the
two window rectangles (`wd+0x30`), and takes a truly maximized window for covered by any other in front of it on its
monitor (`OnWindowShowHide` too, for one shown during the peek). Glass counts as opaque in both, so a window seen through
it vanished when the peek started and came back at once when it ended, instead of fading.
- **`_IsCoveredBy`** compares the back window's visible rectangle with the front one's `CTopLevelWindow::GetOpaqueRect`.
- **Truly maximized windows** still get one glass sheet (clone B) per monitor; only their clone A follows `_IsCoveredBy`.
- **The limits** (30 windows, 10 fading clones) are the original's. A window seen through glass now takes one of the 10,
  and those over the limit still vanish at once.
- **Kept:** the step in brightness of an inactive window's glass as the fade starts and ends. A frame's blur balance is
  `1 - (1 - ColorizationBlurBalance) * factor` (factor: theme int 2432, 100 % active, 40 % inactive); Peek's glass
  (`GetGlassInstructionForLivePreview`, `fNoFactor`) takes the setting as it is, so inactive glass lets through what active
  glass does (at a setting of 42: 77 % before, 42 % in the clone). Active glass has no such step (19041, red behind it:
  129 -> 132; inactive 202 -> 120). The colour's own balance keeps the factor in both.
- **Kept:** clone A's glass is not blurred. It is drawn into a cached visual image, where dwmcore's `DrawGlass` fills with
  a flat colour (`m_flags & 8`), so what lies behind the glass turns sharp for the fade. Both are the original's code.
- Host tests: `FeatureTests` `CLivePreview_SeenThroughGlass`, `CLivePreview_MaximizedSeenThroughGlass`. Checked on 19041
  (build 208, 2026-12-24): red behind a sheet of glass, a caption and a maximized sheet of glass fades over 200 ms.

## Open questions
None open.

Resolved:
- ~~`+0x160` / `+0x168`~~ resolved: they are created in this class, by the no-monitor branch of the per-monitor setup (`CBitmapSource::CreateOrUpdateImageBrush(CTopLevelWindow::s_pbsEnvironmentMap, &+0x160, &+0x168, NULL, Fill)`, trace 1034): `+0x160` is the environment-map image brush that fills each window's glass region, and `+0x168` its viewport resource, sent the virtual-screen rect (`desk+0x280`, trace 1045). Names in `/src`: `m_pEnvironmentBrush`, `m_pEnvironmentViewport`.
- ~~Monitor rect at `LivePreviewResource+0x70`~~ resolved: Hex-Rays split the temporary struct (`Src` at `rsp+0x30`, `rcDst` at `rsp+0xA0`), so `CopyRect(&rcDst, monitorRect)` writes `temp+0x70`. The element's `+0x70` is the monitor rect.
- ~~`GetAnimationDuration` returns~~ resolved (see the method): 0/1 → 0.2, 2/3 → 0.15, otherwise or with animations off → 0.001.
- ~~`RestartTimeline` kinds~~ confirmed (asm 0x7FF72FC1C26 / 0x7FF72FC2457): `_FadeInToNormal` sets `m_state = 4` and calls `RestartTimeline(4, GetAnimationDuration(1))`; `_FadeOutToGlass` sets `m_state = 3` and calls `RestartTimeline(3, GetAnimationDuration(0))`. The kind is the same register as the state (`edx`, which `GetAnimationDuration` doesn't touch).
- ~~`wd+0x1D3` bits 0x1 / 0x2~~ resolved from `_CollectWindows` (both bits are written only there and in `OnWindowShowHide`): bit 0x02 suppresses the window's fading clone (clone A), bit 0x01 its glass clone (clone B), and both together leave the window out of the peek. Both are set over the window limit (30), for the excluded classes (`#32768`, `SysShadow`, `tooltips_class32`), for a maximized window off every monitor, and for a window behind a truly maximized window on the same monitor. Bit 0x01 alone is set for windows with a clip region, `WS_EX_TOOLWINDOW` or no full caption; bit 0x02 alone over the clone limit (10) or when a front window with a clone covers this one completely. `src/CWindowData.h` calls them `WD3_PEEK_NO_CLONE_B` / `WD3_PEEK_NO_CLONE_A`.
- ~~`m_state` values 0, 1 and 2~~ resolved: they don't exist. The binary stores only 3 (`_FadeOutToGlass`, 0x7FF72FC245E) and 4 (`_FadeInToNormal`, 0x7FF72FC1C2E) into `+0x19C`, and reads it in `ValidateVisual` and in `CWindowList::RegisterThumbnail`. Before the first fade the field is 0 from the zeroed allocation. The numbering follows the timeline kinds of `CLivePreviewTimeline` (3 and 4).
- ~~`NotifyWinEvent` 0x21 / 0x22~~ resolved: private events. No public SDK names them: `WinUser.h` defines `EVENT_SYSTEM_DESKTOPSWITCH` (0x20) and then jumps to the Windows 8 `EVENT_SYSTEM_SWITCHER_*` values (0x24..) (checked in the Windows 10 SDK 10.0.22621, which also carries the Windows 7 definitions). udwm raises 0x21 when the peek starts and 0x22 when it ends, on the live-preview hook window; "peek start/end" is our name.
- ~~The bit at `wd+0x1D2 & 0x80`~~ resolved: `DWMWA_EXCLUDED_FROM_PEEK`, cached from `IDwmWindow` vt+0xD0 (`WD2_EXCLUDED_FROM_PEEK`). `_IsEligibleForLivePreview` rejects windows that set it.
- ~~`OnNotifyRoundTripReply`~~ resolved: yes, it resets the matching id to `-1` (see the method).

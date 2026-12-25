# CFlip3D

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** none · **Size:** 0x300 bytes (768) (from `CDesktopManager::Initialize` @ 0x7FF72FB8F1C: `WPF heap AllocClear(768)`, then `CFlip3D::CFlip3D`)
**Source:** `../shared/dll/udwm/export/classes/CFlip3D.c` (51 functions). Per-window state is in `Flip3DWindow` (see `Flip3DWindow.md`).

## Purpose

The Win+Tab "Flip 3D" view. It is a `CVisual` that is inserted as a child of `CDesktopManager::m_pSceneRootVisual` while the view is open. It keeps the z-ordered list of Flip3D windows (the windows it shows, each a `Flip3DWindow` in a generic table), computes the 3D camera and per-window transforms, and builds the render instructions (background rect, 3D scene draw, window list resource). It is driven from the Flip3D hook window (`DwmInputWndProc`, class "Flip3D") through `CDesktopManager::ProcessInput`, `HandleThreadMessage` (hotkeys / Win+Tab app command), and `OnActivate`. It also receives per-window events (`OnWindowCreate/Destroy/ShowHide/OwnerChanged/MoveSize`) from `CWindowList`.

It is a single long-lived object: created once in `CDesktopManager::Initialize`, reused for every view. A "view" is entered by `EnterView(sticky)` (state 0 → 1), animated, and left by `BeginExitView` / `ImmediateExitView` (state → 3 → 0). Animation uses two `CTimeline<float>` objects (enter/exit at +0x208, rotation step at +0x210) driven by `CDesktopManager`'s global time; the object registers itself for `OnGlobalTimeUpdated` ticks while a timeline runs.

## Field layout

Byte offsets. The CVisual base is documented in `CVisual.md`; only the parts used here are listed.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CFlip3D::vftable` @ 0x7FF72FE2D20 |
| +0x10 | CResource* | (CVisual) `m_pVisualRes` | `*(this+0x10)+0x10` is the MIL channel used for every CResource/CVisual this class creates |
| +0x18 | CVisual* | `m_parent` | `CVisual::RemoveChild(parent, this)` in `ImmediateExitView`; set by `AddChild` in `EnterViewEncrypted` |
| +0x50 | DWORD | `m_dirtyFlags` (CVisual dirty word) | bits used here: 0x80 (secondary window reps), 0x1000 (structure), 0x2000 (camera), 0x4000 (models/3D scene), 0x8000 (desktop wash). `ImmediateExitView` clears 0xF000 |
| +0x54 | BYTE | `m_fRTLMirror` | bit 0 = RTL mirror (`CVisual::SetRTLMirror`). Read by `ProcessKeyboardInput`, `HitTest3DScene`, `EnsureResources` |
| +0x58 | DWORD | (CVisual) | not used here |
| +0xE0 | BYTE | `m_flags224` | bit 0 `m_bSticky` (set from `EnterView(a2)`); bit 1 `m_bWinKeyDown` (tracked on VK 91/92 keydown); bit 2 `m_bMonitorDirty` (set by `UpdateMonitorRect`, consumed by `UpdateScene3D`); bit 3 `m_bRotDirBackward` (1 = rotating toward the back; picks `WindowBeingFlipped` and interpolation sign); bit 4 `m_bRotating528` (rotation timeline in progress; `cur63/cur64` valid) |
| +0xE4 | DWORD | `m_state` | 0 Idle, 1 Entering (enter timeline running), 2 Selecting (exit + rotate to selected window), 3 Exiting (exit timeline running), 4 Active (interactive), 5 Rotating to a target window (Home key) |
| +0xE8 | CVisual* | `m_pBackgroundVisual` | visual A: contains one `CRectangleInstruction` (solid fill, rect = virtual screen, opacity = `m_pWashOpacity`), created in `EnsureInstructions` |
| +0xF0 | CVisual* | `m_pSceneVisual` | visual B: contains one `CDrawScene3DInstruction` referencing `m_pScene3D` |
| +0xF8 | D2DMatrix (64 B) | `m_matEyeToWorld` | inverse of the view matrix (`D2DMatrixInverse`, or identity on failure). Used to transform the eye (origin) and the near-plane point for hit testing |
| +0x138 | D2DMatrix | `m_matView` | view matrix (copy of the `Src` matrix sent in MILCMD 123) |
| +0x178 | D2DMatrix | `m_matProj` | projection matrix (copy of the `v16` matrix sent in MILCMD 123) |
| +0x1B8 | CResource* | `m_pScene3D` | type 1 resource (`CResource::Create(1, channel)`), receives MILCMD 122 |
| +0x1C0 | CResource* | `m_pCamera` | type 3 resource, receives MILCMD 123 (view + projection) |
| +0x1C8 | CResource* | `m_pWindowListRes` | type 5 resource = dwmcore **Model3DGroup** (the list of window models plus the ambient light), updated with MILCMD 124 `MODEL3DGROUP` |
| +0x1D0 | CResource* | `m_pWashOpacity` | double resource (`ResourceHelper::CreateOrUpdateDouble`), desktop wash opacity |
| +0x1D8 | Flip3DWindow* | `m_pPressedWindow` | window under the left button at press (`ProcessMouseMove`). Cleared by `RemoveWindowFromView` |
| +0x1E0 | Flip3DWindow* | `m_pHomeWindow` | front window at entry (`EnterViewEncrypted` sets `GetFrontWindow()`), kept valid by `RemoveWindowFromView`. Target of the Home key (`BeginRotateToWindow`) |
| +0x1E8 | Flip3DWindow* | `m_pRotateTarget` | target of a Home-key rotation (state 5). Cleared by `StopRotation` / `TickRepeatedRotate` |
| +0x1F0 | Flip3DWindow* | `m_pSelectedWindow` | window chosen by `SelectWindow` / Enter / click. Its `+0x18` CWindowData is the window to switch to on exit (`ImmediateExitView`). Also special-cased in `QualifiesForView` |
| +0x1F8 | Flip3DWindow* | `m_pFlipCur63` | the "outgoing" window of the rotation step (`WindowBeingFlipped` when bit 3 clear) |
| +0x200 | Flip3DWindow* | `m_pFlipCur64` | the "incoming" window of the rotation step (`WindowBeingFlipped` when bit 3 set) |
| +0x208 | CTimeline<float>* | `m_pEnterExitTimeline` | 520 in source. Created by `ActivateTimeline(this, &slot, ...)`; enter (0→1) and exit (1→0) |
| +0x210 | CTimeline<float>* | `m_pRotateTimeline` | 528 in source. One rotation step; progress is `GetCurrentValue()` |
| +0x218 | int32 | `m_vsLeft` | virtual screen RECT left (copied from CDesktopManager +0x280 in `EnterViewEncrypted`) |
| +0x21C | int32 | `m_vsTop` | virtual screen top |
| +0x220 | int32 | `m_vsRight` | `left + cx` |
| +0x224 | int32 | `m_vsBottom` | `top + cy` |
| +0x228 | double | `m_waLeft` | work-area left (`GetMonitorInfoW(MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY))`, rcWork) |
| +0x230 | double | `m_waTop` | work-area top |
| +0x238 | double | `m_waWidth` | work-area width (clamped ≥ 0) |
| +0x240 | double | `m_waHeight` | work-area height (clamped ≥ 0) |
| +0x248 | LIST_ENTRY (sentinel) | `m_windowList` | circular doubly linked list of `Flip3DWindow` links. Sentinel address = this+0x248; `Flink` at +0x248, `Blink` at +0x250. Head (Flink) = back-most, tail (Blink) = front-most |
| +0x258 | RTL_GENERIC_TABLE (0x48 B) | `m_windowTable` | Win32 generic table keyed by `CWindowData*` (compare = `CGenericTableMap<CWindowData*,Flip3DWindow>::CompareTableData`), element size 112 (0x70) = `Flip3DWindow` |
| +0x2A0 | DWORD | `m_windowCount` | `dword[168]`. Number of entries in the window list (qualified windows) |
| +0x2A4 | DWORD | `m_maxVisible` | `dword[169]` = 10 (ctor). Visible window cap; also the denominator of the rotation/fade math |
| +0x2A8 | float | `m_rotStep` | `dword[170]`. Per-step rotation rate used by `TickRepeatedRotate` (sign = direction) |
| +0x2AC | int32 | `m_wheelAccum` | `dword[171]`. Mouse-wheel / key accumulator, consumed 120 units at a time by `RotateList` |
| +0x2B0 | int32 | `m_lastRepeatVk` | `dword[172]`. Last key-down VK (auto-repeat) |
| +0x2B4 | vec3 | `m_vecA` | (-2.0, 0.5, -2.25) — control point of the world-position curve (`GetWorldFromParametric`) |
| +0x2C0 | vec3 | `m_vecB` | (-1.8, 0.55, -1.25) — control point |
| +0x2CC | vec3 | `m_vecC` | (-1.45, -0.1, -0.3) — control point |
| +0x2D8 | vec3 | `m_vecD` | (1.0, 0.85, 0.75): Bézier weights of the window-size scale in `NormalizeWindowSize` |
| +0x2E4 | vec3 | `m_camOffset` | (-1.1, 0.35, 0.35): camera translation offset, negated and scaled by the progress value in `UpdateCamera` |
| +0x2F0 | vec3 | `m_camAngles` | (pitch 0.0872664600610733 = 5°, yaw 0.4363323152065277 = 25°, roll 0.06108652427792549 = 3.5°) (radians). Passed to `D2DMatrixRotationYawPitchRoll(yaw=+0x2F4, pitch=+0x2F0, roll=+0x2F8)` scaled by progress |
| +0x2FC | float | `m_camFovScale` | 1.15 (`dword[191]`). Projection width/height at full progress: `s = progress*1.15 + (1-progress)` |

Size check: last field `m_camFovScale` at +0x2FC ends at 0x300. The generic table occupies +0x258..+0x2A0, which is why `m_windowCount` sits right after it.

Float values, decoded (IEEE-754 single):
- `dword[173..181]` = `-2.0, 0.5, -2.25, -1.8, 0.55, -1.25, -1.45, -0.1, -0.3` (raw `C0000000 3F000000 C0100000 BFE66666 3F0CCCCD BFA00000 BFB9999A BDCCCCCD BE99999A`)
- `dword[182..184]` = `1.0, 0.85, 0.75` (`3F800000 3F59999A 3F400000`)
- `dword[185..187]` = `-1.1, 0.35, 0.35` (`BF8CCCCD 3EB33333 3EB33333`)
- `dword[188..190]` = `0.0872664600610733, 0.4363323152065277, 0.06108652427792549` (`3DB2B8C2 3EDF66F3 3D7A35DD`, i.e. 5°, 25°, 3.5° in radians)
- `dword[191]` = `1.149999976158142` (`3F933333`)

## Vtable

Vtable at 0x7FF72FE2D20. Only the overridden or interesting slots are listed; the rest are `CVisual` defaults (see `CVisual.md`).

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | 0x7FF72FC02B0 | `CFlip3D::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB693C | `virtual CFlip3D::Initialize(MIL_CHANNEL* const)` (overrides CVisual) |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` (not overridden) |
| 3 | +0x18 | 0x7FF72FD3998 | `virtual CFlip3D::ValidateVisual(void)` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` (not used for CFlip3D; see slot 12) |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize(tagSIZE const*)` (called from `UpdateMonitorRect` with the work-area size) |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FD379C | `virtual CFlip3D::OnGlobalTimeUpdated(void)` (called by `CDesktopManager::UpdateGlobalTime` for every registered visual) |

## Methods

### Lifecycle

### `CFlip3D::CFlip3D(void)` — 0x7FF72FB68B0
1. `CVisual::CVisual(this)`; `vptr = CFlip3D::vftable`.
2. `RtlInitializeGenericTable(this+0x258, CompareTableData, AllocTableData, FreeTableData, NULL)` (the free routine is the COMDAT-folded `CGenericTableMap<HWND__*,...>::FreeTableData`).
3. `m_windowList` sentinel: `Flink = Blink = this+0x248` (empty).
4. `D2DMatrixIdentity` on `m_matEyeToWorld` (+0xF8), `m_matProj` (+0x178), `m_matView` (+0x138).
5. `m_maxVisible (+0x2A4) = 10`.
Note: `m_windowCount`, the camera constants, and the rest are set elsewhere (`InitializeModelAndCamera`, `EnterViewEncrypted`).

### `virtual HRESULT CFlip3D::Initialize(MIL_CHANNEL* ch)` — 0x7FF72FB693C
`CVisual::Initialize(this, ch)`. On success: `DisablePrefiltering`, `DisableAnisotropicFiltering`, `DisableTrilinearFiltering` (on `this`) and `SetInterpolationMode(this, 6)`. MIL 0x177 on failure. (The three `Disable*` calls are on the same object; the decompiled argument names were lost.)

### `virtual CFlip3D::~CFlip3D(void)` — 0x7FF72FC02F0
`vptr = CFlip3D::vftable`; `ImmediateExitView()`; loop `RtlEnumerateGenericTableWithoutSplaying` → for each element `Flip3DWindow::~Flip3DWindow` and `RtlDeleteElementGenericTable`; `CVisual::~CVisual`.

### `void CFlip3D::ImmediateExitView(void)` — 0x7FF72FC0354
Tears the view down. Steps in order:
1. `if (m_parent) CVisual::RemoveChild(m_parent, this)`.
2. If `m_pSelectedWindow` (+0x1F0) is set: let `w = m_pSelectedWindow->+0x18` (CWindowData). If `w.flags` bit `0x20000000` (`CWindowData+0x64` bit 29 = minimized) is clear: post `WM_USER+3 (0x403)` with `w.hwnd` (+0x28) to the event thread (`SwitchToThisWindow`). If `m_pSelectedWindow` is null: `CDesktopManager::EnableGlobalInputHooks(0)`.
3. Remove every window from the view: `while (sentinel.Flink != sentinel) RemoveWindowFromView(this, Flink)`.
4. For every window in `CWindowList` (`CDesktopManager::m_pWindowList` +0x8 sentinel) with `ShouldBeHidden(this, w)` and `!QualifiesForView(this, w)`: `RestoreWindow(w)`.
5. `DeactivateTimeline(this, +0x208)`, `DeactivateTimeline(this, +0x210)` (each unregisters and releases).
6. `m_dirtyFlags &= 0xFFFF0FFF`; `m_state (+0xE4) = 0`.
7. `CTopLevelWindow3D::SetHighSchedulerPriority(0)`.
8. `m_flags224 &= ~0x10`.
9. Clear `m_pPressedWindow` (+0x1D8, `qword[59]`), `m_pFlipCur63` (+0x1F8, `qword[63]`), `m_pFlipCur64` (+0x200, `qword[64]`) and `m_pSelectedWindow` (+0x1F0, `qword[62]`). `m_pRotateTarget` (+0x1E8) is not touched here.
10. `m_windowCount = 0`, dwords `+0x2AC` and `+0x2B0` = 0 (wheel accumulator, last VK).
11. `CVisual::RemoveAllChildren(this)`.
12. Release and null: `+0xE8`, `+0xF0`, `+0x1B8`, `+0x1C0`, `+0x1C8`, `+0x1D0`.

### `void CFlip3D::EnterView(bool sticky)` — 0x7FF72FD2634 (returns HRESULT)
Gate: if `CDesktopManager::m_startupFlags1 & 8` or `!IsFeatureEnabled(6)`, return `0x80070032` (`ERROR_NOT_SUPPORTED`). Else `EnterViewEncrypted(this, sticky)`. (The symbol `EnterViewEncrypted` is the literal name; the body is the plain enter path, no crypto.)

### `HRESULT CFlip3D::EnterViewEncrypted(bool sticky)` — 0x7FF72FD268C
1. If `m_state != 0`: return S_OK.
2. Copy the virtual screen into `+0x218..+0x227` (left, top, right = left+cx, bottom = top+cy).
3. Look at the window list (`CWindowList` sentinel at +0x8 with `Flink` at +0x10). Walk until the second window that `QualifiesForView` (requires ≥ 2 qualifying windows; otherwise return S_OK, no view).
4. `UpdateMonitorRect()` (MIL 0x2D9).
5. If `m_parent` is already set (re-entry after a previous view): skip to step 9.
6. Else (fresh entry): `CVisual::AddChild(CDesktopManager::m_pSceneRootVisual, this, 1)`. Then walk the window list head→tail (back→front): `QualifiesForView(w)` → `AddNewWindowToBack(this, w)` (MIL 0x2EC on failure); else `ShouldBeHidden(w)` → `HideWindow(w)` (0x2F0). Then `m_pHomeWindow (+0x1E0) = GetFrontWindow()`; `SetDirtyFlags(0x1000)`.
7. (Common path, label LABEL_22) `ActivateTimeline(this, &+0x208, 0.25 /*qword_7FF72FEA1F8*/, 0.0f, 1.0f, linear)` (asm 0x7FF72FD280A). Fail → MIL 0x2F9.
8. `SetDirtyFlags(0x6000)`; `InitializeModelAndCamera()`.
9. Create visual A (`+0xE8`) and visual B (`+0xF0`) with `CVisual::Create(channel, &slot)`; `AddChild(this, A, 1)`, `AddChild(this, B, 1)` (MIL 0x303, 0x304, 0x306, 0x307).
10. `m_flags224 = (sticky & 1) | (m_flags224 & 0xFC)` (bit 0 = sticky; bit 1 cleared).
11. `CDesktopManager::EnableGlobalInputHooks(1)` (MIL 0x30F).
12. RTL mirror: `IsBiDiLocalizedSystemEx(0)`, else `GetWindowLongW(hookHwnd, GWL_EXSTYLE=-20) & WS_EX_LAYOUTRTL (0x400000)`; `CVisual::SetRTLMirror(this, bool)`.
13. `MoveAllEnabledWindowsAboveFlip3D()`; `CTopLevelWindow3D::SetHighSchedulerPriority(1)`; if `WinSqmIsOptedIn_CachedInDwm()`: `CDwmWinSqm::Flip3dInvoked(&g_DwmWinSqmInstance)`.
14. `m_state = 1`.
15. On any failure in the chain: `ImmediateExitView()` and return 1 (quirk: returns 1, not an HRESULT).

### `HRESULT CFlip3D::BeginExitView(void)` — 0x7FF72FD29CC
If `m_state` is nonzero and not 2 or 3: `DeactivateTimeline(this, +0x208)`; `ActivateTimeline(this, +0x208, qword_7FF72FEA1F8 as double, start = 1.0, end = 0.0)` (fade out); on success `m_state = 3`, `SetDirtyFlags(0x6000)`, `NotifyWinEvent(EVENT_SYSTEM_SWITCHEND=0x15, hook, 0, 0)`. MIL 0x346.

### `void CFlip3D::OnDisplayChange(void)` — 0x7FF72FB638C
If `m_state`: `UpdateMonitorRect()` (MIL 0x750).

### `void CFlip3D::OnActivate(bool activated)` — 0x7FF72FD2F08
- If `!activated || (m_flags224 & 1)` (deactivated, or sticky mode): if `m_state` and `!activated` → `BeginExitView()` (MIL 0x56C).
- Else (activated, not sticky), confirmed in the asm: `SetLastError(0)`; `r = GetAsyncKeyState(VK_RWIN=0x5C)`; if `r == 0 && GetLastError() != 0` → return (desktop not accessible). Then the same for `l = GetAsyncKeyState(VK_LWIN=0x5B)`. If neither `r` nor `l` has any bit in `0xFF80` (key not down) → `ImmediateExitView()`. So the view is dropped when the activating click happens without a Win key held.

### Window list maintenance

### `HRESULT CFlip3D::OnWindowShowHide(CWindowData* w, bool* outVisible)` — 0x7FF72FA2620
`*outVisible = (m_state != 0)`. If in view: look up the `Flip3DWindow` for `w` in the table (temp key ctor/dtor), and `QualifiesForView(w)`, `ShouldBeHidden(w)`. If qualifies and not in table: `AddNewWindowToBack(this, w)` (MIL 0x4B9, `CWindowData::SetInFlip3D` via AddNew). If not qualifies: if in table → `DestroyWindow(this, fw)`; then `HideWindow(w)` if `ShouldBeHidden`, else `RestoreWindow(w)`. (Hex-Rays dropped the return value of `QualifiesForView`; the disassembly is needed.)

### `HRESULT CFlip3D::OnWindowOwnerChanged(CWindowData* w)` — 0x7FF72FA2898
`OnWindowShowHide(this, w, &dummy)`.

### `void CFlip3D::OnWindowMoveSize(CWindowData* w)` — 0x7FF72FA6D70
If in view and the window is in the table: `Flip3DWindow::OnOriginalRectUpdated(fw, this, NULL)`.

### `HRESULT CFlip3D::OnWindowCreate(CWindowData* w)` — 0x7FF72FAFA10
If in view: if `QualifiesForView(w)` → `AddNewWindowToBack(this, w)` (MIL 0x453). Else if `w.+0x88 != 2` and `w.hwnd != hookHwnd` and `(w.+0x68 & 8) (WS_EX_TOPMOST)`: `SetForegroundWindowAsync(hookHwnd, hookHwnd, 1)` (MIL 0x460) then `MoveAllEnabledWindowsAboveFlip3D()` (MIL 0x464).

### `void CFlip3D::OnWindowDestroy(CWindowData* w)` — 0x7FF72FBAAC0
If in view: find `fw` in the table, `DestroyWindow(this, fw)`.

### `void CFlip3D::DestroyWindow(Flip3DWindow* fw)` — 0x7FF72FD2D30
If `fw`: `StopRotation()`; `RemoveWindowFromView(this, fw)`; if the list is now empty-or-single: `SelectFrontWindow()`.

### `void CFlip3D::RemoveWindowFromView(Flip3DWindow* fw)` — 0x7FF72FD2B94
1. `CWindowData::SetInFlip3D(fw->+0x18, 0)`.
2. Clear references to `fw` in `+0x1D8` (pressed), `+0x200`, `+0x1F8`, `+0x1F0` (selected). If `m_pRotateTarget (+0x1E8) == fw`, call `StopRotation()` instead.
3. If `fw->+0x18` (CWindowData) has a non-null `+0x120` pointer: `RestoreWindow(w)`.
4. If `m_pHomeWindow (+0x1E0) == fw`: new home = `fw.Blink` (previous in the list), wrapping to the sentinel's Blink if that is the sentinel; if the list is empty-or-single the home becomes null.
5. If `m_pRotateTarget == fw` (the code uses `[61]`): `StopRotation()`.
6. Unlink: `prev.Flink = next; next.Blink = prev`; `--m_windowCount`.
7. `Flip3DWindow::~Flip3DWindow(fw)`; `RtlDeleteElementGenericTable(table, fw)`; `SetDirtyFlags(0x1000)`.

### `void CFlip3D::AddNewWindowToBack(CWindowData* w)` — 0x7FF72FD2A9C
`RtlInsertElementGenericTable(table, &temp{window=w}, 112, &isNew)`. If the element is new: insert at the list head (back) — `new.Flink = S.Flink; new.Blink = S; S.Flink.Blink = new; S.Flink = new`; `++m_windowCount`; `StopRotation()`; `HideWindow(w)` (MIL 0x3CB); `CWindowData::SetInFlip3D(w, 1)`; `SetDirtyFlags(0x1000)`. Allocation failure: `E_OUTOFMEMORY` (MIL 0x3BC).

### `HRESULT CFlip3D::MoveAllEnabledWindowsAboveFlip3D(void)` — 0x7FF72FD2CA4
For every window in `CWindowList` whose `+0x88 == 2`: `SetForegroundWindowAsync(hookHwnd, w.hwnd, 0)` (MIL 0x43D on failure, return).

### `static bool CFlip3D::QualifiesForView(CWindowData* w)` — 0x7FF72FD23E0
Returns 1 if **either** the window is `m_pSelectedWindow`'s window (`m_pSelectedWindow->+0x18 == w`) **or** none of the following exclusions hold; returns 0 otherwise. The exclusions (any true → 0), with `hwnd = w.+0x28`, `ex = w.+0x68` (cached extended style) and `v6 = hwnd != NULL && hwnd != GetDesktopWindow()`:
- `w.+0x120 == NULL` (C1)
- `w.+0x20 == NULL` (C2)
- `w.+0x64` bit 28 (`WS_VISIBLE`) clear (C3)
- `w.+0x88 != 0` (C4, Flip3D policy not `DWMFLIP3D_DEFAULT`)
- `!(ex & (WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE)) == 0 && hwnd != desktopReplacementHwnd` (C5): `(ex & 0x8000080) != 0 && (ex & 0x40000) == 0 && hwnd != CWindowList+0x1D8`
- `!v6` (C6)
- `(ex & WS_EX_APPWINDOW 0x40000) == 0 && w.+0x1A8 (owner) != NULL` (C7: owned windows need `WS_EX_APPWINDOW`)
- OpenDWM (PORT10), not in the original: the window is cloaked (`w.+0x1D4 & 0x20`). A shown, cloaked window has its
  visual and the `WS_VISIBLE` style (`CWindowList.md`, `CloakChange`), so C1 and C3 would let it in; 10240 has no
  Flip3D and leaves cloaked windows out of its other views of the desktop.
- OpenDWM (PORT10), not in the original: the window is a child (`w.+0x64 & WS_CHILD`). 10240 gives layered child
  windows sprites of their own (each UWP frame's `Windows.UI.Core.CoreWindow` and `ApplicationFrameInputSinkWindow`),
  so they are in `CWindowList` beside the top-level windows. Their frame's card shows their content, and alone they
  were empty cards. `ShouldBeHidden` still holds for them, so the view hides them and restores them on exit with the
  other shown windows. Windows 7 gives no child window a sprite.

### `static bool CFlip3D::ShouldBeHidden(const CWindowData* w)` — 0x7FF72FD24BC
`hwnd(w.+0x28) != NULL && (w.+0x1D0 & 1) && w.+0x88 == 0`.

### `bool CFlip3D::IsVisibleInView(const Flip3DWindow* fw)` — 0x7FF72FD24E4
With `cur63 = m_pFlipCur63`, `cur64 = m_pFlipCur64`, `f = m_flags224`:
```
if (fw->+0x68 (inSet byte)) {
  if (fw == cur63) goto L5;
  if (fw != cur64) return true;
}
if (fw == cur63) { L5: if (f & 0x10) goto L6; return true; }
L6: return (fw == cur64 && (f & 0x10));
```
In words: window is visible if it is in the visible set (`+0x68`) and not one of the two rotation windows; `cur63` is visible unless a rotation is in progress; `cur64` is visible only while a rotation is in progress.

### `bool CFlip3D::AreAllQualifiedWindowsVisible(void) const` — 0x7FF72FD2530
`m_windowCount <= m_maxVisible`.

### `Flip3DWindow* CFlip3D::WindowBeingFlipped(void)` — 0x7FF72FD2550
`(m_flags224 & 8) ? cur64 : cur63`.

### Camera and model setup

### `void CFlip3D::InitializeModelAndCamera(void)` — 0x7FF72FD2570
Writes the constants `+0x2B4..+0x2FC` listed in the layout table (dwords 173..191). These are not computed; they are the static tuning. See the "Constants" section.

### `void CFlip3D::UpdateMonitorRect(void)` — 0x7FF72FD3824
1. `GetMonitorInfoW(MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY))`. Store `rcWork` as doubles: `m_waLeft = rcWork.left`, `m_waTop = rcWork.top`, `m_waWidth = max(0, right-left)`, `m_waHeight = max(0, bottom-top)`. On failure: zero the four doubles (`memset(+0x228, 0, 0x20)`).
2. `m_flags224 |= 4` (monitor dirty for `UpdateScene3D`); `SetDirtyFlags(0x4000)`.
3. `CVisual::SetSize(this, {(int)m_waWidth, (int)m_waHeight})` (vslot 7).
4. For each window in the list (head→back): `Flip3DWindow::OnOriginalRectUpdated(fw, this, NULL)`.
5. If visual A (+0xE8) exists: `CVisual::ClearInstructions(A)` (MIL 0x73E on failure).

### `HRESULT CFlip3D::UpdateScene3D(void)` — 0x7FF72FD3F48
1. If `m_pScene3D` is null: `CResource::Create(1, channel, &m_pScene3D)`. Else if `(m_flags224 & 4) == 0`: return (no change). Fail: MIL 0x823.
2. `m_flags224 &= ~4`.
3. MILCMD 122 (0x34 bytes): `{ u32 cmd = 122; u32 0; double work[4] (copy of +0x228..+0x247); u32 handle(m_pWindowListRes)->+0x18; u32 handle(m_pCamera)->+0x18; u32 0 }` sent to `m_pScene3D`. Fail: MIL 0x831.

### `HRESULT CFlip3D::UpdateCamera(void)` — 0x7FF72FD4044
Builds the camera and sends it as MILCMD 123 (`0x8C` bytes: `u32 cmd = 123; u32 0; float view[16]; float proj[16];`).

1. Create `m_pCamera` (type 3) if null (MIL 0x84E).
2. `progress = m_pEnterExitTimeline ? (finished ? CLivePreview::ms_opacityGlassSheet : GetCurrentValue()) : ms_opacityGlassSheet`. The value is called `CV` below. (`ms_opacityGlassSheet` = 1.0f, confirmed.)
3. Matrix chain (row vectors, `Src = Src × X`; D2D helpers follow D3DX conventions):
   ```
   Src  = Translation(0, 0, 1)                                  // pivot
   Src  = Src × RotationYawPitchRoll(yaw = CV*0.4363323, pitch = CV*0.0872665, roll = CV*0.0610865)
   Src  = Src × Translation(0, 0, -1)                           // pivot back
   Src  = Src × Translation(+1.1*CV, -0.35*CV, -0.35*CV)        // from m_camOffset
   Src  = Src × LookAtRH(eye=(0,0,1), at=(0,0,0), up=(0,1,0))
   ```
   (The `+1.1` and `-0.35` come from `-(CV * (-1.1))` and `-(CV * 0.35)`; the decompile negates via XOR with the sign mask.)
4. Projection: `s = CV*1.15 + (1 - CV)`; `Proj = PerspectiveRH(w = s, h = s, zn = 1.0, zf = 50.0)`.
5. Send MILCMD 123: `Src` at +0x08 (view), `Proj` at +0x48 (projection), total 0x8C bytes (fields +0x04 reserved = 0). Fail: MIL 0x8A6.
6. On success: `if (!D2DMatrixInverse(m_matEyeToWorld, NULL, Src)) D2DMatrixIdentity(m_matEyeToWorld)`; `m_matView = Src`; `m_matProj = Proj`.

### `HRESULT CFlip3D::UpdateDesktopWash(void)` — 0x7FF72FD43B0
`v = (m_pEnterExitTimeline && !finished) ? GetCurrentValue() * 0.5 : 0.5`; `ResourceHelper::CreateOrUpdateDouble(v, &m_pWashOpacity)` (MIL 0x8CE).

### `HRESULT CFlip3D::EnsureInstructions(void)` — 0x7FF72FD3D48
1. If visual A has instructions (`+0xD8` count nonzero): skip to step 4.
2. If `m_pWashOpacity` is null: `ResourceHelper::CreateOrUpdateDouble(0.0, &m_pWashOpacity)`.
3. Visual A gets `CRectangleInstruction`: `rect = (vs.left, vs.top, vs.width, vs.height)` as doubles (CDesktopManager +0x280..+0x28C), `SetSolidFill(color = stru_7FF72FE4550, opacity = 1.0, res = m_pWashOpacity)`, `AddInstruction(A, instr)`. Errors 0x804, 0x805, 0x807.
4. Visual B: if it has no instructions: `CDrawScene3DInstruction::Create(m_pScene3D, &instr)`; `AddInstruction(B, instr)` (MIL 0x80C / 0x80D).

### `HRESULT CFlip3D::UpdateStructure(void)` — 0x7FF72FD4430
Rebuilds window ordering and sends the window list (MILCMD 124).

1. Walk the list from tail (front) toward head: `QualifiesForView(w)` must hold; otherwise `DestroyWindow(this, w)`.
2. Walk tail→head with a depth counter `d` starting at 0: `w.+0x5C = d; d--`; `w.+0x68 (inSet) = (w.+0x5C > -m_maxVisible)`. So the tail is depth 0 (front), and the 10 frontmost windows are in the visible set.
3. `SetDirtyFlags(0x4000)`.
4. Collect resources: for each window from head→tail with `IsVisibleInView(w)` and `(w != WindowBeingFlipped() || !(flags224 & 0x10))`: `Flip3DWindow::EnsureResources(w, mirror, &res)` and append `res` to the local array (MIL 0xBB on growth failure).
5. The rotating window `WindowBeingFlipped` (when `cur64` and bit 0x10): `EnsureResources`; if bit 3 set it is appended at the end, else inserted at index 0.
6. `m_pWindowListRes` (type 5) is created on first use (`CResource::Create(5, channel, &m_pWindowListRes)`, MIL 0x941).
7. Build the handle array: `[ambientLight.handle, w0.handle, w1.handle, ...]` where `ambientLight = CDesktopManager::GetSharedAmbientLight()`.
8. `CResource::SendWithData(m_pWindowListRes, {u32 124, 0, 0, u32 byteCount}, 0x10, handles, byteCount)` (MIL 0x959).
9. Release the local references.

### `void CFlip3D::GetWorldFromParametric(float t, Flip3DWindow* fw)` — 0x7FF72FD4A78
Writes `fw->+0x30` (world position x,y,z) and adjusts `fw->+0x34 -= fw->+0x48`; copies 8 bytes `fw->+0x44..0x4B` into `fw->+0x3C..0x43`. The position is a **quadratic Bézier** through the control points `A` = `m_vecA` (+0x2B4), `B` = `m_vecB` (+0x2C0), `C` = `m_vecC` (+0x2CC). Recovered from the asm; Hex-Rays lost the scalars because `t` and `1-t` stay in `xmm0`/`xmm4` across the `D2DVector3::operator*` calls, which only clobber `xmm1..xmm3`:
```c
float u = 1.0f - t;                          // 1.0f = ms_opacityGlassSheet
D2DVector3 P = A*u*u + B*2.0f*t*u + C*t*t;   // evaluated as ((A*u)*u + ((B*2)*t)*u) + (C*t)*t; 2.0f = dword_7FF72FE3820
fw->m_pos = P;                               // +0x30..+0x38
*(UINT64*)&fw->+0x3C = *(UINT64*)&fw->+0x44; // copy the normalized size (2 floats) to the quad extents
fw->m_pos.y -= fw->+0x48;                    // drop by the normalized height, so the window sits on the curve by its bottom edge
```
(The 2D enter/exit blend with `fw.+0x20/+0x24` happens in `UpdateModels`, not here.)

### `HRESULT CFlip3D::UpdateModels(void)` — 0x7FF72FD4B78
Per-window transform update, head→back (`v8 = S.Flink`).
1. `CV = m_pEnterExitTimeline ? (finished ? ms : GetCurrentValue()) : ms` (ms = `ms_opacityGlassSheet`).
2. `R = m_pRotateTimeline ? (finished ? ms : GetCurrentValue()) : ms` (rotation progress).
3. `N = clamp(m_windowCount, 5, m_maxVisible)` (`v7`).
4. For each window with `IsVisibleInView(w)`:
   - `idx = w.+0x5C`.
   - If `R == 1.0`: `v12 = idx`. Else:
     - if (`flags224 & 0x10`) and `w == WindowBeingFlipped()` and `w == cur64`: `idx' = (flags224 & 8) ? 1 : -m_windowCount`.
     - `v12 = (idx' + (flags224 & 8 ? -1 : +1)) * (1 - R) + idx' * R`.
   - `GetWorldFromParametric(this, t = 1 - (v12 - 0.5)/(-N), w)`, i.e. `t = 1 + (v12 - 0.5)/N`.
   - If `CV != 1.0`: 2D blend (position `w.+0x20/+0x24`, size `w.+0x28`, offset `w.+0x3C` etc.).
   - `Flip3DWindow::UpdateTransform(w)` (MIL 0x9FD).
   - `Flip3DWindow::UpdateAlpha(w, this, idx)` (MIL 0x9FE).

### Rotation and selection

### `void CFlip3D::StopRotation(void)` — 0x7FF72FD5084
If `m_pRotateTimeline` exists: `DeactivateTimeline(this, +0x210)`; `cur63 = cur64 = NULL`; `flags224 &= ~0x10`; `m_pRotateTarget = NULL`; if `m_state == 5` → `m_state = 4`; `SetDirtyFlags(0x1000)`.

### `HRESULT CFlip3D::RotateList(int delta)` — 0x7FF72FD50EC
`delta` is in wheel units (120 = one notch). Each call consumes at most one notch from the accumulator.
1. `m_wheelAccum += delta`.
2. If `delta == 0 && m_wheelAccum == 0 && m_lastRepeatVk != 0`: re-run the key (`ProcessKeyboardInput(true, m_lastRepeatVk, false)`).
3. If there is no active rotation timeline: `notches = m_wheelAccum / 120` (truncated); direction `sign = (notches > 0) ? 1 : (notches < 0 ? -1 : 0)`; `m_wheelAccum -= 120*sign`.
4. If `sign != 0` and the list is not empty-or-single:
   - `flags224` bit 3 = (sign < 0).
   - Pick the element to move: the front (tail) when moving "back", the back (head) when moving "forward"; the other end is the anchor. Unlink the moved element from its position and relink it at the opposite end (a single-step cyclic rotation of the z-order).
   - `cur63`/`cur64` = the moved element and its neighbour (order depends on bit 3).
   - `flags224 |= 0x10`; `ActivateTimeline(this, &+0x210, duration, 0.0f, 1.0f, linear)` where `duration = (m_state == 2 || m_state == 5) ? |m_rotStep (+0x2A8)| : 0.175` (`qword_7FF72FEA488`); on success `SetDirtyFlags(0x1000)`. (asm 0x7FF72FD5295..0x7FF72FD52E6)
5. Error: MIL 0xAC8 (delta path), 0xB0C (timeline).

### `HRESULT CFlip3D::BeginRotateToWindow(const Flip3DWindow* target)` — 0x7FF72FD4E34
Used by the Home key (state ≥ 4).
1. `m_wheelAccum = 0`.
2. If state == 5 and `target == m_pRotateTarget`: `StopRotation()`.
3. If state != 5 (or the rotation is not yet running): if the list is not empty-or-single and `front != target` and `front != NULL`:
   - `dFwd = DistanceBetween(front, target, dir=Flink)`, `dBack = DistanceBetween(front, target, dir=Blink)`. Direction `+1` if `dBack > dFwd` (steps = dFwd), else `-1` (steps = dBack).
   - If `steps != 0`: `state = 5`; `rate = min(qword_7FF72FEA488 (double), qword_7FF72FEA490 (double) / steps)`; `m_rotStep = (float)(dir * rate)`; `m_pRotateTarget = target`; `TickRepeatedRotate()` (MIL 0xA4F).

### `HRESULT CFlip3D::TickRepeatedRotate(void)` — 0x7FF72FD4F7C
1. If the rotation timeline is active and not finished: return.
2. State 2 (selecting): if `GetFrontWindow() != m_pSelectedWindow`: `RotateList(m_rotStep <= 0 ? -120 : +120)` (MIL 0xA78).
3. State 5 (rotating to target): if `GetFrontWindow() == m_pRotateTarget`: `m_pRotateTarget = NULL`, `state = 4`. Then `RotateList(0)` (MIL 0xA87) on this path, or `RotateList(m_rotStep <= 0 ? -120 : +120)` (MIL 0xA71) when still rotating.

### `HRESULT CFlip3D::SelectWindow(Flip3DWindow* fw)` — 0x7FF72FD537C
1. `BeginExitView()` (MIL 0xB45).
2. `CDesktopManager::EnableGlobalInputHooks(0)`.
3. If `fw`: if `fw.window` is minimized (bit 29): `PostThreadMessageW(event thread, WM_USER+3 = 0x403, fw.hwnd)`. Else if `fw.hwnd == desktopReplacementHwnd`: `FindWindowW(L"Shell_TrayWnd")` and `PostMessageW(tray, 0x579, 1, 0)` (show desktop, guess).
4. `m_pSelectedWindow = fw`.
5. If `fw != GetFrontWindow()`: `steps = DistanceBetween(front, fw, dir=Blink)`; `state = 2`; `m_rotStep = -0.25f / steps`; `TickRepeatedRotate()` (MIL 0xB71).

### `HRESULT CFlip3D::SelectFrontWindow(void)` — 0x7FF72FD54D0
`SelectWindow(GetFrontWindow())` (MIL 0xB82).

### `Flip3DWindow* CFlip3D::GetFrontWindow(void)` — 0x7FF72FD5330
`(S.Blink != S) ? S.Blink - 8 : NULL` (the tail, i.e. front-most).

### `Flip3DWindow* CFlip3D::GetBackWindow(void)` — 0x7FF72FD5358
`(S.Flink != S) ? S.Flink - 8 : NULL` (the head, i.e. back-most).

### `int CFlip3D::DistanceBetween(const Flip3DWindow* a, const Flip3DWindow* b, bool forward)` — 0x7FF72FD2390
Counts the steps from `a` to `b` following `Flink` if `forward` else `Blink`, excluding the sentinel. (The arguments were passed as `this, a, b, dir` in the decompile; the `this` argument is the CFlip3D.)

### `unsigned int CFlip3D::GetWindowByIndex(int)` — 0x7FF72FD55D0
From the front window, walks `n` steps (Flink direction, skipping the sentinel) and returns the window, or NULL when out of range.

### `static void CFlip3D::NormalizeWindowSize(D2DVector2* v, const MilPointAndSizeD* workArea)` — 0x7FF72FD5510
Recovered from the asm. `W = (float)workArea.width`, `H = (float)workArea.height`; reads the CFlip3D instance through `s_pDesktopManagerInstance->+0x2A8` (the function is static).
```c
if (v->x > W || v->y > H)                         // fit inside the work area, keeping aspect ratio
    *v *= min(W / v->x, H / v->y);
float u = max(v->x / W, v->y / H);                // 0..1: how much of the work area the window fills
float s = D.x*(1-u)*(1-u) + 2.0f*D.y*u*(1-u) + D.z*u*u;   // quadratic Bézier, D = m_vecD (+0x2D8) = (1.0, 0.85, 0.75)
*v *= s;                                           // small windows keep their size, full-size ones shrink to 75%
```

### Input

### `HRESULT CFlip3D::ProcessKeyboardInput(bool down, uint vk, bool repeat)` — 0x7FF72FD2FF0
Key down (`down == true`):
- `m_lastRepeatVk (+0x2B0) = vk` when `repeat`.
- `v11 = (state == 1) || (state >= 4)` (keys accepted while entering or in view). When `repeat` and a rotation timeline is still running or `m_wheelAccum != 0`, the key is ignored.
- `flags224 bit 1 = (vk == 91 || vk == 92)` (Win key down).
- VK_TAB (9): direction `+120` unless Shift is down (`GetKeyState(VK_SHIFT=16)`) → `-120`. VK_LEFT (37) / VK_RIGHT (39) / VK_UP (38) / VK_DOWN (40) → `RotateList(±120)` (direction depends on RTL mirror bit `+0x54 bit 0`). The rotation keys all go through the same code path (`LABEL_19`).
- VK_RETURN (13): if state ≥ 4: `SelectFrontWindow()` (MIL 0x5C1).
- VK_HOME (36): if state ≥ 4: `BeginRotateToWindow(m_pHomeWindow)` (MIL 0x5BA).
- VK_ESCAPE (27): `BeginExitView()` (MIL 0x5F5).
Key up (`down == false`):
- `if (m_lastRepeatVk == vk) m_lastRepeatVk = 0`.
- Win key (91/92) released: if `sticky` or the other Win key is still down → if `!(flags224 & 2)`: return; else `BeginExitView()`. Otherwise (no sticky, both Win keys up): `SelectFrontWindow()` (MIL 0x5E4). This is the Win+Tab "release to choose" behaviour.

### `HRESULT CFlip3D::ProcessMouseMove(const POINT& pt, bool isButton, uint mkFlags)` — 0x7FF72FD3248
Only when state ≥ 4.
- `hit = HitTest3DScene(pt)` (always computed).
- If `isButton`:
  - press (`mkFlags & MK_LBUTTON`): `m_pPressedWindow = hit`.
  - release: if `m_pPressedWindow != NULL`: if `hit == m_pPressedWindow` → `SelectWindow(hit)` (MIL 0x620); clear `m_pPressedWindow`; return. Otherwise (release outside) → `BeginExitView()` (MIL 0x628).

### `HRESULT CFlip3D::ProcessMouseWheel(int delta, bool horizontal)` — 0x7FF72FD3318
When state == 3 or ≥ 4 (decompile: `v3 >= 4 || v3 == 1`): if `horizontal && RTL` → negate. If `|(delta + m_wheelAccum) / 120| < 5` → `RotateList(delta)` (MIL 0x643).

### `Flip3DWindow* CFlip3D::HitTest3DScene(const POINT& pt)` — 0x7FF72FD33A4
1. Work-area normalized point: `nx = (pt.x - (m_waLeft - m_vsLeft)) / m_waWidth - 0.5` (x mirrored as `m_waWidth - x` when RTL); `ny = -((pt.y - (m_waTop - m_vsTop)) / m_waHeight - 0.5)`.
2. Ray origin `eye = TransformCoord((0,0,0), m_matEyeToWorld)`; near point `p = TransformCoord((nx*s, ny*s, -1), m_matEyeToWorld)` with `s = m_camFovScale` (1.15, full-view value). Direction `d = normalize(p - eye)`. Both transforms use `m_matEyeToWorld` (confirmed: `r8 = this+0xF8` is set once and `D3DXVec3TransformCoord` only reads `r8`, 0x7FF72FD345A).
3. Walk the list tail→head (front-most first). For each `IsVisibleInView(w)`: intersect the ray with the two triangles of the window quad, built from `w.+0x30` (base position), `w.+0x3C` (dx) and `w.+0x40` (dy). A hit on a minimized window (`+0x64` bit 29) or one without a clip resource (`+0x100` NULL) counts directly; otherwise, if the window has a region (`GetWindowRgnEx(hwnd, rgn, 1)` non-zero), require `PtInRegion` at the barycentric point mapped through `GetMonitorToWorldTransform`. First hit wins.

### Timelines

### `HRESULT CFlip3D::ActivateTimeline(CTimeline<float>** slot, double duration, float start, float end)` — 0x7FF72FD2D80
(Decompiled signature has 5 arguments; the 5th is the `end` float passed as int bits.)
1. If `*slot != NULL`: return S_OK (already running).
2. ETW `UdwmAnimation_Start` (`Template_qp`, arg 5 for slot 520, 6 for slot 528) if enabled.
3. `obj = WPF heap Alloc(56)`; `CTimelineBase::CTimelineBase(obj, duration)`; `obj->+0x28 = start (float)`; `obj->+0x2C = end - start`; `obj->+0x30 = 0`; `obj.vptr = CTimeline<unsigned int>::vftable` (COMDAT-folded; actually `CTimeline<float>`). Fail: `E_OUTOFMEMORY` (MIL 0x514).
4. `*slot = obj`; `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)` (so `OnGlobalTimeUpdated` ticks run).

### `HRESULT CFlip3D::DeactivateTimeline(CVisual* this, CTimeline<float>** slot)` — 0x7FF72FC04B8
If `*slot`: ETW `UdwmAnimation_Stop` (5 for 520, 6 for 528) if enabled; `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`; `Release(*slot)`; `*slot = NULL`.

### Per-frame update

### `virtual HRESULT CFlip3D::OnGlobalTimeUpdated(void)` — 0x7FF72FD379C
`SetDirtyFlags(0x4000)`; if the enter/exit timeline (+0x208) exists: `SetDirtyFlags(0x2000 | 0x8000)`. If `m_flags224 & 0x10` and `m_pRotateTimeline` exists and `GetCurrentValue() > 0.5`: clear `flags224` bit 4 and `SetDirtyFlags(0x1000)`.

### `HRESULT CFlip3D::ValidateVisual(void)` — 0x7FF72FD3998 (vslot 3)
Processes the dirty word. Order:
1. `0x1000` → `UpdateStructure()`; clear bit.
2. `0x2000` → `UpdateCamera()`; clear bit.
3. `0x8000` → `UpdateDesktopWash()`; clear bit.
4. `0x0080` → `Validate()` on each window's SWR (+0x60). Clear bit.
5. `0x4000` → `UpdateModels()`, `UpdateScene3D()`, `EnsureInstructions()`; then:
   - enter/exit timeline finished → `DeactivateTimeline(520)`; state 1 → 4 and `NotifyWinEvent(EVENT_SYSTEM_SWITCHSTART=0x14, hook, 0, 0)` + `NotifyWinEvent(EVENT_OBJECT_FOCUS=0x8005, hook, OBJID_CLIENT=-4, CHILDID_SELF=1)`; state 2 or 3 → `ImmediateExitView()`.
   - rotation timeline finished → `DeactivateTimeline(528)`; if `flags224 & 0x10` → `SetDirtyFlags(0x1000)`; clear `cur63`, `cur64`, `flags224 & ~0x10`; if state 2 or 5 → `TickRepeatedRotate()`; else `RotateList(0)` + `NotifyWinEvent(0x8005, hook, -4, 1)`.
   - re-run 0x2000 (`UpdateCamera`), 0x1000 (`UpdateStructure` + `UpdateModels`); clear 0x4000.
6. 0x0080 again.
7. `CVisual::ValidateVisual(this)` (MIL 0x7E9).

## Constants, strings, registry values, messages

### Enumerations

| Name | Values |
|---|---|
| `m_state` (+0xE4) | 0 Idle, 1 Entering, 2 Selecting, 3 Exiting, 4 Active, 5 Rotating to target |
| `m_flags224` (+0xE0) | bit 0x01 sticky, 0x02 win-key down, 0x04 monitor dirty, 0x08 rotation backward, 0x10 rotation (528) in progress |
| CVisual dirty bits used | 0x0080 SWR validate, 0x1000 structure, 0x2000 camera, 0x4000 models/scene3D, 0x8000 wash |
| `CFlip3D` ctor | `m_maxVisible = 10` |

### Window messages sent by CFlip3D (to the event thread unless noted)

| Value | Purpose |
|---|---|
| 0x403 (WM_USER+3) | `SwitchToThisWindow(hwnd)` on exit (`ImmediateExitView`, `SelectWindow` for minimized windows) |
| 0x404 (WM_USER+4) | `SetForegroundWindowAsync` (posted to hook window) |
| 0x579 | to `Shell_TrayWnd` when the desktop replacement is selected (guess: show-desktop) |

### Events (`NotifyWinEvent`)

| Event | Value | Where |
|---|---|---|
| EVENT_SYSTEM_SWITCHSTART | 0x0014 | enter finished (state 1 → 4) |
| EVENT_SYSTEM_SWITCHEND | 0x0015 | `BeginExitView` |
| EVENT_OBJECT_FOCUS | 0x8005 | after rotation step, enter finished |

`NotifyWinEvent(event, hookHwnd, OBJID_CLIENT=-4, CHILDID_SELF=1)`.

### Win32 constants

| Value | Meaning |
|---|---|
| 0x80070032 | `ERROR_NOT_SUPPORTED`, returned by `EnterView` gate |
| 0x400000 | `WS_EX_LAYOUTRTL`, read with `GWL_EXSTYLE (-20)` |
| 0x10000000 (bit 28) | `CWindowData+0x64` `WS_VISIBLE` |
| 0x20000000 (bit 29) | `CWindowData+0x64` `WS_MINIMIZE` (used for the `SwitchToThisWindow` path and `HitTest`) |
| 0x08000000 | `WS_EX_NOACTIVATE` (within the cached ex-style at `CWindowData+0x68`) |
| 0x00000080 | `WS_EX_TOOLWINDOW` |
| 0x00000008 | `WS_EX_TOPMOST` (bit 3 of `CWindowData+0x68`) |
| 0x00040000 | `WS_EX_APPWINDOW` |
| 0xF140 | `SC_SCREENSAVE` (WM_SYSCOMMAND) → exit view (in `DwmInputWndProc`) |
| 91 / 92 | VK_LWIN / VK_RWIN |
| 9, 13, 27, 36, 37–40 | VK_TAB, VK_RETURN, VK_ESCAPE, VK_HOME, arrows |
| 120 | one wheel notch |

### Floats and doubles

| Name | Value | Used in |
|---|---|---|
| `dword[173..181]` vectors A, B, C | see layout table | `GetWorldFromParametric` |
| `dword[182..184]` vector D | (1.0, 0.85, 0.75) | consumer not recovered |
| `dword[185..187]` vector E | (-1.1, 0.35, 0.35) | `UpdateCamera` translation |
| `dword[188..190]` angles | (5°, 25°, 3.5°) in radians (0.0872664600610733, 0.4363323152065277, 0.06108652427792549) | `UpdateCamera` rotation |
| `dword[191]` | 1.149999976158142 | `UpdateCamera` projection; `HitTest3DScene` |
| `qword_7FF72FEA1F8` (double, `.data`) | enter/exit duration = **0.25** s | `BeginExitView`, `EnterViewEncrypted` |
| `qword_7FF72FEA488` (double, `.data`) | max rotation rate = **0.175** | `BeginRotateToWindow` |
| `qword_7FF72FEA490` (double, `.data`) | rotation budget = **0.75** (divided by the step count) | `BeginRotateToWindow` |
| `CLivePreview::ms_opacityGlassSheet` (float, 0x7FF72FE2888) | 1.0f (confirmed) | idle progress value; enter/rotate end value |
| `stru_7FF72FE4550` (D3DCOLORVALUE, `.rdata`) | solid-fill color for visual A = `{r=0, g=0, b=0, a=1}` (opaque black) | `EnsureInstructions` |
| `FLOAT_N1_0` | -1.0f | near-plane z in `HitTest3DScene` |
| `_mask__NegFloat_` | 0x80000000 | sign flip in `UpdateCamera` |
| `_mask__AbsDouble_` | 0x7FFFFFFFFFFFFFFF | `|x| >= 1.19e-6` test in `UpdateAlpha` (0x0000011920929 = 1.1920929e-6) |

### ETW

Provider `Microsoft_Windows_Dwm_UdwmHandle`. Events: `UdwmAnimation_Start` (`Template_qp`, 5 = enter/exit timeline 520, 6 = rotation 528), `UdwmAnimation_Stop` (same ids), `Flip3dInvoked` via `CDwmWinSqm::Flip3dInvoked`.

### Resource and command payloads

| Command | Size | Layout | Sent to |
|---|---|---|---|
| 122 (0x7A) | 0x34 | `{u32 cmd; u32 0; double work[4] (+0x228..+0x247); u32 windowListHandle (+0x28); u32 cameraHandle (+0x2C); u32 0 (+0x30)}` | `m_pScene3D` |
| 123 (0x7B) | 0x8C | `{u32 cmd; u32 0; float view[16] (+0x08); float proj[16] (+0x48)}` | `m_pCamera` |
| 124 (0x7C) | 0x10 + 4·N | `{u32 cmd; u32 0; u32 0; u32 byteCount}` + handle array | `m_pWindowListRes` (`SendWithData`) |

Resource type ids created here: 1 (Scene3D), 3 (camera), 5 (window list), plus the double resource (ResourceHelper) and the rectangle instruction.

### Timeline object

`CTimeline<float>` allocated 56 bytes from the WPF heap; `CTimelineBase(duration)` base; `+0x28` start (float); `+0x2C` delta (end - start); `+0x30` dword 0. Value = `start + delta * progress` (progress from the base). `IsFinished()` on the base.

## Relationships

- **Created by:** `CDesktopManager::Initialize` (one per process; pointer kept at `CDesktopManager+0x2A8`). Released in `~CDesktopManager` (through `ImmediateExitView` first).
- **Driven by:** `CDesktopManager` — `ProcessInput` (key/mouse), `HandleThreadMessage` (hotkey start/stop), `DwmInputWndProc` (WM_ACTIVATE, WM_GETOBJECT, WM_APPCOMMAND, SYSCOMMAND, WINDOWPOSCHANGED), `UpdateSettings` (`OnDisplayChange`), `CDesktopManager::UpdateGlobalTime` (`OnGlobalTimeUpdated` via vslot 12).
- **Window events from:** `CWindowList` (`OnWindowCreate/Destroy/ShowHide/OwnerChanged/MoveSize`). Also `CWindowData::SetInFlip3D`, `HideWindow`, `RestoreWindow`, `CWindowData` `+0x64/+0x68/+0x88/+0x1D0`.
- **Owns:** `Flip3DWindow` entries (generic table), the `CTimeline<float>` objects, `CVisual`s A/B, CResources (Scene3D, camera, window list, wash double), D2D matrices.
- **Uses:** `CVisual` (Create, AddChild, RemoveChild, RemoveAllChildren, AddInstruction, ClearInstructions, SetSize, SetRTLMirror, SetDirtyFlags, DisableZBuffer/DisablePrefiltering/…, SetInterpolationMode, ValidateVisual), `CTopLevelWindow3D::SetHighSchedulerPriority`, `CDwmWinSqm::Flip3dInvoked`, `CWindowData::SetInFlip3D`, `CResource::Create/Send/SendWithData`, `ResourceHelper::CreateOrUpdateDouble`, `CRectangleInstruction`, `CDrawScene3DInstruction`, `CSecondaryWindowRepresentation::Validate` (via Flip3DWindow), `D2DMatrix*` / `D2DVector*` helpers, `Flip3DWindow::*`.

## Re-implementation notes

- **Two lists, one table.** The window order is the circular `LIST_ENTRY` list at `+0x248` (links live at `Flip3DWindow+0x08/+0x10`). The generic table at `+0x258` owns the `Flip3DWindow` memory (112 bytes) and is keyed by `CWindowData*` at `Flip3DWindow+0x18`. Removing from one without the other breaks lookups.
- **Head is back, tail is front.** `AddNewWindowToBack` inserts at the head; `GetFrontWindow` returns the tail; `UpdateStructure` assigns depth 0 to the tail. Keep this orientation or the 3D layout is mirrored.
- **Pointer arithmetic everywhere.** Hex-Rays shows `(v - 8)` for `LIST_ENTRY` → `Flip3DWindow` conversions; in C++ use the `Flip3DWindow` base and a member `LIST_ENTRY` at +0x08.
- **Camera matrices are row-vector D3DX-style.** `D2DMatrixMultiply(out, a, b)` = `a × b`; `D3DXVec3TransformCoord` = `v × M` with `w` divide.
- **MILCMD 123 layout** is fixed (0x8C bytes, view at +0x08, proj at +0x48). dwmcore reads it, so keep the exact offsets.
- **Dirty-flag discipline.** `EnterViewEncrypted` sets 0x6000 before creating visuals; `UpdateMonitorRect` sets 0x4000; `OnGlobalTimeUpdated` sets 0x4000 and optionally 0x2000|0x8000. `ValidateVisual` clears each bit when it finishes its step.
- **Timelines are registered.** `ActivateTimeline` calls `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)`; `DeactivateTimeline` unregisters. The count of registered visuals (`dword[196]`) gates `UpdateGlobalTime`'s per-visual calls and `CheckForActiveAnimations`.
- **Quirks to keep:** `EnterViewEncrypted` returns 1 (not an HRESULT) after a failed chain, and `UpdateStructure`'s second loop builds the `(0,0,…)` depth values from INT_MAX-initialized `Flip3DWindow.+0x5C`.
- **Constant tables** (`+0x2B4..+0x2FC`) are written by `InitializeModelAndCamera` every time the view is entered. Keep them as data (they are not computed).
- **Hit-test model.** The window quad is two triangles in the world plane. Corners are `base = w.+0x30` plus `(dx,dy) = w.+0x3C/+0x40`. The two triangles are `(p, p+dx, p+dy)` and `(p+dx, p+dx+dy, p+dy)` (see open questions).

## Open questions
None open.

Resolved:
- ~~`GetWorldFromParametric` formula~~ resolved: quadratic Bézier (see the method).
- ~~`ActivateTimeline` arguments~~ resolved. Signature `(CTimeline<float>** slot /*rdx*/, double duration /*xmm2*/, float from /*xmm3*/, float to /*stack*/, InterpolationMode /*stack*/)`. Enter: `(+0x208, 0.25, 0, 1, 0)`. Exit (`BeginExitView`): `(+0x208, 0.25, 1, 0, 0)`. Rotate: `(+0x210, 0.175 or |rotStep|, 0, 1, 0)`.
- ~~HitTest second matrix~~ confirmed: `m_matEyeToWorld` (+0xF8).
- ~~HitTest triangle order~~ resolved (asm 0x7FF72FD3597..0x7FF72FD35E9): the three stack vertices start as `p = w.+0x30`; then `v1.x += dx`, `v2.y += dy`, giving `(p, p+dx, p+dy)`. For the second try `v0 = v1` and `v1.y += dy`, giving `(p+dx, p+dx+dy, p+dy)`. The walk goes from the list tail (front-most) to the head and stops at the first hit (`r13` tested at the loop top, 0x7FF72FD3523).
- ~~Vector D consumer~~ resolved: `NormalizeWindowSize` (window-size Bézier scale).
- ~~`qword_7FF72FEA1F8`, `qword_7FF72FEA488`, `qword_7FF72FEA490`, `stru_7FF72FE4550` values~~ resolved from the DLL (see the constants table). The three doubles live in writable `.data`, but every reference in the binary is a load (`movsd xmmN, cs:qword_...`), so they're effectively constants. Implement them as `static const double`.
- ~~Enter/exit durations~~ resolved: 0.25 s enter/exit, 0.175 s per rotation step, 0.75 s total rotation budget.
- ~~`EnterViewEncrypted` naming~~ resolved as far as the binary can tell: the body has no cryptography, and the public symbol is the only name there is, so it is kept. (Most likely the name of a code-obfuscation wrapper used around licensing-gated features; Flip3D is SKU-gated by `Flip3dAllowed`.)
- ~~`OnActivate` win-key test~~ resolved (see the method): RWIN then LWIN, with a `GetLastError` access check after each.
- ~~`CWindowData` field meanings~~ resolved from `CWindowData.md` (dwmredir's `IDwmWindow` getters): `+0x20` `m_hSprite`, `+0x28` `m_hwnd`, `+0x64` `m_dwStyle` (bit 28 `WS_VISIBLE`, bit 29 `WS_MINIMIZE`), `+0x68` `m_dwExStyle`, `+0x88` `m_flip3DPolicy` (`DWMFLIP3D_DEFAULT` 0, `EXCLUDEBELOW` 1, `EXCLUDEABOVE` 2), `+0x100` `m_pClipResource`, `+0x120` `m_pTopLevel`, `+0x1A8` `m_pOwner`, `+0x1D0` `m_flags0` (bit 0 visible). The `+0x210` in an earlier draft of `QualifiesForView` was a conversion slip for `+0x1A8` (asm 0x7FF72FD248F).
- ~~State 5 reachability~~ resolved: state 5 (rotating to a target) always ends. It is left by `TickRepeatedRotate` once the target is in front (→ 4), by `StopRotation` (→ 4), which `RemoveWindowFromView` calls when the target window goes away (asm 0x7FF72FD2C42), and by `BeginExitView`/selection (→ 3/2). Each tick in state 5 rotates the cyclic list one step towards the target, so the target reaches the front after at most `count - 1` steps.

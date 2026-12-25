# CWindowArrangementTransition

**Base:** none (plain object, not a `CBaseObject`) · **Implements:** none · **Size:** 0x20 bytes (32), allocated from `WPF::g_pProcessHeap` (vslot +0x08) in `CWindowList::...` (`CWindowList.c` line 5301) and stored in `CWindowList+0x1D0` (`this[58]`)
**Source:** `../shared/dll/udwm/export/classes/CWindowArrangementTransition.c` (8 functions)

## Purpose
Implements the Aero Snap (window arrangement) transition. When the shell arranges a window (snaps it, moves it into a new position), `CWindowList` forwards the start, continue and end notifications here. The transition places a glass sheet (`CAnimatedGlassSheet`) and a ripple (`CRippleEffect`) directly beneath and above the window's top-level visual in the desktop's visual tree, animates the sheet from the grab point to the window's new rectangle while fading it in, and fades it out at the end. There is one transition object per `CWindowList`; it tracks at most one window at a time (`+0x10` HWND, `+0x18` active flag).

The transition is driven entirely by notifications (`MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION`). Each notification carries the window handle, the target rectangle and the grab point. Timing comes from the two animations' own timelines, which tick on the desktop's global clock.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CAnimatedGlassSheet* | m_pSheet | Created by `EnsureAnimationObjects` (480-byte object). Released in dtor |
| +0x08 | CRippleEffect* | m_pRipple | Created by `EnsureAnimationObjects` (368-byte object, `CRippleEffect::CRippleEffect`). Released in dtor |
| +0x10 | HWND (QWORD) | m_hwnd | Window being arranged. Set to the notification's HWND at start; cleared at end and on destroy |
| +0x18 | BYTE | m_bActive | 1 between a successful start and the end notification |
| +0x20 | | | end of object |

Constructor: zeroes +0x00, +0x08, +0x10 and sets +0x18 = 0.

## Vtable
None.

## Notification layout used here
`MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION` (as read by these functions):

| Offset | Type | Use |
|--------|------|-----|
| +0x08 | HWND | window handle; looked up with `CWindowList::FindWindowDataByHwnd` (start) and stored in `m_hwnd` |
| +0x10 | RECT | target rectangle (`a2 + 16`). Used as the sheet's "to" rect (start) and as the new target (continue) |
| +0x20 | POINT | grab/start point (x at +0x20, y at +0x24). Used for the zero-size "from" rect and as the ripple origin |

## Methods

### `CWindowArrangementTransition::CWindowArrangementTransition()` — 0x7FF72FDE27C
Zeroes +0x00, +0x08, +0x10 and sets +0x18 = 0.

### `CWindowArrangementTransition::~CWindowArrangementTransition()` — 0x7FF72FDE298
Releases the sheet (+0x00) and ripple (+0x08) if non-null. Does not null them (the object is freed right after).

### `HRESULT CWindowArrangementTransition::EnsureAnimationObjects()` — 0x7FF72FDE2C8
Creates the two animation objects on first use.
1. `ch = CDesktopManager::s_pDesktopManagerInstance->+0x20` (the MIL channel; `GetChannel()`).
2. If `m_pSheet` is null:
   - `obj = HeapAlloc(480)`; `CAnimatedGlassSheet::CAnimatedGlassSheet(obj)` if allocated, else 0.
   - If created: `hr = obj->Initialize(ch)` (vslot +0x08). On success store in `m_pSheet` and take ownership; on failure release `obj`. `MilInstrumentationCheckHR(..., 0xF)` on failure.
   - On allocation failure: `hr = 0x8007000E` (E_OUTOFMEMORY) and `MilInstrumentationCheckHR(..., 0xF)`.
   - If `hr < 0`: `MilInstrumentationCheckHR(..., 0x2A)` and return `hr`.
3. If `m_pRipple` is null: `obj = HeapAlloc(368)`; `CRippleEffect::CRippleEffect(obj)`; `hr = obj->Initialize(ch)` (vslot +0x08); store in `m_pRipple` on success; errors reported with `0xF` and `0x2F`.
4. Return the HRESULT.

### `HRESULT CWindowArrangementTransition::OnWindowArrangementStart(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *n)` — 0x7FF72FDE470
1. `hr = 0`. `m_bActive = 0`.
2. `wd = CWindowList::FindWindowDataByHwnd(CDesktopManager+0x2A0 (`CWindowList*`), n->hwnd)`.
3. If `wd` and `ShouldShowTransition(wd)`:
   1. `EnsureAnimationObjects()` (on failure return, error `0x4E`).
   2. `parent = desk->m_pSceneRootVisual` (`CDesktopManager+0x60`). Confirmed in the asm (0x7FF72FDE4A8): the base register is `r9` = `s_pDesktopManagerInstance`, loaded before the `FindWindowDataByHwnd` call and still live after it (LTCG). It's the same root that window visuals are added to and removed from (`ImmediateDestroyWindow`).
   3. `CVisual::RemoveChild(parent, m_pSheet)` (error `0x53`); `CVisual::RemoveChild(parent, m_pRipple)` (error `0x54`).
   4. `CVisual::InsertChildBefore(parent, m_pSheet, wd->m_pTopLevel)` (error `0x55`) so the sheet sits **under** the window's top-level visual (`wd+0x120`).
   5. `CVisual::InsertChildAfter(parent, m_pRipple, wd->m_pTopLevel)` (error `0x56`) so the ripple sits **over** it.
   6. `from = RECT{n->x, n->y, n->x, n->y}` (zero-size rect at the grab point: left = right = `n+0x20`, top = bottom = `n+0x24`).
   7. If `CDesktopManager+0x1A` (BYTE, "animations enabled", guess) is 0:
      - `CAnimatedGlassSheet::StartRectAnimation(m_pSheet, &from, &n->rect, 0.000001)` (error `0x6B`);
      - `CAnimatedGlassSheet::UpdateAlphaAnimation(m_pSheet, 1.0f, 0.000001f)` (error `0x6C`).
   8. Else (animations enabled):
      - `StartRectAnimation(m_pSheet, &from, &n->rect, 0.2)` (error `0x5E`);
      - `UpdateAlphaAnimation(m_pSheet, 1.0f, 0.1f)` (error `0x5F`);
      - `CRippleEffect::Start(m_pRipple, &n->point, ms_animationDuration_NormalToGlass)` (error `0x60`).
   9. ETW (see Constants): `UdwmGlassSheetAnimation_Start` if its keyword gate passes; `UdwmRippleAnimation_Start` if the ripple's gate passes.
   10. `m_bActive = 1`; `m_hwnd = n->hwnd`.
4. Return `hr` (0 when the window was not shown or everything succeeded).

Note: when the transition is not shown, `m_bActive` stays 0 and `m_hwnd` keeps its previous value.

### `HRESULT CWindowArrangementTransition::OnWindowArrangementContinue(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *n)` — 0x7FF72FDE73C
If `m_bActive`:
- If `CDesktopManager+0x1A` is set: `CAnimatedGlassSheet::UpdateRectAnimation(m_pSheet, &n->rect, 0.2f)` (error `0x88`).
- Else: `UpdateRectAnimation(m_pSheet, &n->rect, 0.000001f)` (error `0x8C`).
- ETW `UdwmGlassSheetAnimation_Update` if its gate passes.
Return the HRESULT (0 when inactive).

### `HRESULT CWindowArrangementTransition::OnWindowArrangementEnd(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *n)` — 0x7FF72FDE808
If `m_bActive`:
- If animations enabled: `CAnimatedGlassSheet::UpdateAlphaAnimation(m_pSheet, 0.0f, 0.2f)` (error `0xA5`).
- Else: `UpdateAlphaAnimation(m_pSheet, 0.0f, 0.000001f)` (error `0xA9`).
- `m_hwnd = 0`; `m_bActive = 0`.
- ETW `UdwmGlassSheetFadeOut_Start` if its gate passes.
The sheet fades to 0 over 0.2 s (or instantly). Its visual is not removed here; that happens in `OnWindowDestroyed` (or when the sheet's `StopAnimation` hides it).

### `HRESULT CWindowArrangementTransition::OnWindowDestroyed()` — 0x7FF72FDE8E8
1. If `m_pSheet`: `CAnimatedGlassSheet::StopAnimation(m_pSheet)`, then the sheet's virtual `Hide` (vslot +0x68).
2. If `m_pRipple`: `CRippleEffect::Stop(m_pRipple)`.
3. `m_hwnd = 0`. Returns 0. (`m_bActive` is not cleared here.)

### `bool CWindowArrangementTransition::ShouldShowTransition(CWindowData *wd)` — 0x7FF72FDE928
Returns true only when all of these hold:
1. `wd+0x1D0` (BYTE) has neither bit `0x20` nor `0x40`.
2. `wd+0x1D0` has bit `0x01` set (the window is eligible for animation; same bit as `CLivePreview::_IsEligibleForLivePreview`).
3. `CDesktopManager+0x318` (DWORD) bit `0x10` is clear (a desktop-wide "no transitions" flag, guess).
4. The object at `CDesktopManager+0x2A8` has DWORD `+0xE4` equal to 0 (some competing mode, such as Flip3D or the magnifier, is not active; guess).
5. Not (`CLivePreview` at `CDesktopManager+0x2C8` has its active byte `+0xE0` set and `CLivePreview::_IsInLivePreview(wd)` is true).

## Constants, strings, registry values, messages
- Durations: `0.2` (animations enabled, rect and alpha), `0.1` (alpha on start), `0.000001` (animations disabled, every step), `ms_animationDuration_NormalToGlass` (ripple duration; `CLivePreview` static float at `.rdata` 0x7FF72FE434C, = 0.2f).
- Alpha targets: `1.0f` on start, `0.0f` on end.
- Animations enabled flag: `CDesktopManager+0x1A` (BYTE).
- HRESULT: `0x8007000E` (E_OUTOFMEMORY) on allocation failure.
- ETW provider `Microsoft_Windows_Dwm_UdwmHandle`; events `UdwmGlassSheetAnimation_Start`, `UdwmGlassSheetAnimation_Update`, `UdwmGlassSheetFadeOut_Start`, `UdwmRippleAnimation_Start`. Gate: provider enabled, level check, and keyword bitmask checks on the two globals `qword_7FF72FEA1C8` and `qword_7FF72FEA1D0`.
- `MilInstrumentationCheckHR` line numbers used as trace IDs: 0x2A, 0x4E, 0x53-0x56, 0x5E-0x60, 0x6B-0x6C, 0x88, 0x8C, 0xA5, 0xA9.

## Relationships
- Owned by `CWindowList` (`CWindowList+0x1D0`). `CWindowList::OnWindowArrangementStart`, `OnWindowArrangementContinue`, `OnWindowArrangementEnd` (`CWindowList.c` lines 1132-1151, 5321) forward to the three `On...` methods. The dtor is called from `CWindowList` cleanup (`CWindowList.c` line 3872). `OnWindowDestroyed` is called when a window goes away (`CWindowList.c` line 477).
- Uses `CAnimatedGlassSheet` (`CAnimatedGlassSheet.md`) and `CRippleEffect` (`CRippleEffect.md`).
- Uses `CVisual::RemoveChild`, `InsertChildBefore`, `InsertChildAfter` on the window's parent visual.
- Reads `CWindowData` fields `+0x120` (top-level), `+0x1D0` (flags) and `CLivePreview` state.

## Re-implementation notes
- The sheet must be inserted before the top-level visual and the ripple after it, in that order, or the glass is hidden behind the window. Keep the RemoveChild calls before the InsertChild calls, because the same visual is re-inserted.
- The two animation starts happen in a fixed order: rect first, then alpha, then ripple. The ripple `Start` is only in the animated branch.
- The disabled-animations branch uses `0.000001`, not 0; the animations still run once per frame and finish immediately. Do not special-case zero.
- `m_bActive` is the single gate for Continue and End. Start sets it only on success, End clears it.
- The notification struct is 0x28 bytes and ends with the grab point (`POINT ptGrab`, +0x20); the dispatcher checks no size. (It was missing from `src/DwmMessages.h` until layer 7.)

## Open questions
None open.

Resolved:
- ~~Parent visual~~ resolved: `CDesktopManager+0x60` (scene root), not `wd+0x60`.
- ~~`CDesktopManager+0x1A`~~ confirmed: `m_bMinAnimateEnabled = SPI_GETANIMATION.iMinAnimate != 0 && !(startupFlags1 & 1)`. It is the system "animate windows when minimizing and maximizing" setting, which gates every udwm transition.
- ~~`CRippleEffect::Start` duration type~~ resolved: `Start(const POINT*, float)` (mangled name), so the `COERCE_DOUBLE` is only Hex-Rays' rendering of a float passed in `xmm`. It gets 0.2f.
- ~~`CWindowData+0x1D0` bit 0x01~~ resolved: the same bit, "visible" (`IDwmWindow vt+0x38`, see `CWindowData.md`).

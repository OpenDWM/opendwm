# CAnimatedGlassSheet

**Base:** `CMesh2DVisual` (→ `CVisual`) · **Implements:** none · **Size:** 0x1E0 bytes (480), allocated from `WPF::g_pProcessHeap` in `CWindowArrangementTransition::EnsureAnimationObjects` (`CWindowArrangementTransition.c` line 48)
**Source:** `../shared/dll/udwm/export/classes/CAnimatedGlassSheet.c` (18 functions)

## Purpose
The glass "sheet" that Aero Snap / window arrangement uses as a transient visual. It is a rounded-rectangle glass region (a `CMesh2DVisual` made of 12 frame-border `CMeshImage` pieces plus one environment-map `CMeshImage` clipped to a round-rect `HRGN`). It can animate its own rectangle and its own opacity: `StartRectAnimation` interpolates the visual's offset and size from one rectangle to another, `StartAlphaAnimation` interpolates its opacity. Each animation owns a `CTimeline<float>` (see `CTimeline.md`), and both are advanced from the desktop's global clock through `RegisterGlobalTimer` (`CDesktopManager::RegisterForGlobalTimeChangeNotification`). The only creator is `CWindowArrangementTransition`, which drives it from the arrangement notifications (start / continue / end).

## Field layout
Offsets are bytes. CVisual and CMesh2DVisual fields are not documented here; the ones this class touches are listed.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | | `CAnimatedGlassSheet::vftable` @ 0x7FF72FE2E60 |
| +0x020..+0x067 | | | CMesh2DVisual / CVisual base (not documented here) |
| +0x068 | POINT | m_offset (CVisual) | Written by `CVisual::SetOffset` from `OnRectUpdated`; read as the "from" point in `UpdateRectAnimation` |
| +0x070 | SIZE | m_size (CVisual) | Written via the size vcall (`CVisual::SetSize`) from `OnRectUpdated`; read in `UpdateRectAnimation` |
| +0x0A0 | double | m_opacity (CVisual) | Current opacity. `UpdateAlphaAnimation` reads it as the "from" value (converted to float). `CVisual::SetOpacity` writes it |
| +0x108 | CMeshImage* [12] | m_frameImages[0..11] | 12 frame-border mesh images (the window-frame segments; see Initialize). Released in the dtor |
| +0x168 | CMeshImage* | m_envImage | Environment-map / glass image. Gets the viewport and the round-rect geometry (`OnEnvironmentMapUpdated`) |
| +0x170 | RECT | m_rectFrom | Start rectangle of the current rect animation (`StartRectAnimation` a2) |
| +0x180 | RECT | m_rectTarget | Requested target rectangle (`StartRectAnimation` a3). `UpdateRectAnimation` compares against it |
| +0x190 | RECT | m_rectAdjusted | Target rectangle after `AdjustTargetRect` (snapping and insets). This is what the animation finally lands on |
| +0x1A0 | CTimeline<float>* | m_pRectTimeline | Progress for the rect animation (start 0, delta 1.0f, linear). Released when finished or stopped |
| +0x1A8 | float | m_alphaFrom | Alpha animation start (`StartAlphaAnimation` a2) |
| +0x1AC | float | m_alphaTo | Alpha animation target (`StartAlphaAnimation` a3). `StopAnimation` hides the sheet when this is ~0 |
| +0x1B0 | CTimeline<float>* | m_pAlphaTimeline | Progress for the alpha animation (start = from, delta = to - from, linear) |
| +0x1C8 | int | m_insetLeft | Inset applied to rect left in `AdjustTargetRect` (`+= m_insetLeft`) and negated for the region in `OnEnvironmentMapUpdated` |
| +0x1CC | int | m_insetRight | `-=` on rect right; added to region width in `OnEnvironmentMapUpdated` |
| +0x1D0 | int | m_insetTop | `+=` on rect top; negated for region top |
| +0x1D4 | int | m_insetBottom | `-=` on rect bottom; added to region height |
| +0x1D8 | BYTE | m_globalTimerRegistered | 1 while registered with `CDesktopManager` for global time updates |
| +0x1D9 | BYTE | m_mirrored | When set, `OnEnvironmentMapUpdated` mirrors the x coordinate about the desktop (RTL) |
| +0x1E0 | | | end of object (480 bytes) |

Insets +0x1C8..+0x1D4 are the same four values that `CAnimatedGlassSheet::Initialize` writes (`this[114..117]`); see Methods, `Initialize`, for the derivation and its caveat.

## Vtable
Only the slots relevant to this class are listed. Slot offsets are in hex.

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FDC994 | `CAnimatedGlassSheet::`scalar deleting destructor'` |
| 1 | +0x08 | 0x7FF72FDCA68 | `CAnimatedGlassSheet::Initialize(MIL_CHANNEL*)` (overrides `CMesh2DVisual`'s) |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` (not overridden) |
| 3 | +0x18 | 0x7FF72FDDC18 | `CAnimatedGlassSheet::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FA3070 | `CMesh2DVisual::ValidateVisualPostSubgraph` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize(const SIZE*)` (called by `Hide` and `OnRectUpdated`) |
| 12 | +0x60 | 0x7FF72FDE260 | Symbol is `CRippleEffect::OnGlobalTimeUpdated`. Used here as the global-time hook of the sheet (see Open questions) |
| 13 | +0x68 | 0x7FF72FDCFD0 | `CAnimatedGlassSheet::Hide` |
| 15 | +0x78 | 0x7FF72FBF110 | `CMesh2DVisual::CloneVisualTree` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |

## Methods

### `CAnimatedGlassSheet::CAnimatedGlassSheet()` — 0x7FF72FDC96C
`CMesh2DVisual::CMesh2DVisual(this)`, then sets the vptr. No other initialisation; the owner zero-fills the allocation? (not verified: the caller does not memset, so the animation fields rely on `StopAnimation`-style initial state. Treat as open question.)

### `virtual CAnimatedGlassSheet::~CAnimatedGlassSheet()` — 0x7FF72FDC9D4
1. Set vptr. `UnRegisterGlobalTimer()`.
2. For `i = 0..11`: release `this[33+i]` (+0x108 + 8i) if non-null (no null-out).
3. Release `this[45]` (+0x168), then `this[54]` (+0x1B0, alpha timeline), then `this[52]` (+0x1A0, rect timeline). Note the order.
4. `CMesh2DVisual::~CMesh2DVisual`.

### `virtual HRESULT CAnimatedGlassSheet::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FDCA68
1. `hr = CMesh2DVisual::Initialize(this, ch)`; on failure `MilInstrumentationCheckHR(5, ..., 0x48)` and return it (the rest is skipped).
2. Read frame data: `frame = CTopLevelWindow::s_rgpwfWindowFrames[0]` (a `WindowFrame*`). For `i = 0..11`, `part = CTopLevelWindow::GetWindowFramePart(frame, 15 + i)` and the part's bitmap size (`part+0x18` as a QWORD of two ints) is scaled by the desktop DPI-like factors: `size.cx = (int)(cx * CDesktopManager+0x290)`, `size.cy = (int)(cy * CDesktopManager+0x298)` (double scales at desktop indices 82 and 83).
3. Compute the sheet insets and the 12 segment records. Recovered from the stack layout: step 2's loop writes the scaled sizes into a local `SIZE sz[12]` at `rsp+0x150`, which Hex-Rays split into the scalars `v111..v125`. Below, `cxN`/`cyN` = `sz[N]` = scaled size of frame part `15+N`.
   ```c
   // sheet insets (this+0x1B8..+0x1D4); +0x1C8..+0x1D4 are what AdjustTargetRect/OnEnvironmentMapUpdated use
   +0x1B8 = cx8 + cx2;    +0x1BC = cx3 + cx9;    +0x1C0 = cy10 + cy1;   +0x1C4 = cy6 + cy11;
   +0x1C8 = cx2;          +0x1CC = cx3;          +0x1D0 = cy1;          +0x1D4 = cy6;
   ```
   Segment records (24 bytes each at `rsp+0x30`): `{MARGINS insetFromParent (l, r, t, b); int cx; int cy}`. `X` = `0x7FFFFFFF` (unset):

   | i (part) | l | r | t | b | cx | cy |
   |---|---|---|---|---|---|---|
   | 0 (15) | −cx0 | X | −cy0 | X | cx0 | cy0 |
   | 1 (16) | 0 | 0 | −cy1 | X | X | cy1 |
   | 2 (17) | X | −cx2 | −cy2 | X | cx2 | cy2 |
   | 3 (18) | −cx3 | X | 0 | 0 | cx3 | X |
   | 4 (19) | X | −cx4 | 0 | 0 | cx4 | X |
   | 5 (20) | −cx5 | X | X | −cy5 | cx5 | cy5 |
   | 6 (21) | 0 | 0 | X | −cy6 | X | cy6 |
   | 7 (22) | X | −cy6 † | X | −cy7 | cx7 | cy7 |
   | 8 (23) | −(cx0+cx8) | X | −cy0 | −cy5 | cx8 | X |
   | 9 (24) | X | −(cx4+cx9) | −cy1 † | −cy6 | cx9 | X |
   | 10 (25) | −(cx0+cx8) | −(cx9+cx2) | −(cy10+cy1) | X | X | cy10 |
   | 11 (26) | −(cx5+cx8) | −(cx7+cx9) | X | −(cy6+cy11) | X | cy11 |

   So parts 15..22 are the inner ring (corners and edges hanging outside the sheet by their own size) and 23..26 the outer ring (left, right, top, bottom). † marks entries where the original uses a size from a different part than symmetry suggests (record 7 right = `−cy6`, confirmed in the asm at 0x7FF72FDCE02 from `r9d = cy6`; record 9 top = `−cy1`). They're probably equal for the stock theme. Reproduce them as-is.
4. For `i = 0..11`:
   - `hr = CMeshImage::Create(ch, &this[33+i])` (error: `MilInstrumentationCheckHR(5, ..., 0x8E)`, goto cleanup).
   - `CMesh2DVisual::AddMeshImage(this, img)`.
   - `CMeshImage::SetBitmapSource(img, GetWindowFramePart(frame, 15 + i))`.
   - `CMeshImage::SetInsetFromParent(img, &insets[i])` (24-byte records).
   - `SetSize` with the segment's cx and/or cy, only when the value is not `0x7FFFFFFF` (INT_MAX means "not set").
   - `CMeshImage::SetHiddenMargins(img, mask)` with `mask = (l == X ? 1 : 0) | (r == X ? 2 : 0) | (t == X ? 4 : 0) | (b == X ? 8 : 0)`. This confirms the `MeshHiddenMargins` bits: 1 = left, 2 = right, 4 = top, 8 = bottom.
5. Create the env image: `CMeshImage::Create(ch, &this[45])` (error `0xAF`), `SetBitmapSource(this[45], GetWindowFramePart(frame, 0))`, `AddMeshImage(this, this[45])`.
6. On any failure after step 1, `CMesh2DVisual::RemoveAllMeshImages(this)`.

### `void CAnimatedGlassSheet::Hide()` — 0x7FF72FDCFD0 (virtual slot +0x68)
`SetOpacity(this, 0.0f)`, then virtual slot +0x38 (`SetSize`) with `{0, 0}`. Used by `StopAnimation` and `OnWindowDestroyed` (through slot +0x68).

### `HRESULT CAnimatedGlassSheet::StopAnimation()` — 0x7FF72FDD000
1. `UnRegisterGlobalTimer()`.
2. If the rect timeline (+0x1A0) is set: release it, null it. If ETW `UdwmGlassSheetAnimation_End` is enabled, emit it with `(this+0x180, +0x184, +0x188, +0x18C)` (the target rect). ETW gate: provider enabled, level >= 4 or 0, keyword checks (`qword_7FF72FEA1C8` / `qword_7FF72FEA1D0`).
3. If the alpha timeline (+0x1B0) is set: if `fabs(m_alphaTo) < 1.1920929e-6` then call `Hide()` (vslot +0x68) and emit `UdwmGlassSheetFadeOut_End` if enabled.
4. Release the alpha timeline (+0x1B0), null it.
5. Return 0.

### `HRESULT CAnimatedGlassSheet::StartRectAnimation(const RECT *from, const RECT *to, float duration)` — 0x7FF72FDD150
1. Release the old rect timeline (+0x1A0) if any.
2. Allocate 56 bytes from `WPF::g_pProcessHeap` (vslot +0x10). If allocated: `CTimelineBase::CTimelineBase(obj, duration)`, `start (int, +0x28) = 0`, `easing (+0x30) = 0`, `delta (float, +0x2C) = 1.0f`, vptr = `CTimeline<unsigned int>::vftable`. Store at +0x1A0.
3. On allocation failure: `hr = 0x8007000E` (E_OUTOFMEMORY), `MilInstrumentationCheckHR(5, ..., 0xFA)`, `StopAnimation()`, return hr.
4. Copy `*from` to +0x170 and `*to` to +0x180 (16-byte moves).
5. `hr = RegisterGlobalTimer()`. On failure `MilInstrumentationCheckHR(..., 0xFF)` and `StopAnimation()`, return hr. On success `AdjustTargetRect()` (its return value is ignored).

### `HRESULT CAnimatedGlassSheet::StartAlphaAnimation(float from, float to, float duration)` — 0x7FF72FDD270
1. Release the old alpha timeline (+0x1B0).
2. Allocate 56 bytes; `CTimelineBase(duration)`, `easing = 0`, `start (float, +0x28) = from`, `delta (float, +0x2C) = to - from`, vptr = uint vftable. Store at +0x1B0.
3. On failure: E_OUTOFMEMORY, `MilInstrumentationCheckHR(..., 0x11F)`, `StopAnimation()`, return.
4. `m_alphaFrom (+0x1A8) = from`, `m_alphaTo (+0x1AC) = to`.
5. `RegisterGlobalTimer()`; on failure `MilInstrumentationCheckHR(..., 0x124)` and `StopAnimation()`.

### `HRESULT CAnimatedGlassSheet::UpdateRectAnimation(const RECT *newTarget, float duration)` — 0x7FF72FDD370
If `!EqualRect(newTarget, &m_rectTarget)`: build `from` as `{x = m_offset.x (+0x68), y = m_offset.y (+0x6C), right = x + m_size.cx (+0x70), bottom = y + m_size.cy (+0x74)}` and call `StartRectAnimation(from, newTarget, duration)`. Failure: `MilInstrumentationCheckHR(..., 0x143)`. If the rects are equal, do nothing (return 0).

### `HRESULT CAnimatedGlassSheet::UpdateAlphaAnimation(float to, float duration)` — 0x7FF72FDD41C
`StartAlphaAnimation(from = (float)m_opacity (+0xA0), to, duration)`. Failure: `MilInstrumentationCheckHR(..., 0x154)`. Note the "from" is the visual's current opacity, so an animation that interrupts another starts where the sheet currently is.

### `HRESULT CAnimatedGlassSheet::RegisterGlobalTimer()` — 0x7FF72FDD464
If `m_globalTimerRegistered == 0`: `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)`; on success set +0x1D8 = 1; on failure `MilInstrumentationCheckHR(..., 0x165)`. Returns the registration HRESULT (0 if already registered).

### `void CAnimatedGlassSheet::UnRegisterGlobalTimer()` — 0x7FF72FDD4BC
If +0x1D8: `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`, then clear +0x1D8. Always returns 0.

### `int CAnimatedGlassSheet::ClampValue(int a, int b, int v)` — 0x7FF72FDD4E8
`lo = min(a, b); hi = max(a, b); return clamp(v, lo, hi)`. (Returns `lo` when `v <= lo`, `hi` when `v >= hi`, else `v`.)

### `HRESULT CAnimatedGlassSheet::UpdateTransition()` — 0x7FF72FDD50C
Called from `ValidateVisual` when the visual's dirty flag 0x4000 is set (CVisual dirty word at +0x50).

Alpha part (if +0x1B0 set):
- If `IsFinished(alphaTimeline)`: `cur = m_alphaTo (+0x1AC)`; release and null the alpha timeline; if `fabs(m_alphaTo) < eps` and ETW `UdwmGlassSheetFadeOut_End` enabled, emit it.
- Else `cur = CTimeline<float>::GetCurrentValue(alphaTimeline)`.
- `OnAlphaUpdated(this, cur)` (sets opacity).

Rect part (if +0x1A0 set):
- If `IsFinished(rectTimeline)`: `OnRectUpdated(this, &m_rectAdjusted)`; release and null the rect timeline; ETW `UdwmGlassSheetAnimation_End` with the target rect.
- Else `t = GetCurrentValue(rectTimeline)` and for each edge (left, top, right, bottom) compute:
  - if `from_edge == to_edge`: `edge = to_edge`;
  - else `edge = ClampValue(from_edge, to_edge, (int)((float)((1.0f - t) * (float)from_edge) + (float)(t * (float)to_edge)))`.
  The four pairs are `(+0x170 from, +0x190 adjusted)`, `(+0x174, +0x194)`, `(+0x178, +0x198)`, `(+0x17C, +0x19C)`.
  - Then `OnRectUpdated(this, &result)`.

Finally, if neither timeline is set, `StopAnimation()`.

### `void CAnimatedGlassSheet::OnRectUpdated(const RECT *r)` — 0x7FF72FDD824
`SetOffset(this, POINT{r->left, r->top})`; `w = max(0, r->right - r->left)`, `h = max(0, r->bottom - r->top)`; virtual slot +0x38 (`SetSize`) with `{w, h}`; then `OnEnvironmentMapUpdated(this, r)`.

### `void CAnimatedGlassSheet::OnAlphaUpdated(float a)` — 0x7FF72FDD894
`CVisual::SetOpacity(this, a)`.

### `void CAnimatedGlassSheet::OnEnvironmentMapUpdated(const RECT *r)` — 0x7FF72FDD8A8
1. `d = CDesktopManager::s_pDesktopManagerInstance+0x280` (16 bytes, desktop bounds, read as x, y, cx, cy). `left = r->left`, `w = max(0, r->right - r->left)`.
2. If `m_mirrored` (+0x1D9): `left = 2*d.x - w - left + d.cx - 1`.
3. `viewport = {d.x - left, d.y - r->top, d.cx, d.cy}`; `CMeshImage::SetViewPort(this->m_envImage, &viewport)`.
4. Region bounds (in visual space):
   - `x0 = -m_insetLeft (+0x1C8)`, `y0 = -m_insetTop (+0x1D0)`;
   - `x1 = m_insetRight (+0x1CC) + w`; if `x0 > x1` then `x1 = -m_insetLeft`;
   - `h = max(0, r->bottom - r->top)`; `y1 = m_insetBottom (+0x1D4) + h`; if `y0 > y1` then `y1 = -m_insetTop`.
5. `CreateRoundRectRgn(clamp(x0), clamp(y0), clamp(x1 + 1), clamp(y1 + 1), 4, 4)` with `clamp(v) = min(max(v, -134217728), 134217727)` (`-2^27` .. `2^27-1`). Corner ellipse 4 x 4.
6. If the region is non-null: `CMeshImage::SetGeometry(m_envImage, rgn)`; `DeleteObject(rgn)`. Else: `hr = HRESULT_FROM_WIN32(GetLastError())`, if `hr >= 0` then `hr = CheckGUIHandleQuota(0, 0x8007000E, 0x88980003)`; `MilInstrumentationCheckHR(..., 0x23B)`.

### `HRESULT CAnimatedGlassSheet::AdjustTargetRect()` — 0x7FF72FDDA78
1. `m_rectAdjusted (+0x190) = m_rectTarget (+0x180)`.
2. `mon = MonitorFromRect(&m_rectAdjusted, MONITOR_DEFAULTTONULL)`. If non-null: `GetMonitorInfoW(mon, &mi)` with `mi.cbSize = 40`.
3. If OK, snap the adjusted rect 8 pixels (scaled) away from the work area, for each edge that coincides with the work-area edge:
   - `if (adj.left == rcWork.left) adj.left += (int)(8.0 * desk.scaleX)` (where `scaleX = CDesktopManager+0x290`, a double);
   - `if (adj.right == rcWork.right) adj.right -= (int)(8.0 * scaleX)`;
   - `if (adj.top == rcWork.top) adj.top += (int)(8.0 * scaleY)` (`scaleY = CDesktopManager+0x298`);
   - `if (adj.bottom == rcWork.bottom) adj.bottom -= (int)(8.0 * scaleY)`.
   Then apply the insets: `adj.left += m_insetLeft; adj.right -= m_insetRight; adj.top += m_insetTop; adj.bottom -= m_insetBottom`.
4. If `GetMonitorInfoW` fails: `hr = HRESULT_FROM_WIN32(GetLastError())`; if `hr >= 0` then `hr = 0x88980003`-style fallback (-2003304445); `MilInstrumentationCheckHR(..., 0x251)`; return hr. Note the function returns 0 on success even when no monitor is found (`MonitorFromRect` NULL is not an error).

### `HRESULT CAnimatedGlassSheet::ValidateVisual()` — 0x7FF72FDDC18
If `(dirty & 0x4000)`: `UpdateTransition()`, then clear 0x4000. Then `hr = CVisual::ValidateVisual(this)` (error `0x287`) and return it.

## Constants, strings, registry values, messages
- `1.1920929e-6` (zero test for alpha/offset, see `CTimelineBase.md`).
- `1.0f` for the rect timeline delta; `0.0` for `Hide` opacity.
- `8.0` pixel snap distance in `AdjustTargetRect`, scaled by DPI-like doubles at `CDesktopManager+0x290` / `+0x298`.
- `0x7FFFFFFF` (INT_MAX) meaning "unset" for frame segment sizes and margins.
- Region clamp limits `-134217728` (`-2^27`) and `0x7FFFFFF` (`2^27-1`); corner ellipse 4 x 4.
- `0x88980003`, `0x8007000E`, `-2003304445` (0x88980003 as HRESULT). Error paths only.
- ETW: provider `Microsoft_Windows_Dwm_UdwmHandle`, events `UdwmGlassSheetAnimation_End` (with rect), `UdwmGlassSheetFadeOut_End`, `UdwmGlassSheetFadeOut_Start`, `UdwmGlassSheetAnimation_Update`, `UdwmGlassSheetAnimation_Start` (the last four are emitted from `CWindowArrangementTransition`).
- Frame parts used: `CTopLevelWindow::s_rgpwfWindowFrames[0]`, parts `15..26` (segments) and `0` (environment image).
- No strings or registry values in this class.

## Relationships
- Created by `CWindowArrangementTransition::EnsureAnimationObjects` and held in `CWindowArrangementTransition+0x00`. Driven from `OnWindowArrangementStart` / `Continue` / `End` (`CWindowArrangementTransition.md`). `OnWindowDestroyed` calls `StopAnimation` and `Hide`.
- Owns two `CTimeline<float>` objects (`CTimeline.md`), which in turn use `CTimelineBase` and the global clock (`CDesktopManager::GetGlobalTime`).
- Uses `CMesh2DVisual` / `CMeshImage` (frame segments and environment image), `CTopLevelWindow::GetWindowFramePart` and `CTopLevelWindow::s_rgpwfWindowFrames`, `CDesktopManager` (global time registration, `s_pDesktopManagerInstance` scales at +0x280, +0x290, +0x298).
- Uses `CVisual::SetOffset`, `SetSize` (vslot +0x38), `SetOpacity`, `ValidateVisual`.

## Re-implementation notes
- Keep the RECT/POINT/SIZE placements exactly: `CWindowArrangementTransition` writes the "from" and "to" rects directly, and `UpdateRectAnimation` reads the visual's offset and size, so any drift desynchronises the animation.
- Animation order matters: `StartRectAnimation` must release the old timeline first, then create the new one, then copy the rects, then register, then adjust the target. `StopAnimation` is called on every failure path.
- `UpdateTransition` is the only place that writes the visual's rect and opacity from the timelines. The rect lerp uses single-precision arithmetic in the original (`(float)((1.0f - t) * from) + (float)(to * t)`) and then truncates to int.
- Keep `AdjustTargetRect` before the first `UpdateTransition`: the adjusted target (+0x190) is the value `UpdateTransition` lands on.
- Mirrored layout (+0x1D9) only changes the environment-map viewport and region X; the visual rect itself is not mirrored here.
- A fade-out that finishes on a tick never hides the sheet (found in layer 7). `UpdateTransition` releases the alpha timeline before it calls `StopAnimation`, whose `Hide` branch needs that timeline, so the sheet stays at its last size with opacity 0 until the next start moves it. `Hide` only runs when an animation is cut short (`OnWindowDestroyed`). `/src` keeps this.
- The insets at +0x1B8..+0x1C4 are dead stores: the four `mov [rdi+1B8h..1C4h]` in `Initialize` (0x7FF72FDCB8F..0x7FF72FDCBC1) are the only accesses in the binary. `/src` keeps the fields for the layout.

## Open questions
None open.

Resolved:
- ~~`Initialize` segment and inset math~~ resolved (see the method: the stack array `sz[12]` at `rsp+0x150`).
- ~~The 12-entry inset array~~ resolved: 12 records of 24 bytes (MARGINS + cx + cy), fully tabulated in `Initialize`.
- ~~Vtable slot +0x60~~ resolved: 0x7FF72FDE260 is a one-liner `SetDirtyFlags(this, 0x4000); return 0;`. `CAnimatedGlassSheet::OnGlobalTimeUpdated` compiled to identical code and was folded with `CRippleEffect`'s, so the symbol name is just the surviving duplicate.
- ~~Who else sets dirty bit 0x4000 on a sheet~~ resolved: nobody. Every `SetDirtyFlags(…, 0x4000)` in the binary targets a `CThumbnailVisual` (`CWindowData`/`CWindowList` loops over `wd+0x168`), a `CTopLevelWindow`, `CFlip3D`, `Flip3DWindow` or `CRippleEffect`, where the bit has its own meaning. For a sheet the bit comes only from the per-tick `OnGlobalTimeUpdated` (0x7FF72FDE260), which runs while the sheet is registered for global-time notifications. `StartRectAnimation` registers it (`RegisterGlobalTimer`), so the first tick after a start sets the bit and `ValidateVisual` runs `UpdateTransition`.
- ~~`+0x0A0` m_opacity~~ confirmed: `CVisual+0xA0` is `double m_opacity` (init 1.0), see `CVisual.md`.
- ~~Unzeroed animation pointers~~ resolved: the only allocation site (`CWindowArrangementTransition`, 0x7FF72FDE310) uses `WPF::g_pProcessHeap->vt[+0x10]`, which is `AllocClear`, so `+0x1A0`/`+0x1B0` start out NULL. A re-implementation must zero-initialize them too (in the ctor).

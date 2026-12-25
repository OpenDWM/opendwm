# Flip3DWindow

**Base:** none (plain struct, not a `CBaseObject`; a vtable with three slots) · **Implements:** `ISecondaryWindowRepresentationChangedListener` (`OnSWRInvalidated`, `OnSizeChanged`, `OnRootVisualChanged`), the listener of its `CSecondaryWindowRepresentation` · **Size:** 0x70 bytes (112). Taken from `CFlip3D::AddNewWindowToBack` @ 0x7FF72FD2A9C: `RtlInsertElementGenericTable(this+0x258, &temp, 112)`. Allocation and freeing are done by the generic table's allocator (`CGenericTableMap<CWindowData*,Flip3DWindow>::AllocTableData/FreeTableData`), not by `new`.
**Source:** `../shared/dll/udwm/export/classes/Flip3DWindow.c` (8 functions)

## Purpose

Per-window state of one entry in the Flip 3D view. One `Flip3DWindow` exists for each `CWindowData` that `CFlip3D` shows. It stores the window's 2D rectangle in flip space, the world-space position and quad extents computed by `CFlip3D::UpdateModels` / `GetWorldFromParametric`, the depth index that drives the animation, the minimized-window rectangle, and the `CSecondaryWindowRepresentation` (SWR) that carries the window's thumbnail and 3D transform into dwmcore.

Lifetime: created by `CFlip3D::AddNewWindowToBack` (generic-table insert, linked into `CFlip3D`'s circular list), destroyed by `CFlip3D::RemoveWindowFromView` / `~CFlip3D` (dtor releases the SWR, then `RtlDeleteElementGenericTable`). The back-pointer `+0x18` (`CWindowData*`) is not owned.

## Field layout

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `Flip3DWindow::vftable` @ 0x7FF72FE42C8 |
| +0x08 | LIST_ENTRY.Flink | `m_link.Flink` | `CFlip3D` list link (head = back, tail = front). Sentinel is `CFlip3D+0x248` |
| +0x10 | LIST_ENTRY.Blink | `m_link.Blink` | |
| +0x18 | CWindowData* | `m_pWindow` | the window. Generic-table compare key. Not owned |
| +0x20 | float | `m_x` | 2D flip-space rect x. Normal path: `rect.left + SWR source offset.x`. Minimized path: `GetFinalMinRect` output x. Scaled by the work-area scale in `OnOriginalRectUpdated` |
| +0x24 | float | `m_y` | 2D flip-space rect y. Same rules; scaled by sy |
| +0x28 | float | `m_w` | 2D width (normal: relative rect width; minimized: final width). Scaled by sx |
| +0x2C | float | `m_h` | 2D height. Scaled by sy |
| +0x30 | float[3] | `m_pos` | world position (x, y, z). Written by `CFlip3D::GetWorldFromParametric`. Used as the quad base in `HitTest3DScene` and as the translation in `UpdateTransform` |
| +0x3C | float | `m_dx` | quad extent along x (world). Written by `UpdateModels` (2D blend, 8 bytes at +0x3C..+0x43). Used as the scale x in `UpdateTransform` |
| +0x40 | float | `m_dy` | quad extent along y. Scale y in `UpdateTransform` |
| +0x44 | float | `m_nw` | window width after `CFlip3D::NormalizeWindowSize` and the work-area scale (`sx`). Set in `OnOriginalRectUpdated` |
| +0x48 | float | `m_nh` | window height after normalization and scale `sy` |
| +0x4C | RECT (16 B) | `m_minRect` | `GetWindowMinimizeRect(hwnd)` output (raw left, top, right, bottom). Zeroed on failure |
| +0x5C | int32 | `m_depth` | depth index: 0 = front-most, -1, -2 ... toward the back. Initialized to INT_MAX (0x7FFFFFFF). Set by `CFlip3D::UpdateStructure` |
| +0x60 | CSecondaryWindowRepresentation* | `m_pSWR` | created by `EnsureResources` (`CSecondaryWindowRepresentation::Create(72, this, m_pWindow, &m_pSWR)`), released in the dtor |
| +0x68 | BYTE | `m_inVisibleSet` | 1 when `m_depth > -m_maxVisible` (set by `UpdateStructure`). Read by `CFlip3D::IsVisibleInView` |
| +0x69 | BYTE | `m_mirrored` | RTL mirror flag. Set by `EnsureResources(a2)` from `CFlip3D+0x54 & 1` |

Unused: +0x6A..+0x6F. Size is 0x70.

Initialization note: the constructor zeroes +0x20..+0x37 and +0x4C..+0x5B, sets `m_pSWR = NULL`, `m_inVisibleSet = 0`, `m_mirrored = 0`, `m_depth = INT_MAX`. It does not touch +0x38..+0x4B (the `m_dx/m_dy/m_nw/m_nh` area); those are written before first use by `OnOriginalRectUpdated` and `UpdateModels`. Re-implementations should zero the whole struct.

## Vtable

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | 0x7FF72FD5D10 | `virtual Flip3DWindow::OnSWRInvalidated(const CSecondaryWindowRepresentation*)` |
| 1 | +0x08 | 0x7FF72FD5D30 | `virtual Flip3DWindow::OnSizeChanged(const CSecondaryWindowRepresentation*)` |
| 2 | +0x10 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` (COMDAT-folded stub, same address as many CVisual slots; not a real Flip3DWindow override) |

There is no destructor slot. The class is not deleted through the vtable.

## Methods

### `Flip3DWindow::Flip3DWindow(void)` — 0x7FF72FD5630
1. `m_pWindow (+0x18) = NULL`; `vptr = Flip3DWindow::vftable`.
2. Zero dwords `+0x20 .. +0x38` (7 dwords) and the 16 bytes at `+0x4C`.
3. `m_pSWR (+0x60) = NULL`.
4. `m_inVisibleSet (+0x68) = 0`; `m_mirrored (+0x69) = 0`.
5. `m_depth (+0x5C) = 0x7FFFFFFF`.

### `Flip3DWindow::~Flip3DWindow(void)` — 0x7FF72FD5694
`vptr = Flip3DWindow::vftable`. If `m_pSWR`: `CBaseObject::Release(m_pSWR)` and null it.

### `HRESULT Flip3DWindow::EnsureResources(bool mirror, CResource** outModel)` — 0x7FF72FD56C8
1. `m_mirrored (+0x69) = mirror`.
2. If `m_pSWR` is null: `CSecondaryWindowRepresentation::Create(72, this, m_pWindow, &m_pSWR)` (MIL 0xBFF on failure, return that HRESULT).
3. `CSecondaryWindowRepresentation::GetModel3D(m_pSWR, outModel)` (MIL 0xC02 on failure).
Returns the HRESULT. `outModel` receives a new reference to the window's 3D model resource. `CFlip3D::UpdateStructure` uses that resource's handle (`+0x18`) in the window-list array.

### `void Flip3DWindow::OnOriginalRectUpdated(CFlip3D* flip, const CSecondaryWindowRepresentation* swr)` — 0x7FF72FD574C
Called from `CFlip3D::UpdateMonitorRect` (for every window), `CFlip3D::OnWindowMoveSize` (swr = NULL), and the SWR callbacks (`OnSizeChanged`). The body runs only if `swr != NULL || m_pSWR != NULL`.

1. `GetMonitorToWorldTransform(&offset (vec2), &scale (vec2), flip + 0x228 /* work area */)` yields the translation `v24` and scale `(sx, sy) = v28`.
2. Raw size: `rect = swr->GetRelativeWindowRect()` (`swr` or `m_pSWR`); `w = max(0, right-left)`, `h = max(0, bottom-top)`. Store `m_nw (+0x44) = w`, `m_nh (+0x48) = h`.
3. If the window is minimized (`CWindowData+0x64` bit 29):
   - `GetWindowMinimizeRect(hwnd, &m_minRect (+0x4C))`; on failure zero the RECT.
   - `CTopLevelWindow3D::GetFinalMinRect(&m_minRect, aspect = h/w, &rectF)` gives `(x, y, w, h)` floats, stored to `+0x20, +0x24, +0x28, +0x2C`.
4. Else:
   - If the window is the desktop replacement (`hwnd == CWindowList+0x1D8`): `+0x20 = +0x24 = 0`.
   - Else: `GetSourceOffset(swr)` gives an integer offset; `+0x20 = rect.left + offset.x`, `+0x24 = rect.top + offset.y`.
   - `+0x28 = w`, `+0x2C = h`.
5. `NormalizeWindowSize(&m_nw, flip + 0x228)` (`CFlip3D::NormalizeWindowSize`, applies the work-area size).
6. If `m_mirrored`: `x = flip.workW - (m_w + x) + 2*flip.workLeft` (mirror about the work-area centre; written back to `+0x20`).
7. `(x, y) += offset` (`D2DVector2::operator+=`).
8. Scale by the work-area scale: `x *= sx; y *= sy; w (+0x28) *= sx; h (+0x2C) *= sy; m_nw (+0x44) *= sx; m_nh (+0x48) *= sy`.
9. `CVisual::SetDirtyFlags(flip, 0x4000)` (unconditional, even if steps 1-8 were skipped).

Note the decompile's first lines pass the work area as `flip + 552` (= +0x228). The asm has a single scale block (six `mulss`, 0x7FF72FD5949..0x7FF72FD5979) inside the `if`; only the `SetDirtyFlags` at 0x7FF72FD5988 runs on both paths.

### `HRESULT Flip3DWindow::UpdateAlpha(const CFlip3D* flip, int index)` — 0x7FF72FD59AC
Computes the window's opacity and calls `CSecondaryWindowRepresentation::SetOpacity(opacity)` (MIL 0xCF6 on failure). Inputs: `R` = rotation timeline value (`flip+0x210`, if active and not finished, else no-rotation), `C` = enter/exit timeline value (`flip+0x208`, else 1.0), `N = flip.m_maxVisible`, `index` = the caller's index (the window's position counted from the front). With a rotation running the code compares `m_depth` (`+0x5C`) instead (asm 0x7FF72FD5A8C..0x7FF72FD5AB4); without one it compares `index` (`r12d`, 0x7FF72FD5AD3).

```
v4 = 1.0 (rotation fade); v10 = 1.0 (visibility fade); v11 = 1.0 (minimize/desktop factor)
if (!flip.AreAllQualifiedWindowsVisible()) {             // count > N
    if (rotating) {                                       // R valid
        if (flip.flags224 & 8) {                          // backward
            if (m_depth > 1 - N) {
                if (m_depth != 2 - N) goto L20;             // v10 stays 1
                v10 = R*0.5 + 0.5; goto L20-part
            }
        } else if (m_depth > -N) {                        // forward
            if (m_depth != 1 - N) goto L20;
            v10 = (1 - R)*0.5 + 0.5; goto L20-part
        }
    } else if (index > 1 - N) goto L20;                    // v10 stays 1
    v10 = 0.5;                                             // outside the visible range
}
L20:
if (C != 1.0) {                                           // |C - 1| >= 1.1920929e-6
    if (v10 != 1.0) v10 = C*v10 + 1 - C;
    if (window minimized) v11 = C*C;                      // CWindowData+0x64 bit 29
    else if (hwnd == desktop replacement) v11 = C;
}
if ((flip.flags224 & 0x10) && this == flip.cur64) {       // incoming window during rotation
    v12 = min(R, 0.5); v4 = 1 - 2*v12;
} else if (!(flip.flags224 & 0x10) && this == flip.cur63) {  // outgoing window
    v4 = (R - 0.5)*2;
}
opacity = v4 * v10 * v11
```
(`L20`-part: the `v10 = R*0.5+0.5` / `(1-R)*0.5+0.5` branches jump to the `v10` assignment and then to `L20`, as in the decompile's `LABEL_17` / `LABEL_20`. The decompile's exact label targets should be verified in IDA.)

### `HRESULT Flip3DWindow::UpdateTransform(void)` — 0x7FF72FD5C44
```
M = Identity
if (m_mirrored) { M[0][0] = -1.0f; M[3][0] = ms_opacityGlassSheet; }   // x' = -x + 1.0 (ms = 1.0f, confirmed)
S = Scaling(m_dx, m_dy, 1.0)
T = Translation(m_pos.x, m_pos.y, m_pos.z)
final = M × S × T
return SWR->SetTransform3D(final)
```
The mirror translation is `CLivePreview::ms_opacityGlassSheet`, used as the translation of the mirror matrix (value 1.0f, confirmed). Matrices are row-vector D3DX style.

### `virtual void Flip3DWindow::OnSWRInvalidated(const CSecondaryWindowRepresentation*)` — 0x7FF72FD5D10
`CVisual::SetDirtyFlags(CDesktopManager::m_pFlip3D, 0x80)` (secondary-representation validation on the next `CFlip3D::ValidateVisual`).

### `virtual void Flip3DWindow::OnSizeChanged(const CSecondaryWindowRepresentation* swr)` — 0x7FF72FD5D30
`OnOriginalRectUpdated(this, CDesktopManager::m_pFlip3D, swr)`.

## Constants, strings, registry values, messages

- Constructor sentinel: `m_depth = 0x7FFFFFFF` (INT_MAX).
- `UpdateAlpha` threshold `1.1920929e-6` (`_mask__AbsDouble_` test).
- `UpdateAlpha` / `UpdateTransform` use `CLivePreview::ms_opacityGlassSheet` (1.0f, confirmed; `UpdateTransform` mirror translation).
- `EnsureResources` SWR create size argument: `72` (meaning not recovered; it is the first argument to `CSecondaryWindowRepresentation::Create`).
- Win32 used: `GetWindowMinimizeRect` (USER32), `GetMonitorInfo` through `CFlip3D`.
- Window bits: `CWindowData+0x64` bit 29 (minimized), `CWindowData+0x88 == 2` (not checked here).
- MIL error ids: 0xBFF, 0xC02 (EnsureResources), 0xCF6 (UpdateAlpha), 0x9FD/0x9FE are in CFlip3D::UpdateModels.

## Relationships

- **Owned by:** `CFlip3D` generic table (`this+0x258`), linked into `CFlip3D`'s window list.
- **Owns:** `CSecondaryWindowRepresentation` (`+0x60`), released in the dtor.
- **Back-pointers:** `m_pWindow` (`CWindowData`), `CFlip3D` passed in as `flip` (not stored; the owner is found through `CDesktopManager::m_pFlip3D`).
- **Called by:** `CFlip3D` — `AddNewWindowToBack`, `RemoveWindowFromView`, `~CFlip3D`, `UpdateMonitorRect` (`OnOriginalRectUpdated`), `OnWindowMoveSize`, `UpdateStructure` (`EnsureResources`), `UpdateModels` (`GetWorldFromParametric`, `UpdateTransform`, `UpdateAlpha`), `HitTest3DScene` (reads `+0x30/+0x3C/+0x40/+0x18`).
- **SWR callbacks:** `CSecondaryWindowRepresentation` calls `OnSWRInvalidated` and `OnSizeChanged` on its owner.

## Re-implementation notes

- **Generic table semantics.** The element is inserted with `RtlInsertElementGenericTable(…, 112)`; the table compares `CWindowData*` at `+0x18`. The insert call returns the element pointer and a "new" flag; `AddNewWindowToBack` only links the element into the CFlip3D list when the flag says it is new.
- **Link offset.** The list links are at `+0x08`/`+0x10` inside the element. CFlip3D code converts a link pointer to the element with `link - 8`.
- **Floats only.** `OnOriginalRectUpdated` converts the integer rect and source offset with `cvtdq2ps` before storing `+0x20..+0x2C`; the one integer store (`r13d = 0` for the desktop window) is the bit pattern of 0.0f.
- **Uninitialized middle.** `+0x38..+0x4B` is not zeroed by the constructor; initialize the whole struct.
- **The third vtable slot** is the listener's `OnRootVisualChanged`, which `Flip3DWindow` doesn't override: the empty body was folded with `CVisual::OnMouseLeave` (`ret`).
- **Mirror handling** happens in two places with different formulas: `OnOriginalRectUpdated` mirrors the 2D x position about the work area, and `UpdateTransform` uses a mirror matrix (`x' = -x + ms`). Keep both.

## Open questions
None open.

Resolved:
- ~~Interface of the three-slot vtable~~ resolved: `ISecondaryWindowRepresentationChangedListener`, the listener type in the mangled `CSecondaryWindowRepresentation::Create(TMILFlagsEnum<SWRUsage::FlagsEnum>, ISecondaryWindowRepresentationChangedListener*, CWindowData*, …)`. Its slots, by `CThumbnailVisual`'s full implementation (`vtables.txt`, 0x7FF72FE3838): `OnSWRInvalidated`, `OnSizeChanged`, `OnRootVisualChanged`.
- ~~The `72` passed to `CSecondaryWindowRepresentation::Create`~~ resolved: the `SWRUsage` flags, `0x48` = `0x40` (3D mode: the parts are 3D meshes) | `0x08` (opacity through the opacity resource, so `UpdateAlpha` fades the model). See `CSecondaryWindowRepresentation.md`.
- ~~Branch targets in `UpdateAlpha` and the scale block in `OnOriginalRectUpdated`~~ resolved from the asm: `UpdateAlpha` compares `m_depth` in the rotating branches and the `index` argument in the static one (see the method); `OnOriginalRectUpdated` has one scale block, inside the `if` (see the note under the method).
- ~~`ms_opacityGlassSheet`~~ resolved: the pooled 1.0f literal. See `CFlip3D.md`.
- ~~`CWindowData` `+0x64` bits and `+0x88`~~ resolved from `CWindowData.md`: `+0x64` is `m_dwStyle` (bit 29 `WS_MINIMIZE`), `+0x88` `m_flip3DPolicy` (`DWMFLIP3D_*`).

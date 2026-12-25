# CButton

**Base:** `CMesh2DVisual` (→ `CVisual`) · **Implements:** none · **Size:** 0x180 bytes (`HeapAlloc(384)` in `CTopLevelWindow.c:2121`, then `CButton::CButton`)
**Source:** `../shared/dll/udwm/export/classes/CButton.c` (25 functions). Vtable: `CButton::vftable` @ 0x7FF72FE3040.

## Purpose
A caption button (minimise, maximise/restore, close, and the other frame buttons) drawn by udwm on the non-client frame of a top-level window. It is a mesh visual with two child mesh images, `m_pMeshA` (the image for the current state) and `m_pMeshB` (the image for the previous state, used for the crossfade). Each mesh image is a `CMeshButton` (see CMeshButton.md). The button chooses its image from a 4-entry state array, reacts to mouse enter/leave/press/capture, and runs a 0-to-1 crossfade timeline when the hover state changes.

It is created by `CTopLevelWindow` (frame code, `CTopLevelWindow.c:2121`), the frame owns the button and calls `Initialize(channel)` as the vtable slot +8.

Button states (`ButtonStates`, names inferred from usage):
| Value | Meaning |
|-------|---------|
| 0 | normal (enabled, not hovered) |
| 1 | hovered |
| 2 | hovered and left button down (pressed) |
| 3 | disabled (not enabled) |
| 4 | blank: no image (used for the outgoing mesh after a non-animated change) |

## Field layout
The base class `CMesh2DVisual` and `CVisual` fields (below +0x108) are documented in CVisual.md / Mesh2D.md. Offsets used by this class:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CButton::vftable` @ 0x7FF72FE3040 |
| +0x18 | CVisual* | m_pParent | CVisual base; non-owning. Used as the mesh's parent in `RedrawVisual`. |
| +0x50 | DWORD | m_dirtyFlags | CVisual dirty word. Used here: `0x8000` = redraw needed (`RedrawVisual`); `0x10000` = crossfade needs stepping (`UpdateCrossfade`). |
| +0x68 | POINT | m_offset | CVisual base; button position within its parent. |
| +0x70 | SIZE | m_size | CVisual base; button size. Passed to `CMeshImage::SetSize` for `m_pMeshA`. |
| +0x108 | BYTE | m_stateBits | see below |
| +0x110 | CMeshButton* | m_pMeshA | (this[34]) current-state image. Owned. |
| +0x118 | CMeshButton* | m_pMeshB | (this[35]) previous-state / crossfade image. Owned. |
| +0x120 | CBitmapSourceArray (DynArray) | m_rgStateImages | 4 `CBitmapSource*` entries (normal, hover, pressed, disabled). Count DWORD at +0x138, data pointer at +0x120. Element size 8. |
| +0x140 | CBitmapSourceArray (DynArray) | m_rgCenteredImages | 4 `CBitmapSource*` entries (centred glyph per state). Count DWORD at +0x158. |
| +0x160 | CBitmapSource* | m_pGlowImage | glow bitmap, shown on hover/pressed when drop-shadow glow is enabled. Owned. |
| +0x168 | DWORD | m_nState | current `ButtonStates` value |
| +0x16C | float | m_opacityX | read by `ComputeFadeValues` as the start of term `a`. Written by `RedrawVisual` with term `b` (see Methods). `m_pMeshA` opacity in `RedrawVisual`. |
| +0x170 | float | m_opacityY | read by `ComputeFadeValues` as the factor of term `b`. Written by `RedrawVisual` with term `a`; set to 1.0f when the timeline is finished. |
| +0x178 | CTimeline<float>* | m_pCrossfadeTimeline | 56-byte object, created by `ActivateTimeline`, released by `DeactivateTimeline`. |

`m_stateBits` (+0x108) bits:
| Bit | Name | Set by | Cleared by |
|-----|------|--------|-----------|
| 0x01 | enabled | ctor, `SetEnabled(true)` | `SetEnabled(false)` |
| 0x02 | hover | `OnMouseEnter` | `OnMouseLeave` |
| 0x04 | left button down | `OnMouseLeftButton(true)` | `OnMouseLeftButton(false)`, `OnMouseLeave` |
| 0x08 | mouse capture | `SetMouseCapture(true)` | `SetMouseCapture(false)`, `OnMouseLeave` |
| 0x10 | ghost | `SetGhost` | never cleared |
| 0x20 | reverse RTL mirror | `SetReverseRTLMirror(true)` | `SetReverseRTLMirror(false)` |

Note: `OnMouseLeave` clears `0xF1` (bits 0x02, 0x04, 0x08). Leaving the button therefore also drops capture.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB7D4 | scalar deleting destructor (calls `~CButton` 0x7FF72FBB814) |
| 1 | +0x08 | 0x7FF72FB1E50 | `Initialize(MIL_CHANNEL*)` (CButton) |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` (inherited) |
| 3 | +0x18 | 0x7FF72FA93F0 | `ValidateVisual` (CButton) |
| 4 | +0x20 | 0x7FF72FA3070 | `CMesh2DVisual::ValidateVisualPostSubgraph` (inherited) |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` (inherited) |
| 6 | +0x30 | 0x7FF72FB17CC | `UpdateLayout` (CButton) |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` (inherited) |
| 8 | +0x40 | 0x7FF72FBDBD0 | `OnMouseEnter` (CButton) |
| 9 | +0x48 | 0x7FF72FBD978 | `OnMouseLeave` (CButton) |
| 10 | +0x50 | 0x7FF72FBD950 | `OnMouseLeftButton(bool)` (CButton) |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` (inherited; button uses the visual's own size and offset) |
| 12 | +0x60 | 0x7FF72FBDF30 | `OnGlobalTimeUpdated` (CButton) |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` (inherited) |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` (inherited) |
| 15 | +0x78 | 0x7FF72FBF110 | `CMesh2DVisual::CloneVisualTree` (inherited) |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` (inherited) |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` (inherited) |
| 18 | +0x90 | 0x7FF72FB1804 | `UpdateOffset` (CButton) |
| 19 | +0x98 | 0x7FF72FB18B8 | `CMesh2DVisual::UpdateMesh` (inherited) |

## Methods

### `CButton::CButton(void)` — 0x7FF72FB207C
`CMesh2DVisual::CMesh2DVisual(this)`; vtable = CButton; `DynArrayImpl<0>(this+0x120, 0, 0, 0, elemSize=8)`; `DynArrayImpl<0>(this+0x140, 0, 0, 0, 8)`; `m_stateBits |= 0x01` (enabled).

### `virtual CButton::~CButton(void)` — 0x7FF72FBB814
1. vtable = CButton.
2. `DeactivateTimeline(this, &this[+0x178])`.
3. If `m_pMeshA`: `CMeshImage::DisconnectFromParent(m_pMeshA)`.
4. Release `+0x160` (glow) and null it.
5. Release `+0x110` (meshA) and null it.
6. Release `+0x118` (meshB) and null it. (`m_pMeshB` is not disconnected first, unlike `m_pMeshA`.)
7. `CBitmapSourceArray::ReleaseContents(+0x120, true)`; same for `+0x140`.
8. `DynArrayImpl<0>` dtors for `+0x140` and `+0x120`.
9. `CMesh2DVisual::~CMesh2DVisual`.

### `HRESULT CButton::Initialize(MIL_CHANNEL* ch)` — 0x7FF72FB1E50 (vt+0x08)
1. `CMesh2DVisual::Initialize(this, ch)` (trace 0x3A).
2. `CMeshButton::Create(ch, &m_pMeshA)` (trace 0x3C).
3. `CMeshButton::Create(ch, &m_pMeshB)` (trace 0x3D).
4. `CMesh2DVisual::AddMeshImage(this, m_pMeshB)` (trace 0x43). B is added first, so it sits under A.
5. `CMesh2DVisual::AddMeshImage(this, m_pMeshA)` (trace 0x44).
6. `CMeshImage::SetInsetFromParent(m_pMeshB, {0,0,0,0})`.

### `virtual HRESULT CButton::ValidateVisual(void)` — 0x7FF72FA93F0 (vt+0x18)
```
if (flags & 0x10000) { if (!(flags & 0x8000)) UpdateCrossfade(); flags &= ~0x10000 }
if (flags & 0x8000)  { hr = RedrawVisual() (trace 0xE4 on fail); flags &= ~0x8000 }
return CVisual::ValidateVisual(this)       // trace 0xE8 on fail
```

### `HRESULT CButton::RedrawVisual(void)` — 0x7FF72FA9960
The main state-to-visual update. Let `flags = m_stateBits`, `old = m_nState`, `prevState = old`.
```
// 1. compute the new state
if (flags & 1):  state = (flags & 2) ? (((flags & 4) != 0) + 1) : 0      // 0, 1 or 2
else:            state = 3                                              // disabled
m_nState = state

// 2. draw the new state into m_pMeshA
DrawStateW(this, m_pMeshA, state)                                       // trace 0x14D

// 3. choose the mesh parent, and animate only on hover on/off
if ((state == 0 && old == 1) || (state == 1 && old == 0)) {
    animate = true;  target = this                  // self
} else {
    animate = false; target = (state != 0 && state != 3) ? this : m_pParent
}
if (target != m_pMeshA->parent) {                  // m_pMeshA +0x68
    CMeshImage::DisconnectFromParent(m_pMeshA)
    CMesh2DVisual::AddMeshImage(target, m_pMeshA)  // trace 0x164
    UpdateMeshPositionAndSize()
}

// 4a. animate
if (animate) {
    if (!m_pCrossfadeTimeline || IsFinished(m_pCrossfadeTimeline))
        m_opacityY (+0x170) = 1.0f
    else {
        ComputeFadeValues(this, &a, &b)
        m_opacityY (+0x170) = a; m_opacityX (+0x16C) = b   // asm-confirmed; intentional, see below
    }
    CMeshImage::SetOpacity(m_pMeshA, m_opacityX)         // +0x16C (= term b)
    CMeshImage::SetOpacity(m_pMeshB, m_opacityY)         // +0x170 (= term a)
    DrawStateW(this, m_pMeshB, prevState)                 // trace 0x17A
    ActivateTimeline(this, &m_pCrossfadeTimeline, 0.16, 0.0f, 1.0f, linear)   // trace 0x17C; asm-confirmed
}
// 4b. not animated
else {
    DeactivateTimeline(this, &m_pCrossfadeTimeline)
    DrawStateW(this, m_pMeshB, 4)                         // trace 0x189
    SetOpacity(m_pMeshA, 1.0f)
    SetOpacity(m_pMeshB, 0.0f)
}
```
The swap is deliberate (it was listed as bug `udwm.md` 16.5 before layer 3). Mesh A always shows the new state and mesh B the previous one. When the hover state flips mid-fade, the previous state is the one that was fading *in* on mesh A, so mesh B now starts from the incoming value `a`, and mesh A from the outgoing value `b`. The hand-over itself is continuous. But `ActivateTimeline` restarts the running timeline with `Restart(0.0)`: a zero-length timeline counts as running at its start instant only, so the next tick finds it finished, `UpdateCrossfade` triggers a redraw, and the button snaps to the new state one frame later instead of fading for 0.16 s.

Note that `+0x16C` is only written on this interrupted path. A fresh fade (no live timeline) keeps whatever `+0x16C` held, normally 0 (the object is allocated zeroed), but a value left over from an earlier interruption carries into the next fade's start. `/src` keeps this.

The `ActivateTimeline` call (asm: `call ActivateTimeline`, xmm2 = `__real@3fc47ae140000000`, i.e. the double value of 0.16f; r9 = 0.0f; stack arg = `CLivePreview::ms_opacityGlassSheet` = 1.0f; stack arg 6 = 0 = linear) runs the fade from 0.0 to 1.0 over 0.16 s.

### `void CButton::DrawStateW(CMeshButton* mesh, ButtonStates state)` — 0x7FF72FA9A60 (`this` is the CButton)
```
primary = centred = glow = null
idx = (flags & 0x10) ? 1 : state                        // ghost forces the hover image
if (state != 4 && count(+0x138) >= 4) {
    primary = m_rgStateImages[idx]
    if (count(+0x158) >= 4) centred = m_rgCenteredImages[idx]
}
if ((state == 1 || state == 2) && m_pGlowImage && desk->m_fDropShadow /* CDesktopManager+0x12 */) {
    CVisual::MoveToFront(this)                          // trace 0x1C0 on fail
    glow = m_pGlowImage
}
CMeshImage::SetBitmapSource(mesh, primary)
CMeshButton::SetCenteredImage(mesh, centred)
CMeshButton::SetGlowImage(mesh, glow)
CMeshButton::SetReverseRTLMirror(mesh, (flags & 0x20) != 0)
```
The glow is gated on the desktop's drop-shadow setting (`CDesktopManager+0x12`, `m_fDropShadow` in CDesktopManager.md). `state == 4` gives a blank mesh.

### `void CButton::SetEnabled(bool)` — 0x7FF72FA9C44
If bit 0x01 differs from the argument: toggle, `SetDirtyFlags(this, 0x8000)`.

### `HRESULT CButton::SetVisualStates(const CBitmapSourceArray& states, const CBitmapSourceArray& centred, CBitmapSource* glow)` — 0x7FF72FA9C68
```
dirty = false
if (!(m_rgStateImages == states))  { CopyAndAddRef(+0x120 <- states) (trace 0x60, return on fail); dirty = true }
if (!(m_rgCenteredImages == centred)) { CopyAndAddRef(+0x140 <- centred) (trace 0x66, return on fail); dirty = true }
if (m_pGlowImage != glow) { Release old; m_pGlowImage = glow; AddRef(glow); dirty = true }
if (dirty) SetDirtyFlags(this, 0x8000)
```
`CBitmapSourceArray::operator==` compares element pointers. `CopyAndAddRef` replaces the contents and AddRefs each entry.

### `void CButton::UpdateMeshPositionAndSize(void)` — 0x7FF72FB178C
```
CMeshImage::SetSize(m_pMeshA, &m_size)                  // +0x70
offset = (m_pMeshA->parent == this) ? {0,0} : m_offset  // +0x68
CMeshImage::SetOffset(m_pMeshA, offset)
```
If the mesh is parented to the button itself (hover, self-parent), its offset is zero. If it is hoisted to the parent visual, the button's position is applied as the mesh offset. Only `m_pMeshA` is updated here.

### `virtual HRESULT CButton::UpdateLayout(void)` — 0x7FF72FB17CC (vt+0x30)
`CMesh2DVisual::UpdateLayout(this)` (trace 0xF7 on fail), then `UpdateMeshPositionAndSize()`.

### `virtual HRESULT CButton::UpdateOffset(void)` — 0x7FF72FB1804 (vt+0x90)
`CVisual::UpdateOffset(this)` (trace 0x108 on fail), then `UpdateMeshPositionAndSize()`.

### `HRESULT CButton::ActivateTimeline(CVisual* this, CTimelineBase** slot, double duration, float from, float to)` — 0x7FF72FBDD68
```
ETW UdwmAnimation_Start (opcode 7)
if (*slot) Restart(*slot, 0.0)                  // existing timeline: new arguments ignored
else {
    t = heap_alloc(56)                          // CTimeline<float>
    CTimelineBase::CTimelineBase(t, duration)
    t->m_start (+0x28) = from
    t->m_easing (+0x30) = 0                     // linear
    t->m_delta (+0x2C)  = to - from             // the 'to' argument is passed in the int slot as float bits
    t->vtable = CTimeline<float> (COMDAT-folded CTimeline<unsigned int>::vftable in the dump)
    *slot = t
    CDesktopManager::RegisterForGlobalTimeChangeNotification(this)
}
alloc failure -> E_OUTOFMEMORY (trace 0x212)
```
`CTimeline<float>::GetCurrentValue` returns `start + delta * eased(progress)` (CTimeline.md), so the crossfade value runs from `from` to `to`.

### `void CButton::DeactivateTimeline(CVisual* this, CTimelineBase** slot)` — 0x7FF72FA7A6C
If `*slot`: ETW `UdwmAnimation_Stop` (opcode 7), `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`, `Release(*slot)`, `*slot = null`.

### `void CButton::ComputeFadeValues(float* a, float* b)` — 0x7FF72FBDEAC
```
t = CTimeline<float>::GetCurrentValue(m_pCrossfadeTimeline)      // 0..1
a = (1 - m_opacityX) * (t * 2) + m_opacityX                          // reads +0x16C (asm); clamped to 1.0f
if (a > 1.0f) a = 1.0f
b = (1 - t) * m_opacityY                                              // reads +0x170 (asm)
```
The fade-in term rises at double speed and is clamped to 1. The fade-out term decays linearly. The inputs are read from +0x16C and +0x170.

### `virtual HRESULT CButton::OnGlobalTimeUpdated(void)` — 0x7FF72FBDF30 (vt+0x60)
`SetDirtyFlags(this, 0x10000)`; returns 0. The actual step runs in `ValidateVisual`.

### `void CButton::UpdateCrossfade(void)` — 0x7FF72FBDF68
If the timeline is finished: `DeactivateTimeline(this, &m_pCrossfadeTimeline)`, `SetDirtyFlags(this, 0x8000)`. Else: `ComputeFadeValues(&a, &b)`; `SetOpacity(m_pMeshA, a)`; `SetOpacity(m_pMeshB, b)`.

### `virtual void CButton::OnMouseEnter(void)` — 0x7FF72FBDBD0 (vt+0x40)
`m_stateBits |= 0x02`; `SetDirtyFlags(this, 0x8000)`.

### `virtual void CButton::OnMouseLeave(void)` — 0x7FF72FBD978 (vt+0x48)
`m_stateBits &= 0xF1`; `SetDirtyFlags(this, 0x8000)`.

### `virtual void CButton::OnMouseLeftButton(bool)` — 0x7FF72FBD950 (vt+0x50)
Sets bit 0x04 to the argument; dirty `0x8000` if changed.

### `void CButton::SetMouseCapture(bool)` — 0x7FF72FBDC00
Sets bit 0x08 to the argument; dirty `0x8000` if changed.

### `void CButton::SetReverseRTLMirror(bool)` — 0x7FF72FC4DC4
Sets bit 0x20; dirty `0x8000` if changed.

### `void CButton::SetGhost(void)` — 0x7FF72FD12A4
`m_stateBits |= 0x10`; dirty `0x8000`. Never cleared.

## Constants, strings, registry values, messages
- Dirty bits in `+0x50`: `0x8000` redraw, `0x10000` crossfade tick.
- State values 0..4 (see table). `DrawStateW` uses `4` as "no image".
- Timeline: created with `CTimelineBase(0.16)` (double), `from = 0.0f`, `to = 1.0f`, easing = 0 (linear), from `RedrawVisual`.
- `CLivePreview::ms_opacityGlassSheet` = 1.0f (`.rdata` 0x7FF72FE2888, verified with `tools/peek.py`). Here it is the pooled 1.0f used as the 'to' value of the fade.
- ETW `UdwmAnimation_Start` / `UdwmAnimation_Stop`, opcode 7 (gate: see CIconicBitmapRegistry.md).
- Trace line numbers: 0x3A, 0x3C, 0x3D, 0x43, 0x44, 0x60, 0x66, 0xE4, 0xE8, 0xF7, 0x108, 0x14D, 0x164, 0x17A, 0x17C, 0x189, 0x1C0, 0x212.
- HRESULT: E_OUTOFMEMORY `0x8007000E` (timeline alloc).

## Relationships
- Created and owned by `CTopLevelWindow` (frame buttons). Its visual parent is set by the frame.
- Owns `CMeshButton` x2 (`m_pMeshA`, `m_pMeshB`), which own their `CBitmapSource` references (CMeshButton.md).
- Uses `CMesh2DVisual` (`AddMeshImage`, `UpdateLayout`, `UpdateMesh`), `CMeshImage` (`DisconnectFromParent`, `SetSize`, `SetOffset`, `SetOpacity`, `SetBitmapSource`, `SetInsetFromParent`), `CTimeline<float>` / `CTimelineBase` (CTimeline.md, CTimelineBase.md), `CDesktopManager` (`RegisterForGlobalTimeChangeNotification`, `UnregisterForGlobalTimeChangeNotification`, `m_fDropShadow` at +0x12, `s_pDesktopManagerInstance`), `CBitmapSourceArray` (`operator==`, `CopyAndAddRef`, `ReleaseContents`).
- `CMeshImage::SetBitmapSource`, `SetCenteredImage`, `SetGlowImage`, `SetReverseRTLMirror` are invoked on `CMeshButton` objects (see CMeshButton.md).

## Re-implementation notes
- Layout: `static_assert(sizeof(CButton) == 0x180)` for the derived part, and check that `m_stateBits` at +0x108 and the arrays at +0x120 / +0x140 match the base-class size.
- Keep the button state machine exact: state is computed from bits 0x01, 0x02, 0x04 only. Bits 0x08, 0x10, 0x20 do not change the state.
- The parent choice in `RedrawVisual` decides z-order (self-parent on hover, parent otherwise). Re-implement it as written.
- `DrawStateW` calls `MoveToFront` only for hover/pressed with glow, so glow raises the button in its parent.
- `ActivateTimeline` ignores its new arguments when a timeline already exists (it restarts with delay 0). Keep that, or a re-hover will not change the fade duration.
- DynArray element size is 8 for both state arrays (`DynArrayImpl<0>(…, 0, 0, 0, 8)`). The ctor only reads its first two arguments (inline buffer and capacity, see `DynArrayImpl.md`); the extra values are unused template parameters.
- **Crossfade inversion** (confirmed in the asm, not a decompiler artifact). `RedrawVisual`'s animate branch stores `a -> +0x170` and `b -> +0x16C` (asm `movss [rbx+170h], xmm0` with xmm0 = arg_0 = a), then applies `+0x16C` (= b, falling) to `m_pMeshA` and `+0x170` (= a, rising) to `m_pMeshB`. `UpdateCrossfade` applies `a` to `m_pMeshA` and `b` to `m_pMeshB`, and `ComputeFadeValues` reads `+0x16C` as the start of `a`. So the two paths disagree: a redraw during a live fade swaps the images and feeds the stored values back into the next `ComputeFadeValues` step. The intended semantics are those of `UpdateCrossfade` (A = incoming state, rising; B = outgoing, falling). The first redraw of a new hover (timeline not yet created) gives A = stale `+0x16C` (0 from zeroed memory) and B = 1.0, which matches the intent.

## Open questions
None open.

Resolved:
- ~~The `(v3 = 0, v7)` expression~~ resolved (asm 0x7FF72FA99B7..0x7FF72FBD99C): `animate = (new == Normal && old == Hover) || (new == Hover && old == Normal)`; the mesh parent is the button itself when `animate` or when the new state is Hover or Pressed, and the frame (`m_pParent`, +0x18) for Normal and Disabled without a fade. Hex-Rays' comma expression is exactly that: `esi` (animate) is cleared only after both fade tests fail. `/src` computes the same.
- ~~`CMesh2DVisual` fields~~ resolved: `CVisual` covers +0x00..+0xDF (`CVisual.md`); `CMesh2DVisual` adds the mesh-image DynArray (+0xE0) and clip margins pointer (+0x100), total 0x108 (`CMesh2DVisual.md`). `CButton`'s own fields start at +0x108 (allocation 0x180).

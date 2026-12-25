# CRippleEffect

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** CVisual virtuals · **Size:** 0x170 bytes (from `CWindowArrangementTransition` at CWindowArrangementTransition.c:84, `AllocClear(368)`)
**Source:** `../shared/dll/udwm/export/classes/CRippleEffect.c` (10 functions; `UpdateTransition` is recovered from `../shared/dll/udwm/export/disasm/CRippleEffect.asm`, since Hex-Rays produced nothing for it)
**Vtable:** `0x7FF72FE2F00` (`CRippleEffect::vftable`)

## Purpose
A ripple highlight shown on window arrangement (`CWindowArrangementTransition`). It is a visual with one child
`CImage` that shows a 12-frame atlas strip from the theme (theme part 69). The ripple is positioned at a point (the
origin), scaled by the DesktopManager DPI factors, and faded in and out by a `CTimelineBase` whose duration is
`CLivePreview::ms_animationDuration_NormalToGlass`. It is driven by the global timer (notifications from CDesktopManager).

## Field layout
CVisual base at 0x00..0xDF (see CVisual.md). Members:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CRippleEffect::vftable` @ 0x7FF72FE2F00 |
| +0x10..+0xDF | | CVisual base | |
| +0xE0 | POINT | m_origin | (x, y) set by Start from `*pt` (stored as one QWORD) |
| +0xE8 | SIZE | m_size | frame 0 size scaled: `w = (int)(frameW * DM[+0x290])`, `h = (int)(frameH * DM[+0x298])` |
| +0xF0 | float | m_duration | duration passed to Start |
| +0xF8 | CTimelineBase* | m_timeline | 56-byte timeline (CTimeline<uint> vptr). Replaced on each Start |
| +0x100 | BYTE | m_registered | 1 while registered for global timer notifications |
| +0x108 | CImage* | m_image | child image (AddRef'd by AddChild) |
| +0x110..+0x16F | CBaseObject*[12] | m_frames | atlas bitmaps (CBitmapSource), owned |

The object is 0x170 bytes; the last 0x10 bytes are not touched by these functions.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FDDD10 | `virtual CRippleEffect::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FDDDC4 | `virtual CRippleEffect::Initialize(MIL_CHANNEL *)` |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` |
| 3 | +0x18 | 0x7FF72FDE20C | `virtual CRippleEffect::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` |
| 6 | +0x30 | 0x7FF72FAFB24 | `CVisual::UpdateLayout` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` |
| 8..10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FDE260 | `virtual CRippleEffect::OnGlobalTimeUpdated` |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBEDF0 | `CVisual::CloneVisualTree` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |

Slot 15 is listed in vtables.txt as `CVisual::CloneVisualTree` at 0x7FF72FBEDF0; the address shown here is the vtables.txt value.

## Methods
### `CRippleEffect::CRippleEffect()` — 0x7FF72FDDCE8
`CVisual::CVisual(this)`; vptr = `CRippleEffect::vftable`.

### `virtual ~CRippleEffect()` — 0x7FF72FDDD50
1. vptr = `CRippleEffect::vftable`.
2. `Stop()`.
3. Release and NULL the 12 frame pointers (`+0x110..+0x16F`).
4. Release and NULL `m_image` (`+0x108`).
5. `CVisual::~CVisual`.

### `virtual HRESULT CRippleEffect::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FDDDC4
1. `CVisual::Initialize(this, ch)`. Failure logged at 0x2E.
2. `CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(DM+0x328 (HTHEME), 69, 12, 0, &m_frames)`. Failure logged at 0x33.
3. Size: `m_size.w = (int)(frame0.width * DM[+0x290])`, `m_size.h = (int)(frame0.height * DM[+0x298])`. `frame0` is `m_frames[0]` (its width and height at `+0x18`/`+0x1C`).
4. `CImage::Create(ch, &m_image)`. Failure logged at 0x3B.
5. `CVisual::AddChild(this, m_image, 1)`. Failure logged at 0x3C.
6. `m_image->SetSize(&m_size)` (vtable slot 7 of the image).

### `HRESULT CRippleEffect::Start(const POINT *pt, float duration)` — 0x7FF72FDDF10
1. `pt == NULL` → E_POINTER (`-2147467261`, 0x80004003), logged at 0x4E; then `Stop()`.
2. Release the old `m_timeline`.
3. `AllocClear(56)` → `CTimelineBase(duration)` (0x7FF72FA8D… ctor family), then `+0x28 = 0` (DWORD), `+0x2C = 1.0f` (float), `+0x30 = 0` (DWORD), vptr = `CTimeline<uint>::vftable`. Failure logged at 0x56 (`-2147024882`), then `Stop()`.
4. `RegisterGlobalTimer()`. Failure logged at 0x58, then `Stop()`.
5. `m_origin = *pt`; `m_duration = duration`.
6. `image->SetInsetFromParentLeft(origin.x - m_size.w / 2)`; `image->SetInsetFromParentTop(origin.y - m_size.h / 2)`, confirmed in the asm (0x7FF72FDE012..0x7FF72FDE04C). Fields: `origin` at +0xE0/+0xE4, size at +0xE8/+0xEC. The `/ 2` is signed and truncates toward zero (`cdq; sub; sar`). The top value is computed in `r9d` before the first call and survives it (LTCG).
7. `SetOpacity(this, 1.0)`.

### `HRESULT CRippleEffect::Stop()` — 0x7FF72FDE08C
`UnRegisterGlobalTimer()`; Release and NULL `m_timeline`; `SetOpacity(this, 0.0)`. Returns 0.

### `HRESULT CRippleEffect::RegisterGlobalTimer()` — 0x7FF72FDE0D0
If `!m_registered`: `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)`; on success `m_registered = 1`; failure logged at 0x88.

### `HRESULT CRippleEffect::UnRegisterGlobalTimer()` — 0x7FF72FDE128
If `m_registered`: `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`; `m_registered = 0`. Returns 0.

### `HRESULT CRippleEffect::UpdateTransition()` — 0x7FF72FDE154
Recovered from the disassembly (Hex-Rays produced nothing). Called from `ValidateVisual` when dirty bit 0x4000 is set. It is a frame flip-book over the 12 atlas frames; it touches neither opacity nor position.

```c
HRESULT CRippleEffect::UpdateTransition()
{
    float t = m_pTimeline->GetCurrentValue();          // +0xF8, CTimeline<float>
    unsigned frame = (unsigned)(int)(t * 12.0f);       // cvttss2si; constant __real@41400000
    if (frame >= 12) frame = 11;                       // unsigned compare: also catches negatives
    m_pImage->SetBitmapSource(m_frames[frame]);        // +0x108 CImage*, +0x110 CBitmapSource*[12]
                                                       // (HRESULT ignored)
    if (m_pTimeline->IsFinished()) {
        Stop();                                        // HRESULT ignored
        // ETW: if the Microsoft-Windows-Dwm-Udwm provider is enabled (dword_7FF72FEA1DC != 0),
        // level byte_7FF72FEA1E0 is 0 or >= 4, and keyword masks qword_7FF72FEA1C8/1D0 match
        // 0x8000000000000001:
        //   TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmRippleAnimation_End);
    }
    return S_OK;                                       // always
}
```

### `virtual HRESULT CRippleEffect::ValidateVisual()` — 0x7FF72FDE20C
1. If dirty bit 0x4000: `UpdateTransition()`; clear 0x4000.
2. `CVisual::ValidateVisual`. Failure logged at 0xCA.

### `virtual HRESULT CRippleEffect::OnGlobalTimeUpdated()` — 0x7FF72FDE260
`CVisual::SetDirtyFlags(this, 0x4000)`. Returns 0.

## Constants, strings, registry values, messages
- Theme part 69 (0x45), 12 atlas frames, theme handle `DM+0x328` (index 101 of CDesktopManager).
- DPI scale factors `DM+0x290` (x) and `DM+0x298` (y), doubles.
- Dirty flag 0x4000 (transition update). Object size 0x170.
- Duration global: `CLivePreview::ms_animationDuration_NormalToGlass` = 0.2 (float, at 0x7FF72FE434C, read with peek.py). The caller passes it to `Start`. The InspectorWindow variant at 0x7FF72FE4350 is 0.15 and is not used here.
- Error lines: 0x2E, 0x33, 0x3B, 0x3C, 0x4E, 0x56, 0x58, 0x88, 0xCA.

## Relationships
- Owner: `CWindowArrangementTransition` (creates at CWindowArrangementTransition.c:84-88; calls `Start` at :242 and `Stop` at :429).
- Child: `CImage` (CImage.md).
- Timeline: `CTimelineBase` / `CTimeline<uint>` (see CTimeline.md and CTimelineBase.md).
- Global timer and DPI: `CDesktopManager` (`RegisterForGlobalTimeChangeNotification`, `DM+0x290/+0x298/+0x328`).
- Atlas: `CTopLevelWindow::CreateBitmapsFromAtlasImageStrip`.

## Re-implementation notes
- The timeline is recreated on every Start; the old one is released first.
- Keep the 12-entry frame array: `UpdateTransition` indexes it with `timeline value × 12`, clamped to 11.
- `Stop` must always unregister the global timer and zero the opacity, because the destructor calls it.
- `/src` guards `UpdateTransition` against a missing timeline: `Stop` (from `OnWindowDestroyed`) between the clock tick and the validation would leave the dirty bit set with no timeline, which the original dereferences.

## Open questions
None open.

Resolved:
1. ~~`UpdateTransition` not decompiled~~ resolved from the disassembly (see above).
2. ~~Top inset in `Start`~~ confirmed: `origin.y - h/2` (see the method).
3. ~~Slot 15 address~~ resolved with `peek.py` (0x7FF72FE2F78): `0x7FF72FBEDF0` = `CVisual::CloneVisualTree` (not overridden). The `0x7FF72FDEDF0` in an earlier draft of the table was a typo; `CClientArea` has its own override at 0x7FF72FBE9A0.

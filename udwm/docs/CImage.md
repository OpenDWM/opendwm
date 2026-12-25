# CImage

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** CVisual virtuals · **Size:** 0x118 bytes (from `CImage::Create`, `AllocClear(280)`, CImage.c:213)
**Source:** `../shared/dll/udwm/export/classes/CImage.c` (12 functions)
**Vtable:** `0x7FF72FE31A0` (`CImage::vftable`)

## Purpose
A visual that shows a bitmap. Two drawing modes, chosen in `UpdateBitmap`:
- **Geometry mode** (geometry resource set): one `CDrawGeometryInstruction` (cmd 111) filled with an image brush.
- **Nine-grid mode** (no geometry): one `CDrawNineGridInstruction` built from the bitmap source.

It owns the image brush resource (+0xF0, type 0x34), a viewport resource (+0xF8, type 0x1F) and an opacity resource
(+0x100, type 0x1C), all created by `CBitmapSource::CreateOrUpdateImageBrush`. Dirty bits 0x1000 (bitmap/geometry) and
0x2000 (viewport) are handled in `ValidateVisual`. CRippleEffect uses CImage for its ripple bitmap.

## Field layout
CVisual base at 0x00..0xDF (see CVisual.md). Members used here:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CImage::vftable` @ 0x7FF72FE31A0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pVisualRes | Hide sends cmd 31 here when no opacity resource exists |
| +0x50 | DWORD | m_dirtyFlags | 0x20 (opacity needs update), 0x1000 (bitmap/geometry), 0x2000 (viewport) |
| +0x70 / +0x74 | SIZE | m_size | CVisual size. Used as fallback viewport size |
| +0xA0 | double | m_opacity | CVisual opacity. Sent by UpdateOpacity (cmd 18) |
| +0xD8 | DWORD | m_instructions count | CVisual instruction list count. UpdateBitmap adds the geometry instruction only when this is 0 (see open question 1) |
| +0xE0 | CBitmapSource* | m_pBitmap | AddRef'd |
| +0xE8 | CResource* | m_pGeometry | AddRef'd. NULL selects nine-grid mode |
| +0xF0 | CResource* | m_pImageBrush | type 0x34 (CBitmapSource brush). Set by CreateOrUpdateImageBrush |
| +0xF8 | CResource* | m_pViewport | type 0x1F. Receives cmd 21 |
| +0x100 | CResource* | m_pOpacity | type 0x1C. Receives cmd 18 |
| +0x108 | MilPointAndSizeL (16 B) | m_viewport | x, y, w, h ints. Zero w/h means "use visual size" |

Size 0x118.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBBC00 | `virtual CImage::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB21D0 | `virtual CImage::Initialize(MIL_CHANNEL *)` |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` |
| 3 | +0x18 | 0x7FF72FA74E8 | `virtual CImage::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` |
| 6 | +0x30 | 0x7FF72FAFB24 | `CVisual::UpdateLayout` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` |
| 8..10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 13 | +0x68 | 0x7FF72FD7950 | `virtual CImage::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBEDF0 | `CVisual::CloneVisualTree` |
| 16 | +0x80 | 0x7FF72FB509C | `virtual CImage::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |

## Methods
### `virtual HRESULT CImage::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FB21D0
`CVisual::Initialize(this, ch)`. Failure logged at 0x2C.

### `static HRESULT CImage::Create(MIL_CHANNEL *ch, CImage **out)` — 0x7FF72FB21F4
1. `out == NULL` → E_INVALIDARG (`-2147024809`), logged at 0x13.
2. `AllocClear(280)`; ctor 0x7FF72FB2280. Allocation failure: E_OUTOFMEMORY, logged at 0x13.
3. `vtable[+8](obj, ch)` (Initialize). Failure logged at 0x13, object Released.
4. `*out = obj`.

### `CImage::CImage()` — 0x7FF72FB2280
`CVisual::CVisual(this)`; vptr = `CImage::vftable`.

### `virtual ~CImage()` — 0x7FF72FBBC40
vptr; Release and NULL `+0xE0`, `+0xE8`, `+0xF0`, `+0xF8`, `+0x100`; `CVisual::~CVisual`.

### `virtual HRESULT CImage::ValidateVisual()` — 0x7FF72FA74E8
1. If dirty bit 0x1000: `UpdateBitmap()`; on failure logged at 0x88 and returned; clear 0x1000.
2. If dirty bit 0x2000: `UpdateViewPort()`; on failure logged at 0x8F and returned; clear 0x2000.
3. `CVisual::ValidateVisual`. Failure logged at 0x94.

### `HRESULT CImage::UpdateBitmap()` — 0x7FF72FB1B80
Branch A, geometry set (`+0xE8 != NULL`):
1. If `+0xE0` (bitmap) is set:
   a. If `+0x100` (opacity) is NULL: mark 0x20 on the visual.
   b. `CBitmapSource::CreateOrUpdateImageBrush(m_pBitmap, &m_pImageBrush, &m_pViewport, &m_pOpacity, MilStretch=1)`. Failure logged at 0xB3.
   c. If instruction count (`+0xD8`) is 0: `CDrawGeometryInstruction::Create(m_pImageBrush, m_pGeometry, &instr)` and `AddInstruction(instr)`. Failures logged at 0xBB, 0xBD.
2. If `+0xE0` is NULL: `ClearInstructions(this)` (log 0xC2 on failure).

Branch B, no geometry:
1. Release `+0xF0`, `+0xF8`, `+0x100` (NULL them).
2. `ClearInstructions(this)`. Failure logged at 0xCC.
3. If bitmap set: `CBitmapSource::GetDrawNineGridInstruction(bitmap, &instr)` and `AddInstruction(instr)`. Failures logged at 0xD0, 0xD1. Release the local `instr`.

### `void CImage::SetBitmapSource(CBitmapSource *bs)` — 0x7FF72FB20E4
If different: Release the old `+0xE0`, store `bs` with AddRef, mark 0x1000. Returns 0.

### `HRESULT CImage::SetGeometry(CResource *g)` — 0x7FF72FB4E0C
If `g != +0xE8`: `ClearInstructions` (failure logged at 0x57); mark 0x1000; Release old `+0xE8`, store `g` with AddRef; `SetViewPort(NULL)`.

### `void CImage::SetViewPort(const MilPointAndSizeL *vp)` — 0x7FF72FB4E90
If `vp`: copy 16 bytes to `+0x108`; else zero them. Mark 0x2000.

### `HRESULT CImage::UpdateViewPort()` — 0x7FF72FB4EF8
If `+0xF8` (viewport) is set:
1. Buffer (40 bytes): `[0] = 21` (cmd 21), `[4]` = handle (Send), `+0x08 (double) = x`, `+0x10 (double) = y`, `+0x18 (double) = w`, `+0x20 (double) = h`.
   `w = viewport.w`, or the visual width `+0x70` when zero; `h = viewport.h`, or the visual height `+0x74` when zero.
2. `CResource::Send(m_pViewport, buf, 0x28)`. Failure logged at 0xED.

### `virtual HRESULT CImage::UpdateOpacity()` — 0x7FF72FB509C
If `+0x100` (opacity) is set: buffer `{18, handle, 0, double m_opacity (+0xA0)}` (16 bytes); `CResource::Send(m_pOpacity, buf, 0x10)`. Failure logged at 0x110.

### `virtual void CImage::Hide()` — 0x7FF72FD7950
If `+0x100` set: send cmd 18 with `0.0` to `+0x100`. Else send cmd 31 `{31, 0, 0, 0}` to the visual resource (`+0x10`). Both 16 bytes.

## Constants, strings, registry values, messages
- Dirty bits: 0x20, 0x1000, 0x2000.
- Commands: 18 (0x12) scalar, 21 (0x15) viewport, 31 (0x1F) hide.
- Resource types: 0x34 image brush (via CreateOrUpdateImageBrush), 0x1F viewport, 0x1C opacity.
- `MilStretch::Fill` (1) passed to CreateOrUpdateImageBrush.
- Object size 0x118; viewport at +0x108.
- Error lines: 0x13, 0x2C, 0x57, 0x88, 0x8F, 0x94, 0xB3, 0xBB, 0xBD, 0xC2, 0xCC, 0xD0, 0xD1, 0xED, 0x110.

## Relationships
- `CBitmapSource` (+0xE0): supplies the nine-grid instruction and the image brush.
- `CDrawGeometryInstruction` / `CDrawNineGridInstruction`: instructions on this visual.
- `CRippleEffect` (CRippleEffect.c:73): child image of the ripple visual.
- `CDesktopManager.c:2146` draws bitmaps with `CDrawImageInstruction` (a different instruction, not CImage).

## Re-implementation notes
- Geometry-mode instruction is added only once (instruction count check). Brush, viewport and opacity are updated in place by `CreateOrUpdateImageBrush`, so changing them does not rebuild the instruction.
- Keep the order of checks in `ValidateVisual` (0x1000 before 0x2000).
- `SetGeometry(NULL)` resets the viewport; keep that side effect.
- The dirty flag 0x20 is set by `UpdateBitmap` and handled by the base `CVisual::ValidateVisual` through the virtual `UpdateOpacity`.

## Open questions
None open.

Resolved:
1. ~~`+0xD8` as a gate~~ resolved: it is always `CVisual::m_instructions`' count (the DynArray at `+0xC0`, count at its `+0x18`). In geometry mode the geometry draw is the image's only instruction, and every change that invalidates it clears the list first: `SetGeometry` (`ClearInstructions`, error 0x57) and the switch to nine-grid mode (error 0xCC). The brush it references keeps its handle, because `CreateOrUpdateImageBrush` updates `*brush` in place when it exists. So "count == 0" means exactly "the geometry instruction must be built".
2. ~~Who clears dirty flag 0x20~~ resolved: `CVisual::ValidateVisual`, which calls the virtual `UpdateOpacity` (overridden here to send the opacity resource) and then clears the bit (`VISUAL_DIRTY_OPACITY`, error 0xCB). `UpdateBitmap` sets it when it is about to create a new opacity resource, so the new resource gets the current opacity.
3. ~~`MilStretch` value 1~~ resolved: `Fill`. The values follow WPF's `Stretch` (None 0, Fill 1, Uniform 2, UniformToFill 3), and `CThumbnailVisual` passes 2 for its aspect-preserving thumbnails. udwm puts it into `MILCMD_IMAGEBRUSH.Stretch` (`+0x7C`).

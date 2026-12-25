# CMeshButton

**Base:** `CMeshImage` (refcount +0x08, see CMeshImage.c / Mesh2D.md) · **Implements:** none · **Size:** 0xB8 bytes (`HeapAlloc(184)` in `CMeshButton::Create`)
**Source:** `../shared/dll/udwm/export/classes/CMeshButton.c` (14 functions). Vtable: `CMeshButton::vftable` @ 0x7FF72FE3370.

## Purpose
The mesh image used by a `CButton` (caption button) to draw one state of the button. Beyond the base `CMeshImage`, it can draw two extra bitmaps:
- a **glow** bitmap, appended as a nine-grid (stretchable) mesh around the button, and
- a **centred** bitmap (the glyph, for example the minimise bar or the close cross), appended as a single textured rectangle, scaled to fit the image area and centred.

`CButton` owns two of these (current state and previous state, for the crossfade). The button sets the bitmaps through `SetGlowImage` and `SetCenteredImage` in `CButton::DrawStateW`.

## Field layout
Offsets are bytes. Base `CMeshImage` fields are not fully decoded here; only the ones this class reads are listed.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CMeshButton::vftable` @ 0x7FF72FE3370 |
| +0x08 | DWORD | m_cRef | CBaseObject refcount (in the base class) |
| +0x10 | POINT | m_offset | `CMeshImage` base (`this[4..5]`): destination origin of the mesh image rect, used by `AppendMesh` |
| +0x18 | SIZE | m_size | `CMeshImage` base (`this[6..7]`): destination size, written by `SetSize` |
| +0x48 | QWORD | m_pSourceBitmap | (`this[9]`) bitmap-like object. Its +0x40 16-byte block is read as margins (left, right, top, bottom) when the centred image is placed. May be null (margins then 0). |
| +0x68 | CMesh2DVisual* | m_pParentVisual | the Mesh2D visual this image is attached to. `SetReverseRTLMirror` dirties it. Compared by `CButton::RedrawVisual` / `UpdateMeshPositionAndSize`. |
| +0xA0 | CBitmapSource* | m_pGlowImage | (`this[20]`) glow bitmap, AddRef'd. Its +0x20 block is `_MARGINS` (nine-grid). |
| +0xA8 | CBitmapSource* | m_pCenteredImage | (`this[21]`) centred glyph bitmap, AddRef'd. Its +0x18 is the pixel size (cx, cy). Its +0x50 block is a RECT (the source clip: left, top, right, bottom). Its +0x20 block is `_MARGINS`. |
| +0xB0 | BYTE | m_bReverseRTL | RTL mirror flag, passed to `AppendMeshRect` |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB8E8 | vector deleting destructor (calls `~CMeshButton` 0x7FF72FBB928) |
| 1 | +0x08 | 0x7FF72FB1C74 | `CMeshImage::Initialize(MIL_CHANNEL*)` (inherited) |
| 2 | +0x10 | 0x7FF72FA9554 | `CMeshButton::AppendMesh(Mesh2D&)` (override) |
| 3 | +0x18 | 0x7FF72FA8A78 | `CMeshImage::AppendMeshNineGrid(Mesh2D&, CBitmapSource*)` (inherited; called with the glow bitmap) |
| 4 | +0x20 | 0x7FF72FA94F0 | `CMeshButton::AddApproximateMeshSize(uint*, uint*)` (override) |
| 5 | +0x28 | 0x7FF72FA89D0 | `CMeshImage::AddNineGridMeshSize(_MARGINS const&, uint*, uint*)` (inherited; called for glow and centred) |

## Methods

### `CMeshButton::CMeshButton(void)` — 0x7FF72FB1FB8
`CMeshImage::CMeshImage(this)`; vtable = CMeshButton. The new fields (+0xA0, +0xA8, +0xB0) are not set here; the allocation is zeroed by the caller (`Create` relies on this via `HeapAlloc`).

### `virtual CMeshButton::~CMeshButton(void)` — 0x7FF72FBB928
vtable = CMeshButton. Release `+0xA0` (nulled), release `+0xA8` (nulled). `CMeshImage::~CMeshImage`.

### `static HRESULT CMeshButton::Create(MIL_CHANNEL* ch, CMeshButton** out)` — 0x7FF72FB1F2C
```
if (!out) return E_INVALIDARG (0x80070057)              // trace 0xBA
p = heap_alloc(184) ; if (!p) return E_OUTOFMEMORY (0x8007000E)   // trace 0xBA
obj = CMeshButton(p)
hr = obj->vtbl[+0x08](ch)          // CMeshImage::Initialize(channel)
if (hr >= 0) *out = obj; else trace 0xBA
Release(obj) if not transferred
return hr
```
Note the alloc is 184 bytes; the trace line is shared (0xBA) for all three failures.

### `HRESULT CMeshButton::AppendMesh(Mesh2D& mesh)` — 0x7FF72FA9554 (vt+0x10)
Appends this image's geometry to `mesh`. Three steps, each only if the previous succeeded:
1. `CMeshImage::AppendMesh(this, mesh)` (base image). Trace 0x29A on failure.
2. If `m_pGlowImage != null`: `vtbl[+0x18](this, mesh, m_pGlowImage)`, i.e. `AppendMeshNineGrid(mesh, glow)`. Asm: `r8` holds `this+0xA0` (loaded before the branch) and is passed as the third argument; trace 0x29E on failure.
3. Else-branch, if `m_pCenteredImage != null`:
```
x = (float)m_x; y = (float)m_y; w = (float)m_width; h = (float)m_height
L,R,T,B = (m_pSourceBitmap ? m_pSourceBitmap->+0x40 : {0,0,0,0})   // as read: L=[0], R=[1], T=[2], B=[3]
cx = centred->cx (+0x18); cy = centred->cy (+0x1C)
if (cx > 0 && cy > 0) {
    availW = max(0, w - (L + R))
    availH = max(0, h - (T + B))
    s = availW / cx
    if (availH / cy <= s) s = availH / cy          // fit within both dimensions
    s = (s <= 1.0f) ? s : 1.0f                     // never upscale (CLivePreview::ms_opacityGlassSheet = 1.0f)
    dstW = s * cx;  dstH = s * cy
    dstX = (float)floor((availW - dstW) * 0.5 + 0.5) + (x + L)
    dstY = (float)floor((availH - dstH) * 0.5 + 0.5) + (y + T)
    srcRect = { (double)centred->+0x50 (left), (double)centred->+0x54 (top),
                (double)max(0, centred->+0x58 - +0x50), (double)max(0, centred->+0x5C - +0x54) }
    dstRect = { dstX, dstY, dstW, dstH }           // four floats
    CMeshImage::AppendMeshRect(this, mesh, RECT const* = NULL, &srcRect, &dstRect, m_bReverseRTL)   // trace 0x2CB; asm: 5 args + this
}
```
Where `floor` is applied as `floor(v + 0.5)` (round to nearest). `AppendMeshRect` (mangled `(Mesh2D&, RECT const*, MilPointAndSizeD, MilPointAndSizeF, bool)`) takes the source rect as doubles and the destination as floats, both by reference (Win64 ABI), and the RECT pointer is NULL. An earlier seventh argument in the pseudocode is a Hex-Rays artifact; the call has no seventh argument (asm).

The clamp uses `CLivePreview::ms_opacityGlassSheet` (1.0f), so scale is capped at 1.0: the centred glyph is never enlarged beyond its natural size.

### `virtual HRESULT CMeshButton::AddApproximateMeshSize(uint* w, uint* h)` — 0x7FF72FA94F0 (vt+0x20)
```
CMeshImage::AddApproximateMeshSize(this, w, h)            // base
if (m_pGlowImage)    vtbl[+0x28](this, m_pGlowImage + 0x20, w, h)     // AddNineGridMeshSize(margins)
if (m_pCenteredImage) vtbl[+0x28](this, m_pCenteredImage + 0x20, w, h)
```
Each bitmap contributes its nine-grid margins to the estimated size.

### `void CMeshButton::SetGlowImage(CBitmapSource* b)` — 0x7FF72FA98C4
If `b != m_pGlowImage`: Release old, store `b` (AddRef), `CMeshImage::SetDirtyFlags(this, 1, 0x2000)`.

### `void CMeshButton::SetCenteredImage(CBitmapSource* b)` — 0x7FF72FA98F8
Same as `SetGlowImage` but for `+0xA8`.

### `void CMeshButton::SetReverseRTLMirror(bool)` — 0x7FF72FA9B3C
If `m_bReverseRTL != arg`: store, then `CVisual::SetDirtyFlags(m_pParentVisual, 0x2000)` (the parent Mesh2D visual, not the mesh).

## Constants, strings, registry values, messages
- Dirty bits: `CMeshImage::SetDirtyFlags(this, 1, 0x2000)` (bit 0x2000 = mesh content changed). `CVisual::SetDirtyFlags(parent, 0x2000)`.
- `AppendMesh` rounding: `floor(v + 0.5)`. Scale cap 1.0f (`CLivePreview::ms_opacityGlassSheet`).
- Centred image: source rect is the RECT at bitmap +0x50 (left, top, right, bottom). Pixel size at bitmap +0x18.
- Trace line numbers: 0xBA (Create), 0x29A, 0x29E, 0x2CB (AppendMesh).
- HRESULTs: E_INVALIDARG `0x80070057`, E_OUTOFMEMORY `0x8007000E`.

## Relationships
- Owned by `CButton` (`+0x110` current state, `+0x118` previous state). `CButton::DrawStateW` sets the primary bitmap through the base `CMeshImage::SetBitmapSource`, and the centred and glow bitmaps through this class.
- Parented to a `CMesh2DVisual` (`+0x68`); the parent is the button itself or the button's parent visual (see CButton.md).
- Calls `CMeshImage` (`AppendMesh`, `AppendMeshRect`, `AddApproximateMeshSize`, `Initialize`, `SetDirtyFlags`, `~CMeshImage`), `CVisual::SetDirtyFlags`, `CBitmapSource` (`AddRef`/`Release`, +0x18 size, +0x20 margins, +0x50 clip).
- `Mesh2D` (writer target for `AppendMesh*`; see Mesh2D.md).

## Re-implementation notes
- Size: `static_assert(sizeof(CMeshButton) == 0xB8)`. Fields +0xA0, +0xA8 are CBitmapSource pointers; +0xB0 is a BYTE.
- The glow path calls the base `AppendMeshNineGrid` through the vtable, so a re-implementation must keep it virtual. The centred path calls `AppendMeshRect` directly.
- Keep the order: base mesh, then glow nine-grid, then centred rect, and stop at the first error.
- The centred layout uses `min(availW/cx, availH/cy)` with the availability computed after removing the margins.

## Open questions
None open.

Resolved:
- ~~Arguments of the glow and centred appends~~ resolved from the asm: the glow bitmap is the third argument of `AppendMeshNineGrid` (`r8`), and `AppendMeshRect` has no seventh argument (see Methods).
- ~~`+0x48`~~ resolved: it's the `CMeshImage` base field `m_pSource` (`CBitmapSource*`, see `CMeshImage.md`; `+0x50` is the optional rect list). `CMeshButton` derives from `CMeshImage`, so its +0x40 block is the base class's opacity/colour region (`+0x44` = premultiplied colour), not a separate margins block.
- ~~`+0x10..+0x1C`~~ resolved: the `CMeshImage` base fields `m_offset` (`+0x10`) and `m_size` (`+0x18`); the field table now uses those names.

# CMesh2DVisual

**Base:** `CCanvas` (→ `CVisual`) · **Implements:** none · **Size:** 0x108 (see open question 1). Derived sizes: `CTopLevelMesh2DVisual` 0x110, `CButton` 0x180, `CAnimatedGlassSheet` 0x1E0. `CMesh2DVisual` itself is never allocated (protected ctor, subclasses only).
**Source:** `../shared/dll/udwm/export/classes/CMesh2DVisual.c` (15 functions). Vtable `CMesh2DVisual::vftable` @ `0x7FF72FE2A00`.

## Purpose
A canvas visual that draws a list of **mesh images** (`CMeshImage`) as one dwmcore mesh. Each mesh image is a textured quad set (rectangles from a `CBitmapSource`, a region, or a nine-grid). `UpdateMesh` (slot 19) rebuilds the dwmcore geometry from the images and records a `CDrawMesh2DInstruction` on the visual; `ValidateVisualPostSubgraph` (slot 4) drives the rebuild after the children are validated. Used as the base of `CTopLevelMesh2DVisual` (window frame/mesh for top-level windows), `CButton` (buttons) and `CAnimatedGlassSheet` (glass sheets).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 .. +0xE0 | | `CCanvas` / `CVisual` base | see `CVisual.md`; CCanvas adds nothing (`CCanvas::Create` allocates 0xE0). |
| +0xE0 | `DynArrayImpl<0>` | m_meshImages | 0x20 bytes: data +0xE0 (`CMeshImage*`, 8-byte elements, each `AddRef`'d), inline ptr +0xE8, inline capacity +0xF0, capacity +0xF4, **count +0xF8** (`DWORD`). |
| +0x100 | `MARGINS*` | m_pClipMargins | heap block (16 bytes, `Alloc` via vt+0x08) or NULL. Four ints `{cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight}`. Set by `SetClipMargins`. |
| +0x108 | | (end of documented fields) | `CTopLevelMesh2DVisual` adds a byte flag here (see that doc). |

Decompiler index forms: `*((_QWORD*)this+28)` = +0xE0 (list data), `*((_DWORD*)this+62)` = +0xF8 (list count), `*((_QWORD*)this+32)` = +0x100 (clip margins).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FD8FF0` | `vector deleting destructor` |
| 1 | +0x08 | `0x7FF72FB1190` | `virtual HRESULT Initialize(MIL_CHANNEL*)` → `CCanvas::Initialize` |
| 2 | +0x10 | `0x7FF72FA2E70` | `UpdateRenderData` (CVisual) |
| 3 | +0x18 | `0x7FF72FA14E0` | `ValidateVisual` (CVisual) |
| 4 | +0x20 | `0x7FF72FA3070` | `virtual HRESULT ValidateVisualPostSubgraph()` (own) |
| 5 | +0x28 | `0x7FF72FA32D8` | `SetParent` (CVisual) |
| 6 | +0x30 | `0x7FF72FB03B0` | `virtual HRESULT UpdateLayout()` (own; calls `CCanvas::UpdateLayout`) |
| 7 | +0x38 | `0x7FF72FA47A8` | `SetSize` (CVisual) |
| 8-10 | +0x40/48/50 | `0x7FF72FBC3D0` | mouse no-ops (CVisual) |
| 11 | +0x58 | `0x7FF72FBCD90` | `DoHitTest` (CVisual) |
| 12 | +0x60 | `0x7FF72FAFBA4` | `OnGlobalTimeUpdated` (CVisual) |
| 13 | +0x68 | `0x7FF72FD9FF4` | `Hide` (CVisual) |
| 14 | +0x70 | `0x7FF72FDA038` | `Unhide` (CVisual) |
| 15 | +0x78 | `0x7FF72FBF110` | `virtual HRESULT CloneVisualTree(CVisual**)` (own) |
| 16 | +0x80 | `0x7FF72FBC580` | `UpdateOpacity` (CVisual) |
| 17 | +0x88 | `0x7FF72FDA1C4` | `GetMirrorTransform` (CVisual) |
| 18 | +0x90 | `0x7FF72FAFCD4` | `UpdateOffset` (CVisual) |
| 19 | +0x98 | `0x7FF72FB18B8` | `virtual HRESULT UpdateMesh()` (own; the mesh rebuild) |

Overrides in derived vtables (from `vtables.txt`): `CTopLevelMesh2DVisual` overrides 1 (inherits `CMesh2DVisual::Initialize`), 15 and 19; `CAnimatedGlassSheet` overrides 0, 1, 3 (`ValidateVisual`), 12 (its PDB name is folded to `CRippleEffect::OnGlobalTimeUpdated`) and 13 (`Hide`); `CButton` overrides 1, 3 (`ValidateVisual`), 6 (`UpdateLayout`), 8/9/10 (`OnMouseEnter`/`OnMouseLeave`/`OnMouseLeftButton`), 12 (`OnGlobalTimeUpdated`) and 18 (`UpdateOffset`).

## Dirty bits used by this class
| Bit | Value | Set by | Handled in `ValidateVisualPostSubgraph` |
|-----|-------|--------|------------------------------------------|
| layout | 0x1000 | `UpdateLayout` (CMesh2DVisual); also sent by `CMeshImage::SetInsetFromParent` and `ReleaseCompositionResources` (owner notification) | `UpdateMeshLayout()` (non-virtual), then clear |
| mesh | 0x2000 | `InsertMeshImageAtIndex`, `RemoveMeshImage`, `RemoveAllMeshImages`, `SetClipMargins`, `CMeshImage::SetDirtyFlags` (owner notification) | `vt[19]` `UpdateMesh()` (error line 0xB6), then clear |
| render data | 0x04 (CVisual) | `ClearInstructions`, `AddInstruction`, `UpdateLayout` of CVisual | `vt[2]` `UpdateRenderData()` (error line 0xBD), then clear |

`ValidateVisualPostSubgraph` (0x7FF72FA3070) runs after the children (slot 4 in `CVisual::RenderRecursive`):
```c
if (flags & 0x1000) { UpdateMeshLayout(); flags &= ~0x1000; }
if (flags & 0x2000) { hr = vt[19](this) /*UpdateMesh*/; if (hr<0) { MIL(0xB6); return hr; } flags &= ~0x2000; }
if (flags & 0x4)    { hr = vt[2](this)  /*UpdateRenderData*/; if (hr<0) MIL(0xBD); else flags &= ~0x4; }
return hr;
```
`UpdateMesh` calls `ClearInstructions` and `AddInstruction`, which set bit 0x4 again; the final step therefore always runs after a mesh rebuild.

## Methods

### `CMesh2DVisual::CMesh2DVisual()` — 0x7FF72FB1310 (ctor)
`CCanvas::CCanvas(this)` (→ `CVisual::CVisual`), `vptr = CMesh2DVisual::vftable`, `DynArrayImpl<0>(this+0xE0, 0, 0)`. The clip-margin pointer is left NULL by the zeroed allocation.

### `virtual CMesh2DVisual::~CMesh2DVisual()` — 0x7FF72FBB4D4
`vptr = vftable`; `RemoveAllMeshImages()`; `Free(this+0x100)` (vt+0x20; free of NULL is a no-op in `ProcessHeapImpl::Free`); `DynArrayImpl<0>::~DynArrayImpl(this+0xE0)`; `CCanvas::~CCanvas(this)`.

### `virtual HRESULT CMesh2DVisual::Initialize(MIL_CHANNEL* const)` — 0x7FF72FB1190 (vt[1])
`hr = CCanvas::Initialize(this, channel)`; on failure `MIL(0x3C)`.

### `static HRESULT CMesh2DVisual::Create(MIL_CHANNEL* const, CMesh2DVisual**)` — OpenDWM (PORT10), not in the original
As `CCanvas::Create`: `HeapNew<CMesh2DVisual>()`, `Initialize(channel)`, released on failure (trace 40061). The
original only creates its subclasses (`CTopLevelMesh2DVisual` in `CTopLevelWindow::Initialize`). Used by
`CTopLevelWindow::UpdateAccentShadows` for an accent's drop shadows (`../../docs/accent-plan.md` decision 6).

### `virtual HRESULT CMesh2DVisual::UpdateLayout()` — 0x7FF72FB03B0 (vt[6])
`hr = CCanvas::UpdateLayout(this)` (CVisual layout + child layout-dirty flags). On failure `MIL(0xCF)`; else `SetDirtyFlags(0x1000)`.

### `void CMesh2DVisual::UpdateMeshLayout()` — 0x7FF72FA4920
For each mesh image `img` (index 0..count-1):
- `DoCanvasLayout(this->m_size (+0x70), img+0x20 (margins), img+0x18 (size), &pos, &size)` (see `CVisual::DoCanvasLayout`).
- If it returns TRUE: `CMeshImage::SetOffset(img, pos)` and `CMeshImage::SetSize(img, size)`.
Note the parent size used is this visual's own size, not the image's owner chain.

### `HRESULT CMesh2DVisual::InsertMeshImageAtIndex(CMeshImage* img, UINT index)` — 0x7FF72FA71D0
1. If `index > count` → `E_INVALIDARG` (lines 0x1AC/0x78).
2. `DynArrayImpl<0>::AddMultiple(this+0xE0, 8, 1)` (error 0x1B5); shift elements `[index, count-1)` right; `data[index] = img`.
3. If OK: `CBaseObject::AddRef(img)`; `img->m_pOwner (+0x68) = this`; `SetDirtyFlags(0x2000)`.

### `void CMesh2DVisual::RemoveMeshImage(CMeshImage* img)` — 0x7FF72FA7294
Find `img` in the list; if found, shift left and `count--`. Then unconditionally: `img->m_pOwner = NULL`; `CBaseObject::Release(img)`; `SetDirtyFlags(0x2000)`. **Quirk:** the Release runs even when `img` was not in the list (no matching AddRef) — keep only if the caller guarantees membership.

### `HRESULT CMesh2DVisual::InsertAfterMeshImage(CMeshImage* img, CMeshImage* after)` — 0x7FF72FA7308
If `after != NULL`: find its index `i` (not found → `E_INVALIDARG`, line 0x5F), `pos = i + 1`. If `after == NULL`: `pos = 0` (insert at the bottom). Calls `InsertMeshImageAtIndex(img, pos)` (error 0x66).

### `HRESULT CMesh2DVisual::AddMeshImage(CMeshImage* img)` — 0x7FF72FB1A0C
`InsertMeshImageAtIndex(img, count)` (append at the top).

### `HRESULT CMesh2DVisual::AddDrawMesh2DInstruction(CResource* texture, CResource* mesh)` — 0x7FF72FA7D88
`CDrawMesh2DInstruction::Create(mesh, texture, &inst)` (**argument order: mesh first**; error 0x151), then `CVisual::AddInstruction(this, inst)` (error 0x153); releases `inst`.

### `void CMesh2DVisual::RemoveAllMeshImages()` — 0x7FF72FBB520
For each image: `img->m_pOwner = NULL`; `Release(img)`. `count = 0`; `ShrinkToSize(this+0xE0, 8)`; `SetDirtyFlags(0x2000)`.

### `HRESULT CMesh2DVisual::SetClipMargins(const MARGINS* m)` — 0x7FF72FBE3C8
- `m == NULL`: if no clip block, return S_OK; else `Free` it, null the pointer, `SetDirtyFlags(0x2000)`.
- `m != NULL`: if no block: `Alloc(16)` (error `E_OUTOFMEMORY`, line 0x171), copy, dirty. If a block exists and differs: copy, dirty. Otherwise no-op. Returns S_OK.

### `HRESULT CMesh2DVisual::UpdateMesh()` — 0x7FF72FB18B8 (vt[19])
Rebuilds the mesh draw instruction. Step by step:
1. `clip`: if `m_pClipMargins` is non-NULL, build RECT `{ m.cxLeft, m.cyTop, W - m.cxRight, H - m.cyBottom }` with `W,H = this->m_size`; otherwise `clip = NULL` (the INT_MIN/INT_MAX defaults in the code are dead).
2. `CVisual::ClearInstructions(this)` (error 0x109).
3. `CResource::Create(13, channel, &meshList)` (error 0x111). Type 13 = a mesh instruction list resource.
4. Pass 1 over images: `tex = img->m_pSource (+0x48)->m_pTexture (+0x10, CResource*)`. The first non-NULL `tex` becomes `texture`. For each image with `tex`: `CMeshImage::SetMarginClip(img, clip)`, `CMeshImage::Validate(img)` (error 0x123, abort), `validCount++`.
5. If `texture != NULL`:
   - `CResource::BeginCommand(meshList, {129, h, 0}, 12, 4*validCount)` (error 0x12C). Opcode 129 starts a list of mesh-image handles.
   - Pass 2: for each image with `tex`: `CResource::AppendCommandData(meshList, &img->m_pMeshRes (+0x70)->handle, 4)` (error 0x135).
   - `CResource::EndCommand(meshList)` (error 0x139). **On an error in pass 2 or EndCommand the channel is left in the begin state**; the code does not call EndCommand on that path.
   - `AddDrawMesh2DInstruction(this, texture, meshList)` (error 0x13A).
6. Release `meshList`.
If no image has a texture, only step 2 has effect (instructions cleared, nothing added).

### `HRESULT CMesh2DVisual::CloneVisualTree(CVisual** pp)` — 0x7FF72FBF110 (vt[15])
`CCanvas::CloneVisualTree(this, pp)` (error 0x187); on success, for each mesh image: `CMeshImage::ReleaseCompositionResources(img)` (drops the image's dwmcore mesh resource so the clone can rebuild it). The clone is a plain `CCanvas`, not a `CMesh2DVisual`, so mesh images are not copied.

## Constants, strings, registry values, messages
- Opcodes sent through this class's visual resource or lists: `129` (0x81, begin mesh-image handle list on a type-13 resource), payload = 4-byte mesh-resource handles.
- MIL resource type `13` (mesh instruction list, used in UpdateMesh and CTopLevelMesh2DVisual::GetInstructionForLivePreview).
- Dirty bits 0x1000, 0x2000 (see table).
- Error line arguments as cited (original source line numbers).
- HRESULT `E_INVALIDARG` 0x80070057, `E_OUTOFMEMORY` 0x8007000E.

## Relationships
- Parent: `CCanvas` → `CVisual`. Children of concrete types: `CTopLevelMesh2DVisual` (created by `CTopLevelWindow::Initialize`, CTopLevelWindow.c:4240), `CAnimatedGlassSheet` (created in `CWindowArrangementTransition::EnsureAnimationObjects`, 480 bytes), `CButton` (CTopLevelWindow.c:2121, 384 bytes).
- Owns (refcounted) its `CMeshImage` items (`AddRef`/`Release`); each image holds a non-owning back pointer `m_pOwner` (+0x68).
- Uses `CMeshImage::{SetOffset, SetSize, SetMarginClip, Validate, SetDirtyFlags, ReleaseCompositionResources}`, `CDrawMesh2DInstruction::Create`, `CVisual::{DoCanvasLayout, ClearInstructions, AddInstruction}`, `CResource::{Create, BeginCommand, AppendCommandData, EndCommand}`.
- `CTopLevelMesh2DVisual::GetInstructionForLivePreview` reads the same image list (indices 13..22/26); see that doc.

## Re-implementation notes
- `UpdateMesh` requires the image's `m_pSource->m_pTexture` (+0x48 → +0x10) and `m_pMeshRes` (+0x70 of the image); `Validate` creates `m_pMeshRes`, so Validate must run before the handle is read (it does, in pass 1).
- The begin/append/end sequence must always end with `EndCommand`, or the channel is left in an open command. The original does not do that on the error path; a faithful port may reproduce that, but it is a latent bug.
- `RemoveMeshImage` releases without a matching AddRef when the image is not in the list. Re-implement with a membership check if you want safety.
- The clip rectangle conversion (margins → RECT using the visual's size) matters for `CMeshImage::AppendMeshRect`.
- `CloneVisualTree` clones as `CCanvas`; subclasses rely on this (CTopLevelMesh2DVisual has its own switch, see that doc).

## Open questions
None open.

Resolved:
1. ~~Size~~ resolved: **0x108**. The ctor (0x7FF72FB1310) is `CCanvas` (0xE0) + DynArray at +0xE0, and the highest field touched by any `CMesh2DVisual` method is the pointer at +0x100. `CTopLevelMesh2DVisual` is allocated with 0x110 (`AllocClear(0x110)`, 0x7FF72FB0B67) and adds its byte at +0x108. `CMesh2DVisual` itself is never allocated directly (protected ctor; only subclasses).
2. ~~Offset in `UpdateMesh`'s clip RECT~~ resolved (asm 0x7FF72FC9D7A..0x7FF72FC9DA2): `{m.cxLeft, m.cyTop, this->m_size.cx - m.cxRight, this->m_size.cy - m.cyBottom}` with `[rdi+70h]`/`[rdi+74h]` of the visual itself; no image or owner offset is applied. The RECT is in the visual's own coordinates, the same space as the images' offsets.
3. ~~Re-entrancy of `SetMarginClip` during `UpdateMesh`~~ resolved: none. `SetMarginClip` (0x7FF72FA7D50) only stores the RECT and calls `CMeshImage::SetDirtyFlags(1, 0x2000)`, which ORs 1 (geometry dirty) into the image's `+0x78` and calls `CVisual::SetDirtyFlags(0x2000)` on the owner; nothing is validated there. That bit makes the following `CMeshImage::Validate` rebuild the image's mesh with the new clip. `UpdateMesh` runs from `ValidateVisualPostSubgraph`, which clears 0x2000 only after `UpdateMesh` has returned successfully (0x7FF72FA3070), so the bit set during the pass is absorbed and the mesh is not rebuilt twice.

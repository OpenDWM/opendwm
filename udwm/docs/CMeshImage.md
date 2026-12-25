# CMeshImage

**Base:** `CBaseObject` (not a visual) · **Implements:** none · **Size:** 0xA0 bytes (160) (from `CMeshImage::Create`, `CMeshImage.c:1129`: `AllocClear(160)`)
**Source:** `../shared/dll/udwm/export/classes/CMeshImage.c` (24 functions). Vtable `CMeshImage::vftable` @ `0x7FF72FE3340` (6 slots). `CMeshButton` (184 bytes) is a subclass with its own vtable @ `0x7FF72FE3370`.

## Purpose
One textured mesh element of a `CMesh2DVisual`. It turns a source (`CBitmapSource`: texture resource, nine-grid margins and a source rectangle) plus optional rectangle lists, a clip, a viewport and an opacity into 2D mesh geometry: vertex positions, UVs, a per-vertex colour and an index list, held in a temporary `Mesh2D` that is streamed to a dwmcore mesh resource (`CMeshImage+0x70`, MIL type 12). The owning `CMesh2DVisual` then references the mesh resource from its mesh draw instruction. Lifetime: created by `Create`, owned (refcounted) by the owner visual's list, and holds its `CBitmapSource` (refcounted). The back pointer `+0x68` is non-owning.

Two-stage update: setters change fields and mark dirty bits (`CMeshImage::SetDirtyFlags` also marks the owner visual with `0x2000` or `0x1000`); `Validate` (called from `CMesh2DVisual::UpdateMesh`) regenerates the geometry or only the colour.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMeshImage::vftable` @ `0x7FF72FE3340` |
| +0x08 | `DWORD` | m_cRef | `CBaseObject` refcount |
| +0x10 | `POINT` | m_offset | x (int) +0x10, y +0x14. `SetOffset` (dirty bit 1, owner 0x2000). Used as the origin added to clip and destination rects. |
| +0x18 | `SIZE` | m_size | cx +0x18, cy +0x1C. `SetSize` (dirty 1, owner 0x2000). Default for viewport width/height when they are 0. |
| +0x20 | `MARGINS` | m_insetFromParent | cxLeftWidth +0x20, cxRightWidth +0x24, cyTopHeight +0x28, cyBottomHeight +0x2C. Default 0x7FFFFFFF. `SetInsetFromParent` (dirty 1, owner **0x1000**). Used with the owner's size by `DoCanvasLayout` in `UpdateMeshLayout`. |
| +0x30 | `RECT` | m_clipBounds | clip bounds in parent space (offset by m_offset). Default `{INT_MIN, INT_MIN, INT_MAX, INT_MAX}` (unbounded). `SetClip` (dirty 1, owner 0x2000). |
| +0x40 | `DWORD` | m_hiddenMargins | nine-grid flags (`MeshHiddenMargins::FlagsEnum`): bit0 hide left column, bit1 right column, bit2 top row, bit3 bottom row. `SetHiddenMargins`. |
| +0x44 | `DWORD` | m_colour | packed alpha: all four bytes equal the alpha (`0x01010101 * a`). Default `0xFFFFFFFF` (ctor `-1`). Written by `SetOpacity(float)`; copied into the per-vertex colour array by `AppendMeshRect`. |
| +0x48 | `CBitmapSource*` | m_pSource | refcounted (`SetBitmapSource`). Its +0x10 = texture `CResource*`, +0x20 = nine-grid `MARGINS`, +0x30 = a RECT used by the nine-grid destination (see AppendMeshNineGrid), +0x50 = source RECT (texels). |
| +0x50 | `DynArrayImpl<RECT>*` | m_pRects | heap block (0x20 bytes, 16-byte elements) or NULL; set by `SetGeometry(HRGN)`. Each RECT is one quad (rectangle geometry). Count at +0x18 of the block. |
| +0x58 | `MilPointAndSizeL` | m_viewport | x +0x58, y +0x5C, w +0x60, h +0x64. `SetViewPort`. When w/h are 0 the size at +0x18/+0x1C is used. Its origin is subtracted in `AppendMesh`. |
| +0x68 | `CMesh2DVisual*` | m_pOwner | non-owning back pointer; set by `InsertMeshImageAtIndex` and cleared by `RemoveMeshImage`. Dirty notifications go to it. |
| +0x70 | `CResource*` | m_pMeshRes | dwmcore mesh geometry resource, MIL type 12; created by `EnsureMeshResource`; released in dtor and `ReleaseCompositionResources`. Its +0x18 = handle (used in the owner's list command). |
| +0x78 | `DWORD` | m_dirtyFlags | bit0 = geometry dirty (full rebuild); bit1 = colour dirty. Cleared (`&= ~3`) at the end of `Validate`. |
| +0x80 | `MIL_CHANNEL*` | m_pChannel | stored by `Initialize`; used by `EnsureMeshResource`. |
| +0x88 | `RECT` | m_marginClip | margin clip RECT from `CMesh2DVisual::UpdateMesh`, valid when `m_hasClip` is set. |
| +0x98 | `BYTE` | m_hasClip | bool, set by `SetMarginClip`. |
| +0x99 | `BYTE` | m_mirror | bool (ctor 0), passed as the mirror flag to `AppendMeshRect`; read by `AppendMeshNineGrid`. |
| +0xA0 | | (end) | sizeof 0xA0. |

Decompiler index forms: `this[1]` (m128i) = +0x10; `this[2]` = +0x20; `this[3]` = +0x30; `this[4]` = +0x40; `this[9]` (m128i) = +0x90 (+9 byte = +0x99); `*((_DWORD*)this+17)` = +0x44; `*((_DWORD*)this+30)` = +0x78; `*((_QWORD*)this+9)` = +0x48; `*((_QWORD*)this+10)` = +0x50; `*((_QWORD*)this+13)` = +0x68; `*((_QWORD*)this+14)` = +0x70; `*((_QWORD*)this+16)` = +0x80.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FBB70C` | vector deleting dtor (`~CMeshImage`) |
| 1 | +0x08 | `0x7FF72FB1C74` | `virtual HRESULT Initialize(MIL_CHANNEL*)` |
| 2 | +0x10 | `0x7FF72FA8570` | `virtual HRESULT AppendMesh(Mesh2D&)` |
| 3 | +0x18 | `0x7FF72FA8A78` | `virtual HRESULT AppendMeshNineGrid(Mesh2D&, CBitmapSource*)` |
| 4 | +0x20 | `0x7FF72FA850C` | `virtual void AddApproximateMeshSize(uint*, uint*)` |
| 5 | +0x28 | `0x7FF72FA89D0` | `virtual void AddNineGridMeshSize(const MARGINS&, uint*, uint*)` |

`CMeshButton::vftable` (0x7FF72FE3370) overrides slot 2 (`CMeshButton::AppendMesh`, 0x7FF72FA9554), slot 4 (`CMeshButton::AddApproximateMeshSize`, 0x7FF72FA94F0), and slot 0; slots 1, 3 and 5 are inherited.

## Methods

### `CMeshImage::CMeshImage()` — 0x7FF72FB1DF4 (ctor)
`CBaseObject::CBaseObject(this)`; `+0x44 = -1` (opaque); `+0x30 = +0x34 = INT_MIN`; `+0x38 = +0x3C = INT_MAX`; `+0x20 = +0x24 = +0x28 = +0x2C = INT_MAX`; `+0x99 = 0`; `vptr = CMeshImage::vftable`.

### `static HRESULT CMeshImage::Create(MIL_CHANNEL* const, CMeshImage**)` — 0x7FF72FB1D68
`AllocClear(160)` (vt+0x10); ctor; `vt[1](channel)` (Initialize); on failure release. Out-pointer NULL → `E_INVALIDARG` (line 0x93). OOM → `E_OUTOFMEMORY`.

### `virtual HRESULT CMeshImage::Initialize(MIL_CHANNEL*)` — 0x7FF72FB1C74 (vt[1])
`m_pChannel = channel`; return S_OK.

### `virtual CMeshImage::~CMeshImage()` — 0x7FF72FBB74C
`vptr = vftable`; if `m_pRects`: `DynArrayImpl<0>::~DynArrayImpl` then `Free` the block (vt+0x20); release and null `m_pSource`; release and null `m_pMeshRes`; `CBaseObject::~CBaseObject`. `m_pOwner` is not released (non-owning).

### `void CMeshImage::DisconnectFromParent()` — 0x7FF72FA7B0C
If `m_pOwner`: `CMesh2DVisual::RemoveMeshImage(m_pOwner, this)`.

### `void CMeshImage::SetMarginClip(const RECT* r)` — 0x7FF72FA7D50
- `r == NULL`: if `!m_hasClip` return; else `m_hasClip = 0`, `SetDirtyFlags(1, 0x2000)`.
- `r != NULL`: if `!m_hasClip || !EqualRect(&m_marginClip, r)`: `m_hasClip = 1`, copy the RECT, `SetDirtyFlags(1, 0x2000)`.

### `HRESULT CMeshImage::Validate()` — 0x7FF72FA7EB0
Brings the dwmcore mesh resource up to date. Outline:
1. `EnsureMeshResource()` (error 0x208 on failure).
2. If `m_dirtyFlags & 1` (geometry dirty):
   - Build a stack `Mesh2D` (four `DynArrayImpl<0>`s at Mesh2D +0x00 positions (12-byte elements), +0x20 UVs (16-byte), +0x40 indices (4-byte), +0x60 colours (4-byte); clip pointer at +0x88 = `&m_marginClip` if `m_hasClip`, else NULL; z at +0x80). `Mesh2D::Reset`.
   - `vt[4](this, &vertexCount, &indexCount)` (AddApproximateMeshSize). Then `Grow` positions by `vertexCount` (12 bytes; error 0x21C), UVs by `vertexCount` (16; 0x21D), colours by `vertexCount` (4; 0x21E), indices by `indexCount` (4; 0x21F).
   - `vt[2](this, &mesh)` (AppendMesh; error 0x227).
   - Header `{128, h, posBytes, uvBytes, colourBytes, indexBytes}` (24 bytes) with `BeginCommand(m_pMeshRes, header, 24, total)` (error 0x241), where `posBytes = 12*posCount`, `uvBytes = 16*uvCount`, `colourBytes = 4*colourCount`, `indexBytes = 4*indexCount` and `total` is their sum.
   - `AppendCommandData` in that order: positions (0x243), UVs (0x244), colours (0x245), indices (0x246). `EndCommand` (0x247).
   - Release the four arrays. (Failure paths release them too.)
3. Else if `m_dirtyFlags & 2` (colour dirty): `CResource::Send(m_pMeshRes, {102, h, m_colour}, 12)` (error 0x252). If bit0 is set the geometry path already includes the colour, so bit1 is not sent separately.
4. `m_dirtyFlags &= ~3`.

### `HRESULT CMeshImage::EnsureMeshResource()` — 0x7FF72FA8198
If `m_pMeshRes == NULL`: `CResource::Create(12, m_pChannel, &m_pMeshRes)` (error 0x517).

### `void CMeshImage::SetOffset(const POINT&)` — 0x7FF72FA8410
If differs: store at +0x10 and `SetDirtyFlags(1, 0x2000)`.

### `void CMeshImage::SetSize(const SIZE&)` — 0x7FF72FA8438
If differs: store at +0x18 and `SetDirtyFlags(1, 0x2000)`.

### `virtual void CMeshImage::AddApproximateMeshSize(uint* verts, uint* indices)` — 0x7FF72FA850C (vt[4])
If `m_pSource` is NULL: nothing. If `m_pRects` non-NULL: `*verts += 4 * count(m_pRects)`, `*indices += 6 * count(m_pRects)`. Otherwise: `vt[5](this, &m_pSource->+0x20 (MARGINS), verts, indices)` (nine-grid count).

### `virtual void CMeshImage::AddNineGridMeshSize(const MARGINS& m, uint* verts, uint* indices)` — 0x7FF72FA89D0 (vt[5])
`cells = ((m.cxRight > 0) + (m.cxLeft > 0) + 1) * ((m.cyBottom > 0) + (m.cyTop > 0) + 1)`; `*verts += 4*cells`; `*indices += 6*cells`.

### `void CMeshImage::SetDirtyFlags(DWORD selfBits, DWORD ownerBits)` — 0x7FF72FA8544
`m_dirtyFlags |= selfBits`; if `m_pOwner`: `CVisual::SetDirtyFlags(m_pOwner, ownerBits)`. The owner bit used is 0x2000 for geometry/source changes and 0x1000 for layout (`SetInsetFromParent`, `ReleaseCompositionResources`).

### `virtual HRESULT CMeshImage::AppendMesh(Mesh2D& mesh)` — 0x7FF72FA8570 (vt[2])
Structure as decompiled (see open question 1):
- If `m_pSource` is non-NULL: `rects = m_pRects`. If `rects` is non-NULL and its count > 0: for each RECT `r` (index `i`), if `!IsRectEmpty(r)`: `AppendMeshRect(this, mesh, r, uv, dst, m_mirror)` where `uv` and `dst` are built from `r` (the destination rectangle is `r` plus `m_offset`, clipped to the bounds and viewport logic, see AppendMeshRect). On an error: `MIL(0x3D3)` and return the error.
- Else (`m_pSource` NULL): `vt[3](this, mesh)` (the nine-grid slot, arguments partly lost by the decompiler).

### `HRESULT CMeshImage::AppendMeshRect(CMeshImage* this, Mesh2D& mesh, const RECT* srcRect, double uv[4], float dst[4], bool mirror)` — 0x7FF72FA8614
Called with `srcRect = NULL` for nine-grid cells, and with the source rectangle for rectangle lists. Parameters: `uv` = source rectangle as `{x, y, w, h}` doubles (texels); `dst` = destination rectangle as `{x, y, w, h}` floats; `mirror` = horizontal flip.
1. **Clip.** If `m_clipBounds` is not the unbounded sentinel, or `mesh.clip` (+0x88) is non-NULL: `rc = m_clipBounds + m_offset`; if `mesh.clip`: `rc = IntersectRect(rc, mesh.clip)` when the bounds are set, else `rc = *mesh.clip`. Then `ClipRectAndSimilarRect(rc, dst, uv)` clips `dst` to `rc` and scales `uv` proportionally.
2. If `dst.w > 0 && dst.h > 0`:
   - **Positions** (4 × `D2DVector3 {x, y, z}` floats, z = `mesh.m_z` +0x80): TL = `(x, y)`, TR = `(x+w, y)`, BR = `(x+w, y+h)`, BL = `(x, y+h)`.
   - **UVs** (4 × double pairs from `uv`): TL = `(u0, v0)`, TR = `(u1, v0)`, BR = `(u1, v1)`, BL = `(u0, v1)` with `u1 = u0 + uw`, `v1 = v0 + vh`. If `mirror`: when `srcRect` is given, each U is reflected about the source rect (`u' = srcRect.left + srcRect.right - u`); when not, TL↔TR and BL↔BR are swapped.
   - **Colours**: four DWORDs = `m_colour` (+0x44).
   - **Indices**: six `vertexBase + table[i]` where `vertexBase` is the mesh's position count before the append and `table` is six DWORD constants at `0x7FF72FE33A0` = `{1, 0, 3, 3, 2, 1}` (read with `tools/peek.py`), giving the triangles (1,0,3) and (3,2,1) over the TL,TR,BR,BL vertices.
   - Appends: positions to mesh +0x00 (`DynArray`, 12-byte, errors 0x4E8, 0xB0 overflow, 0xBB), UVs to +0x20 (16-byte, 0x4E9), colours to +0x60 (`AddMultiple` 4-byte ×4, 0x4EA), indices to +0x40 (4-byte, 0x4EE). Each append checks capacity against the DynArray `capacity` field and either grows or copies.
   Returns the first failure.

### `void CMeshImage::AppendMeshNineGrid(Mesh2D& mesh, CBitmapSource* src)` — 0x7FF72FA8A78 (vt[3])
Splits the image into a 3×3 grid and appends one `AppendMeshRect` per visible cell:
- `margins = src+0x20` (nine-grid insets); source size `sz = (src+0x50 RECT w, h)` clamped ≥ 0.
- `CDrawNineGridInstruction::GetNineGridLayout(&margins, &sz, &layout)`; for each cell `k` in 0..8: `GetCurrentRect(k, &layout, &dstInt)` and `GetCurrentRect(k, &layoutSrc, &srcInt)`.
- Destination: `rcDest = { m_offset.x - outset.left, m_offset.y - outset.top, m_size.cx + outset.left + outset.right, m_size.cy + outset.top + outset.bottom }` with `outset = src+0x30`. Each hidden margin grows `rcDest` by that nine-grid inset on its side (left/top also move the origin), so the hidden cells fall outside the visible rectangle. The destination layout is `GetNineGridLayout(margins, rcDest)`; the source layout uses the source rect `src+0x50` (`{left, top, max(w,0), max(h,0)}`).
- Skip a cell when its width or height ≤ 0, or when hidden by `m_hiddenMargins`: column 0 hidden if bit0, column 2 if bit1, row 0 if bit2, row 2 if bit3.
- Centre column/row cells (index 1) get a half-pixel offset on the left/top and a 1-pixel shrink on the right/bottom (`x += 0.5`, `w -= 1`) to avoid bleeding.
- `AppendMeshRect(this, mesh, NULL, srcDouble, dstFloat, m_mirror)` per cell; error line 0x481 on failure.

### `void CMeshImage::SetOpacity(float a)` — 0x7FF72FA9368
`v = (int)floor(a*255 + 0.5)`, clamped to `[0,255]`; `colour = 0x01010101 * v`; if different from `m_colour`: `SetDirtyFlags(2, 0x2000)` and store. (The decompiler dropped the store value; `colour` is inferred from the comparison.)

### `void CMeshImage::SetBitmapSource(CBitmapSource* s)` — 0x7FF72FA9850
If different: release old `m_pSource`; store `s`; `AddRef(s)` if non-NULL; `SetDirtyFlags(1, 0x2000)`.

### `void CMeshImage::SetHiddenMargins(int flags)` — 0x7FF72FA9B60
If different: store at +0x40; `SetDirtyFlags(1, 0x2000)`.

### `void CMeshImage::SetViewPort(const MilPointAndSizeL* vp)` — 0x7FF72FA9EC8
Copy 16 bytes to +0x58, or zero them if NULL; `SetDirtyFlags(1, 0x2000)` (unconditional).

### `void CMeshImage::SetInsetFromParent(const MARGINS& m)` — 0x7FF72FAA118
If any of the four differs: copy to +0x20; `SetDirtyFlags(1, 0x1000)`.

### `HRESULT CMeshImage::SetGeometry(HRGN hrgn)` — 0x7FF72FAA158
- `hrgn == NULL`: destroy `m_pRects` (DynArray dtor, Free) and null it; `SetDirtyFlags(1, 0x2000)`.
- Otherwise: `GetRegionData` twice (sizes from `GetRegionData(hrgn, 0, 0)`), `GpMalloc` the buffer (error 0x285), copy; create `m_pRects` if needed (`Alloc(32)` + `DynArrayImpl<0>(…, 16)`, error 0x291); set count 0; `AddMultiple(m_pRects, 16, nCount)` (error 0x298); copy the RECTs; `SetDirtyFlags(1, 0x2000)`.
- On `GetRegionData` failure: `MIL(0x282)` (size query) or `MIL(0x28D)` (data query), with the Win32 error mapped to an HRESULT (`0x80070000 | err`, or `-2003304445` when the mapped value is non-negative). Free the buffer with `GpFree` on exit.

### `void CMeshImage::SetClip(const RECT& r)` — 0x7FF72FB2FC0
If not `EqualRect`: store at +0x30; `SetDirtyFlags(1, 0x2000)`.

### `void CMeshImage::ReleaseCompositionResources()` — 0x7FF72FBF180
Release and null `m_pMeshRes` (+0x70); `SetDirtyFlags(1, 0x1000)`.

## Constants, strings, registry values, messages
- Opcodes: `128` (0x80, mesh geometry with a 24-byte header and four arrays, on the type-12 mesh resource), `102` (0x66, colour update: `{102, h, colour}` 12 bytes).
- MIL resource type `12` (mesh geometry).
- Colour packing `0x01010101`; default colour `0xFFFFFFFF`.
- Sentinels: `0x7FFFFFFF` (margins unset), `INT_MIN`/`INT_MAX` (unbounded clip).
- Index table `0x7FF72FE33A0` = six DWORDs `{1, 0, 3, 3, 2, 1}` (read with `tools/peek.py`).
- Dirty bits: self `1` (geometry), `2` (colour); owner `0x2000` (mesh rebuild), `0x1000` (layout).
- Hidden-margin flags: `1` left, `2` right, `4` top, `8` bottom.
- HRESULT `E_OUTOFMEMORY`, `E_INVALIDARG`, `ERROR_ARITHMETIC_OVERFLOW` as in the other classes.

## Relationships
- Owned by `CMesh2DVisual` (list at +0xE0; back pointer at +0x68). `CTopLevelMesh2DVisual` uses the same images, with index ranges 13..22 for the live-preview mesh.
- Refers to a `CBitmapSource` (+0x48), whose +0x10 is the texture `CResource`; the nine-grid layout comes from `CDrawNineGridInstruction::GetNineGridLayout` / `GetCurrentRect` (other group).
- Uses `Mesh2D` (the stack geometry container; see the Mesh2D helper docs), `DynArrayImpl<0>` (`DynArrayImpl.md`), `ClipRectAndSimilarRect`, `IntersectRect`, `EqualRect`, `OffsetRect`, `IsRectEmpty`, `GetRegionData`, `GpMalloc/GpFree`.
- `CMeshButton` (created by `CMeshButton::Create`, `CMeshButton.c:237`, 184 bytes) subclasses this and overrides `AppendMesh` (it calls the base, then optionally slot 3).

## Re-implementation notes
- The `Mesh2D` stream layout matters for dwmcore: positions 12 bytes (float x, y, z), UVs 16 bytes (two doubles), colours 4 bytes, indices 4 bytes. Keep this order in the 128 command.
- `Validate` must always end with `EndCommand` (the error paths of `BeginCommand` … `EndCommand` do so).
- `AddApproximateMeshSize` and the actual append must produce the same counts; the buffers are grown from the approximate counts, so an undercount would overflow (the code relies on exact counts).
- The clip is applied in `AppendMeshRect` in parent space: `m_clipBounds + m_offset`, intersected with the mesh-level clip (Mesh2D +0x88).
- `SetOpacity` rounds with `floor(a*255 + 0.5)`.
- `SetGeometry` uses GDI region data; the HRESULT mapping for GDI errors is unusual (`-2003304445` for a non-negative value) — keep it only if you need bit-exact errors.

## Open questions
None open.

Resolved:
1. ~~AppendMesh branch structure~~ resolved (asm 0x7FF72FA8590): `if (!m_pSource /*+0x48*/) return S_OK; if (!m_pRects /*+0x50*/) return vt[3](this, mesh) /* AppendMeshNineGrid, whole image */; else for each non-empty rect → AppendMeshRect(...)`. Not inverted: Hex-Rays had dropped the `mesh` argument of `vt[3]` and the agent misread the nesting. This matches `AddApproximateMeshSize`.
2. ~~The nine-grid destination rectangle~~ resolved in layer 3: see `AppendMeshNineGrid` (outset `src+0x30` around `m_offset`/`m_size`, grown by the hidden margins).
3. ~~`SetOpacity` value~~ resolved (asm 0x7FF72FA9368): `a = clamp((int)floor(opacity*255.0f + 0.5), 0, 255); c = a * 0x01010101; if (c != +0x44) { SetDirtyFlags(2, 0x2000); +0x44 = c; }`. The 0.5 is the pooled double at 0x7FF72FE3198.
4. ~~`Validate` Grow counts~~ resolved: `vt[4]` (`AddApproximateMeshSize(&nVerts, &nIdx)`), then `Grow(pos, 12, nVerts)`, `Grow(uv, 16, nVerts)`, `Grow(+0x60 colours, 4, nVerts)`, `Grow(+0x40 indices, 4, nIdx)`. See `Mesh2D.md` for the corrected array roles.
5. ~~Naming of `+0x78` and `+0x48/+0x50`~~ resolved: the public symbols carry no member names, so every field name is ours and describes its use (they match `src/CMeshImage.h`). `+0x78` is the image's own dirty word (1 = geometry, set by offset, size, clip, hidden-margin and source changes; 2 = colour, set by `SetOpacity`), cleared by `Validate`; `+0x48` is the bitmap source and `+0x50` the optional rectangle list of `SetGeometry`.

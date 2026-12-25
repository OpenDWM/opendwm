# CMILMesh3D
**Base:** `CMILObject` (+0x00), `IMILMesh3D` (+0x18) · **Size:** 0xB0 bytes (`Create`: `Alloc(176)`)
**Source:** export/classes/CMILMesh3D.c (22 functions); `/src/CMILMesh3D.{h,cpp}`. Differential test:
`Diff_CMILMesh3D` (the original's mesh called through our `IMILMesh3D` declaration).

## Purpose
A triangle mesh with fixed vertex and index counts: positions, texture coordinates, 32-bit indices, optional blend
colours, and cached position and texture-coordinate bounds. Created by `CMilMeshGeometry3DDuce` (layer 5).

## IMILMesh3D ({3DA1B28D-4B61-40B9-A0C1-1FA2E230437E}, 0x7FF4E183AC8), vtable 0x7FF4E179D20
+0x18 GetBounds, +0x20 CopyPositionsFrom, +0x28 CopyTextureCoordinatesFrom, +0x30 CopyIndicesFrom, +0x38
CopyBlendColorsFrom, +0x40 CloneMesh, +0x48 GetNumVertices, +0x50 NotifyPositionChange, +0x58 an empty method (folded
`retn`; name unknown), +0x60 GetPositions, +0x68 GetTextureCoordinates, +0x70 GetBlendColors, +0x78 GetIndices, +0x80
SetPosition. The primary vtable 0x7FF4E178150 adds +0x28 GetDiffuseColors, +0x30 HasBlendColors, +0x38
CopyTextureCoordinatesFromDoubles.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x20 | `UINT *` | m_pIndices | |
| +0x28 | `D2DVector3 *` | m_pPositions | |
| +0x30 | `D2DVector2 *` | m_pTextureCoordinates | |
| +0x38 | `DWORD *` | m_pDiffuseColors | never set in dwmcore |
| +0x40 | `DWORD *` | m_pBlendColors | |
| +0x48 | `UINT` | m_cVertices | |
| +0x4C | `UINT` | m_cIndices | |
| +0x50 | `CMilPointAndSize3F` | m_bounds | |
| +0x68 | `CRectF<BaseSampling>` | m_textureCoordinateBounds | |
| +0x78 | `BOOL` | m_fBoundsValid | both bounds |
| +0x80 | `size_t` | m_cbPositions | `12 · vertices` |
| +0x88 | `size_t` | m_cbTextureCoordinates | `8 · vertices` |
| +0x90 | `size_t` | m_cbIndices | `4 · indices` |
| +0x98 | `size_t` | m_cbDiffuseColors | 0 |
| +0xA0 | `size_t` | m_cbBlendColors | 0 until CopyBlendColorsFrom |
| +0xA8 | `bool` | | false, not read |

## Methods
- 0x7FF4E0ED02C `static Create(factory, vertices, indices, IMILMesh3D **)`: OOM (144); constructor failure (147, deleted);
  AddRef, returns the interface.
- 0x7FF4E0ED0E4 constructor: sizes with overflow checks (60, 61, 62; they cannot fail for 32-bit counts), allocates the
  positions (77) and texture coordinates (87) when there are vertices and the indices (100) when there are indices,
  uninitialized; errors through `*phr`.
- 0x7FF4E0E90E0 destructor: frees indices, positions, diffuse, texture coordinates, blend colours.
- 0x7FF4E172474 `HrFindInterface`: `IID_IMILMesh3D` → the interface, else E_NOINTERFACE (no NULL check).
- 0x7FF4E0E7F68 `GetBounds` / 0x7FF4E0EA2C8 `GetTextureCoordinateBounds` (non-virtual): `CalculateBounds` when invalid
  (507 / 533).
- 0x7FF4E0ECD28 `CalculateBounds` (private): the position box from `D3DXComputeBoundingBox` (575) or `sc_boxEmpty`;
  the texture rectangle by separate `>`/`<` comparisons (NaN skipped) or all zero; valid = TRUE.
- 0x7FF4E0ECA6C `CopyPositionsFrom(p, cb)`: `cb` must equal the array size and `p` non-NULL (199); invalidates the bounds.
- 0x7FF4E172308 `CopyTextureCoordinatesFrom(p, cb)`: NULL clears; size mismatch → E_INVALIDARG (243); bounds not
  invalidated.
- 0x7FF4E0ECAB0 `CopyTextureCoordinatesFromDoubles(p, cb)`: converts to float; vertices beyond `cb / 16` get (0, 0);
  NULL clears.
- 0x7FF4E0ECB78 `CopyIndicesFrom(p, cb)`: exact size (349).
- 0x7FF4E0ECBB8 `CopyBlendColorsFrom(p, cb)`: frees the array when `cb` is 0 or changes; `cb` must be `4 · vertices`
  (407); allocates (392) and copies.
- 0x7FF4E172360 `CloneMesh`: Create (435) and copies positions, texture coordinates, indices, blend colours (441-444).
- 0x7FF4E0E905C GetNumVertices, 0x7FF4E172468 NotifyPositionChange (invalidates), 0x7FF4E1724C4 SetPosition
  (E_INVALIDARG for a bad index; bounds not invalidated), 0x7FF4E0EA360/348/330/30C, 0x7FF4E1724F8 the getters,
  0x7FF4E0EA378 HasBlendColors.

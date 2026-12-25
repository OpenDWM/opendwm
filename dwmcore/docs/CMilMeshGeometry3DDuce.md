# CMilMeshGeometry3DDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** 0x68 bytes (104) (factory type 0x0A, `AllocClear(104)`, `CResourceFactory.md`; dtor 0x7FF4E0E6740)
**Source:** export/classes/CMilMeshGeometry3DDuce.c (7 functions). Command: opcode 127 (`MILCMD_MESHGEOMETRY3D`, header + four arrays, same header shape as `MILCMD_MESHGEOMETRY2D`).

## Purpose
A 3D triangle mesh (positions, normals or texture coordinates, indices) realised into a `CMILMesh3D` (the 3D pipeline's mesh, not in this group) on demand. Used by `CMilGeometryModel3DDuce` (the window quad of Flip3D). Realisation is cached; a change drops the cache.

## Field layout (arrays follow the 2D mesh pattern)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMILMesh3D*` | m_pRealization | the realised mesh (`Realize`), released by `ClearRealization` and every update |
| +0x28 | `UINT` | m_cbPositions | `cmd+8`, a multiple of 12 (lines 765 / 773) |
| +0x30 | `D2DVector3*` | m_pPositions | heap copy |
| +0x38 | `UINT` | m_cbTextureCoordinates | `cmd+0x0C`, a multiple of 16 (798 / 806) |
| +0x40 | `MilPoint2D*` | m_pTextureCoordinates | doubles; `CMILMesh3D::CopyTextureCoordinatesFromDoubles` |
| +0x48 | `UINT` | m_cbIndices | `cmd+0x10`, a multiple of 4 (831 / 839) |
| +0x50 | `UINT*` | m_pIndices | |
| +0x58 | `UINT` | m_cbColors | `cmd+0x14`, a multiple of 4 (864 / 872) |
| +0x60 | `DWORD*` | m_pColors | blend colours; `CopyBlendColorsFrom` |
| +0x68 | | (end) | sizeof 0x68. The size of each array is stored before it is checked |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E603C, `t == 10`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E61E4), slot 8 `OnChanged` (base), `ClearRealization()` (0x7FF4E0E6270), `GetRealization(CMILMesh3D **)` (0x7FF4E0E7914), `Realize(CMILMesh3D **)` (0x7FF4E0ECEC0).

## Methods
### 0x7FF4E0E6F84 `ProcessUpdate(handles, cmd, data, cbData)` (opcode 127)
The arrays are read exactly as in `CMilMeshGeometry2DDuce.ProcessUpdate` (`CMilMeshGeometry2DDuce.md`): each size checked against `cbData` and its record size (12, 16, 4, 4), copied with `WPF::HrAlloc`. Failure → `DoStackCapture` (line numbers not traced). Then `CFillTessellator::SendGeometryModifiers` (folded no-op) and `NotifyOnChanged(this, 0)`.

### 0x7FF4E0E7914 `GetRealization(CMILMesh3D **out)`: returns the cached realisation, calling `Realize` when it is absent.
### 0x7FF4E0ECEC0 `Realize(CMILMesh3D **out)`
`*out = NULL`; no positions: no mesh (S_OK). `n = cbPositions / 12`. Without indices the vertex count is `3 * (n / 3)` and
there are no indices; with indices only the leading run of indices `< n` is used, cut to whole triangles (`3 * (k / 3)`;
none: no mesh) and all `n` vertices are kept. `CMILMesh3D::Create(NULL, vertices, indices)` (line 130), then
`CopyTextureCoordinatesFromDoubles(texture coordinates, cb)` (136), `CopyPositionsFrom(positions, 12 * vertices)` (146),
`CopyIndicesFrom(indices, 4 * count)` when there are indices (158), `CopyBlendColorsFrom(colors, cb)` (164). The original
leaks the mesh when a copy fails (`dwmcore.md` §16.19, fixed).
### 0x7FF4E0E6270 `ClearRealization()`: releases the cached `CMILMesh3D` (if any).
### 0x7FF4E0E61E4 `UnRegisterNotifiers()`: no resource references; clears the cache.
### 0x7FF4E0E603C `IsOfType(t)` → `t == 10`.
### 0x7FF4E0E6740 `~CMilMeshGeometry3DDuce()`: `ClearRealization()`, the arrays are freed through `g_pProcessHeap`, `~CMilSlaveResource()`.

## Constants
- Opcode 127. Record sizes 12 (positions), 16 (B), 4 (C), 4 (D).
- Type 10 exact.

## Relationships
- Used by: `CMilGeometryModel3DDuce` (mesh), realised for `CMILMesh3D` (3D pipeline).

## Open questions
1. Per-array semantics (normals vs texture data) and the exact `Realize` argument order were not traced in full; compare with `CMILMesh3D::Create`.
2. Error line numbers for this class were not extracted; use the asm when re-implementing.

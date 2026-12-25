# CMilGeometry2DDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** abstract; base data at +0x20 (vertex buffer) and +0x28 (index buffer). Concrete: `CMilMeshGeometry2DDuce` 0x98 (152), `CMilGeometry2DGroupDuce` 0x88 (136) (`CResourceFactory.md`)
**Source:** export/classes/CMilGeometry2DDuce.c (4 functions). Concrete vtables: `CMilMeshGeometry2DDuce` (its own), `CMilGeometry2DGroupDuce` (`{for CMilGeometry2DDuce}`, `{for CMilCyclicResourceListEntry}`).

## Purpose
Base of the 2D **mesh** geometries: a geometry defined as a triangle mesh (`MilVertexXYZDUV2` vertices, 32 bytes each, and a 32-bit index list). Concrete subclasses supply the vertex and index data through virtuals; the base caches the flattened buffers for the mesh pipeline (`CDrawingContext::DrawMesh2D`, instruction 106). Type 11 (0x0B) is the mesh category (`IsOfType`).

## Field layout (base)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | flags +0x18 (not used by this class's `OnChanged`) |
| +0x20 | `MilVertexXYZDUV2*` | m_vertices | cached vertex buffer (`count × 32` bytes, `Alloc`), NULL when not built |
| +0x28 | `UINT*` | m_indices | cached index buffer (`count × 4` bytes, `Alloc`), NULL when not built |

## Vtable (virtuals used by the base)
Concrete `CMilMeshGeometry2DDuce` (0x7FF4E0DE790..0x7FF4E0DFEA4 region): `GetVertexCount()` 0x7FF4E0DEAC4 (vtable +0x48), `GetIndexCount()` 0x7FF4E0DFC74 (+0x50), `GetIndicesCore(UINT first, UINT *dst, UINT n)` 0x7FF4E0DFE24 (+0x68), `GetVerticesCore(MilVertexXYZDUV2 *dst, UINT n)` 0x7FF4E0DFEA4 (+0x70). Other concrete virtuals: `GetGeometryBounds` 0x7FF4E0DFBC4, `GetTextureBounds` 0x7FF4E0DFD58.

## Methods
### 0x7FF4E0D4B40 `GetMeshData(const MilVertexXYZDUV2 **verts, UINT *cVerts, const UINT **indices, UINT *cIndices)`
1. If `m_vertices != NULL` → go to the output stage (cache hit).
2. `cVerts = GetVertexCount()`; if `cVerts * 32 > 0xFFFFFFFF` → `hr = 0x80070216` (overflow; name is a guess), `DoStackCapture(…, 47)`.
3. `m_vertices = g_pProcessHeap->Alloc(cVerts * 32)` (not zeroed). NULL → `E_OUTOFMEMORY`, `DoStackCapture(…, 49)`.
4. `hr = GetVerticesCore(m_vertices, cVerts)`; failure → `DoStackCapture(hr, 50)`.
5. `cIndices = GetIndexCount()`; overflow of `cIndices * 4` → line 56. `m_indices = Alloc(cIndices * 4)`; NULL → `E_OUTOFMEMORY`, line 58.
6. `hr = GetIndicesCore(0, m_indices, cIndices)`; failure → line 59.
7. Output: `*verts = m_vertices`; `*cVerts = GetVertexCount()`; `*indices = m_indices`; `*cIndices = GetIndexCount()`. Return 0.
8. On any failure: `FreeCaches()` and return `hr`.

### 0x7FF4E0DEE90 `FreeCaches()`: `Free(m_vertices)`, `m_vertices = NULL`, `Free(m_indices)`, `m_indices = NULL`.
### 0x7FF4E0DF730 `OnChanged(flags)` (slot 8): `FreeCaches()`; return 1. (A geometry change drops the flattened buffers; they are rebuilt on next use.)
### 0x7FF4E14AEB4 `IsOfType(t)` → `t == 11`.

## Constants
- Vertex size 32 bytes (`MilVertexXYZDUV2`), index size 4 bytes.
- Overflow code `0x80070216` (guess), `E_OUTOFMEMORY` 0x8007000E.
- `DoStackCapture` lines 47, 49, 50, 56, 58, 59.

## Relationships
- Subclasses: `CMilMeshGeometry2DDuce` (type 12, op 128 update, op 102 constant opacity 0x7FF4E0DE790), `CMilGeometry2DGroupDuce` (type 13, op 129 update).
- Consumers: `CDrawingContext::DrawMesh2D` (instruction 106), the HW mesh pipeline.

## Open questions
1. Slot numbers come from the call sites (`vt+0x48`, `+0x50`, `+0x68`, `+0x70`); confirm against the concrete vtables.
2. `GetIndicesCore`'s first argument is passed as 0 by the base (a base-vertex or start offset); its meaning is in `CMilMeshGeometry2DDuce.md`.

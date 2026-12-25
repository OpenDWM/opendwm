# CMilMeshGeometry2DDuce

**Base:** `CMilGeometry2DDuce` (→ `CMilGeometryDuce`, `CMilSlaveResource`) · **Implements:** none · **Size:** 0x98 bytes (152) (factory type 0x0C, constructed by `CMilMeshGeometry2DDuce(CComposition*)`, `CResourceFactory.md`; ctor 0x7FF4E0E303C, dtor 0x7FF4E0F0CA0)
**Source:** export/classes/CMilMeshGeometry2DDuce.c (13 functions). Base: `CMilGeometry2DDuce.md`. Command struct in udwm: `udwm/src/CMeshImage.cpp` (`MILCMD_MESHGEOMETRY2D`, 0x18 header + four arrays; `MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY`).

## Purpose
A 2D triangle-mesh geometry: positions, texture coordinates, per-vertex colours and a 32-bit index list, flattened on demand into `MilVertexXYZDUV2` vertices (32 bytes). Opcode 128 (`MILCMD_MESHGEOMETRY2D`, variable length). udwm uses it for the mesh images of the glass, magnifier and Flip3D effects (`CMeshImage`, `CMesh2DVisual`). Opcode 102 sets a constant colour (opacity) for every vertex.

## Command layout (opcode 128, udwm `MILCMD_MESHGEOMETRY2D`)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (128) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `UINT` | cbPositions (12 bytes per vertex: x, y, z) |
| +0x0C | `UINT` | cbTextureCoordinates (16 bytes per record) |
| +0x10 | `UINT` | cbColors (4 bytes per vertex, `DWORD` colour) |
| +0x14 | `UINT` | cbIndices (4 bytes per index) |
| +0x18 | | the four arrays follow, in the order positions, texture coordinates, colours, indices |

Dispatch check: the header is 24 bytes (0x18). Each array's size must be a multiple of its record size and not exceed the bytes delivered (`cbData`); violations give `0x88980403`.

## Command layout (opcode 102, `MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY`)
`Type` (+0), `Handle` (+4), `DWORD Color` (+8). 12 bytes.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base (`CMilSlaveResource`) | | |
| +0x20 | `MilVertexXYZDUV2*` | (base) m_vertices | flattened vertex cache (`CMilGeometry2DDuce`) |
| +0x28 | `UINT*` | (base) m_indices | flattened index cache |
| +0x30 | `DWORD` | m_countDirty | bit2 (0x04): counts must be recomputed; `GetVertexCount` clears it |
| +0x34 | `DWORD` | m_vertexCount | cached vertex count |
| +0x58 | `DWORD` | m_cbPositions | array A size (cmd+8) |
| +0x60 | `BYTE*` | m_pPositions | array A: positions, 12-byte records (`HrAlloc`) |
| +0x68 | `DWORD` | m_cbTexCoords | array B size (cmd+12) |
| +0x70 | `BYTE*` | m_pTexCoords | array B: texture coordinates, 16-byte records |
| +0x78 | `DWORD` | m_cbColors | array C size (cmd+16) |
| +0x80 | `BYTE*` | m_pColors | array C: colours, 4-byte records (the target of `ProcessSetConstantOpacity`) |
| +0x88 | `DWORD` | m_cbIndices | array D size (cmd+20) |
| +0x90 | `BYTE*` | m_pIndices | array D: indices, 4-byte records |
| +0x98 | | (end) | sizeof 0x98 |

## Vtable (concrete)
Slot 3 dtor, slot 6 `IsOfType` (0x7FF4E0DEE74; `t == 12 || t == 11`), slot 7 `UnRegisterNotifiers` (0x7FF4E0DEFA0), slot 8 `OnChanged` (0x7FF4E0DF840; frees the caches and returns 1), slot 9 `GetVertexCount` (0x7FF4E0DEAC4), slot 10 `GetIndexCount` (0x7FF4E0DFC74), `GetIndicesCore(first, out, n)` (0x7FF4E0DFE24, the base's `+0x68`), `GetVerticesCore(dst, n)` (0x7FF4E0DFEA4, `+0x70`), `GetGeometryBounds` (0x7FF4E0DFBC4), `GetTextureBounds` (0x7FF4E0DFD58).

## Methods
### 0x7FF4E0DF850 `ProcessUpdate(handles, cmd, data, cbData)` (opcode 128)
1. Read the header (`cbPositions`, `cbTexCoords`, `cbColors`, `cbIndices`). `UnRegisterNotifiers()` (vtable +0x38).
2. Array A: `cbPositions` must be `≤ cbData` and a multiple of 12, else `0x88980403`. Copy into `m_pPositions` (`WPF::HrAlloc`). Store `m_cbPositions`.
3. Array B: if `cbTexCoords != 0`: check `≤ cbData` and a multiple of 16; allocate and copy into `m_pTexCoords`.
4. Array C: if `cbColors != 0`: check `≤ cbData` and a multiple of 4; allocate and copy into `m_pColors`.
5. Array D: if `cbIndices != 0`: check `≤ cbData`, a multiple of 4 (and the high-word check in the pseudocode); allocate and copy into `m_pIndices`.
6. `CFillTessellator::SendGeometryModifiers(this, handles)` (folded no-op returning 0) on the normal path; failure → `DoStackCapture`.
7. `NotifyOnChanged(this, 0)`. Allocation failure → `E_OUTOFMEMORY`; the caches are freed on the error path.

### 0x7FF4E0DEAC4 `GetVertexCount()` (`vt+0x48`)
If `m_countDirty & 4`: `n = min(cbPositions/12, cbColors/4)` and, when texture coordinates are present, `min(n, cbTexCoords/16)`; store `m_vertexCount = n`; clear bit2. Return `m_vertexCount`.

### 0x7FF4E0DFC74 `GetIndexCount()` (`vt+0x50`): `cbIndices >> 2`.

### 0x7FF4E0DFE24 `GetIndicesCore(first, UINT *dst, UINT n)` (`vt+0x68`)
Copies `n` indices from array D starting at `first` into `dst`.

### 0x7FF4E0DFEA4 `GetVerticesCore(MilVertexXYZDUV2 *dst, UINT n)` (`vt+0x70`)
For `i` in `0..n-1`: `dst[i]` = position `pPositions[i]` (x, y, z; the 12-byte record), texture coordinate `pTexCoords[i]` (the first two floats of the 16-byte record), colour `pColors[i]` (DWORD). The MilVertexXYZDUV2 layout is `{ position(3 floats), diffuse(DWORD), u, v }` (32 bytes; field order to be checked against `udwm/src/MilVertex*`). Missing arrays give defaults (not traced in detail).

### 0x7FF4E0DE790 `ProcessSetConstantOpacity(handles, cmd)` (opcode 102)
`count = GetVertexCount()` (vt+0x48). If `count == cbColors >> 2`, fill array C with `Color` (`cmd+8`) for every vertex (`pColors[i] = Color`), then `NotifyOnChanged(this, 0)`. Otherwise `0x88980403`, `DoStackCapture(…, 0x3A)`.

### 0x7FF4E0DEFA0 `UnRegisterNotifiers()`: no resource references are held by this class; sets the count dirty bit.
### 0x7FF4E0DF840 `OnChanged(flags)`: `FreeCaches()` (base) and return 1.
### 0x7FF4E0DEE74 `IsOfType(t)` → `t == 12 || t == 11`.

## Constants
- Opcodes 128 (update) and 102 (constant colour). Record sizes: positions 12, texture coordinates 16, colours 4, indices 4. Header 0x18 bytes (opcode 128), 12 bytes (opcode 102).
- Flattened vertex size 32 bytes.
- Errors: `0x88980403` (size and alignment checks, line 0x3A for opacity), `E_OUTOFMEMORY` on `HrAlloc` failure, `0x80070216` (count overflow, guess).

## Relationships
- Base: `CMilGeometry2DDuce`, `CMilGeometryDuce`.
- Consumers: `CDrawingContext::DrawMesh2D` (instruction 106: geometry + image source), the HW mesh pipeline (`GetMeshData`), udwm `CMeshImage`/`CMesh2DVisual`.
- Parent group: `CMilGeometry2DGroupDuce` (opcode 129) lists these as children.

## Open questions
1. Texture coordinate records are checked as multiples of 16; if udwm writes 8-byte (u, v) pairs, the check and the stride must be re-verified in `udwm/src/CMeshImage.cpp` (`AppendMesh`).
2. The exact `MilVertexXYZDUV2` field order and the defaults used when an array is absent (`GetVerticesCore`) were not traced line by line.
3. The high-word check on array D in the pseudocode (`& 0x300000000`) suggests a second size field; compare with the udwm struct (only the four sizes are declared there).

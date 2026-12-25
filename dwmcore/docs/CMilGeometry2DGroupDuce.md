# CMilGeometry2DGroupDuce

**Base:** `CMilGeometry2DDuce` (primary, +0x00) and `CMilCyclicResourceListEntry` (secondary) · **Implements:** none · **Size:** 0x88 bytes (136) (factory type 0x0D, `AllocClear(136)`, `CResourceFactory.md`; dtor 0x7FF4E0DEF30; `GetResource` 0x7FF4E14E7FC maps the cyclic sub-object back)
**Source:** export/classes/CMilGeometry2DGroupDuce.c (14 functions; the rest are the vertex/index virtuals).

## Purpose
A group of 2D mesh geometries (type 11 category children, e.g. `CMilMeshGeometry2DDuce`). Its flattened mesh is the concatenation of the children's meshes, in child order. Opcode 129 (`MILCMD_GEOMETRY2DGROUP`, variable length: count, then a DWORD handle per child). The udwm mesh-list of the magnifier and Flip3D (`CMeshImage` list) uses it (`udwm.md` §5 type 0x0D).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base (`CMilSlaveResource`) | | |
| +0x20 | `MilVertexXYZDUV2*` | (base) cache | flattened vertices (`CMilGeometry2DDuce` base cache) |
| +0x28 | `UINT*` | (base) cache | flattened indices |
| +0x30 | `CMilCyclicResourceListEntry` (secondary, at +0x30, ~0x18 bytes) | | cyclic-list membership (not in this group); `GetResource` = `this - 0x30` |
| +0x48 | `DWORD` | m_childCount | number of children (`UnmarshalResourceArray` count) |
| +0x50 | `CMilGeometry2DDuce**` | m_children | children array (heap block of 8-byte pointers) |
| +0x58 | `DWORD` | m_cachedVertexCount | cached total vertex count (`GetVertexCount` writes it) |
| +0x80 | `DWORD` | m_groupFlags | bit3 (0x08) = child list changed (cleared by `GetVertexCount`) |

Note: the offsets in the Hex-Rays output use DWORD and QWORD indices; the mapping above follows `this[10]` (+0x50), `this[18]` (+0x48) and `this+128` (+0x80).

## Vtable (virtuals)
Slot 3 dtor, slot 6 `IsOfType` (0x7FF4E0DEED4; `t == 13 || t == 11`), slot 7 `UnRegisterNotifiers` (0x7FF4E0DEE4C), slot 8 `OnChanged` (0x7FF4E0DF714), slot 9 `GetVertexCount` (0x7FF4E0D3D98), slot 10 `GetIndexCount` (0x7FF4E0D3E1C), `GetGeometryBounds` (0x7FF4E0DFA94), `GetTextureBounds` (0x7FF4E0D4100), `GetIndicesCore` (0x7FF4E0E0094), `GetVerticesCore` (0x7FF4E0E0180).

## Methods
### 0x7FF4E0DF74C `ProcessUpdate(handles, cmd, data, cbData)` (opcode 129)
1. `count = cmd+8` (DWORD). `UnRegisterNotifiers()`.
2. `UnmarshalResourceArray(&data, &cbData, count, 0x0B, NULL, &m_childCount, &m_children, handles, 1)`: resolves `count` handles into `m_children`, each must be a mesh-category (11) geometry. Failure → `DoStackCapture`, `UnRegisterNotifiers`, return.
3. `RegisterNotifiers(handles)` → `RegisterNNotifiersInternal(this, m_children, m_childCount)`.
4. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0DF814 `RegisterNotifiers(handles)`: `RegisterNNotifiersInternal` over the children.
### 0x7FF4E0DEE4C `UnRegisterNotifiers()`: `UnRegisterNNotifiersInternal` over the children, free the array, count = 0.
### 0x7FF4E0D3D98 `GetVertexCount()`
If the group's dirty counter bits are set (the same re-entrancy counter protocol as `NotifyOnChanged`, bits 1-2 of +0x18): sum over children `child->GetVertexCount()`, store into +0x58, clear the group's child-changed bit (+0x80 bit3). Returns +0x58.

### 0x7FF4E0D3E1C `GetIndexCount()`: sum over children of their index counts (same pattern).
### 0x7FF4E0E0180 `GetVerticesCore(MilVertexXYZDUV2 *dst, UINT n)`
For each child in order: `GetVerticesCore(child, dst, childVertexCount)` (child call returns its own vertices into `dst`), then `dst += 32 * childVertexCount`, `n -= childVertexCount`, until `n` is used up. Failure → `DoStackCapture(hr, 0x1C6)`.
### 0x7FF4E0E0094 `GetIndicesCore(first, UINT *dst, UINT n)`: the same walk over the children's index lists, offsetting each child's indices by its base vertex.
### 0x7FF4E0DFA94 `GetGeometryBounds(CRectF *out)`: union of the children's bounds. `0x7FF4E0D4100 GetTextureBounds`: union of the children's texture bounds.
### 0x7FF4E0DF714 `OnChanged(flags)`: `flags` bit (dirty) set on the group and returns 1; `FreeCaches` of the base is applied through the group's cache rules.
### 0x7FF4E0DEED4 `IsOfType(t)` → `t == 13 || t == 11`.
### 0x7FF4E14E7FC `GetResource()`: returns `this - 0x30` (the owner of the cyclic entry).

## Constants
- Opcode 129; header 12 bytes (`Type`, `Handle`, `cChildren` at +8), then `cChildren` DWORD handles.
- Vertex size 32 bytes.
- Category type 11 for children. Exact type 13 (0x0D).
- Errors: `DoStackCapture` at 0x1C6 (vertices) and the UnmarshalResourceArray path.

## Relationships
- Base: `CMilGeometry2DDuce`, `CMilCyclicResourceListEntry`.
- Children: `CMilMeshGeometry2DDuce` (or nested groups).
- Uses: `UnmarshalResourceArray`, `RegisterNNotifiersInternal`, the child virtuals.
- Consumers: `CDrawingContext::DrawMesh2D`, udwm mesh lists.

## Open questions
1. The child count/handle order vs. the cyclic list membership (the `1` argument of `UnmarshalResourceArray` may mean "register in the cyclic list"): confirm in `UnmarshalResourceArray` (group 2).
2. The exact offsets of the cached counts (+0x58 and +0x80) follow the Hex-Rays DWORD indices; confirm in the asm of `GetVertexCount` (`0x7FF4E0D3D98`).

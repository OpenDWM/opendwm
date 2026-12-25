# CMilGeometryModel3DDuce

**Base:** `CMilModel3DDuce` (transform at +0x20) → `CMilSlaveResource` · **Implements:** none · **Size:** 0x38 bytes (56) (factory type 0x08, `CResourceFactory.md`; dtor 0x7FF4E0E6714)
**Source:** export/classes/CMilGeometryModel3DDuce.c (7 functions). Command: opcode 126 (`MILCMD_GEOMETRYMODEL3D`, 20 bytes).

## Purpose
A 3D model made of one mesh (`CMilMeshGeometry3DDuce`) and one front material, optionally a back material. Used for Flip3D window quads (`udwm.md` §5: type 8, "GeometryModel3D, one window quad"). Rendered with `Render(CModelRenderWalker*)`; its depth extent for sorting comes from `GetDepthSpan`.

## Command layout (opcode 126)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (126) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `HMIL_RESOURCE` | hTransform (a Transform3D, type 0x0E; 0 = none) |
| +0x0C | `HMIL_RESOURCE` | hGeometry (a Geometry3D, type 0x09; 0 = none) |
| +0x10 | `HMIL_RESOURCE` | hMaterial (a brush, type 0x2F; 0 = none) (guess: name) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMilTransform3DDuce*` | m_pTransform | the model's transform, registered (`GetTransform`) |
| +0x28 | `CMilMeshGeometry3DDuce*` | m_pGeometry | the mesh, registered; `GetDepthSpan` realises it |
| +0x30 | `CMilBrushDuce*` | m_pMaterial | the brush the mesh is drawn with, registered |
| +0x38 | | (end) | sizeof 0x38 |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E60A4), slot 7 `UnRegisterNotifiers` (0x7FF4E0E619C), slot 8 `OnChanged` (base), `Render(CModelRenderWalker *)` (0x7FF4E0E8468), `GetDepthSpan(const CMILMatrix *, float &, float &)` (0x7FF4E1518CC).

## Methods
### 0x7FF4E0E6E04 `ProcessUpdate(handles, cmd)` (opcode 126)
1. `m_pGeometry = GetResource(handles, cmd+8)`; NULL → `0x88980403`, error exit (`UnRegisterNotifiers`).
2. `m_pMaterial = GetResource(handles, cmd+12)`; NULL → error exit.
3. `m_pBackMaterial = cmd+16 ? GetResource(handles, cmd+16) : NULL`; NULL on a non-zero handle → error exit.
4. `RegisterNotifiers(handles)` (failure → error exit); `NotifyOnChanged(this, 0)`.

### 0x7FF4E0E6EC8 `RegisterNotifiers(handles)`: `RegisterNotifier` on the three sources.
### 0x7FF4E0E619C `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the three; NULL.
### 0x7FF4E0E8468 `Render(CModelRenderWalker *walker)`: draws the mesh (realised as `CMILMesh3D`) with the front material, or the back material when the walker is on the back face and a back material exists. Body not traced in full.
### 0x7FF4E1518CC `GetDepthSpan(const CMILMatrix *m, float &min, float &max)`: depth extent of the mesh under `m`. Body not traced.
### 0x7FF4E0E60A4 `IsOfType(t)`: answers the creation type 8 (not traced in detail).

## Constants
- Opcode 126; payload 20 bytes. Mesh type 10; material category 47 (brush).

## Relationships
- Uses: `CMilMeshGeometry3DDuce`, brushes (`CMilBrushDuce` family), `CModelRenderWalker`, `CMILMesh3D`.
- Used by: `CMilModel3DGroupDuce` (children), Flip3D window quads.

## Open questions
1. The back-material rule follows the branch structure of `Render`; confirm in the asm.
2. `Render` and `GetDepthSpan` bodies not read in full.

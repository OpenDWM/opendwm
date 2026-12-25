# CMilModel3DGroupDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** 0x38 bytes (56) (factory type 0x05, `AllocClear(56)`, `CResourceFactory.md`; dtor 0x7FF4E0E68E4)
**Source:** export/classes/CMilModel3DGroupDuce.c (8 functions). Command: udwm `CFlip3D.cpp` `MILCMD_MODEL3DGROUP` (opcode 124, 16-byte header + child handles).

## Purpose
A group of 3D models sharing one transform: the model list of a scene (`CMilScene3DDuce` +0x20) and of Flip3D windows. Rendered child by child with the group transform pushed on the walker.

## Command layout (opcode 124)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (124) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `HMIL_RESOURCE` | hTransform (a Transform3D, type 0x0E; 0 = identity) |
| +0x0C | `UINT` | cbChildren (4 bytes per child handle) |
| +0x10 | `HMIL_RESOURCE[]` | child handles (`UnmarshalResourceArray`, model category 4) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMilSlaveResource*` | m_pTransform | group transform, registered; returned by `GetTransform()` |
| +0x28 | `DWORD` | m_childCount | number of children |
| +0x30 | `CMilSlaveResource**` | m_children | child array (heap block) |
| +0x38 | | (end) | sizeof 0x38 |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E6060, `t == 5`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E6148), slot 8 `OnChanged` (base), `GetTransform()` (0x7FF4E0E784C), `Render(CModelRenderWalker *)` (0x7FF4E0E7858), `PostRender(CModelRenderWalker *)` (0x7FF4E0E78D4).

## Methods
### 0x7FF4E0E7188 `ProcessUpdate(handles, cmd, data, cbData)` (opcode 124)
1. `UnRegisterNotifiers()`.
2. `h = cmd+8`: if non-zero, `m_pTransform = GetResource(handles, h)`; NULL → `0x88980403` (error exit). Else NULL.
3. `UnmarshalResourceArray(&data, &cbData, cbChildren/4, 4, NULL, &m_childCount, &m_children, handles, 0)`; failure → error exit.
4. `RegisterNotifiers(handles)`; failure → error exit. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0E726C `RegisterNotifiers(handles)`: `RegisterNNotifiersInternal` over the children, plus the transform.
### 0x7FF4E0E6148 `UnRegisterNotifiers()`: `UnRegisterNNotifiersInternal` over the children, free the array, count 0; unregister the transform.
### 0x7FF4E0E784C `GetTransform()`: returns `m_pTransform`.
### 0x7FF4E0E7858 `Render(CModelRenderWalker *walker)`: pushes the group transform on the walker, renders each child model in order, errors `DoStackCapture`d.
### 0x7FF4E0E78D4 `PostRender(CModelRenderWalker *walker)`: pops the transform pushed by `Render`.
### 0x7FF4E0E6060 `IsOfType(t)` → `t == 5`.

## Constants
- Opcode 124. Child category 4 (model) for the unmarshal call; exact type 5.
- Errors: `0x88980403` (transform handle), `DoStackCapture` (not all lines traced).

## Relationships
- Children: `CMilGeometryModel3DDuce` (type 8) and nested groups.
- Used by: `CMilScene3DDuce` (+0x20), Flip3D (udwm `CFlip3D`), walkers `CModelRenderWalker`, `CPrerenderWalker`.

## Open questions
1. The transform handle is resolved without a type check; confirm the udwm writer sends a 3D transform (type 14/16) or a 2D one (type 38).
2. The walker push/pop calls in `Render`/`PostRender` were not traced in full.

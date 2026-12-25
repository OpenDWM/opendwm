# CMilMatrixTransform3DDuce

**Base:** `CMilSlaveResource` (directly; not a 2D transform) · **Implements:** none · **Size:** 0x60 bytes (96) (factory type 0x10, `AllocClear(96)`, `CResourceFactory.md`; dtor 0x7FF4E0E6910)
**Source:** export/classes/CMilMatrixTransform3DDuce.c (5 functions). Vtable 0x7FF4E177700.

## Purpose
A 4×4 matrix transform for 3D content (scene, camera, model transforms). Opcode 130 (`MILCMD_MATRIXTRANSFORM3D`, 72 bytes). It does not derive from `CMilTransformDuce`, has no animation and no 2D cache. Used by the 3D classes (`CMilGeometryModel3DDuce`, `CMilModel3DGroupDuce`, `CMilScene3DDuce`, `CMilMatrixCameraDuce`) and by `CMilCameraDuce::PrependInverseTransform`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | refcount, vptr, notifier list, flags |
| +0x20 | `CMILMatrix` (4×4 float, 64 B) | m_matrix | row-major transform, filled by `ProcessUpdate` |
| +0x60 | | (end) | sizeof 0x60 |

## Vtable
`CMilMatrixTransform3DDuce::vftable` @ 0x7FF4E177700: slot 3 dtor 0x7FF4E0E6780, slot 6 `IsOfType` 0x7FF4E0E60C0 (returns `t == 16 || t == 14`), slot 7 = the folded no-op `CHwHWNDRenderTarget::UpdatePresentProperties` body, slot 8 `OnChanged` (`CMilSlaveResource::OnChanged`, returns 1), slot 9 `GetRealization(CMILMatrix *)` 0x7FF4E0E7968, slot 10 `Append(CMILMatrix *)` 0x7FF4E1519F0.

## Methods
### 0x7FF4E0E6294 `ProcessUpdate(handles, cmd)` (opcode 130, 72 bytes)
1. Copy 0x48 bytes; call the slot-7 no-op.
2. `memcpy(&m_matrix, cmd+8, 0x40)` (16 floats).
3. `hr = CFillTessellator::SendGeometryModifiers(this, handles)` (the folded body returns 0); `hr < 0` → `DoStackCapture(hr, 0x51A)`.
4. `NotifyOnChanged(this, 0)`; return `hr`.

### 0x7FF4E0E7968 `GetRealization(CMILMatrix *out)` (slot 9): `memcpy(out, &m_matrix, 64)`; return 0.
### 0x7FF4E1519F0 `Append(CMILMatrix *a)` (slot 10): `CBaseMatrix::Multiply(a, &m_matrix)` (a = a × this); return 0.
### 0x7FF4E0E60C0 `IsOfType(t)` → `t == 16 || t == 14`.
### 0x7FF4E0E6910 `~CMilMatrixTransform3DDuce()`: vptr; `~CMilSlaveResource()`.

## Constants
- Opcode 130; payload 72 bytes (`Type`, `Handle`, 16 floats).
- Type 16 (0x10) exact; 14 (0x0E) is the 3D transform category (not creatable, `CResourceFactory.md`).
- `DoStackCapture` line 0x51A (1306).

## OpenDWM: animated elements (`../../docs/dcomp-plan.md` D7e1)
`SetProperty(property, value)`: element id (row id / 4, column id % 4) of `m_matrix`, ids 0-15, notified (10240's
`CMatrixTransform3D::SetProperty` 0x18011C480); another id: `E_INVALIDARG` (44031). Bound animations and scalars reach
it through `MilProperties::Set`.

## OpenDWM: 2D transforms where 3D ones go (`CMilTransform3DDuce`)
10240's `CTransform` is a `CTransform3D` (`CTransform::IsOfType` 0x18007FC00), so a 2D transform goes wherever a 3D one
does: an effect group's transform, a 3D group's children, a visual's effect. `CMilTransform3DDuce::Find(table, h)` is the
3D or 2D transform h names (or nullptr); `GetMatrixOf(resource, &m)` is its realization, or the 2D one's matrix as a 4x4.

## Relationships
- Base: `CMilSlaveResource` only.
- Used by: `CMilGeometryModel3DDuce`, `CMilModel3DGroupDuce`, `CMilMatrixCameraDuce`, `CMilCameraDuce` (`PrependInverseTransform` calls `GetRealization`, slot 9), `CMilScene3DDuce`, Flip3D (udwm).

## Open questions
1. The 4×4 layout is the same `CMILMatrix` layout as the 2D transforms' `GetMatrixCore` output (row-major, translation in `[12..14]`). Confirm with `CBaseMatrix::Multiply`.
2. The `SendGeometryModifiers` call in `ProcessUpdate` is a folded function that returns 0; whether a different function was intended is open.

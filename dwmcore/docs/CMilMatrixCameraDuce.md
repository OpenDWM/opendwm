# CMilMatrixCameraDuce

**Base:** `CMilCameraDuce` (its `PrependInverseTransform` is used; the camera base is abstract, not in this group) → `CMilSlaveResource` · **Implements:** none · **Size:** 0xA8 bytes (168) (factory type 0x03, `AllocClear(168)`, `CResourceFactory.md`; dtor 0x7FF4E0E68B8)
**Source:** export/classes/CMilMatrixCameraDuce.c (8 functions). Command struct: udwm `CFlip3D.cpp` `MILCMD_MATRIXCAMERA` (opcode 123, 140 bytes).

## Purpose
A camera given by explicit view and projection matrices (4×4, `D2DMatrix` layout), optionally transformed by a 3D transform resource (type 14/16). Used by `CMilScene3DDuce` as the scene camera. The view matrix is the camera's pose; the projection matrix is applied when the 3D context state is set up (`ApplyToContextState`).

## Command layout (opcode 123)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (123) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `D2DMatrix` (64 B, 4×4 float) | ViewMatrix |
| +0x48 | `D2DMatrix` (64 B) | ProjectionMatrix |
| +0x88 | `HMIL_RESOURCE` | hTransform (3D transform, `GetResource` with type 14) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMilSlaveResource*` | m_pTransform | 3D transform (type 14, `CMilMatrixTransform3DDuce`), registered; NULL = identity |
| +0x28 | `CMILMatrix` (64 B) | m_viewMatrix | view matrix (4×4 row-major) |
| +0x68 | `CMILMatrix` (64 B) | m_projectionMatrix | projection matrix (4×4) |
| +0xA8 | | (end) | sizeof 0xA8 |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E6078; `t == 3`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E6124), slot 8 `OnChanged` (base), slot 9 `GetViewTransform(CMILMatrix *out)` (0x7FF4E0E8EE4), slot 12 (+0x60) `ApplyToContextState(...)` (0x7FF4E0E77F0). `ShouldComputeClipPlanes` (0x7FF4E0B441C) returns 0 (the matrix camera does not compute clip planes; the vtable entry is the folded name in `vtables.txt`).

## Methods
### 0x7FF4E0E6488 `ProcessUpdate(handles, cmd)` (opcode 123, 140 bytes)
1. Copy the 0x8C-byte command; `UnRegisterNotifiers()`.
2. `h = cmd+0x88`. If non-zero: `m_pTransform = GetResource(handles, h, 14)` (type check: 3D transform); NULL → `0x88980403` (`DoStackCapture`, error exit). Else NULL.
3. `m_viewMatrix = cmd+8` (64 bytes) at +0x28; `m_projectionMatrix = cmd+0x48` (64 bytes) at +0x68.
4. `RegisterNotifiers(handles)`; failure → error exit (`UnRegisterNotifiers`, `DoStackCapture`).
5. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0E652C `RegisterNotifiers(handles)`: `RegisterNotifier(this, m_pTransform)` (NULL-safe).
### 0x7FF4E0E6124 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal(m_pTransform)`; NULL.
### 0x7FF4E0E8EE4 `GetViewTransform(CMILMatrix *out)` (slot 9)
`out = m_viewMatrix` (64 bytes); `hr = CMilCameraDuce::PrependInverseTransform(m_pTransform, out)` (the inverse of the camera transform is prepended; identity when the transform is NULL). Failure → `DoStackCapture(hr, 0x4E)`.

### 0x7FF4E0E77F0 `ApplyToContextState(CContextState *state, float nearZ, float farZ, bool …, float …, float …, bool &flag)` (slot 12)
1. `state.projection = m_projectionMatrix` (64 bytes to `state+0xC0`).
2. `hr = GetViewTransform(&state.view)` (the view matrix into `state+0x80`); failure → `DoStackCapture(hr, 0x2C)`.
3. The remaining arguments (clip-plane / depth parameters) are handled as in the context state; the body beyond step 2 was not traced.

### 0x7FF4E0B441C `ShouldComputeClipPlanes()` → `false`.

## Constants
- Opcode 123; payload 140 bytes.
- Transform type 14 (3D transform category, checked).
- Matrix layout: `CMILMatrix` 4×4 row-major floats (the same as `CMilMatrixTransform3DDuce`).
- Errors: `0x88980403` (missing transform), `DoStackCapture` 0x4E, 0x2C.

## Relationships
- Base: camera base (`CMilCameraDuce`, `PrependInverseTransform`), `CMilSlaveResource`.
- Uses: `CMilMatrixTransform3DDuce` (transform), `CContextState` (view/projection).
- Used by: `CMilScene3DDuce::RenderCamera`, `IsDepthSpanRequired` (through `ShouldComputeClipPlanes`).

## Open questions
1. The argument list of `ApplyToContextState` (the clip planes, the `float` near/far values and the `bool &` result) was only partially read; check the asm before implementing.
2. The composition of view and projection in the context state (state+0x80 and state+0xC0) follows the offsets in the pseudocode; confirm with `CContextState` (group 2/4 docs).

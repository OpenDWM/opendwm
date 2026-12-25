# CMilTranslateTransformDuce

**Base:** `CMilTransformDuce` (→ `CMilSlaveResource`) · **Implements:** none · **Size:** 0x80 bytes (128) (factory type 0x28, `Alloc`/`AllocClear(128)`, `CResourceFactory.md`; dtor 0x7FF4E10FBE8)
**Source:** export/classes/CMilTranslateTransformDuce.c (7 functions). Vtable 0x7FF4E177090.

## Purpose
Translation transform: `(dx, dy)`, each optionally driven by an animation resource (a double value, `TMilSlaveValue<double>`). Created by udwm's `CreateTranslateTransform` path; command opcode 133 (`MILCMD_TRANSLATETRANSFORM`, 32 bytes).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | flags +0x18 bit0 = cached matrix dirty |
| +0x20..+0x4F | `CMILMatrix` cache | m_cachedMatrix (base) | 4×4 float (see `CMilTransformDuce.md`), the 0x30 bytes used by the base are the 2D part; the translate uses the full cache block |
| +0x60 | `double` | m_dx | from the command (`cmd+8`), or the value of `m_dxAnim` after `SynchronizeAnimatedFields` |
| +0x68 | `CMilSlaveResource*` | m_dxAnim | double value resource (or NULL). Registered as a notifier source. |
| +0x70 | `double` | m_dy | from the command (`cmd+16`), or the anim value |
| +0x78 | `CMilSlaveResource*` | m_dyAnim | double value resource (or NULL). Registered. |

Note: the base class has a cache at +0x20 (48 bytes of 2D data) and this class uses offsets +0x60..+0x78; the object is 0x80 bytes.

## Vtable
`CMilTranslateTransformDuce::vftable` @ 0x7FF4E177090: slot 3 dtor 0x7FF4E10FBA8 (vector deleting), slot 6 `IsOfType` 0x7FF4E10FA4C, slot 7 `UnRegisterNotifiers` 0x7FF4E10FA18, slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`, 0x7FF4E0D7290), slot 9 `GetMatrixCore` 0x7FF4E10FC80.

## Methods
### 0x7FF4E10FAC4 `ProcessUpdate(handles, cmd)` (opcode 133, 32 bytes)
Command `MILCMD_TRANSLATETRANSFORM`: `UINT Type` (+0), `HANDLE Handle` (+4), `double dx` (+8), `double dy` (+16), `HANDLE hDxAnim` (+24), `HANDLE hDyAnim` (+28).
1. Copy the 32 bytes to a local.
2. `UnRegisterNotifiers()` (vtable +0x38).
3. `m_dx = cmd.dx`. If `hDxAnim != 0`: `m_dxAnim = GetResource(handles, hDxAnim)` (no type check; NULL → `0x88980403`, line 1580) else `m_dxAnim = NULL`.
4. `m_dy = cmd.dy`; the same for `hDyAnim` (line 1600).
5. `RegisterNotifiers()` (failure → line 1610, `DoStackCapture`, the error path also calls `UnRegisterNotifiers`).
6. `NotifyOnChanged(this, 0)` (dependents, e.g. visuals, are told; and `OnChanged` sets the matrix dirty bit).
Returns the HRESULT.

### 0x7FF4E10FB5C `RegisterNotifiers(handles)`
`RegisterNotifier(this, m_dxAnim)` (failure → line 1634), `RegisterNotifier(this, m_dyAnim)` (failure → line 1635). NULL sources are no-ops.

### 0x7FF4E10FA18 `UnRegisterNotifiers()`
`UnRegisterNotifierInternal(this, m_dxAnim)`; `m_dxAnim = NULL`; the same for `m_dyAnim`.

### 0x7FF4E10FBE8 `~CMilTranslateTransformDuce()`
vptr; `UnRegisterNotifiers()`; `~CMilSlaveResource()`.

### 0x7FF4E10FC40 `SynchronizeAnimatedFields()`
If `m_dxAnim`: `m_dx = m_dxAnim->value` (the double at +0x20 of the `TMilSlaveValue<double>`). If `m_dyAnim`: `m_dy = m_dyAnim->value`. Returns 0.

### 0x7FF4E10FC80 `GetMatrixCore(CMILMatrix *out)` (slot 9)
`hr = SynchronizeAnimatedFields()` (error → `DoStackCapture(hr, 0x2B)`); then `D2DMatrixTranslation(out, m_dx, m_dy, 0.0)` (the translation matrix in the CMILMatrix layout: `out[12] = dx`, `out[13] = dy`, identity otherwise). Returns `hr`.

### 0x7FF4E10FA4C `IsOfType(t)` → `t == 40 || t == 38`

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: x (0) or y (1), as a double, notified when it changed (10240's
`CTranslateTransform::SetProperty` 0x18007FB20); another id: `E_INVALIDARG` (40951).

## Constants
- Opcode 133; payload 32 bytes; errors `0x88980403` (lines 1580, 1600) and `DoStackCapture` lines 1610, 1634, 1635, 0x2B.

## Relationships
- Base: `CMilTransformDuce`.
- Animation sources: `TMilSlaveValue<double,MILCMD_DOUBLERESOURCE,28>` (`TMilSlaveValue.md`), read by value at +0x20.
- Used by: `CMilVisual` (+0x60), brushes, transform groups (`CMilTransformGroupDuce` children).

## Open questions
1. RESOLVED (layer 5): the type is checked. Hex-Rays drops `GetResource`'s type argument (passed in `r8d`); the asm
   (`tools/calls.py`) shows type 0x1C (double) for both animations.
2. `D2DMatrixTranslation` is called with `(out, dx, dy, 0.0)`; the fourth argument's meaning (z) was not checked.

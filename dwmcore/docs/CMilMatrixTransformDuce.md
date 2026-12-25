# CMilMatrixTransformDuce

**Base:** `CMilTransformDuce` · **Implements:** none · **Size:** 0x98 bytes (152) (factory type 0x2A, `AllocClear(152)`, `CResourceFactory.md`; the factory sets the cached-matrix dirty bit, flag +0x18 bit0; dtor 0x7FF4E151C68)
**Source:** export/classes/CMilMatrixTransformDuce.c (6 functions). Vtable 0x7FF4E177130.

## Purpose
A 2×3 affine matrix transform `(M11, M12, M21, M22, Dx, Dy)` (WPF `Matrix` order), optionally driven by a matrix animation resource (`TMilSlaveValue<_MilMatrix3x2D>`, type 33). Opcode 135 (`MILCMD_MATRIXTRANSFORM`, 60 bytes; udwm `CVisual`/`CText`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | base | | `CMilTransformDuce` (cache at +0x20, dirty bit +0x18 bit0) |
| +0x60 | `double[6]` | m_matrix | `M11, M12, M21, M22, OffsetX, OffsetY` (from `cmd+8..+56`, 48 bytes) |
| +0x90 | `CMilSlaveResource*` | m_matrixAnim | matrix value animation (`TMilSlaveValue<_MilMatrix3x2D>`, value at +0x20, 48 bytes), or NULL; registered |

## Vtable
`CMilMatrixTransformDuce::vftable` @ 0x7FF4E177130: slot 3 dtor 0x7FF4E14AD40, slot 6 `IsOfType` 0x7FF4E14AD80, slot 7 `UnRegisterNotifiers` 0x7FF4E14ED34, slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetMatrixCore` 0x7FF4E151C94.

## Methods
### 0x7FF4E14EC44 `ProcessUpdate(handles, cmd)` (opcode 135, 60 bytes)
1. Copy 0x3C bytes; `UnRegisterNotifiers()`.
2. `m_matrix[0..5] = cmd+8..+56` (6 doubles).
3. `hAnim = cmd+56` (the DWORD after the matrix, udwm's `Reserved`). If non-zero: `m_matrixAnim = GetResource(handles, hAnim)` (no type check); NULL → `0x88980403` at line 1864 (`DoStackCapture`), `UnRegisterNotifiers`, return. Else NULL.
4. `RegisterNotifiers(handles)` (failure → line 1874).
5. `NotifyOnChanged(this, 0)`.

### 0x7FF4E14ED00 `RegisterNotifiers(handles)`: `RegisterNotifier(this, m_matrixAnim)` (NULL-safe).
### 0x7FF4E14ED34 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal(this, m_matrixAnim)`; `m_matrixAnim = NULL`.
### 0x7FF4E151C94 `GetMatrixCore(CMILMatrix *out)` (slot 9)
1. Source `v`: if `m_matrixAnim` is set, copy its 48-byte value (`anim+0x20`) to a local; else use `this+0x60`.
2. Build the 4×4 row-major `out` (CMILMatrix layout, 16 floats):
   ```
   out[0]=v[0] (M11)   out[1]=v[1] (M12)   out[2]=0   out[3]=0
   out[4]=v[2] (M21)   out[5]=v[3] (M22)   out[6]=0   out[7]=0
   out[8]=0            out[9]=0            out[10]=1  out[11]=0
   out[12]=v[4] (Dx)   out[13]=v[5] (Dy)   out[14]=0  out[15]=1
   ```
3. Return 0 (no error path).

### 0x7FF4E14AD80 `IsOfType(t)` → `t == 42 || t == 38`

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: element 0-5 (M11, M12, M21, M22, Dx, Dy), as a double, notified when it changed
(10240's `CMatrixTransform::SetProperty` 0x18011FC10); another id: `E_INVALIDARG` (40956).

## Constants
- Opcode 135; payload 60 bytes (`Type`, `Handle`, six doubles, `Reserved` = anim handle).
- Errors: `0x88980403` at line 1864 (missing animation), `DoStackCapture` at 1874.

## Relationships
- Base: `CMilTransformDuce`. Animation: `TMilSlaveValue<_MilMatrix3x2D,...,33>` (`TMilSlaveValue.md`).
- Used by: `CMilVisual` (+0x60), brushes, `CMilTransformGroupDuce` children.

## Open questions
1. The anim handle is read from `cmd+56` (the `Reserved` field of udwm's struct). Its use as a matrix animation is inferred from the matrix animation type (33) and the `TMilSlaveValue` value offset; check the udwm writer that sends opcode 135 with a non-zero Reserved.

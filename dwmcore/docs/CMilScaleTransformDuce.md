# CMilScaleTransformDuce

**Base:** `CMilTransformDuce` · **Implements:** none · **Size:** 0xA0 bytes (160) (factory type 0x29, `AllocClear(160)`; dtor 0x7FF4E151B4C)
**Source:** export/classes/CMilScaleTransformDuce.c (7 functions). Vtable 0x7FF4E1770E0.

## Purpose
Scale transform about a centre `(cx, cy)`: scale factors `(sx, sy)`, each with an optional double animation. Opcode 134 (`MILCMD_SCALETRANSFORM`, 56 bytes).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | base | | as `CMilTransformDuce` (cache at +0x20) |
| +0x60 | `double` | m_scaleX | `cmd+8`, or the anim value |
| +0x68 | `CMilSlaveResource*` | m_scaleXAnim | double value, registered |
| +0x70 | `double` | m_scaleY | `cmd+16`, or the anim value |
| +0x78 | `CMilSlaveResource*` | m_scaleYAnim | double value, registered |
| +0x80 | `double` | m_centerX | `cmd+24` or anim value |
| +0x88 | `CMilSlaveResource*` | m_centerXAnim | registered |
| +0x90 | `double` | m_centerY | `cmd+32` or anim value |
| +0x98 | `CMilSlaveResource*` | m_centerYAnim | registered |

## Vtable
`CMilScaleTransformDuce::vftable` @ 0x7FF4E1770E0: slot 3 dtor, slot 6 `IsOfType` 0x7FF4E14ADDC, slot 7 `UnRegisterNotifiers` 0x7FF4E14EB84, slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetMatrixCore` 0x7FF4E151B78.

## Methods
### 0x7FF4E14E97C `ProcessUpdate(handles, cmd)` (opcode 134, 56 bytes)
Payload: `Type` (+0), `Handle` (+4), `double scaleX` (+8), `double scaleY` (+16), `double centerX` (+24), `double centerY` (+32), handles `hScaleXAnim` (+40), `hScaleYAnim` (+44), `hCenterXAnim` (+48), `hCenterYAnim` (+52).
1. Copy 0x38 bytes; `UnRegisterNotifiers()`.
2. Store the four doubles; resolve each non-zero handle with `GetResource(handles, h)` (no type check) into the anim slots (missing → `0x88980403` at lines 1696, 1716, 1736, 1756).
3. `RegisterNotifiers()` (failure → line 1766 with `DoStackCapture`, and `UnRegisterNotifiers` on the error path) → `NotifyOnChanged(this, 0)`.

### 0x7FF4E14EAF8 `RegisterNotifiers(handles)`: `RegisterNotifier` for the four anim slots, failures at lines 1790, 1791, 1792, 1793.
### 0x7FF4E14EB84 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` + NULL for the four anim slots.
### 0x7FF4E14EBE8 `SynchronizeAnimatedFields()`: for each non-null anim slot copy its double value (+0x20) into the matching value field. Returns 0.
### 0x7FF4E151B78 `GetMatrixCore(CMILMatrix *out)` (slot 9)
1. `SynchronizeAnimatedFields()` (failure → `DoStackCapture(hr, 0x28)`).
2. Build `T(-cx, -cy)`, `S(sx, sy)`, `T(cx, cy)` (D2D helpers `D2DMatrixTranslation`, `D2DMatrixScaling`, `D2DMatrixMultiply`), and set `out = T(-c) × S × T(c)` (the scale about the centre). Operand order is as in the code (row-vector convention; mark as guess until checked against the asm).
### 0x7FF4E14ADDC `IsOfType(t)` → `t == 41 || t == 38`
### 0x7FF4E151B4C `~CMilScaleTransformDuce()`: vptr; `UnRegisterNotifiers()`; `~CMilSlaveResource()`.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: scale x, y (0-1), center x, y (2-3), as doubles, notified when changed (10240's
`CScaleTransform::SetProperty` 0x18007F500); another id: `E_INVALIDARG` (40961).

## Open questions
1. RESOLVED (layer 5): `GetMatrixCore` builds `T(-c) · S · T(c)` (row vectors; `D2DMatrixMultiply(out, out, tmp)`), which
   keeps the centre fixed. The four animations are double resources (type 0x1C).
2. Anim handles are resolved without a type check, as for the translate transform.

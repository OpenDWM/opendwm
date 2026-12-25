# CMilExpressionValue

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e1). A plain struct.

## Purpose
10240's `CExpressionValue`: a typed value, a `MilExpressionType` and its floats. What a property bag holds, what a
resource's typed property is set to or read as (`MilProperties.md`), and (D7e2) what expressions compute.

## Types (`MilExpressionType`, 10240's `DCOMPOSITION_EXPRESSION_TYPE`)
The high nibble is the float count, except for the matrices:

| Value | Type | Floats |
|---|---|---|
| 0 | none | 0 |
| 0x11 | scalar | 1 |
| 0x22 | vector2 | 2 |
| 0x33 | vector3 | 3 |
| 0x44 | vector4 | 4 |
| 0x65 | 3x2 matrix | 6 |
| 0x106 | 4x4 matrix | 16 |

`GetExpressionTypeChannelCount` (0x180101554): that count; 0 for any other value.

## Fields
- `fQuaternion`: a vector4 that is 19041's quaternion (type 71): products and quotients are the rotations'. `Set` clears it,
  `SetQuaternion` sets it.
- `type`, `fValid` (it holds a value), `rgf[16]`: the floats, the rest zero. 10240 keeps a matrix's floats on the heap;
  ours keeps them inline.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| constructor, `Reset` | `CExpressionValue::Reset` 0x1801216BC | a scalar's type, no value, zeros |
| `Set(type, floats)` | `SetDataType` 0x180121750 and the write after it | the type and its floats, valid; an unknown type: `E_INVALIDARG` (44001) |
| `SetScalar(value)` | | `Set(Scalar, &value)` |
| `GetChannelCount` | | the type's float count |
| `operator==` | 0x180121238 | the same type and validity; valid values: a scalar compared as a float, the others bit by bit |

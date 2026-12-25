# CMilExpressionValueStack

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e2). A plain class, the expression manager's.

## Purpose
10240's `CExpressionValueStack`: the stack of `CMilExpressionValue`s expressions run their programs on
(`CMilExpressionDuce.md`), and keyframe animations push their values to. Its operators take their operands from the top,
the last pushed being the top one, and leave their result in the lowest operand's place.

## State
- `m_values`: a `DynArray<CMilExpressionValue>`, the top last. It grows; 10240 reserves the program's `maxStack`
  (`CheckAvailableStackSpace` 0x1801010F8).

## Methods
A refused operator returns `E_FAIL` and leaves the stack as it was.

| Method | 10240 | Behaviour |
|---|---|---|
| `GetDepth`, `SetDepth`, `Top`, `Pop` | | `SetDepth` only lowers |
| `Push`, `PushValue` | `PushConstant` 0x180101F58 .. 0x180102254 | 44201, 44202 |
| `Absolute`, `Negate` | 0x180100C88, 0x180101C08 | a scalar or vector, each float |
| `Add`, `Subtract` | 0x180100E4C, 0x180102B00 | two of the same type (44204), scalars or vectors (44205), each float, the lower one first |
| `Multiply` | 0x1801019D0 | the same, each float; two 4x4 matrices: their product, the lower one's, then the top one's |
| `Divide` | 0x180101280 | each float of the lower one by the top one's; a 0 there: 44206 |
| `Modulus` | 0x1801018D8 | two scalars; the divisor above 0 (a NaN passes, 44209); `fmodf`, a negative remainder up by the divisor |
| `Min`, `Max` | 0x180101814, 0x180101750 | two scalars; a NaN on top wins |
| `Clamp` | 0x180101150 | three scalars: the value, the minimum, the maximum (a NaN value becomes the minimum) |
| `Scale` | 0x180102774 | any value by the scalar on top |
| `Transform` | 0x180102F90 | a vector2 by the 3x2 matrix on top (`x*m11 + y*m21 + dx`, `x*m12 + y*m22 + dy`), a vector4 by the 4x4 one (a row vector); either with another type: 44220, 44221. Another lower value stays, and the top goes |
| `MakeVector(c)` | `Vector2` 0x18010333C, `Vector3` 0x1801033FC, `Vector4` 0x1801034E0 | c scalars, the first lowest (44222, 44223) |
| `MakeMatrix3x2`, `MakeMatrix4x4` | 0x180101584, 0x180101668 | 6 or 16 scalars, row by row |
| `TranslateMatrix`, `ScaleMatrix` | 0x180103148, 0x1801029FC | a vector3 into a 4x4 matrix (`D2DMatrixTranslation`, `D2DMatrixScaling`) |
| `AxisAngleRotateMatrix` | 0x180101028 | a vector3's axis and the scalar on top's angle in degrees (times 0.017453292), `D2DMatrixRotationAxis` |
| `Swizzle(pbSwizzle)` | 0x180102CD8 | the top value's floats at the swizzle's indices, as the value of their count (1, 2, 3, 4, 6 or 16; else 44234); an index past the value's floats: `E_FAIL`. 10240 fails at a 17th index; ours at a count above 16, before reading it |
| `GetSwizzleIndex` (static) | the index part of `Swizzle` and of `CBaseExpression::SetOutputValue` | `MilExpressionSwizzle {cIndices, kind, data}`: kind 1 (`Vector`) 2 bits each in `data`'s low byte, kind 2 (`Matrix`) 4 bits each, the first index in the highest bits; another kind: `E_FAIL` (44230) |

Trace lines 44201-44234.

## 19041's operators
19041's expressions have their own operator numbers (`CMilExpressionDuce::CalculateValueWorker19041`) and more operators. Where one
exists in 10240 with another rule, ours has a method of its own; 10240's stays for 10240's expressions.

| Method | 19041 | Behaviour |
|---|---|---|
| `Multiply19041` | 0x18005C7D8 | two of a type, each float; two matrices of a kind, their product; a value by a scalar, either way round; two quaternions: the top one's rotation, then the lower one's |
| `Divide19041` | 0x18005CB94 | also a value by a scalar; a quaternion by one: times its inverse (a 0 in it fails) |
| `Modulus19041` | 0x1801FF450 | the remainder has the lower one's sign |
| `MakeMatrix4x4_19041` | 0x18005D294 | 16 scalars, or a 3x2 matrix |
| `Lerp`, `ColorLerpHsl` | 0x1801FCCCC, 0x180004450 | two values of a type, the progress on top within 0 and 1; the hue goes the way of the numbers, not the short one |
| `Slerp` | 0x180200DA8, 0x18020038C | two quaternions, the short way; or their normalized lerp |
| `Concatenate` | 0x1801FBB54 | two quaternions, the lower one's rotation, then the top one's |
| `Length`, `Distance`, `Normalize`, `VectorDot`, `Vector3Cross`, `Inverse` | | |
| `VectorTransform(c, fNormal)` | 0x180201A00 .. 0x180202734 | a vector by the matrix or quaternion on top; a normal without the translation |
| `UnaryMath`, `Pow`, `Compare`, `BoolBinary`, `BoolNot`, `PopCondition` | | a boolean is a scalar, 0 or 1 |
| `ColorRgb`, `ColorHsl` | 0x18001C098, 0x1801FB744 | alpha, red, green, blue of 0..255; or the hue in radians, saturation, lightness |
| `Matrix3x2From*`, `Matrix4x4From*`, `FromYawPitchRoll`, `QuaternionFrom*` | 0x1801FDE54 .. 0x1801FF284, 0x180200248 .. 0x180200658 | with a center where the operator has more arguments |

`Min`, `Max` and `Clamp` take vectors too, and `Add` and `Subtract` matrices. `Expression19041_*` tests them.

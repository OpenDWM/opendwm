# CBaseMatrix

**Base:** none (value type) · **Size:** 0x40 bytes: 16 `float`s, a row-major 4x4 matrix (the D2D matrix, see D2DMatrix.md).
**Source:** `export/classes/CBaseMatrix.c` (21 functions). Other matrix code: `CBaseMatrixStack` (not in this group),
`CMILMatrix` (CMILMatrix.md), `MILMatrix3x2` (MILMatrix3x2.md), `D2DMatrix` (D2DMatrix.md).

## Convention (applies to every matrix in dwmcore)
- **Row vectors:** a point is the row vector `(x, y, z, w)` and transforms as `p' = p * M`.
- **Row-major storage:** element `(row r, column c)` is at float index `4*r + c`. Stored in memory in that order.
- **Translation in row 3:** `dx = M[12]`, `dy = M[13]`, `dz = M[14]`. The 2-D affine part is `M[0], M[1]` (row 0),
  `M[4], M[5]` (row 1). The homogeneous column is `M[3], M[7], M[11], M[15]`.
- Consequently, for 2-D points: `x' = x*M[0] + y*M[4] + M[12]`, `y' = x*M[1] + y*M[5] + M[13]`.
- Composition: `A.Multiply(B)` sets `A = A * B` (apply A first, then B); `PreMultiply(B)` sets `A = B * A`.

Field table for the 2-D affine view (the names used in the pseudocode):
| Float index | Name | Meaning |
|---|---|---|
| 0 | m11 | x scale / x-from-x |
| 1 | m12 | y-from-x (shear/rotation) |
| 4 | m21 | x-from-y (shear/rotation) |
| 5 | m22 | y scale |
| 12 | dx | translation x |
| 13 | dy | translation y |

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x3F | `float[16]` | m | row-major 4x4 (row vectors, translation in row 3) |

## Methods (addresses are IDA addresses)
- `SetToIdentity()` (`0x7FF4E0B5C1C`): thunk to `D2DMatrixIdentity`.
- `SetToZeroMatrix()` (`0x7FF4E154480`): all 16 floats 0, then `M[15] = 1.0`. (Not a full zero matrix: w stays 1.)
- `IsIdentity()` (`0x7FF4E0BD874`): thunk to `D2DMatrixIsIdentity`.
- `SetToMultiplyResult(a, b)` (`0x7FF4E0BFBDC`): `this = a * b` (thunk to `D2DMatrixMultiply`).
- `Multiply(b)` (`0x7FF4E0E3350`): `this = this * b`. `PreMultiply(b)` (`0x7FF4E1544A8`): `this = b * this`.
- `Scale(sx, sy)` (`0x7FF4E0DE5A0`): thunk to `MatrixAppendScale2D` (appends the 2-D scale; Globals.md).
- `Translate(dx, dy)` (`0x7FF4E110284`): thunk to `MatrixAppendTranslate2D`.
- `Rotate(angle)` (`0x7FF4E154470`): thunk to `MatrixAppendRotate2D`.
- `SetTranslation(dx, dy)` (`0x7FF4E10B7C8`): sets `M[12] = dx`, `M[13] = dy` only (replaces, does not append).
- `Invert(const CBaseMatrix &src)` returns bool (`0x7FF4E11C67C`): `D2DMatrixInverse(this, &det, src) != 0`.
- `SetToInverseOfTranslateOrScale(src)` (`0x7FF4E1543F4`): for a matrix with only scale and translation:
  ```c
  M[0]  = 1 / s.M[0];   M[5] = 1 / s.M[5];   M[10] = 1;  M[15] = 1;
  M[12] = -s.M[12] / s.M[0];   M[13] = -s.M[13] / s.M[5];
  all other entries 0
  ```
- `IsTranslateOrScale()` (`0x7FF4E0D7540`): true iff `M[1], M[2], M[3], M[4], M[6], M[7], M[8], M[9], M[11]` are all 0
  (rotation, shear, and the w column are absent; translation and the diagonal are free).
- `Is2DAxisAlignedPreserving()` (`0x7FF4E0C3F40`): true iff `(M[1] == 0 && M[4] == 0) || (M[0] == 0 && M[5] == 0)`:
  the 2-D part is diagonal or anti-diagonal (axis-aligned rectangles stay rectangles).
- `Transform(const MilPoint2F *src, MilPoint2F *dst, uint n)` (`0x7FF4E0C1250`): for each point:
  `dst.x = x*M[0] + y*M[4] + M[12]`, `dst.y = x*M[1] + y*M[5] + M[13]`. In place is allowed.
- `Transform2DRectToParallelogram(const MilRectF &r, MilPoint2F out[4])` (`0x7FF4E0B7B20`): transforms the four corners
  in the order `(left,top), (left,bottom), (right,bottom), (right,top)` (`r = {left, top, right, bottom}`; read from the
  stores, checked by the differential test).
- `Transform2DBounds(const MilRectF &r, MilRectF &out)` (`0x7FF4E0B7CD0`): transforms the four corners and writes the
  axis-aligned bounds `out = {min x, min y, max x, max y}`. `r` and `out` may alias.
- `Transform2DBoundsConservative(const MilRectF &r, MilRectF &out)` (`0x7FF4E0BBFD4`): `Transform2DBounds`, except that a
  NaN in any transformed corner gives `sc_rcInfinite` (the asm's `ucomiss x, x; jp` loop over the corners; Hex-Rays shows it
  as an empty loop). `r` and `out` must not alias.
- `InferAffineMatrix(const CRectF<In> &source, const CRectF<Out> &target)` (`0x7FF4E0C45A0`, protected): sets this to the
  2-D scale-and-translate matrix that maps `source` (`rdx`) onto `target` (`r8`), computed in **double**:
  `sx = ((double)t.right - t.left) / ((double)s.right - s.left)`, `M[0] = (float)sx`, `M[12] = (float)(t.left - s.left*sx)`;
  the same for y with `M[5]` and `M[13]`. Starts from identity.
- `ComputePrefilteringDimensions(uint w, uint h, float scale, uint &outW, uint &outH)` (`0x7FF4E0EC958`): if `scale > 0`,
  `inv = 1/scale`, `(sx, sy) = GetScaleDimensions()`; if `inv >= sx` then `outW = ComputePrefilteredSize(w, inv, sx)`;
  if `inv >= sy` then `outH = ComputePrefilteredSize(h, inv, sy)` (`ComputePrefilteredSize` in Globals.md).
- `GetScaleDimensions(float &sx, float &sy)` (`0x7FF4E0EC9D0`): `sx = sqrt(M[0]^2 + M[1]^2)`, `sy = sqrt(M[4]^2 + M[5]^2)`
  (lengths of the two 2-D row vectors); a NaN length is reported as 0 (another `ucomiss x, x` test Hex-Rays drops).

## Constants
None (the only literal is `1.0` and the sign mask `_mask__NegFloat_` used for the negated translations).

## Relationships
- `D2DMatrix` helpers (`D2DMatrixMultiply`, `D2DMatrixInverse`, `D2DMatrixIdentity`, `D2DMatrixIsIdentity`) and the
  `MatrixAppend*` family (Globals.md) implement the 4x4 arithmetic.
- `CMILMatrix` (CMILMatrix.md) adds scale/rest decomposition and inversion on top of this type.
- `MILMatrix3x2` (MILMatrix3x2.md) is the 6-float affine form with the same convention.
- Used by the figure code (`CFigureData::Transform`, `GetParallelogramVertices`), bounds code, and the scanner workspace.

## Open questions
None. Every method is checked bit for bit against the original by `Diff_CBaseMatrix` (layer 1 host tests).

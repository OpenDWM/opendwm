# D2DMatrix

**Base:** none (value type) · **Size:** 64 bytes (16 `float`s, row-major 4x4). **Source:** `export/classes/D2DMatrix.c` (1 function,
the 16-float constructor `0x7FF4E0EEC64`).

## Purpose
The 4x4 matrix type of the Direct2D-style math (the storage that `CBaseMatrix` and `CMILMatrix` share, CBaseMatrix.md).
The convention is the same: **row vectors**, `p' = p * M`, row-major storage, translation in row 3 (`M[12..14]`).

## Constructor
`D2DMatrix(float m11, m12, m13, m14, m21, m22, m23, m24, m31, m32, m33, m34, m41, m42, m43, m44)` (`0x7FF4E0EEC64`):
the 16 arguments are stored in **row-major order** (argument `k` at float index `k`):
```c
M[0..3]   = m11 m12 m13 m14
M[4..7]   = m21 m22 m23 m24
M[8..11]  = m31 m32 m33 m34
M[12..15] = m41 m42 m43 m44      // m41, m42, m43 is the translation row
```
So for an affine 2-D matrix the call is `D2DMatrix(a, b, 0, 0, c, d, 0, 0, 0, 0, 1, 0, e, f, 0, 1)` with `(a,b,c,d)` the
2-D part and `(e,f)` the translation.

## Relationships
- Same layout and convention as `CBaseMatrix` (CBaseMatrix.md), whose methods call the `D2DMatrix*` helpers
  (`D2DMatrixIdentity`, `D2DMatrixMultiply`, `D2DMatrixInverse`, `D2DMatrixIsIdentity`, Globals.md).
- Vector counterparts: `D2DVector3` (D2DVector3.md), and `D2DVector4` used by `CMilPointAndSize3F` (CMilPointAndSize3F.md).

## Open questions
None.

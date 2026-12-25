# CMILMatrix

**Base:** `CBaseMatrix` (layout identical to the 4x4 matrix, CBaseMatrix.md) · **Size:** 0x40 bytes (16 floats).
**Source:** `export/classes/CMILMatrix.c` (2 functions: `DecomposeMatrixIntoScaleAndRest` `0x7FF4E154518`, `Invert` `0x7FF4E154598`).

## Purpose
The matrix type of the MIL side of dwmcore (the matrices carried by transform resources and by the figure and brush
code). Adds two operations on top of CBaseMatrix: decomposition into a scale part and a remainder, and inversion.

## Methods
- `Invert()` returns bool (`0x7FF4E154598`): `D2DMatrixInverse(this, &det, this) != 0`: in-place inverse; false if the
  matrix is singular (the matrix is then unspecified).
- `DecomposeMatrixIntoScaleAndRest(CMILMatrix *scale, CMILMatrix *rest, int *ok)` (`0x7FF4E154518`): splits `M = S * R`
  where `S` is the axis scale (the lengths of the two 2-D row vectors) and `R` is the rest (rotation/skew):
  ```c
  GetScaleDimensions(this, &sx, &sy);        // sx = |row0|, sy = |row1| of the 2-D part (CBaseMatrix.md)
  scale->SetToIdentity();
  scale->Scale(sx, sy);                      // S = diag(sx, sy) in the 2-D part
  rest->m = S;  ok = rest->Invert();         // rest = S^-1 (inverted copy)
  *ok = invert result;
  if (ok) rest->Multiply(this);              // rest = S^-1 * M   (so M = S * rest)
  ```
  If `S` is singular (`sx == 0` or `sy == 0`), `ok` is 0 and `rest` is unspecified.

## Relationships
- CBaseMatrix (CBaseMatrix.md) for the arithmetic, `D2DMatrixInverse` (Globals.md).
- Used by the brush and figure code that needs the scale separately (for example to choose a prefiltering size).

## Open questions
1. In `DecomposeMatrixIntoScaleAndRest` the output `rest` is `S^-1 * M`, so `M = S * rest` (row-vector order). Confirm the
   callers use it in that order.

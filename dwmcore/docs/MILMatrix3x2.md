# MILMatrix3x2

**Base:** none (value type) · **Size:** 24 bytes: six `float`s (`m11, m12, m21, m22, dx, dy`).
**Source:** `export/classes/MILMatrix3x2.c` (4 functions: `SetProduct` `0x7FF4E0B5D54`, `SetInverse` `0x7FF4E0BFDA0`,
`TransformPoints` `0x7FF4E0F49F4`, `Transform2DBounds` `0x7FF4E0F4A60`).

## Purpose
The 2-D affine matrix in the **MIL wire form** (`MILMatrix3x2`, the six-number form used in MIL commands and by
udwm/dwmredir), as opposed to the 4x4 `CBaseMatrix` used inside dwmcore. It follows the same convention as CBaseMatrix:
row vectors, `p' = p * M`, translation last.

## Field layout
| Offset | Name | Meaning |
|--------|------|---------|
| +0x00 | m11 | x scale / x from x |
| +0x04 | m12 | y from x |
| +0x08 | m21 | x from y |
| +0x0C | m22 | y scale / y from y |
| +0x10 | dx | translation x |
| +0x14 | dy | translation y |

Equivalent CBaseMatrix entries: `M[0] = m11`, `M[1] = m12`, `M[4] = m21`, `M[5] = m22`, `M[12] = dx`, `M[13] = dy`.

## Methods
- `SetProduct(const MILMatrix3x2 &a, const MILMatrix3x2 &b)` (`0x7FF4E0B5D54`): `this = a * b` (apply a, then b):
  ```c
  this.m11 = a.m11*b.m11 + b.m21*a.m12;
  this.m12 = b.m22*a.m12 + b.m12*a.m11;
  this.m21 = a.m22*b.m21 + a.m21*b.m11;
  this.m22 = b.m22*a.m22 + b.m12*a.m21;
  this.dx  = a.dx*b.m11 + a.dy*b.m21 + b.dx;
  this.dy  = a.dx*b.m12 + a.dy*b.m22 + b.dy;
  ```
  (the code evaluates each term with `float` intermediates; the order of the two products inside each sum is as written).
- `SetInverse(float m11, float m12, float m21, float m22, float dx, float dy)` returns bool (`0x7FF4E0BFDA0`):
  ```c
  det = m11*m22 - m12*m21;
  if (det == 0) return false;
  inv = 1 / det;   if (!finite(inv)) return false;
  this.m11 =  m22 * inv;   this.m12 = -m12 * inv;
  this.m21 = -m21 * inv;   this.m22 =  m11 * inv;
  this.dx  = (m21*dy - m22*dx) * inv;
  this.dy  = (m12*dx - m11*dy) * inv;
  return true;
  ```
  (The pseudocode argument names are `a2..a7` for `m11, m12, m21, m22, dx, dy`.) The inverse is of the row-vector map.
- `TransformPoints(const MilPoint2F *src, MilPoint2F *dst, uint n)` (`0x7FF4E0F49F4`): the loop is fixed to **4 points** in
  this binary (LTCG specialisation: the count parameter is ignored and the loop runs four times): `x' = x*m11 + y*m21 + dx`,
  `y' = x*m12 + y*m22 + dy`.
- `Transform2DBounds(const MilRectF &r, MilRectF &out)` (`0x7FF4E0F4A60`): transforms the rectangle's corners (through
  `TransformPoints`) and writes the axis-aligned bounds (min/max) to `out`.

## Relationships
- CBaseMatrix (CBaseMatrix.md) is the 4x4 form with the same convention; conversion is element-wise (table above).
- Used by the MIL command decoding (matrix payloads of transform resources) and by the paths that keep the wire form.

## Open questions
1. `TransformPoints` ignores its count in this binary (the four-corner loop is fixed); confirm that all callers pass 4 (or
   that the count is the constant 4 everywhere).

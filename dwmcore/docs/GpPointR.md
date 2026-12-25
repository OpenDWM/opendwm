# GpPointR

**Base:** none (value type) · **Size:** 16 bytes (two `double`s: x at +0x00, y at +0x08).
**Source:** `export/classes/GpPointR.c` (1 function, constructor `0x7FF4E0D0B18`).

## Purpose
The **double-precision point** used by the scanner, the bounds accumulator and the figure-to-scanner path. A `MilPoint2F`
(two floats) is widened on construction, optionally transformed by a matrix.

## Constructor
`GpPointR(const MilPoint2F &p, const CMILMatrix *m)` (`0x7FF4E0D0B18`):
```c
x = (double)p.x;  y = (double)p.y;      // widening only: no rounding error
if (m) TransformPoint(m, p, this);      // applies the matrix (row-vector convention, CBaseMatrix.md); writes x, y
```
The widening is exact. The transform uses the matrix's 2-D part and translation (`TransformPoint`, Globals.md), in double
precision for the scanner's use.

## Relationships
- Used by `CScanner::AddLine` / `StartFigure` (CScanner.md) (via `floor` snapping), `CBounds::UpdateWithPoint` (CBounds.md),
  `CFigureBase::Populate` (CFigureBase.md).

## Open questions
1. `TransformPoint`'s output precision (float or double) when called with a `GpPointR` destination: confirm in Globals.md.

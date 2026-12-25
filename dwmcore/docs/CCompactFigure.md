# CCompactFigure

**Base:** unknown (no vtable of its own is visible in this group) · **Size:** unknown.
**Source:** `export/classes/CCompactFigure.c` (1 function).

## Purpose
The file contains a single static helper, `ComputeBoundsOfPoints`, used by `CParallelogramFigure` for its 4-point
bounds. The class has no other methods in this group, so its base, layout and vtable cannot be recovered from this file.

## Methods
- `0x7FF4E0BC74C static ComputeBoundsOfPoints(const MilPoint2F *pts, uint count, MilRectF &r)`: the binary is
  specialised for `count = 4` (LTCG). It computes the bounding box of the points' x and y values:
  ```c
  minx = maxx = pts[0].x;  miny = maxy = pts[0].y;
  nan  = isnan(pts[0].x) || isnan(pts[0].y);
  for (i = 1; i < 4; i++) {
      x = pts[i].x;  y = pts[i].y;
      if (x < minx) minx = x; else if (x > maxx) maxx = x;   // "if less / else if greater"
      if (y < miny) miny = y; else if (y > maxy) maxy = y;
      nan |= isnan(x) || isnan(y);
  }
  if (nan) r = {FLOAT_QNAN, FLOAT_QNAN, FLOAT_QNAN, FLOAT_QNAN};
  else     r = {minx, miny, maxx, maxy};
  ```
  The result is an ordinary min/max; any NaN coordinate makes all four results NaN (`FLOAT_QNAN`, a global constant).

## Relationships
- Called by `CParallelogramFigure::GetBounds` (`0x7FF4E0BC738`) with the figure's 4 points.

## Open questions
1. The class name suggests a compact figure representation; no other `CCompactFigure::` symbol exists in this export. Find
   its constructor's callers (probably in the shape or path code of another group) to recover its base class and layout.

# CParallelogram

**Base:** `CParallelogramFigure` (embedded at +0x08) · **Size:** at least 0x30 bytes (the embedded figure).
**Source:** `export/classes/CParallelogram.c` (4 functions).

## Purpose
The **parallelogram shape**: a `CShapeBase` whose only figure is a `CParallelogramFigure` (four points, CParallelogramFigure.md).
Same role as CRectangle for four-point figures.

## Methods
- `GetCachedBoundsCore(MilRectF &r)` returns 1 (`0x7FF4E0BC71C`): `r = figure.GetBounds()` (CCompactFigure bounds of the 4 points).
- `IsAxisAlignedRectangle()` (`0x7FF4E0C3F80`): returns the figure's `IsAxisAlignedRectangle` (slot +0x50 of the figure vtable).
- `GetTightBounds(MilRectF &r)` returns 0 (`0x7FF4E0C3FA0`): `r = figure.GetBounds()`.
- `GetRectangleCorners(MilPoint2F *out)` (`0x7FF4E149EBC`): forwards to the figure's `GetRectangleCorners` (slot +0x70).

## Relationships
- `CParallelogramFigure` (CParallelogramFigure.md), `CCompactFigure::ComputeBoundsOfPoints` (CCompactFigure.md).

## Open questions
None beyond CParallelogramFigure.md.

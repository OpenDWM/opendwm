# CRectangle

**Base:** `CRectangleFigure` (the figure is embedded at +0x08) · **Size:** at least 0x9C bytes (the embedded figure).
**Source:** `export/classes/CRectangle.c` (3 functions). Vtable: CRectangle's own (rectangle shape).

## Purpose
The **rectangle shape**: a `CShapeBase` whose only figure is a `CRectangleFigure` (rounded or square corners, CRectangleFigure.md).
It exposes the shape interface on top of the figure, so the shape code can use it wherever a shape is expected.

## Methods
- `GetTightBounds(MilRectF &r, const CMILMatrix *m, double tol, bool exact, bool onlyFillable)` returns HRESULT (`0x7FF4E0D697C`):
  if `m` is null or `m->Is2DAxisAlignedPreserving()`: `r = figure.GetBounds()` (CRectangleFigure.md) and, if `m`, the
  rectangle is transformed by `Transform2DBounds(m, r)` (CBaseMatrix.md). Otherwise the base `CShapeBase::GetTightBounds`
  is used (rotated rectangles need the exact fill bounds; error 0x1B1 = 433 on failure).
- `GetTightBounds(MilRectF &r)` returns 0 (`0x7FF4E0D6A50`): `r = figure.GetBounds()` (no matrix).
- `GetCachedBoundsCore(MilRectF &r)` returns 1 (`0x7FF4E149F4C`): `r = figure.GetBounds()` (always valid).

## Relationships
- `CRectangleFigure` (CRectangleFigure.md), `CShapeBase` (CShapeBase.md), `CBaseMatrix` (CBaseMatrix.md).

## Open questions
1. The `tol`, `exact` and `onlyFillable` parameters are not used in the axis-aligned path; the base-class path receives them
   as in CShapeBase's full overload. Confirm the argument mapping in the asm (`export/disasm/CRectangle.asm`).

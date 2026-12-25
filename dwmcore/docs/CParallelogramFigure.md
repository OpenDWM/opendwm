# CParallelogramFigure

**Base:** none (standalone object) · **Implements:** the `IFigureData` read interface (own vtable at `0x7FF4E179A70`) ·
**Size:** at least 0x2C bytes (last field +0x28; probably 0x30 with padding).
**Source:** `export/classes/CParallelogramFigure.c` (14 functions). Uses `CCompactFigure::ComputeBoundsOfPoints`.

## Purpose
A **four-point closed figure** (a parallelogram; usually an axis-aligned rectangle) stored inline as 4 points. It is the
figure of parallelogram brush and clip shapes. `Set` builds it from a rect with the corners in the order
`p0 = (L,T)`, `p1 = (R,T)`, `p2 = (R,B)`, `p3 = (L,B)`; `Transform` maps the 4 points with a matrix. The iteration gives
4 line segments and closes on `p0`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CParallelogramFigure::vftable` @ `0x7FF4E179A70` |
| +0x08 | `MilPoint2F[4]` | m_points | p0..p3 (+0x08..+0x27) |
| +0x28 | `DWORD` | m_segIdx | current segment index 0..3 (`SetToFirstSegment` = 0; `SetToNextSegment` stops at 3) |

`Set` (`0x7FF4E0BBDC0`) writes the rect through DWORD indices: `[2,3] = (L,T)`, `[4,5] = (R,T)`, `[6,7] = (R,B)`,
`[8,9] = (L,B)`, then `m_segIdx = 0`.

## Vtable
`CParallelogramFigure::vftable` @ `0x7FF4E179A70`. Folded slots (ShouldComputeClipPlanes, IsAlphaScalable,
UpdatePresentProperties bodies) are not methods of this class.

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting dtor (folded with CRectangleFigure's) |
| 1, 2 | +0x08, +0x10 | folded |
| 3 | +0x18 | `GetCountsEstimate(uint &, uint &)` |
| 4..9 | +0x20..+0x48 | folded |
| 10 | +0x50 | `IsAxisAlignedRectangle()` |
| 11, 12 | +0x58, +0x60 | `GetAsWellOrderedRectangle(MilRectF &)` |
| 13 | +0x68 | `GetParallelogramVertices(MilPoint2F *, const CMILMatrix *)` |
| 14 | +0x70 | `GetRectangleCorners` (folded from CRectangleFigure; same body) |
| 15 | +0x78 | `SetToFirstSegment()` |
| 16 | +0x80 | `GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)` |
| 17 | +0x88 | `SetToNextSegment()` |
| 18 | +0x90 | `GetCurrentSegmentStart()` |
| 19, 20, 21 | +0x98..+0xA8 | folded |
| 22, 23 | +0xB0, +0xB8 | `GetEndPoint()` |
| 24 | +0xC0 | `SetToLastSegment()` |
| 25 | +0xC8 | `SetToPreviousSegment()` |
| 26 | +0xD0 | `IsAxisAlignedRectangle()` |

## Methods
- `0x7FF4E0BBDC0 Set(const MilRectF &r)`: points as in the layout above; `m_segIdx = 0`.
- `0x7FF4E0BC738 GetBounds(MilRectF &r)`: `CCompactFigure::ComputeBoundsOfPoints(points, 4, r)` (min/max of the 4 points;
  NaN in any coordinate gives all-NaN, see CCompactFigure.md).
- `0x7FF4E0BD83C Transform(const CBaseMatrix *m)`: if `m != NULL` and `!m->IsIdentity()`:
  `CBaseMatrix::Transform(m, points, points, 4)` in place.
- `0x7FF4E0C3FBC IsAxisAlignedRectangle()`: true iff `(p0.x == p3.x && p0.y == p1.y) || (p0.y == p3.y && p0.x == p1.x)`
  (float comparisons; the two ways the corners of an axis-aligned rectangle line up with `p0`).
- `0x7FF4E0C4000 GetEndPoint()`: `&points[0]` (the closing point is the start).
- `0x7FF4E0C40B4 GetParallelogramVertices(MilPoint2F *out, const CMILMatrix *m)`: if `m`: `out[i] = m.Transform(points[i])`
  for i = 0..3 (`CBaseMatrix::Transform`, count 1 each); else copies the 4 points unchanged.
- `0x7FF4E117468 SetToFirstSegment()`: `m_segIdx = 0`; returns 1.
- `0x7FF4E1175A4 SetToNextSegment()`: if `m_segIdx == 3` return 0; else `m_segIdx++`, return 1.
- `0x7FF4E1175C0 GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)`: `kind = 1` (line); `pt = &points[m_segIdx + 1]` if
  `m_segIdx < 3`, else `&points[0]`. Returns 0 (no stop support).
- `0x7FF4E149ED0 GetCountsEstimate(uint &segments, uint &points)`: `segments = 4; points = 5`.
- `0x7FF4E149EE8 GetAsWellOrderedRectangle(MilRectF &r)`: thunk to the bounds code (same as GetBounds).
- `0x7FF4E149EF4 GetCurrentSegmentStart()`: `&points[m_segIdx]`.
- `0x7FF4E149F04 SetToLastSegment()`: `m_segIdx = 3`; returns 1.
- `0x7FF4E16C5B4 SetToPreviousSegment()`: if `m_segIdx != 0`: decrement, return 1; else 0.

## Relationships
- `CCompactFigure::ComputeBoundsOfPoints` (CCompactFigure.md) for the bounds.
- `CBaseMatrix::Transform`, `CBaseMatrix::IsIdentity`, `CMILMatrix` (matrix argument of `GetParallelogramVertices`).
- Same iterator contract as CRectangleFigure (CRectangleFigure.md) and CFigureData (CFigureData.md).

## Open questions
1. Slot 14 is folded from CRectangleFigure's `GetRectangleCorners` (points 0 and 2). Confirm that a parallelogram's
   corner accessor is not a separate method.
2. Slot 26 (`+0xD0`) is beyond the 26 slots of CFigureData's interface; check the IFigureData interface definition
   (the vtable has 27 entries) so the slot numbering matches the caller's expectations.

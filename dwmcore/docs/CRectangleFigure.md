# CRectangleFigure

**Base:** none (standalone object) · **Implements:** the `IFigureData` read interface (its own vtable at `0x7FF4E1799A0`,
slot layout close to CFigureData's, see Vtable) · **Size:** at least 0x94 bytes (last field +0x90). The allocator is not in
this group (the owning shape embeds or allocates it).
**Source:** `export/classes/CRectangleFigure.c` (13 functions). Scalar deleting dtor `0x7FF4E151D40` (folded with PathFigureData's).

## Purpose
A **rectangle figure with optional rounded corners**, stored as a fixed point buffer rather than a dyn array. It is the
figure of a rectangle or rounded-rectangle shape. The buffer is filled with the helpers CFigureData uses
(`InitBufferWithRectanglePoints`, `InitBufferWithRoundedRectanglePoints`) and iterated segment by segment through the
IFigureData cursor.

Two shapes:
- **Square corners** (`m_isRect = 1`): 4 corners, 4 line segments, 5 points in the iteration (the closing point is point 0).
- **Rounded corners** (`m_isRect = 0`): 16 control points (CFigureData.md, `InitBufferWithRoundedRectanglePoints`), 8
  segments: even index = cubic corner arc (kind 2), odd index = line (kind 1); 17 points in the iteration.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CRectangleFigure::vftable` @ `0x7FF4E1799A0` |
| +0x08 | `MilPoint2F[16]` | m_points | square: points 0..3 used; rounded: points 0..15 (+0x08..+0x87) |
| +0x88 | `float` | m_radius | `|radius|` from `Set`; used for both x and y radius |
| +0x8C | `BYTE` | m_isRect | 1 when the radius is 0 (square corners) |
| +0x90 | `DWORD` | m_segIdx | current segment index: 0..3 (square) or 0..7 (rounded) |

## Vtable
`CRectangleFigure::vftable` @ `0x7FF4E1799A0`. Several slots are COMDAT-folded and point at bodies that belong to other
classes (`ShouldComputeClipPlanes`, `CHwConstantAlphaScalableColorSource::IsAlphaScalable`, `UpdatePresentProperties`);
they are not methods of this class.

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting dtor |
| 1, 2 | +0x08, +0x10 | folded (`ShouldComputeClipPlanes`) |
| 3 | +0x18 | `GetCountsEstimate(uint &segments, uint &points)` |
| 4 | +0x20 | folded (`IsAlphaScalable`) |
| 5 | +0x28 | `IsAtASmoothJoin()` |
| 6, 7 | +0x30, +0x38 | folded (`ShouldComputeClipPlanes`) |
| 8 | +0x40 | folded (`IsAlphaScalable`) |
| 9, 10 | +0x48, +0x50 | `IsAxisAlignedRectangle()` |
| 11, 12 | +0x58, +0x60 | `GetAsWellOrderedRectangle(MilRectF &)` |
| 13 | +0x68 | `GetParallelogramVertices(MilPoint2F *, const CMILMatrix *)` (folded from CParallelogramFigure) |
| 14 | +0x70 | `GetRectangleCorners(MilPoint2F *)` |
| 15 | +0x78 | `SetToFirstSegment()` |
| 16 | +0x80 | `GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)` |
| 17 | +0x88 | `SetToNextSegment()` |
| 18 | +0x90 | `GetCurrentSegmentStart()` |
| 19, 20 | +0x98, +0xA0 | folded (`UpdatePresentProperties`, a `ret`) |
| 21 | +0xA8 | folded (`ShouldComputeClipPlanes`) |
| 22, 23 | +0xB0, +0xB8 | `CParallelogramFigure::GetEndPoint()` (folded; returns `&points[0]`) |
| 24 | +0xC0 | `SetToLastSegment()` |
| 25 | +0xC8 | `SetToPreviousSegment()` |

## Methods
- `0x7FF4E0D691C Set(const MilRectF &r, float radius)` returns 0: `m_radius = fabs(radius)`; `m_isRect = (m_radius == 0)`;
  if `m_isRect`: `InitBufferWithRectanglePoints(points, r)` (corners (L,T), (R,T), (R,B), (L,B)); else
  `InitBufferWithRoundedRectanglePoints(points, r, m_radius, m_radius)` (CFigureData.md).
- `0x7FF4E0D6A10 GetBounds(MilRectF &r)`: square: `r = {p0.x, p0.y, p2.x, p2.y}`; rounded: `r = {p0.x, p3.y, p7.x, p11.y}`
  (the extreme points of the rounded layout: left edge at p0, top at p3, right at p7, bottom at p11).
- `0x7FF4E0D6A6C IsAxisAlignedRectangle()`: returns `m_isRect`.
- `0x7FF4E149F68 GetCountsEstimate(uint &segments, uint &points)`: square: 4 segments, 5 points; rounded: 8 segments, 17 points.
- `0x7FF4E149FB0 IsAtASmoothJoin()`: `!m_isRect && (m_segIdx & 1) == 0` (the join before a corner arc is smooth).
- `0x7FF4E149FE0 GetAsWellOrderedRectangle(MilRectF &r)`: `GetBounds(r)` (thunk).
- `0x7FF4E149FF0 SetToFirstSegment()`: `m_segIdx = 0`; returns 1.
- `0x7FF4E14A000 SetToLastSegment()`: `m_segIdx = m_isRect ? 3 : 7`; returns 1.
- `0x7FF4E16C4C0 SetToNextSegment()`: the last index is 3 (square) or 7 (rounded). If `m_segIdx` is the last, return 0;
  else `m_segIdx++` and return 1.
- `0x7FF4E16C594 SetToPreviousSegment()`: if `m_segIdx != 0`: decrement and return 1; else return 0.
- `0x7FF4E16C4F0 GetCurrentSegmentStart()` returns the segment's start point:
  square: `&points[m_segIdx]`; rounded: `&points[4c + 3*(s&1)]` with `c = s >> 1` (curve starts at `points[4c]`, line starts at `points[4c+3]`).
- `0x7FF4E16C528 GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)` returns 0 (no stop support):
  - square: `kind = 1`; `pt = &points[s+1]` for `s < 3`, else `&points[0]` (the closing point).
  - rounded: `kind = (s & 1) == 0 ? 2 : 1`. For `s < 7`: `pt = &points[4c + 1 + 3*(s&1)]`, so a curve (even s) returns
    `&points[4c+1]` (the consumer reads its two control points and the end point, `points[4c+1..4c+3]`), and a line (odd s)
    returns `&points[4c+4]` (the next corner's first point, which is the line's end). For `s >= 7`: `pt = &points[0]`.
- `0x7FF4E16C5CC GetRectangleCorners(MilPoint2F *out)`: `out[0] = points[0]`, `out[1] = points[2]` (diagonal corners).

## Constants
| Value | Meaning |
|-------|---------|
| radius 0 | square corners |
| 17 points / 8 segments | rounded layout |
| 5 points / 4 segments | square layout |
| segment kinds 1 (line), 2 (cubic) | same numbering as CFigureData's type byte `& 3` |

## Relationships
- Uses `CFigureData::InitBufferWithRectanglePoints` and `CFigureData::InitBufferWithRoundedRectanglePoints`.
- Same iterator contract as CFigureData (CFigureData.md) and PathFigureData (PathFigureData.md).
- Consumers: shape code for rectangle geometry, tessellation through the IFigureData cursor.

## Open questions
1. The folded slots (1, 2, 4, 6, 7, 8, 19..21) need no implementation; confirm no caller uses the interface slots
   that map to `HasGaps`, `IsAtAGap`, `IsFillable` on a CRectangleFigure (none of those names appear in its vtable).
2. Confirm the rounded `GetCurrentSegment` pointer arithmetic in the asm (`export/disasm/CRectangleFigure.asm`,
   function `0x7FF4E16C528`); the pseudocode is compressed.

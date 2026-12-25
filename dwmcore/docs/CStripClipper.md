# CStripClipper

**Base:** none declared; implements `IPopulationSink` (the sink interface of CShapeBase::Populate and CScanner, CScanner.md) and
forwards to a downstream `IPopulationSink` at +0x40 · **Size:** at least 0x48 bytes (the downstream sink is at +0x40, the
clip bounds at +0x60..+0x6F and +0x80..+0x97, see below).
**Source:** `export/classes/CStripClipper.c` (10 functions); `CAxisAlignedStripClipper.c` (1 function, CAxisAlignedStripClipper.md).

## Purpose
A **clipper to a strip**: a band between two parallel lines (in the scanner's direction) that sits between a population source
and the scanner. Figure segments are passed through; points outside the band are removed, and each segment that crosses a
band boundary gets an intersection point inserted at the boundary. The result is a polyline lying inside the strip, which the
downstream scanner (CScanner / CTessellator) then processes. Used to split very tall figures into strips so that the scanner's
coordinates stay in its exact range.

## Field layout (offsets from the object start)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `IPopulationSink` interface (the methods below) |
| +0x08 | | (CFlatteningSink-like base, not used here) | |
| +0x10 | BYTE | m_havePoint | a point has been received in this figure (`AddPoint` sets it) |
| +0x18 | GpPointR | m_start | first point of the current figure (x at +0x18, y at +0x20) |
| +0x28 | GpPointR | m_prev | previous point (x at +0x28, y at +0x30) |
| +0x38 | DWORD | m_prevRegion | PointRegion of m_prev (0 below, 1 inside, 2 above) |
| +0x40 | IPopulationSink* | m_downstream | the next sink in the chain |
| +0x50 | double[2] | m_proj | the projection coefficients `(a, b)` of the region test: `v = b * y + a * x`, stored at +0x50 (a) and +0x58 (b) |
| +0x60 | double | m_lower | lower bound of the strip in the projected coordinate (decompiled `a1[12]`) |
| +0x68 | double | m_upper | upper bound (decompiled `a1[13]`) |

(Coefficient and bound slot names follow the decompiled `a1[10..13]` indices converted to bytes; see open questions.)

## Methods
- `GetPointRegion(const GpPointR &p)` returns PointRegion (0x7FF4E16D990): `v = m_proj_b * p.y + m_proj_a * p.x`;
  `return v < m_lower ? 0 : (v > m_upper ? 2 : 1)`. Regions: 0 = before the strip, 1 = inside, 2 = after the strip.
- `StartFigure(const GpPointR &p)` (0x7FF4E16D7CC) returns HRESULT: `m_havePoint = 0`; `r = GetPointRegion(p)`; if `r == 1`:
  `AddPoint(p)` (error 0x31 = 49 on failure). Then `m_start = m_prev = p; m_prevRegion = r`.
- `AddLine(const GpPointR &p)` (0x7FF4E16D84C) returns HRESULT: `r = GetPointRegion(p)`;
  `AddIntersectionPointsOnSegment(m_prev, m_prevRegion, p, r, emitFlag=1)` (inserts the boundary crossings between the previous
  point and p, and p itself when it is inside; error 0x52 = 82 on failure); then `m_prev = p; m_prevRegion = r`.
- `EndFigure(bool closed)` (0x7FF4E16D8D8) returns HRESULT: if `m_havePoint`: `r = GetPointRegion(m_start)`; close the figure toward the
  start with `AddIntersectionPointsOnSegment(m_prev, m_prevRegion, m_start, r, 0)` (error 119 = 0x77); then `downstream.EndFigure(closed)`
  (IPopulationSink slot 5, error 122).
- `SetCurrentVertexSmooth(bool smooth)` (0x7FF4E16CC20): forwards to downstream slot 3 when the current point is inside the strip
  (`GetPointRegion(current) == 1`).
- `SetStrokeState(bool stroke)` (0x7FF4E16CC50): forwards to downstream slot 4 (unconditionally).
- `SetFillMode(MilFillMode)` (0x7FF4E16CC64) returns HRESULT: forwards to downstream slot 6.
- `AcceptPoint(const GpPointR &p, double tol, bool &accepted)` (0x7FF4E16D95C): `accepted = 0`, then the downstream's slot 2
  (`AddLine`) with p; error 0x97 (151) on failure. (Flattening entry point of the sink.)
- `AddPoint(const GpPointR &p)` (0x7FF4E16D9E0) returns HRESULT: if a point was already added in this figure, the downstream
  receives `AddLine(p)` (slot 2, error 257); otherwise `m_havePoint = 1` and the downstream receives `StartFigure(p)` (slot 1,
  error 262).
- `AddIntersectionPointsOnSegment(const GpPointR &a, int ra, const GpPointR &b, int rb, bool emitEnd)` (0x7FF4E16DA34) returns HRESULT:
  the segment from a (region ra) to b (region rb) is cut at the strip boundaries; the crossing points are computed by
  `CAxisAlignedStripClipper::GetIntersectionWithBound`-like code (`this` vtable slot 7, the boundary intersection) and sent with
  `AddPoint`. The cases:
  - both inside (1,1): emit b only if `emitEnd` (errors 301);
  - ra = 1, rb ≠ 1: emit the crossing with the boundary of rb (errors 306);
  - ra ≠ 1, rb = 1: emit the crossing with the boundary of ra, then b when `emitEnd` (errors 313 ff);
  - ra and rb both outside on the same side: nothing;
  - ra and rb on opposite sides (0 and 2): emit the crossings with both boundaries (in the order of travel) and b when inside.

## Constants
| Value | Meaning |
|-------|---------|
| 0, 1, 2 | PointRegion: below, inside, above the strip |
| error lines 49, 82, 119, 122, 151, 257, 262, 301, 306, 313 | original source lines |

## Relationships
- Sink chain: `CShapeBase::Populate` / `CFigureBase::Populate` (CFigureBase.md) → CStripClipper → CScanner (CScanner.md).
- `CAxisAlignedStripClipper` (CAxisAlignedStripClipper.md) is the axis-aligned specialisation whose boundary intersection is simpler.
- `GpPointR` (GpPointR.md).

## Open questions
1. The field offsets of the projection and bounds (decompiled `a1[10..13]`, i.e. bytes +0x50..+0x68) were derived from the
   expressions only; confirm the layout with the constructor's callers (the strip setup in the scanner or stroke code).
2. The virtual slot used for the boundary crossing in `AddIntersectionPointsOnSegment` (`*(a1 + 56)` in the decompile → vtable
   slot 7 of the clipper, `+0x38`): identify the function (the axis-aligned one is `CAxisAlignedStripClipper::GetIntersectionWithBound`).
3. IPopulationSink slot names confirmed by this class: slot 1 StartFigure, 2 AddLine, 3 SetCurrentVertexSmooth, 4 SetStrokeState,
   5 EndFigure(bool), 6 SetFillMode. (CFigureBase.md, open question 1 is resolved.)

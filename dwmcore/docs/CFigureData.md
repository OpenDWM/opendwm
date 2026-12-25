# CFigureData

**Base:** none (root object). **Implements:** `IFigureData` (primary vtable at +0x00, 13 slots + destructor) and
`IFigureBuilder` (secondary vtable at +0x08, 5 slots). The two interfaces share one object: the `IFigureBuilder`
subobject is at `CFigureData+8`, so its methods recover the object with `this - 8`.
**Size:** 0xD0 bytes (last field at +0xCC) · **Allocation:** not visible in this group (the owning figure/shape allocates it; see CShape.md / PathFigureData.md)
**Source:** `export/classes/CFigureData.c` (37 functions). Scalar deleting dtor at `0x7FF4E0D33C8`, ctor at `0x7FF4E0BAA60`.

## Purpose
A **figure** is one subpath: a list of points plus one type byte per segment. It is the in-memory form of a
MIL geometry path figure (`MilCoreSeg` flags, `TMILFlagsEnum<MilCoreSeg::FlagsEnum>`). Figures are built through the
`IFigureBuilder` interface (`StartAt`, `LineTo`, `SetStrokeState`, `Close`, `SetFillable`) or copied from another
`IFigureData` with an optional transform (`SetFrom`). Consumers (the tessellator/scanner path via `CShape`/`CFigureTask`,
and the stroke code) iterate segments with `SetToFirstSegment` / `GetCurrentSegment` / `SetToNextSegment`.

Rectangles and rounded rectangles have dedicated builders (`InitAsRectangle`, `InitBufferWith*Points`). A figure
knows whether it is a rectangle, axis-aligned rectangle or parallelogram from its flags and point count (see
`IsAxisAlignedRectangle`, `IsAParallelogram`), so later stages can use fast paths.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (IFigureData) | `CFigureData::vftable{for IFigureData}` @ `0x7FF4E17AFE0` |
| +0x08 | `void*` | vptr (IFigureBuilder) | `CFigureData::vftable{for IFigureBuilder}` @ `0x7FF4E17B0E0` (the `IFigureBuilder` subobject) |
| +0x10 | `DynArrayImpl` (points) | m_points | 0x20-byte dyn array of `MilPoint2F` (8-byte elements). Layout per DynArrayImpl.md: data ptr +0x10, inline ptr +0x18, inline capacity +0x20 (DWORD), capacity +0x24 (DWORD), count +0x28 (DWORD). Inline storage: 13 elements at +0x30..+0x97. |
| +0x98 | `DynArrayImpl` (segment types) | m_segTypes | 0x20-byte dyn array of `BYTE` (1-byte elements). data +0x98, inline ptr +0xA0, inline capacity +0xA8, capacity +0xAC, count +0xB0. Inline storage: 4 bytes at +0xB8..+0xBB. |
| +0xC0 | `WORD` | m_flags | see the flag table below |
| +0xC4 | `DWORD` | m_curSeg | index into `m_segTypes` of the current segment (`SetToFirstSegment` = 0) |
| +0xC8 | `DWORD` | m_curPoint | index into `m_points` of the current segment's first control/end point (`SetToFirstSegment` = 1, i.e. the first segment starts after point 0) |
| +0xCC | `DWORD` | m_stopSeg | segment index set by `SetStop`; -1 = not set (ctor and `ResetStop`) |

Constructor (0x7FF4E0BAA60): sets both vptrs; `m_points` = empty with inline capacity 13; `m_segTypes` = empty with
inline capacity 4; `m_stopSeg = -1`; `m_flags = 0`; `m_curSeg = 0`; `m_curPoint = 0`.

### Flag word (`m_flags`, WORD at +0xC0)
| Mask | Bit | Meaning | Set by / read by |
|------|-----|---------|------------------|
| 0x0001 | 0 | closed | `Close`, `SetFrom` (when the source reports closed) / `IsClosed` |
| 0x0008 | 3 | has curves | `SetFrom` (curve segment), `SetFrom` loop / `HasCurve` |
| 0x0010 | 4 | parallelogram | `SetFrom` (source `IsAParallelogram`) / `IsAParallelogram` |
| 0x0100 | 8 | not fillable | `SetFillable(0)`, `SetFrom` (source not fillable) / `IsFillable` = `!(flags & 0x100)` |
| 0x0200 | 9 | stroking disabled | `SetStrokeState(0)` / `AddAndSetTypes` (marks new segments as gaps) |
| 0x0400 | 10 | has gaps | `AddAndSetTypes` (segment added while 0x200 set), `SetFrom` (gap segment) / `HasGaps` |

### Segment type byte (one per segment in `m_segTypes`)
| Bits | Meaning |
|------|---------|
| 0..1 (mask 0x3) | segment kind: `1` = line (1 point), any other value (0, 2, 3) = cubic Bezier (3 points: two controls and the end point) |
| 2 (0x4) | gap: the segment is not stroked (the pen was up) |
| 3 (0x8) | smooth join: the join at this segment's start is smooth |

Point counts: a figure starts with one point (`StartAt`), then each segment adds 1 point (line) or 3 points (curve), so
`points = 1 + sum(1 or 3)`. For a closed figure built with `Close`, the closing segment is an extra line segment
back to point 0 if the last point differs from the first.

## Vtable
`IFigureData` (`0x7FF4E17AFE0`), slot = offset/8:

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting destructor `0x7FF4E0D33C8` |
| 1 | +0x08 | `IsEmpty()` (`m_points.count == 0`) |
| 2 | +0x10 | `HasNoSegments()` (`m_segTypes.count == 0`) |
| 3 | +0x18 | `GetCountsEstimate(uint &segments, uint &points)` |
| 4 | +0x20 | `IsClosed()` |
| 5 | +0x28 | `IsAtASmoothJoin()` (current segment's bit 3) |
| 6 | +0x30 | `HasGaps()` |
| 7 | +0x38 | `IsAtAGap()` (current segment's bit 2) |
| 8 | +0x40 | `IsFillable()` |
| 9 | +0x48 | `IsAParallelogram()` |
| 10 | +0x50 | `IsAxisAlignedRectangle()` |
| 11 | +0x58 | `GetAsRectangle(MilRectF&)` (raw corners 0 and 2) |
| 12 | +0x60 | `GetAsWellOrderedRectangle(MilRectF&)` |
| 13 | +0x68 | `GetParallelogramVertices(MilPoint2F*, const CMILMatrix*)` |
| 14 | +0x70 | `GetRectangleCorners(MilPoint2F*)` (copies point 0 and point 2) |
| 15 | +0x78 | `SetToFirstSegment()` |
| 16 | +0x80 | `GetCurrentSegment(uchar &kind, const MilPoint2F *&pts)` |
| 17 | +0x88 | `SetToNextSegment()` |
| 18 | +0x90 | `GetCurrentSegmentStart()` |
| 19 | +0x98 | `SetStop()` |
| 20 | +0xA0 | `ResetStop()` |
| 21 | +0xA8 | `IsStopSet()` |
| 22 | +0xB0 | (folded COMDAT: pseudocode shows `CD3DResource::Manager`, not a CFigureData method; treat as unused) |
| 23 | +0xB8 | `GetEndPoint()` (`points[count - 1]`) |
| 24 | +0xC0 | `SetToLastSegment()` (returns false; stub) |
| 25 | +0xC8 | `SetToLastSegment()` (same stub) |
| 26 | +0xD0 | `HasCurve()` |

`IFigureBuilder` (`0x7FF4E17B0E0`, secondary, `this` = `CFigureData+8`):

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | `StartAt(float x, float y)` (see Methods: the pseudocode is a tail-jump stub, open question 1) |
| 1 | +0x08 | `LineTo(float x, float y, bool smooth)` |
| 2 | +0x10 | `SetStrokeState(int stroke)` |
| 3 | +0x18 | `Close()` |
| 4 | +0x20 | `SetFillable(int fillable)` |

## Methods
Addresses are the IDA addresses; `this` is the `CFigureData*` unless noted.

- `0x7FF4E0BAA60 CFigureData()`: see the constructor above.
- `0x7FF4E0C7880 static InitBufferWithRectanglePoints(MilPoint2F *out, const MilRectF &r)`: writes the 4 corners of
  `r = {left, top, right, bottom}` in order: `(left,top), (right,top), (right,bottom), (left,bottom)` (8 floats).
  `InitAsRectangle` appends a copy of point 0 (5 points).
- `0x7FF4E0CCB44 IsFillable()`: `!(flags & 0x100)`.
- `0x7FF4E0CCB58 SetFillable(int f)`: `f ? flags &= ~0x100 : flags |= 0x100`.
- `0x7FF4E0CCB80 AddAndSetTypes(int count, BYTE kindFlags, bool smooth)` returns HRESULT: appends `count` type bytes,
  each set to `kind = kindFlags & 3 (+ bit 2 if the flags word has 0x200, which also sets 0x400) | (smooth ? 8 : 0)`.
  Note: `kindFlags` is passed as the full MilCoreSeg flags word and `bit 2` is OR-ed in when stroking is disabled.
  Error 0xE0 (`DynArrayImpl::AddMultiple` failure).
- `0x7FF4E0CCD90 InitAsRectangle(const TMilRect<float> &r)`: `InitBufferWithRectanglePoints` into a 5-point temp,
  `points[4] = points[0]`, `AddSegments(this, 5, 4, pts, flags=1)`, then flags `|= 0x11` (closed + parallelogram).
  On failure: flags = 0, `m_points.count = 0`, `m_segTypes.count = 0`. Error 0x383.
- `0x7FF4E0CCE10 AddSegments(int nPoints, int nSegments, const MilPoint2F *pts, BYTE flags, bool smooth)` returns HRESULT.
  LTCG-specialized in this binary: every caller passes `nPoints = 5`, `nSegments = 4`, so the body is fixed:
  append 5 points (fast path copies 5 points when there is capacity; otherwise `DynArrayImpl::AddMultipleAndSet(points, 8, 5, pts)`,
  error 0xBB / 0xB0), then `AddAndSetTypes(4, flags, smooth)`. Error line 0x2A3 on the final failure.
- `0x7FF4E0CCF28 IsEmpty()`, `0x7FF4E0CCF40 IsClosed()` (flag 0x1), `0x7FF4E0CCF54 IsAtASmoothJoin()` (bit 3 of
  `segTypes[m_curSeg]`), `0x7FF4E0CCF74 IsAtAGap()` (bit 2).
- `0x7FF4E0CD000 SetToFirstSegment()`: if `points.count != 0` then `m_curSeg = 0; m_curPoint = 1`; returns
  `points.count != 0`.
- `0x7FF4E0CD030 GetCurrentSegment(uchar &kind, const MilPoint2F *&pts)`: `kind = segTypes[m_curSeg] & 3`;
  `pts = &points[m_curPoint]`; returns `(unsigned)m_curSeg >= (unsigned)m_stopSeg` (with the default stop -1 this is false).
- `0x7FF4E0CD080 IsAxisAlignedRectangle()`: true iff `IsClosed()` and `points.count == 5` and `segTypes.count == 4`,
  and the 5 points form an axis-aligned rectangle: either `p0.y == p1.y && p0.x == p3.x && p1.x == p2.x && p2.y... ` (the
  two alternating patterns checked in the code on the float coordinates: `(p1.y == p0.y... )`). Practically: opposite
  corners share x or y.
- `0x7FF4E0CD120 GetRectangleCorners(MilPoint2F *out)`: copies point 0 and point 2 (16 bytes).
- `0x7FF4E0CD270 SetToNextSegment()`: `if (m_curSeg < segTypes.count - 1)`:
  if the current segment kind is 1 (line) `m_curPoint += 1`, else `m_curPoint += 3`; `m_curSeg += 1`.
  Returns `(old m_curSeg < count - 1)`.
- `0x7FF4E0CD56C IsAParallelogram()`: flag 0x10.
- `0x7FF4E0CE140 SetFrom(const IFigureData &src, const CBaseMatrix *m)` returns HRESULT (the copy routine):
  ```c
  if (src.IsParallelogram()) flags |= 0x10;
  if (!src.IsFillable())     flags |= 0x100;
  points.count = 0; segTypes.count = 0;                    // reset
  if (!src.IsEmpty()) {
      p = src.GetPointsStart();                            // vt+0xB0 slot (decompiler name is wrong)
      append p (transformed by m if m != NULL, one point)  // error 0x205 / 0xB0 / 0xBB
      if (src.SetToFirstSegment()) {                        // slot 15
          do {
              src.GetCurrentSegment(&kind, &pts);           // slot 16
              if (kind == 1) { append 1 point (transformed) } 
              else          { append 3 points; flags |= 8 }
              if (src.IsAtASmoothJoin()) kind |= 8;         // slot 5
              if (src.IsAtAGap())        { kind |= 4; flags |= 0x400; }   // slot 7
              append type byte kind                           // DynArrayImpl AddMultiple, error 0xE0
          } while (src.SetToNextSegment());                  // slot 17
          if (src.IsClosed()) flags |= 1;                    // slot 4
      }
  }
  return hr;
  ```
  Error lines: 0xBB, 0xB0 (overflow), 0x205, 0x209, 0x21E..0x22C (point appends in the loop: 0x222/0x226/0x23A, in the
  code: 538, 542, 552, 556), 574 (type byte), 0xE0.
- `0x7FF4E0CE320 GetAsWellOrderedRectangle(MilRectF &r)`: `r.left = min(p0.x, p2.x)`, `r.right = max(p0.x, p2.x)`,
  `r.top = min(p0.y, p2.y)`, `r.bottom = max(p0.y, p2.y)`.
- `0x7FF4E0D135C HasNoSegments()`, `0x7FF4E0D1370 GetEndPoint()`.
- `0x7FF4E0D2100 StartAt(float x, float y)` (IFigureBuilder slot 0): the pseudocode and the asm are a tail jump:
  `lea rcx, [rcx-8]; jmp CWindowManager::AddEntry`. This is the signature of a folded COMDAT body; the real behaviour
  is not visible here (open question 1).
- `0x7FF4E0D2120 LineTo(float x, float y, bool smooth)` (IFigureBuilder slot 1) returns HRESULT:
  ```c
  if (IsEmpty() || IsClosed()) { DoStackCapture(0x8000FFFF, 0x56); return 0x8000FFFF; }  // E_UNEXPECTED, line 0x56
  append (x,y) to m_points                               // error 0x5A (90) on failure
  AddAndSetTypes(1, 1 /* line */, smooth)               // error 0x5B (91)
  ```
  The first precondition (`!IsEmpty`) means the figure must already have its start point. The error is
  E_UNEXPECTED (`0x8000FFFF`; the pseudocode shows `DoStackCapture(-2147418113, 0x56)` and returns `2147549183`, the
  same value).
- `0x7FF4E0D21F0 Close()` (IFigureBuilder slot 3) returns HRESULT: `if (points.count > 1 && !IsClosed())`: if
  `points[0] != points[count-1]` (as float pairs) call `LineTo(points[0], smooth = false)` (IFigureBuilder slot 1,
  error 0x79); then `flags |= 1`.
- `0x7FF4E115850 HasGaps()`: flag 0x400.
- `0x7FF4E11CFA0 GetParallelogramVertices(MilPoint2F *out, const CMILMatrix *m)`: 4 points: `out[i] = m ? m.Transform(points[i]) : points[i]`
  for i in 0..3 (`CBaseMatrix::Transform`, count 1).
- `0x7FF4E149D54 GetCountsEstimate(uint &segments, uint &points)`: `segments = segTypes.count; points = points.count`.
- `0x7FF4E149D70 GetCurrentSegmentStart()`: `&points[m_curPoint - 1]`.
- `0x7FF4E149D88 SetStop()`: `m_stopSeg = m_curSeg`. `0x7FF4E149D9C ResetStop()`: `m_stopSeg = -1`.
  `0x7FF4E149DAC IsStopSet()`: `m_stopSeg != -1`.
- `0x7FF4E149DC0 HasCurve()`: flag 0x8.
- `0x7FF4E149DD4 SetStrokeState(int stroke)` (IFigureBuilder slot 2): `stroke ? flags &= ~0x200 : flags |= 0x200`.
- `0x7FF4E16D100 SetToLastSegment()`: returns false (stub). Two vtable slots point at it.
- `0x7FF4E16D110 GetAsRectangle(MilRectF &r)`: `r = {points[0].x, points[0].y, points[2].x, points[2].y}` (raw, no sort).
- `0x7FF4E16D140 Transform(const CBaseMatrix &m)`: `CBaseMatrix::Transform(m, points, points, count)` (in place).
- `0x7FF4E16D180 static InitBufferWithRoundedRectanglePoints(MilPoint2F *out, const MilRectF &r, float rx, float ry)`:
  clamps both radii with `ClampRoundedRectangleRadius(size, &radius)` (free function in `_global.c`), then writes 16
  points (32 floats). Let `k = 0.4477152501692065` (= `1 - 0.5522847498`, the cubic circle-arc handle factor), `L, T, R, B`
  the rect, `rx, ry` the clamped radii:
  ```
  p0  = (L,      T+ry)            start of top-left corner
  p1  = (L,      T+ry*k)          control
  p2  = (L+rx*k, T)               control
  p3  = (L+rx,   T)               end of top-left arc, start of top edge
  p4  = (R-rx,   T)               end of top edge
  p5  = (R-rx*k, T)               control
  p6  = (R,      T+ry*k)          control
  p7  = (R,      T+ry)            end of top-right arc
  p8  = (R,      B-ry)            end of right edge
  p9  = (R,      B-ry*k)          control
  p10 = (R-rx*k, B)               control
  p11 = (R-rx,   B)               end of bottom-right arc
  p12 = (L+rx,   B)               end of bottom edge
  p13 = (L+rx*k, B)               control
  p14 = (L,      B-ry*k)          control
  p15 = (L,      B-ry)            end of bottom-left arc
  ```
  The closed path is `p0 -> (p1,p2,p3) -> line p4 -> (p5,p6,p7) -> line p8 -> (p9,p10,p11) -> line p12 -> (p13,p14,p15) -> line p0`.
  Segment types for this path: 4 lines, 4 curves in the order above (curve, line, curve, line, ...).
  (The pseudocode writes the x-components with a Hex-Rays-lost register; the values above are derived from the
  store offsets and the symmetric expressions and should be checked in the asm, see open question 3.)

## Constants
| Value | Meaning |
|-------|---------|
| 0.4477152501692065 (double) | `1 - kappa`, kappa = 0.5522847498 (circle quarter-arc handle factor) |
| 0x8000FFFF (E_UNEXPECTED, 2147549183) | "invalid figure state" for `LineTo` (figure empty or already closed); same value as `CChainPool::SetNext` in CScanner.md |
| `-2147024362` (0x80070216) | DynArray count overflow (HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)) |
| `-1` in m_stopSeg | no stop set |
| flags | see the flag tables |

## Relationships
- Uses `DynArrayImpl<0>` (points, types) and `CBaseMatrix::Transform` (points), `CMILMatrix` (parallelogram vertices),
  `ClampRoundedRectangleRadius` (`_global.c`).
- Is filled by `IFigureBuilder` callers (path geometry: `PathFigureData`, `PathGeometryData`, `CRectangleFigure`,
  `CParallelogramFigure`) and read by the shape and tessellation code (`CShape`, `CShapeBase`, `CFigureTask`, `COutline`).
- `CWindowManager::AddEntry` appears only through the folded `StartAt` stub (see open questions).

## Open questions
1. Resolved: `0x7FF4E0D2100` is the `IFigureBuilder` adjustor (`this - 8`) into `0x7FF4E0C7B90`, a body folded with
   `CWindowManager::AddEntry`; both append one 8-byte element to a DynArray at +0x10. So `StartAt` appends the start point.
2. Slot +0xB0 is `GetStartPoint`, +0xB8 `GetEndPoint` (`src/IFigureData.h`).
3. Resolved: the rounded-rectangle builder is transcribed from the asm (k = 0.4477152501692065).
4. Resolved: `IsAxisAlignedRectangle` is transcribed from the asm; `Diff_CShape_Build` compares it.
5. `GetCurrentSegment`'s return is "stop reached" (unsigned compare of +0xC4 with +0xCC).


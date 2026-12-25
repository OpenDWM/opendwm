# PathFigureData

**Base:** none; implements `IFigureData` (vtable at +0x00, 27 slots, see Vtable) · **Size:** at least 0xB8 bytes
(last field +0xB4). Embedded inside `PathGeometryData` at +0x38 (see PathGeometryData.md), and also created
standalone by `PathGeometryData::IsEmpty` and `GetFigure`.
**Source:** `export/classes/PathFigureData.c` (24 functions). Constructors `0x7FF4E0C80A8` (with figure), `0x7FF4E0E0F80` (empty).

## Purpose
A read-only **view** of one figure inside a **MIL path geometry** (the wire format WPF's `MilPathGeometry` serialization,
as sent by udwm opcode 138 and used by the dwmcore path code). It does not copy data: it keeps a pointer to the
`MilPathFigure` in the command buffer, a cursor (current segment, current point), and an optional transform. It
implements the same `IFigureData` iteration API as `CFigureData` (see CFigureData.md), so the tessellator and the
shape code can use either source. Lifetime: owned by `PathGeometryData` (embedded), or on the stack in the
callers that query one figure.

## Wire format read by this class (MilPathFigure and MilSegment)
These offsets are the decompiled reads (`*(DWORD*)(fig + n)`). All are little-endian, as in the command buffer.

MilPathFigure:
| Offset | Type | Meaning |
|--------|------|---------|
| +0x00 | DWORD | (not read here) |
| +0x04 | DWORD | figure flags: bit 0 (0x1) has gaps, bit 2 (0x4) closed (`IsClosed`) |
| +0x08 | DWORD | number of segments (`HasNoSegments` when 0) |
| +0x0C | DWORD | total byte size of this figure (the next figure starts at `fig + size`) |
| +0x10 | `MilPoint2D` (2 doubles) | start point (`GetStartPoint` converts to float) |
| +0x20 | DWORD | byte offset of the last segment from the figure start (used by `GetEndPoint`) |
| +0x28 | `MilSegment[]` | first segment (`fig + 40`) |

MilSegment (variable length):
| Offset | Type | Meaning |
|--------|------|---------|
| +0x00 | DWORD | type: `1` = single-point line (16 + 16 bytes: header then one point at +0x10), `5` = poly of `n` points |
| +0x04 | DWORD | segment flags: bit 2 (0x4) gap (`IsAtAGap`), bit 3 (0x8) smooth join (`IsAtASmoothJoin`) |
| +0x08 | DWORD | segment byte size (type 1: 32; type 5: `16 + 16 * n`); used to step back in `GetCurrentSegmentStartD` |
| +0x0C | DWORD | for type 5: point count `n` |
| +0x10 | `MilPoint2D[]` | the points (16 bytes each, doubles). Type 1: one point; type 5: `n` points |

Size of a segment: type 1 = 32 bytes; type 5 = `16 + 16 * n`. Other type values are not used by this path (the code
treats only 1 and 5 specially, see `GetCurrentSegment`).

**Key property:** the iterator presents each MIL point as one "segment of kind 1" (a line to that point). A poly
segment of `n` points is therefore iterated as `n` line segments. There are no Bezier segments in this view.

## Field layout (PathFigureData, offsets from the start of the PathFigureData object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `PathFigureData::vftable` @ `0x7FF4E179770` |
| +0x08 | `MilPathFigure*` | m_fig | the figure in the command buffer (or inside a `PathGeometryData`) |
| +0x10 | `DWORD` | m_figSize | the figure's byte size (`*(fig+12)` at construction; used by `PathGeometryData` to step to the next figure) |
| +0x18 | `CMILMatrix*` | m_matrix | transform to apply to every returned point; NULL when identity or absent (`SetFigureData` drops identity) |
| +0x20 | `QWORD` | m_flags | (ctor `&= 0`; not otherwise read here: assumed unused, guess) |
| +0x28 | `MilSegment*` | m_seg | cursor: current segment pointer (`SetToFirstSegment` = `fig + 40`) |
| +0x30 | `DWORD` | m_pointIdx | index of the current point inside a type-5 segment (0 at a segment start) |
| +0x34 | `DWORD` | m_segIdx | index of the current segment in the figure (`-1` = before the first segment, set by `SetFigureData`) |
| +0x38 | `DWORD` | m_stopSegIdx | segment index stored by `SetStop` (`-1` = not set) |
| +0x3C | `DWORD` | m_stopPointIdx | point index stored by `SetStop` (`-1` = not set) |
| +0x40 | `MilPoint2F` | m_curPoint | output buffer for `GetCurrentSegment` (transformed copy of the current point) |
| +0x48 | (8 bytes) | (unused) | |
| +0x50 | (8 bytes) | (unused) | |
| +0xA0 | `MilPoint2F` | m_startPoint | output buffer of `GetStartPoint` / `GetCurrentSegmentStart` (transformed) |
| +0xA8 | `MilPoint2F` | m_endPoint | cached end point (`GetEndPoint`) |
| +0xB0 | `BYTE` | m_endPointValid | 1 once `GetEndPoint` has cached `m_endPoint`; 0 after `SetFigureData` |
| +0xB4 | `DWORD` | m_zero | set to 0 by `SetFigureData` (not read here) |

Note: the `+0x40` and `+0xA0` buffers are written by the getters and returned by pointer. Callers must copy them
before the next call.

## Vtable
`PathFigureData::vftable` @ `0x7FF4E179770` (IFigureData, slot = offset/8):

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting destructor (`0x7FF4E151D40`, a COMDAT fold with `CRectangleFigure`'s) |
| 1 | +0x08 | `CMilMatrixCameraDuce::ShouldComputeClipPlanes` (folded; not a PathFigureData method) |
| 2 | +0x10 | `HasNoSegments()` |
| 3 | +0x18 | `GetCountsEstimate(uint &segments, uint &points)` |
| 4 | +0x20 | `IsClosed()` |
| 5 | +0x28 | `IsAtASmoothJoin()` |
| 6 | +0x30 | `HasGaps()` |
| 7 | +0x38 | `IsAtAGap()` |
| 8 | +0x40 | `PathGeometryData::HasHollows()` (in this table; see open question 2) |
| 9 | +0x48 | `PathGeometryData::IsARegion()` (in this table; see open question 2) |
| 10 | +0x50 | `IsAxisAlignedRectangle()` |
| 11 | +0x58 | `GetAsRectangle(MilRectF &)` |
| 12 | +0x60 | `GetAsWellOrderedRectangle(MilRectF &)` |
| 13 | +0x68 | `GetParallelogramVertices(MilPoint2F *out, const CMILMatrix *m)` |
| 14 | +0x70 | folded COMDAT (`CHwHWNDRenderTarget::UpdatePresentProperties`, a `ret`); unused |
| 15 | +0x78 | `SetToFirstSegment()` |
| 16 | +0x80 | `GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)` |
| 17 | +0x88 | `SetToNextSegment()` |
| 18 | +0x90 | `GetCurrentSegmentStart()` |
| 19 | +0x98 | `SetStop()` |
| 20 | +0xA0 | `ResetStop()` |
| 21 | +0xA8 | `IsStopSet()` |
| 22 | +0xB0 | `GetStartPoint()` (also called by `GetCurrentSegment` and `GetEndPoint` for the closing point) |
| 23 | +0xB8 | `GetEndPoint()` |
| 24 | +0xC0 | `ShouldComputeClipPlanes` (folded, unused here) |
| 25 | +0xC8 | `ShouldComputeClipPlanes` (folded, unused here) |

## Methods
- `0x7FF4E0B5804 SetFigureData(MilPathFigure *fig, DWORD figSize, const CMILMatrix *m)`:
  ```c
  m_figSize = figSize;  m_fig = fig;
  m_matrix = (!m || !IsIdentity(m)) ? m : NULL;         // identity is dropped (see the code's condition)
  m_seg = fig + 40;                                      // first segment (cursor not yet at it)
  m_endPointValid = 0;  m_zero = 0;
  m_pointIdx = 0;  m_segIdx = -1;  m_stopSegIdx = -1;  m_stopPointIdx = -1;
  ```
- `0x7FF4E0C80A8 PathFigureData(fig, figSize, m)`: vptr; `SetFigureData`.
- `0x7FF4E0E0F80 PathFigureData()`: vptr; `SetFigureData(0, 0, 0)`; `m_flags &= 0` (the decompiled `v1` is 0 in the binary).
- `0x7FF4E0B7984 GetParallelogramVertices(MilPoint2F *out, const CMILMatrix *m)`: `out[0] = fig.start` (as float), then
  `out[1..3]` = the three points of the figure's single PolyLine segment (type 5 at `fig+40`, points at `fig+56`,
  `fig+72`, `fig+88`). This is the rectangle form udwm sends: start `(L,T)`, then `(R,T)`, `(R,B)`, `(L,B)`.
  Transform: if neither `m` nor `m_matrix` is set, the points are copied unchanged. If only one is set, that matrix
  is applied (`TransformPoint` per point). If both are set, a 64-byte copy of `m_matrix` is multiplied by `m`
  (`CBaseMatrix::Multiply`) and the product is applied.
- `0x7FF4E0B93CC IsAxisAlignedRectangle()`: if the vtable's `IsARegion`-slot (slot 9) is true: fetch the 4 corners
  (`GetParallelogramVertices(v, NULL)`) and return `RectF_RBFromParallelogramPointsF(v, NULL) == 1` (free function in
  `_global.c`, tests axis alignment). Else false.
- `0x7FF4E0C80EC IsClosed()`: `(fig.flags >> 2) & 1`.
- `0x7FF4E0D37F8 GetAsWellOrderedRectangle(MilRectF &r)`: corners via `GetParallelogramVertices(v, NULL)` then
  `RectF_RBFromParallelogramPointsF(v, &r)` (free function, fills `r` in ordered form).
- `0x7FF4E115C00 HasNoSegments()`: `fig.segCount == 0`.
- `0x7FF4E115C14 IsAtASmoothJoin()`: `(seg.flags >> 3) & 1` for the current segment `m_seg`.
- `0x7FF4E115C28 GetStartPoint()`: `m_startPoint = (float)fig.start` (x at +0x10, y at +0x18 as doubles → floats);
  if `m_matrix`, `TransformPoint(m_matrix, &m_startPoint)`. Returns `&m_startPoint`.
- `0x7FF4E115C80 SetToFirstSegment()`: `result = fig.segCount != 0`; if result: `m_segIdx = 0; m_pointIdx = 0; m_seg = fig + 40`.
  Returns `result`.
- `0x7FF4E115CAC GetSegmentLastPoint(const MilSegment *s)` (private): type 1: `s + 16`; type 5: `s + 16 + 16 * (count - 1)`
  (the last point, `count` at `s+12`); other types: NULL.
- `0x7FF4E115CF0 SetToNextSegment()`: the cursor step. Let `s = m_seg`.
  ```c
  if (s.type == 1) {                                     // single point: next segment is the following one
      last = segCount - 1; keep = m_segIdx < last;
      if (m_segIdx >= last) goto end_of_figure;
      m_seg = s + 32 bytes; m_pointIdx = 0; m_segIdx += 1; return keep;
  } else if (s.type != 5) return 0;
  n = s.count;
  if (m_pointIdx < n - 1) { m_pointIdx += 1; return 1; }   // next point inside the poly
  if (m_segIdx < segCount - 1) { m_seg = s + 16 + 16*n; m_pointIdx = 0; m_segIdx += 1; return 1; }
  end_of_figure:
  if (IsClosed() && m_segIdx < segCount) { lastPoint = GetSegmentLastPoint(m_seg);
      keep = (cached end point != lastPoint); m_segIdx += 1; return keep; }
  return 0;
  ```
  (The decompiled comparison `*(double*)(v8+16) != SegmentLastPoint->X` compares the figure's start point with the last
  point to decide whether the closing segment is needed.)
- `0x7FF4E115DC0 IsAtAGap()`: `m_segIdx < segCount && (s.flags & 4) != 0`.
- `0x7FF4E115DE4 GetCurrentSegment(uchar &kind, const MilPoint2F *&pt)` returns bool "stop reached":
  ```c
  if (m_segIdx >= segCount) {                            // past the end: the closing point
      kind = 1; m_curPoint = GetStartPoint() (via vt[22]); ... fall to the return below
  } else {
      kind = 1;
      if (s.type == 1)       pt = s.point0 (at +16);
      else if (s.type == 5)  pt = s.point[m_pointIdx] (at +16 + 16*m_pointIdx);
      else                   (no point written; m_curPoint keeps its old value)
      m_curPoint = transform(pt, m_matrix);
  }
  pt_out = &m_curPoint;
  return (m_segIdx == m_stopSegIdx && m_pointIdx == m_stopPointIdx);
  ```
  (The decompiled code uses `kind = 1` for every case; the bool is true when the cursor equals the stop position.)
- `0x7FF4E151D78 HasGaps()`: `fig.flags & 1`.
- `0x7FF4E151D8C GetAsRectangle(MilRectF &r)`: corners via `GetParallelogramVertices(v, NULL)`, then
  `r = {v[0].x, v[0].y, v[2].x, v[2].y}` (raw, not sorted).
- `0x7FF4E151DDC GetCountsEstimate(uint &segments, uint &points)`: walks the whole figure: `points` starts at 1 (the
  start point), `segments` starts at 0. For a type-1 segment: `segments += 1, points += 1`. For a type-5 segment:
  `segments += n, points += n`. If the figure is closed (`IsClosed` slot 4) and not already counted, one more
  segment and point. Overflow checks (`count + n < count`) return `0x80070216` with lines 486, 487, 496, 497, 515, 516.
- `0x7FF4E151F20 GetCurrentSegmentStart()`: `m_startPoint = transform(GetCurrentSegmentStartD())` (a pointer to the
  double point at the start of the current segment, see below), returns `&m_startPoint`.
- `0x7FF4E152018 GetCurrentSegmentStartD()` (private): if `m_segIdx == 0` returns `fig + 16` (the figure start point).
  Else: `s = m_seg`; if `m_segIdx < segCount` step back one segment (`s -= s.size`, the DWORD at `s+8`); return
  `GetSegmentLastPoint(s)`.
- `0x7FF4E151F7C GetEndPoint()`: if `IsClosed()` (slot 4): return `GetStartPoint()` (slot 22). Else if
  `m_endPointValid` return `&m_endPoint`. Else compute the last point of the last segment
  (`GetSegmentLastPoint(fig + DWORD(fig+32))`), store it (transformed) in `m_endPoint`, set `m_endPointValid = 1`.
- `0x7FF4E152104 IsStopSet()`: `m_stopSegIdx != -1 || m_stopPointIdx != -1`.
- `0x7FF4E152120 ResetStop()`: both stop fields = -1.
- `0x7FF4E152130 SetStop()`: `m_stopSegIdx = m_segIdx; m_stopPointIdx = m_pointIdx`.

## Constants
| Value | Meaning |
|-------|---------|
| 0x0004 (flags bit 2) | figure closed |
| 0x0001 (figure flags bit 0) | has gaps |
| 0x0004 (segment flags bit 2) | gap segment |
| 0x0008 (segment flags bit 3) | smooth join |
| segment type 1 | single-point line |
| segment type 5 | poly (n points) |
| -1 | "not set" for segment, point and stop indices |
| 0x80070216 | DynArray / count overflow (HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)) |

## Relationships
- `PathGeometryData` embeds one of these at `+0x38` and calls `SetFigureData` on it from `GetFigure`.
- Uses `CBaseMatrix::Transform` / `TransformPoint` (`CMILMatrix`), `CBaseMatrix::IsIdentity`, `CBaseMatrix::Multiply`,
  `RectF_RBFromParallelogramPointsF` (`_global.c`).
- Same iterator contract as `CFigureData` (CFigureData.md), but with 1-point segments only.

## Open questions
1. Only segment types 1 and 5 are handled (the clients send line figures only).
2. Resolved (ICF): slots 8 and 9 are `IsFillable` and `IsAParallelogram` of the figure; their bodies test bit 3 and bit 4
   of the dword at `[[this+8]+4]` (the figure header's flags: `MilPathFigureFlags::IsFillable` 8, `IsRectangleData` 0x10),
   the same code as `PathGeometryData::HasHollows` / `IsARegion` on the geometry header, so the linker folded them.
3. The implicit closing segment is counted when `IsClosed`; the scan needs it (CScanner.md).
4. `MilPathFigure` +0x14..+0x1F / +0x24 are not read (`src/milcore.h` declares the layout).
5. Slot 14 (+0x70) `GetRectangleCorners` is the folded empty function (0x7FF4E0B44CC): a bug, fixed (`dwmcore.md` §16.41).
6. `GetParallelogramVertices`: implemented from the asm; tested through `Diff_CShapeBase_FillTessellator` only for CShape.


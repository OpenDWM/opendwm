# CFigureBase

**Base:** none · **Implements:** none (its vtable has only the scalar deleting destructor) · **Size:** at least 0x10 bytes
(vptr +0x00, figure pointer +0x08).
**Source:** `export/classes/CFigureBase.c` (2 functions). Vtable `0x7FF4E17E258`, scalar deleting dtor `0x7FF4E16CFAC`.

## Purpose
An **adapter** that turns one `IFigureData` (any figure: `CFigureData`, `PathFigureData`, `CRectangleFigure`,
`CParallelogramFigure`) into the two operations the scan and bounds code need:
1. `Populate`: feed the figure into an `IPopulationSink` (the scanner's sink interface, `CScanner` implements it, see
   CScanner.md): `StartFigure`, one `AddLine` per segment end point, `SetCurrentVertexSmooth` per join, `EndFigure`.
2. `UpdateBounds`: extend a `CBounds` with the figure's points (with an optional matrix).

It owns nothing: the figure is referenced through a pointer at `+0x08`, set by the creator (shape code).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CFigureBase::vftable` @ `0x7FF4E17E258` (scalar deleting dtor only) |
| +0x08 | `IFigureData*` | m_figure | the figure (non-owning pointer; the cast is `*(this+8)`) |

## Vtable
`CFigureBase::vftable` @ `0x7FF4E17E258`: slot 0 = `scalar deleting destructor` (`0x7FF4E16CFAC`). No virtual methods.

## Methods
- `0x7FF4E0CD1A0 UpdateBounds(CBounds &bounds, const CMILMatrix *m)` returns HRESULT:
  ```c
  if (figure.HasNoSegments())                           // IFigureData slot 2 (+0x10)
      return 0;
  if (!m && figure.IsAxisAlignedRectangle()) {          // slot 10 (+0x50)
      figure.GetRectangleCorners(v);                    // slot 14 (+0x70): v[0] = point 0, v[1] = point 2
      bounds.UpdateWithPoint(v[0]);  bounds.UpdateWithPoint(v[1]);   // (x0,y0) and (x2,y2)
      return 0;
  }
  // general path: visit every point through a CBoundsTask (a CFigureTask subclass)
  CBoundsTask task(&bounds, m);
  task.DoLineNoHRESULT(figure.GetStartPoint());         // slot 22 (+0xB0)
  hr = CFigureTask::TraverseForward(&task, figure);     // every segment end point -> task.DoLine
  if (hr < 0) DoStackCapture(hr, 0x41);
  return hr;
  ```
  The axis-aligned shortcut is valid because the two corner points then define the box.

- `0x7FF4E0D09C0 Populate(IPopulationSink *sink, const CMILMatrix *m)` returns HRESULT:
  ```c
  if (figure.HasNoSegments()) return 0;                                  // slot 2
  p = GpPointR(figure.GetStartPoint(), m);                               // slot 22, transformed
  hr = sink.StartFigure(p);                                              // IPopulationSink slot 1 (+0x08); error 0x6A
  if (hr < 0) return hr;
  if (!figure.SetToFirstSegment()) return hr;                            // slot 15 (+0x78); figure with no segments
  do {
      figure.GetCurrentSegment(&kind, &pt);                              // slot 16 (+0x80)
      sink.Slot4(!figure.IsAtAGap());                                    // slot 7 (+0x38) = IsAtAGap; IPopulationSink slot 4 (+0x20)
      p = GpPointR(pt, m);
      hr = sink.AddLine(p);                                              // IPopulationSink slot 2 (+0x10); error 0x7A
      if (hr < 0) return hr;
      sink.SetCurrentVertexSmooth(figure.IsAtASmoothJoin());             // slot 5 (+0x28) -> IPopulationSink slot 3 (+0x18)
  } while (figure.SetToNextSegment());                                   // slot 17 (+0x88)
  hr = sink.EndFigure(figure.IsClosed());                                // slot 4 (+0x20) -> IPopulationSink slot 5 (+0x28); error 0x81
  return hr;
  ```
  `GpPointR(p, m)` applies the matrix `m` when it is non-null (`CBaseMatrix::Transform`, count 1) and copies the point
  otherwise. The curve pointer from `GetCurrentSegment` is used as a plain line end point: `kind` is ignored, so the
  scanner receives polylines only. Curves must have been flattened upstream (see open question 2).

## Constants
None.

## Relationships
- Used with `IPopulationSink` implementers: `CScanner` (CScanner.md) through `CChainList`/`AddLine`, and
  `CPopulationSinkAdapter` (vtable `0x7FF4E17E368`, not in this group).
- Uses `CFigureTask::TraverseForward` (CFigureTask.md) and `CBoundsTask` (not in this group: `CBoundsTask::DoLine` at `0x7FF4E0D8C90`).
- `CBounds::UpdateWithPoint` (CBounds.md).

## Open questions
1. (resolved) `IPopulationSink` slot 4 (`+0x20`) is `SetStrokeState(bool)`: CStripClipper forwards it to its downstream slot 4
   (CStripClipper.md). CScanner leaves it as a folded `ret`, so the stroke state has no effect on the scanner. The call is
   `sink.SetStrokeState(!IsAtAGap)`.
2. Curve segments: `Populate` never reads `kind`. Find the flattening step (`CFlatteningSink`/`IFlatteningSink` path,
   `CChainList::AcceptPoint` is its point sink) and confirm which figures reach `Populate` with cubic segments.
3. Who owns the `IFigureData` at `+0x08`, and is `CFigureBase` ever subclassed? (vtable has no virtual entries.)

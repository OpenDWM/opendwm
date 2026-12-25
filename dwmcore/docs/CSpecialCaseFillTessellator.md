# CSpecialCaseFillTessellator

**Base:** none (static helper; no vtable) · **Size:** n/a (operates on the caller's object: `this+0x08` is the matrix).
**Source:** `export/classes/CSpecialCaseFillTessellator.c` (1 function), `TessellateFigure` at `0x7FF4E0C1090`.

## Purpose
Emits one figure that is a **parallelogram or axis-aligned rectangle** as a single quad to the geometry sink, without
scan conversion. Used by `CRegionFillTessellator` (for each fillable figure) and `CRectFillTessellator` (for its figure).

## Method: `0x7FF4E0C1090 static TessellateFigure(const CFillTessellator *owner, const IFigureData &figure, IGeometrySink *sink)` returns HRESULT
```c
MilPoint2F corners[4];
figure.GetParallelogramVertices(corners, owner->m_matrix);   // IFigureData slot +0x68; error line 0x4D on sink failure
hr = sink.AddParallelogram(corners);                          // IGeometrySink slot +0x18 (3 slots after the dtor)
if (hr < 0) DoStackCapture(hr, 0x4D);
return hr;
```
- `owner` is the `this` of the calling fill tessellator; the matrix is read at `owner+0x08`.
- The four corners are emitted in the figure's order (`GetParallelogramVertices` gives them as the figure stores them;
  for rectangles: `(L,T), (R,T), (R,B), (L,B)`, see CRectangleFigure.md).
- Failure path: `DoStackCapture(hr, 0x4D)` (line 77 of the original file) then returns the error.

## Relationships
- `IFigureData::GetParallelogramVertices` (CFigureData.md, CRectangleFigure.md, CParallelogramFigure.md, PathFigureData.md).
- `IGeometrySink` slot +0x18 (its quad/parallelogram entry; the triangle entry is slot +0x10, see CTessellator.md).
- Callers: `CRegionFillTessellator::SendGeometry`, `CRectFillTessellator::SendGeometry`.

## Open questions
1. Name of `IGeometrySink` slot +0x18 (`AddParallelogram`/`AddQuad`): take it from the `IGeometrySink` interface definition
   and its implementers (the hardware vertex buffer, `CHwTVertexBuffer`, or the sink in the render path).

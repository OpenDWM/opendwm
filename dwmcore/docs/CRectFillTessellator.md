# CRectFillTessellator

**Base:** `CFillTessellator` · **Size:** 24 bytes (vptr +0x00, matrix +0x08, figure +0x10).
**Source:** `export/classes/CRectFillTessellator.c` (2 functions). Constructor `0x7FF4E0D3BB0`, vtable `0x7FF4E17AC18`.

## Purpose
Fills **one rectangle (or parallelogram) figure** directly: it calls `CSpecialCaseFillTessellator::TessellateFigure` on
the figure with the matrix. No scanning, no bounds computation: the figure's four corners go straight to the sink as a quad.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CRectFillTessellator::vftable` @ `0x7FF4E17AC18` |
| +0x08 | `CBaseMatrix*` | m_matrix | transform for the figure (may be NULL) |
| +0x10 | `const IFigureData*` | m_figure | the rectangle figure (`CRectangleFigure`, `CParallelogramFigure`, or any figure answering `GetParallelogramVertices`) |

## Methods
- `0x7FF4E0D3BB0 CRectFillTessellator(const IFigureData &figure, const CBaseMatrix *m)`: `m_matrix = m; m_figure = &figure;`
  vptr set.
- `0x7FF4E0D3BD0 SendGeometry(IGeometrySink *sink)` returns HRESULT:
  `hr = CSpecialCaseFillTessellator::TessellateFigure(this, m_figure, sink)`; on failure `DoStackCapture(hr, 0x80)` and
  return `hr`; else return `hr` (0).

## Relationships
- `CSpecialCaseFillTessellator` (CSpecialCaseFillTessellator.md) does the emission.
- `CFillTessellator` (CFillTessellator.md) base.

## Open questions
1. The figure is not checked for being a rectangle here; a non-rectangular figure would be emitted as its four
   `GetParallelogramVertices` points. The callers must only use this class for rectangles or parallelograms.

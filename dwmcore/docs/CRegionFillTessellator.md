# CRegionFillTessellator

**Base:** `CFillTessellator` · **Size:** 24 bytes (vptr +0x00, matrix +0x08, shape +0x10).
**Source:** `export/classes/CRegionFillTessellator.c` (2 functions). Constructor `0x7FF4E0C0C80`, vtable `0x7FF4E17AC38`.

## Purpose
Fills a **region shape** (a `CShapeBase` whose figures are each a closed, axis-aligned or simple figure) by handing
each fillable figure to `CSpecialCaseFillTessellator::TessellateFigure` (quad output) instead of running the scanner.
Figures that are not fillable (`IsFillable` false) are skipped.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CRegionFillTessellator::vftable` @ `0x7FF4E17AC38` |
| +0x08 | `CBaseMatrix*` | m_matrix | transform for the figures (may be NULL) |
| +0x10 | `CShapeBase*` | m_shape | the region shape (its figure list is read through the shape's interface) |

## Methods
- `0x7FF4E0C0C80 CRegionFillTessellator(const CShapeBase &shape, const CBaseMatrix *m)`: `m_matrix = m; m_shape = &shape;`
  vptr set.
- `0x7FF4E0C0FF0 SendGeometry(IGeometrySink *sink)` returns HRESULT:
  ```c
  if (!shape.vt[+0x20]())                       // CShapeBase slot 4: figure count == 0 -> nothing to do
      return 0;
  for (i = 0; ; ) {
      fig = shape.vt[+0x28](i);                  // CShapeBase slot 5: GetFigure(i) (IFigureData)
      if (fig.vt[+0x40]()) {                     // IFigureData slot 8: IsFillable
          hr = CSpecialCaseFillTessellator::TessellateFigure(this, fig, sink);
          if (hr < 0) { DoStackCapture(hr, 0xB6); break; }
      }
      if (++i >= shape.vt[+0x20]()) return hr;
  }
  return hr;
  ```
  (The pseudocode passes `this` where the figure's matrix is needed. `TessellateFigure` reads the matrix from
  `this+0x08`, see CSpecialCaseFillTessellator.md.)

## Relationships
- `CShapeBase` (CShapeBase.md) for the figure list. `CSpecialCaseFillTessellator` (CSpecialCaseFillTessellator.md) for the per-figure output.
- The vtable's slot 1 is `SendGeometry` (CFillTessellator.md).

## Open questions
1. The shape's slots 4/5 are read here as "figure count" and "GetFigure"; `CShapeBase.md` (not yet written in this pass)
   must confirm the numbering (`+0x20`, `+0x28`).
2. Figures that are not fillable are dropped silently: confirm that this matches the stroke-only region semantics in the callers.

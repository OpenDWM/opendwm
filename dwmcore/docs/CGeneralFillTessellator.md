# CGeneralFillTessellator

**Base:** `CFillTessellator` · **Size:** 16 bytes (vptr +0x00, shape pointer +0x10 plus a matrix pointer +0x08 used in the path;
the object is allocated by the caller, probably on the stack of the fill path).
**Source:** `export/classes/CGeneralFillTessellator.c` (1 function). Vtable `0x7FF4E17ABF8`.

## Purpose
The general fill path: rasterizes an arbitrary shape (any number of figures, any fill rule, curves already flattened by the
population sink) into triangles, by running the **scanner + tessellator** pipeline (CScanner.md, CTessellator.md) over the
shape's figures and passing the result to an `IGeometrySink`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CGeneralFillTessellator::vftable` @ `0x7FF4E17ABF8` |
| +0x08 | `CBaseMatrix*` | m_matrix | transform applied to the shape (may be NULL) |
| +0x10 | `CShapeBase*` | m_shape | the shape to fill |

## Vtable
| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | `GetPerVertexDataType` (inherited from CFillTessellator) |
| 1 | +0x08 | `SendGeometry(IGeometrySink *)` (`0x7FF4E0D13D0`) |
| 2 | +0x10 | `SendGeometryModifiers` (inherited) |
| 3 | +0x18 | (folded destructor body) |

## Method: `0x7FF4E0D13D0 SendGeometry(IGeometrySink *sink)` returns HRESULT
```c
CTessellator t;                        // a CScanner built with tolerance 0.25, vptr = CTessellator::vftable
t.m_sink = sink;                       // the sink is stored at the tessellator's +0x200
TMemBlockBase<CChain> blocks...;       // its chain and intersection pools are constructed inline
float bounds[4];  bool empty;
hr = shape.GetTightBounds(bounds, m_matrix, 0.0, true, false);   // CShapeBase slot +0x58; error 217 (asm: xmm3 = 0.0, stack bools 1 and 0)
if (hr < 0) goto fail;
hr = CScanner::SetWorkspaceTransform(&t, bounds, &empty);        // error 218
if (hr < 0) goto fail;
if (!empty) {
    hr = shape.Populate(&t /* as IPopulationSink */, m_matrix);   // CShapeBase::Populate; error 223
    if (hr >= 0) hr = t.Scan();                                    // CScanner::Scan; error 226
}
fail:
DoStackCapture(hr, line);       // lines 217, 218, 223, 226 as applicable
destroy the tessellator's pools and dyn arrays (CScanner destructor sequence)
return hr;
```
- The tolerance argument to the CScanner constructor is the literal `0.25` (`double`), stored at the scanner's +0x1D0 (see
  CScanner.md, open question on its use).
- `GetTightBounds` is called through the shape's virtual (slot +0x58 in CShapeBase's table, `CShapeBase::GetTightBounds`
  with the matrix); the result rectangle sets the workspace (center and `2^26 / extent` scale, CScanner.md).
- An empty shape (`empty == true`) skips population and scanning: no triangles are sent.
- The sink receives triangles from `CTessellator::ProcessAsRight/Left` (CTessellator.md) through its slot +0x10 (`AddTriangle`).

## Relationships
- `CShapeBase` (`GetTightBounds`, `Populate`, CShapeBase.md), `CScanner` / `CTessellator` (CScanner.md, CTessellator.md),
  `TMemBlockBase<CChain>` / `CIntersectionPool` (TMemBlockBase.md).
- Used by the fill path of the render code (drawing a filled geometry without a hardware-native primitive).

## Open questions
1. (resolved from the asm) `GetTightBounds(rect, m_matrix, 0.0, true, false)`: the double is 0.0 (xmm3), the bools are
   1 and 0 on the stack. The meaning of the double and the two bools is not named here (CShapeBase.md, open question).
2. Whether the scanner's own `Populate` uses the matrix (the population passes `m_matrix` to `CShapeBase::Populate`); the
   workspace is computed from the bounds computed with the same matrix, so both must agree.

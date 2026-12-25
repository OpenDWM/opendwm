# CFillTessellator

**Base:** none (abstract) · **Implements:** the geometry generator interface used by the fill path (`SendGeometry`,
`SendGeometryModifiers`, `GetPerVertexDataType`) · **Size:** vptr only (8 bytes at least; subclasses add fields).
**Source:** `export/classes/CFillTessellator.c` (2 functions). Vtable `0x7FF4E17AB40`.

## Purpose
Base of the four fill tessellators. A fill tessellator turns a shape's figures into triangles or quads for the hardware
path: `CGeneralFillTessellator` (full sweep, CScanner/CTessellator), `CRegionFillTessellator` (per-figure special case for
region shapes), `CRectFillTessellator` (one rectangle figure), and the per-figure helper `CSpecialCaseFillTessellator`.
The base only defines the two fixed answers all subclasses share.

## Vtable
`CFillTessellator::vftable` @ `0x7FF4E17AB40`:

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | `virtual HRESULT GetPerVertexDataType(ULONG &type)` (`0x7FF4E0BBE10`) |
| 1 | +0x08 | `SendGeometry(IGeometrySink *)`: pure (`_purecall`) in the base; implemented by each subclass |
| 2 | +0x10 | `virtual HRESULT SendGeometryModifiers(CHwPipelineBuilder *)` (`0x7FF4E0B44A8`) |
| 3 | +0x18 | scalar deleting destructor (the folded `CRectFillTessellator::vector deleting destructor`) |

## Methods
- `0x7FF4E0BBE10 GetPerVertexDataType(ULONG &t)`: `t = 1`. The per-vertex format is the single-type layout 1 (the
  `PointXYA`-style vertex with position only in this path; the number is the same that `CHwTVertexBuffer` expects for
  its format id, see CHwTVertexBuffer.md (not in this group)).
- `0x7FF4E0B44A8 SendGeometryModifiers(CHwPipelineBuilder *)`: returns 0 (no modifiers for fills).

## Subclasses (the vtable slot 1 entries)
| Class | Doc | `SendGeometry` |
|-------|-----|----------------|
| CGeneralFillTessellator | CGeneralFillTessellator.md | `0x7FF4E0D13D0`: full scan conversion |
| CRegionFillTessellator | CRegionFillTessellator.md | `0x7FF4E0C0FF0`: per figure |
| CRectFillTessellator | CRectFillTessellator.md | `0x7FF4E0D3BD0`: one figure |
| CSpecialCaseFillTessellator | CSpecialCaseFillTessellator.md | (no vtable; static helper `TessellateFigure`) |

## Open questions
1. The format id `1` returned by `GetPerVertexDataType`: confirm against the vertex format table of `CHwTVertexBuffer`
   (CHwTVertexBuffer.md, when written).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Its `operator delete` is `CBufferDispenser::FreeInternal`: tessellators live in a dispenser. Found by layer 8's layer test (a process-heap delete corrupted the heap).

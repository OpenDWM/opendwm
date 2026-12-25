# CDeviceAlignedIntermediateRealizer

**Base:** `CBrushIntermediateRealizer` (CBrushIntermediateRealizer.md) · **Implements:** none (`Realize` is the entry point) · **Size:** 0x48 bytes (72): base 0x30 + subclass fields +0x30..+0x47
**Source:** export/classes/CDeviceAlignedIntermediateRealizer.c (5 functions)

## Purpose
The uncached counterpart of CViewportAlignedIntermediateRealizer: the intermediate surface is aligned with the device
pixel grid and built for each draw (no CBrushIntermediateCache, cache pointer NULL). Used for brushes whose transform
or effects prevent reuse across frames. `Realize` multiplies the brush-to-surface and surface-to-world matrices,
transforms the tile parallelogram, intersects the tile with the device bounds, sizes and maps the surface in both axes
(capped at 2048 pixels), creates the surface and drawing context through the base class, and pushes the inverse
mapping onto the new context.

## Field layout (subclass fields)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x30 | int | m_tileMode1 | from the constructor argument a6 (`TileMode1D` of the x axis) |
| +0x34 | byte | m_colourSpaceFlag | from a7 |
| +0x38 | uint | m_format | from a8 (DXGI_FORMAT) |
| +0x40 | pointer | m_renderTargetCreator | from a9 (IRenderTargetCreator) |

The constructor passes `0` as the cache argument to the base class (no caching).

## Methods
### 0x7FF4E15287C CDeviceAlignedIntermediateRealizer(BrushContext, brushToSurface, surfaceToWorld, tile, format, colourFlag, colourSpace, creator)
Base constructor with cache = NULL, then the subclass fields.

### 0x7FF4E1528C4 Realize(IMILRenderTargetBitmap **surface, CDrawingContext **ctx, CMILMatrix *mapping, int *notRealized)
1. `v19 = surfaceToWorld × brushToSurface` (`SetToMultiplyResult`) → the combined brush matrix.
2. The tile rectangle (base +0x20) is turned into a parallelogram (`CParallelogramFigure::Set` + `Transform(v19)`), and its bounds are intersected with the brush's bounding rectangle (`Transform2DBounds(brushToSurface, bounds at ctx+168)` ∩ `ctx+184`) and with the parallelogram bounds. If the result is empty: `*notRealized = 1`.
3. `CalculateSurfaceSizeAndMapping(bounds, &width, &height, &mapping)`: per axis `CalculateSurfaceSizeAndMapping1D` (device pixel grid: width = ceil(length), scale 1, offset = -floor(start), with `floor/ceil` on the bounds), then `AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D`: any axis above 0x800 (2048) is clamped to 2048 and the scale/offset are multiplied by the ratio.
4. `mapping` = inverse of the translate/scale (`SetToInverseOfTranslateOrScale`).
5. `combined = surfaceToWorld × mapping` (`SetToMultiplyResult(v20, ctx+… , v19)`, then `Multiply(v20, mapping)`).
6. `CBrushIntermediateRealizer::CreateSurfaceAndContext(width, height, tileMode, 0, colourFlag, colourSpace, creator, surface, ctx)` (the base-class routine, see CBrushIntermediateRealizer.md; cache not involved).
7. `CDrawingContext::PushTransform(*ctx, combined, multiply=1)` on the new context (success path); errors propagate.

### 0x7FF4E152B14 CalculateSurfaceSizeAndMapping(MilRectF *bounds, uint *width, uint *height, CMILMatrix *mapping)
`mapping = identity`; `CalculateSurfaceSizeAndMapping1D` on the x axis (start/length from bounds, with the base's tile mode) and on the y axis; then both axes pass through `AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D`.

### 0x7FF4E152BD8 CalculateSurfaceSizeAndMapping1D(float start, float length, uint *size, float *scale, float *offset)
Device-aligned: `scale = 1.0`, `size = max(1, ceil(length))` (with int conversion of start and end), `offset = -floor(start)`; the pseudocode's constants are read as 1.0 and sign-flipped offsets.

### 0x7FF4E152C58 AdjustSurfaceSizeAndMappingForMaxIntermediateSize1D(uint *size, float *scale, float *offset) (static)
If `*size > 0x800`: `ratio = 2048 / *size`; `*size = 2048`; `*scale *= ratio`; `*offset *= ratio`.

## Constants
- Maximum device-aligned intermediate size: 2048 (0x800) per axis.
- Tile mode and DXGI format from constructor arguments.

## Relationships
- Base: CBrushIntermediateRealizer. No cache (contrast CViewportAlignedIntermediateRealizer).
- Math: CParallelogramFigure (group 8), CBaseMatrix::SetToMultiplyResult / Multiply / SetToInverseOfTranslateOrScale / Transform2DBounds.
- CDrawingContext: Create (via the base class), PushTransform.

## Open questions
1. The sign conventions of the device-aligned offset (`-floor(start)`) and the bounds test in step 2 were read from Hex-Rays output that lost some variables (`v10`, `v11`, `v13`); confirm in the asm (0x7FF4E152BD8, 0x7FF4E1528C4) before re-implementing the exact mapping.
2. The `CalculateSurfaceSizeAndMapping1D` argument list in the pseudocode is partly lost (`a4` is a double); check the asm.

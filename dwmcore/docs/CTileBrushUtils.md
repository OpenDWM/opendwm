# CTileBrushUtils

**Base:** none (static utility class) · **Implements:** none · **Size:** n/a
**Source:** export/classes/CTileBrushUtils.c (5 functions)

## Purpose
Static helpers that compute the geometry of a tile brush (a brush filled by repeating a tile, MIL `TileBrush`): the
viewbox-to-viewport mapping (stretch, horizontal and vertical alignment), the absolute view rectangles, the tile mapping
matrices used to sample the brush, and the creation of the intermediate bitmap of the tile
(CViewportAlignedIntermediateRealizer, group 4). The mapping functions implement the MIL stretch and alignment rules,
and `GetIntermediateBaseTile` and `CreateTileBrushIntermediate` turn the tile into a bitmap source that the drawing
path samples. Used by the tile brush draw path in CMilTileBrushDuce (group 3) and by the MilUtility export
`MilUtility_GetTileBrushMapping`.

## Methods (all static)
### 0x7FF4E0EE1C0 GetAbsoluteViewRectangles(MilBrushMappingMode viewportMode, MilBrushMappingMode viewboxMode, const MilPointAndSizeD *viewport, const MilPointAndSizeD *viewbox, MilPointAndSizeD *outViewport, MilPointAndSizeD *outViewbox, int *invalid)
1. `*invalid = 0`.
2. If `viewportMode == 1` (relative mode): `outViewport = AdjustRelativeRectangle(viewport)`; if `viewboxMode == 1`: `outViewbox = AdjustRelativeRectangle(viewbox)` (relative rectangles are scaled to absolute units).
3. If any output has a negative width or height: `*invalid = 1`.

### 0x7FF4E0EE954 CalculateTileBrushMapping(const CMILMatrix *brushMatrix, const CMILMatrix *callerMatrix, MilStretch stretch, MilHorizontalAlignment h, MilVerticalAlignment v, int viewportMode, int viewboxMode, const MilPointAndSizeD *viewport, const MilPointAndSizeD *viewbox, float scaleX, float scaleY, MilPointAndSizeD *outViewport, MilPointAndSizeD *outViewbox, void *tileMatrixOut, void *mappingOut, CBaseMatrix *result, int *invalid)
1. `GetAbsoluteViewRectangles(...)` into outViewport/outViewbox; if invalid, return.
2. `src = Scaling(scaleX, scaleY, 1)`.
3. `CalculateViewboxToViewportMapping(outViewport, outViewbox, stretch, h, v, &viewboxMatrix)` and `src = src × viewboxMatrix`.
4. `brushXf = CBrushTypeUtils::GetBrushTransform(callerMatrix, brushMatrix, viewport, &brushXf)` (see CBrushTypeUtils.md).
5. `result = src × brushXf`; optionally copies `src` to `tileMatrixOut` and `brushXf` to `mappingOut`.

### 0x7FF4E0EEB10 CalculateViewboxToViewportMapping(const MilPointAndSizeD *viewport, const MilPointAndSizeD *viewbox, MilStretch stretch, MilHorizontalAlignment h, MilVerticalAlignment v, D2DMatrix *out)
Computes the scale and translation that map the viewbox onto the viewport:
- `scale_x = viewport.w / viewbox.w`, `scale_y = viewport.h / viewbox.h`;
- stretch (`stretch - 2` branch): None (`stretch = 0` or 1) keeps the scale 1 on both axes; Fill uses the independent scales; Uniform (`stretch = 2`) keeps the smaller ratio (`if (scale_x <= scale_y)`), UniformToFill (`stretch = 3`) the larger;
- horizontal alignment: Left (`h = 0`): translate by `-viewbox.x`; Center (`h = 1`): by `-(viewbox.x + viewbox.w/2)` plus viewport centre; Right (`h = 2`): by the full width; the vertical alignment works the same way on y;
- the matrix is `[sx 0 0 0; 0 sy 0 0; 0 0 1 0; tx ty 0 1]` (D2DMatrix::D2DMatrix with twelve floats and the two translation terms).

### 0x7FF4E14B34C GetIntermediateBaseTile(CMilTileBrushDuce *brush, const BrushContext *ctx, const CMILMatrix *brushToSurface, const CMILMatrix *surfaceToWorld, const MilPointAndSizeD *tile, const BrushCachingParameters *cache, …, IMILBitmapSource **outSource, …, int *notRealized)
1. `CreateTileBrushIntermediate(...)` (below); on failure: error line 385.
2. If the intermediate is not realized (`*notRealized` set) → return.
3. Otherwise: `GetBitmapSourceBounds` of the intermediate (line 404 on failure), creates the render target bitmap through the render target creator (`vt[?]`, line 407), `CDrawingContext::BeginFrame(surface's context, rt, 0, NULL)` (line 415), draws the brush tile into it with the tile brush's `DrawIntoBaseTile` (`CMilTileBrushDuce` vt+0xA0, line 419 — compare CMilImageBrushDuce::DrawIntoBaseTile in vtables), `CDrawingContext::EndFrame(ctx, 0)`.
4. Returns the source through `outSource`; releases temporaries.

### 0x7FF4E14B580 CreateTileBrushIntermediate(const BrushContext *ctx, const CMILMatrix *brushToSurface, const CMILMatrix *surfaceToWorld, const MilPointAndSizeD *tile, const BrushCachingParameters *cache, MilTileMode, …, IMILBitmapSource **src, IMILRenderTargetBitmap **rt, CDrawingContext **dc, CMILMatrix *mapping, int *notRealized, int *realized)
If the context is top-level (`*ctx` == 0) or the tile is cached (`tile` non-null): builds a CViewportAlignedIntermediateRealizer (base CBrushIntermediateRealizer) and calls its `Realize(src, rt, dc, mapping, notRealized)`; on success `*realized = 1`. Otherwise (device-aligned case) the caller uses CDeviceAlignedIntermediateRealizer (group 4, CDeviceAlignedIntermediateRealizer.md).

## Constants
- Stretch values: None 0, Fill 1, Uniform 2, UniformToFill 3 (MilStretch; the code branches on `stretch - 2`, so the first two values share a branch).
- Alignment values: left/top 0, centre 1, right/bottom 2.
- Mapping mode values: 1 = relative (the rectangle is expressed in the unit square).
- Line numbers: 385, 404, 407, 415, 419 (GetIntermediateBaseTile).

## Relationships
- Uses CBrushTypeUtils (GetBrushTransform), CViewportAlignedIntermediateRealizer and CDeviceAlignedIntermediateRealizer (group 4), CDrawingContext (BeginFrame, EndFrame, Create), CBaseMatrix (group 8), CMilTileBrushDuce (group 3).
- Exported indirectly through MilUtility_GetTileBrushMapping (dwmcore export list).

## Open questions
1. The tile-brush draw-into call (`DrawIntoBaseTile`) is a virtual of CMilTileBrushDuce in the vtable at slot +0xA0 (the same slot number as CMilImageBrushDuce::DrawIntoBaseTile in vtables.txt); confirm the slot for the tile class.
2. The MilStretch value for "None" and "Fill" share a branch in CalculateViewboxToViewportMapping; check the asm for the exact conditions (0x7FF4E0EEB10).
3. The `*realized` / `*notRealized` out flags of CreateTileBrushIntermediate are the same int in the caller; confirm the polarity at each call site.

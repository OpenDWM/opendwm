# CViewportAlignedIntermediateRealizer

**Base:** `CBrushIntermediateRealizer` (CBrushIntermediateRealizer.md) · **Implements:** none (`Realize` is the entry point) · **Size:** 0x48 bytes (72): base 0x30 + subclass fields +0x30..+0x47
**Source:** export/classes/CViewportAlignedIntermediateRealizer.c (8 functions)

## Purpose
Realizes a tiled or transformed brush into a surface whose pixel grid is aligned with the viewport's sampling (so that
the surface can be reused by later frames and cached in CBrushIntermediateCache). `Realize` decomposes the brush
transforms into scale and remainder, derives the ideal tile in surface space, rounds it to whole pixels with a
per-axis mapping, looks for a reusable cached intermediate, and otherwise creates a new surface through
CBrushIntermediateRealizer::CreateSurfaceAndContext, stores the result in the cache, and returns the surface and the
drawing context to render the tile with.

## Field layout (subclass fields; base at +0x00..+0x2F)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x30 | int | m_tileMode1 | from constructor arg a7 (1-D tile mode of the x axis, `TileMode1D::Enum`) |
| +0x34 | int | m_tileMode2 | from a8 (`TileMode1D` of the y axis; stored at +0x34 = `this[6]` high) |
| +0x38 | byte | m_colourSpaceFlag | from a9 |
| +0x3C | int | m_format | from a10 (DXGI_FORMAT) |
| +0x40 | pointer | m_cache | CBrushIntermediateCache* (or NULL when the brush is not cacheable) (from a11) |

## Methods
### 0x7FF4E152C9C CViewportAlignedIntermediateRealizer(BrushContext, brushToSurface, surfaceToWorld, tile, caching, a7, a8, a9, a10, a11)
Calls the base constructor, then stores the subclass fields above.

### 0x7FF4E152CF8 Realize(IMILBitmapSource **src, IMILRenderTargetBitmap **surface, CDrawingContext **ctx, CMILMatrix *mapping, int *notRealized)
1. `*surface = *ctx = NULL`; `*src` = NULL if given. `v9 = ctx->m_display` (-1 → 0).
2. `DecomposeMatrixIntoScaleAndRest(brushToSurface, scaleA, restA)`; if it fails, or the surface-to-world matrix exists and fails the same decomposition: `*notRealized = 1` (the brush cannot be intermediate-rendered; the caller draws it directly). Return.
3. `CalculateIdealSurfaceSpaceBaseTile(restA, restB, scaleA, brushToSurface, &baseTile, &worldTile)`: intersects the brush's infinite/finite tile with the surface-space bounds; `notRealized` on degenerate matrices.
4. `CalculateSurfaceSizeAndMapping(baseTile, worldTile, &size, &mapping)`: for each axis, `CalculateSurfaceSizeAndMapping1D`:
   - the number of tile samples `n = max(1, ceil(length))` (length clamped to ±2^31);
   - the scale is `n / length`, the offset `-(n/length)*start`;
   - the visible pixel range `[floor(scale*a + offset - 1), floor(scale*b + offset + 1)]` is clipped to `[0, n)`; if empty: flag set (not realized); else the surface width is the visible span and the offset is shifted to it.
   Then `AdjustSurfaceSizeAndMapping1D` caps each axis at 2046 (or 2048 when the other axis is already larger than 2046), rescaling the mapping.
5. `mapping` = inverse of the translate/scale of the surface (`SetToInverseOfTranslateOrScale`), prepended with the translation; `CalculateSurfaceToWorldMapping(mapping, surfaceToWorld, scaleA, world)` builds the matrix that maps the surface to the target (`a5`).
6. If the realizer has a cache (`m_cache`): `CBrushIntermediateCache::FindIntermediate(cache, display, scaleA, mapping, &cached, src, state)`; a reusable intermediate returns through `src` and the matrix is pre-multiplied (`InferAffineMatrix` + `PreMultiply`), and the call returns with `*surface = NULL` (no drawing needed).
7. Otherwise: `CreateSurfaceAndContext(width, height, tile modes, format, colour flag, colour space, surface, ctx)` (base class); errors at lines 264 (create) and 269 (cache store).
8. Render the tile into `*ctx` (the caller does this with the brush), then if cached: `CBrushIntermediateCache::StoreIntermediate(cache, surfaceSource, display, state)` (state = the 0x30-byte CachedBrushRealizationState).
9. Releases temporaries; returns the HRESULT.

### 0x7FF4E1530F0 CalculateIdealSurfaceSpaceBaseTile(...)
Maps the brush's tile rectangle (base +0x20) through the inverse of the brush transform into surface space and intersects it with the surface bounds; the result is the base tile (`a7`) and the world tile (`a8`) (transformed by `a4`). Degenerate tiles (|width| or |height| < 1.19e-6 relative) → `*a6 = 1` (not realized).

### 0x7FF4E153308 CalculateSurfaceSizeAndMapping(...)
Per axis: `CalculateSurfaceSizeAndMapping1D` (above), then `AdjustSurfaceSizeAndMapping1D` (2046/2048 cap).

### 0x7FF4E15345C CalculateSurfaceSizeAndMapping1D(TileMode1D, start, end, ...)
As described in step 4 above. Constants: `g_fTranslucent_Draw_Scale` is used as the 1-pixel margin (the pseudocode uses this global as a padding value, see open question 2).

### 0x7FF4E153650 AdjustSurfaceSizeAndMapping1D(uint otherAxis, uint *size, float *scale, float *offset)
If `*size > 0x7FE` (2046): `*size = (otherAxis > 0x7FE) ? 2048 : 2046`; rescales scale and offset by the ratio.

## Constants
- Max intermediate size per axis: 2046 (2048 if the other axis is also large).
- Degenerate threshold: 1.19209e-6 (≈ 10 × FLT_EPSILON).
- Failure lines: 264 (create), 269 (cache store), and the base class lines.

## Relationships
- Base: CBrushIntermediateRealizer. Cache: CBrushIntermediateCache (CBrushIntermediateCache.md).
- Math: CMILMatrix::DecomposeMatrixIntoScaleAndRest, CBaseMatrix::Invert / Transform2DBounds / InferAffineMatrix / PreMultiply, CMilPoint2F.
- Used by CBrushRealizer subclasses for tiled brushes (CMILBrushBitmap tile, CTileBrushUtils, visual brushes) through CDrawingContext's brush path.

## Open questions
1. `g_fTranslucent_Draw_Scale` appears in CalculateSurfaceSizeAndMapping1D as a pixel margin (±1 pixel); it is probably a different global with the value 1.0 in this build. Check the global at its address before re-implementing (address in the pseudocode, 0x7FF4E153... see line of CalculateSurfaceSizeAndMapping1D).
2. The exact meaning of the `notRealized` flag (`*a6`) for the caller (draw the brush directly or skip) needs the caller side (CMILBrushBitmap / CTileBrushUtils).
3. Both tile-mode values are read from the constructor arguments; the enum values are MilTileMode (group 7). Confirm the mapping of `TileMode1D` values.

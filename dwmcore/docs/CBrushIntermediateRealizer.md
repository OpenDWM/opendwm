# CBrushIntermediateRealizer

**Base:** none (standalone object; not derived from CBrushRealizer) · **Implements:** none (the subclasses implement `Realize`) · **Size:** at least 0x30 bytes (the fields written by the constructor, +0x00..+0x2F); the subclasses add fields (CViewportAlignedIntermediateRealizer at +0x30..+0x48)
**Source:** export/classes/CBrushIntermediateRealizer.c (2 functions)

## Purpose
Base class of the "intermediate" brush realizers: a brush that is too expensive or not directly drawable (a tiled or
transformed brush, a visual brush, a brush with a non-trivial transform) is rendered once into an intermediate bitmap,
and the draw then samples that bitmap. This class holds the common inputs (the brush context, the brush-to-surface
matrices, the tile rectangle and the caching parameters) and provides `CreateSurfaceAndContext`, which allocates the
intermediate surface and a drawing context to render into it. The two concrete realizers are
CViewportAlignedIntermediateRealizer (surface aligned with the viewport, may be cached) and
CDeviceAlignedIntermediateRealizer (surface aligned with the device, uncached).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | const BrushContext* | m_ctx | the brush realization context (`CDrawingContext+0x430` style; see CBrushResourceRealizer.md) |
| +0x08 | const CMILMatrix* | m_brushToSurface | the brush transform as seen from the target (first matrix) |
| +0x10 | const CMILMatrix* | m_surfaceToWorld | the second matrix (world/target transform) |
| +0x18 | const BrushCachingParameters* | m_cachingParams | caching parameters (NULL for device-aligned) |
| +0x20 | float[4] | m_tileRect | the brush tile rectangle, MilRectF (left, top, right, bottom); from `MilPointAndSizeD` input as x, y, x+w, y+h |

The subclass fields (CViewportAlignedIntermediateRealizer): +0x30 int (`m_tileMode1` / rounding flags, from the arg at
a7), +0x34 uint (`m_format` from a8), +0x38 byte (`m_colorSpace` flag from a9), +0x3C int (`m_flags` from a10), +0x40
pointer (`m_renderTargetCreator` from a11). CDeviceAlignedIntermediateRealizer uses +0x30 (int), +0x34 (byte), +0x38
(uint), +0x40 (pointer). The `this[k]` indices in the pseudocode are in 8-byte units; the byte offsets above follow the
constructor's writes.

## Methods
### 0x7FF4E153D20 CBrushIntermediateRealizer(const BrushContext *ctx, const CMILMatrix *brushToSurface, const CMILMatrix *surfaceToWorld, const MilPointAndSizeD *tile, const BrushCachingParameters *cache)
Stores the five inputs. Converts the tile from MilPointAndSizeD (x, y, w, h doubles) to float (left, top, left+w, top+h) at +0x20..+0x2F.

### 0x7FF4E153D7C CreateSurfaceAndContext(uint width, uint height, MilTileMode::Enum tileMode, DXGI_FORMAT fmt, bool, ColorSpace cs, void **surfaceOut, IMILRenderTargetBitmap **rtOut, CDrawingContext **ctxOut)
1. Realizes the context's brush for the surface (`ctx->m_brush->vt[?]` = `CBrushRealizer` EnsureRealization with usage flag 1 (3 if the context is not top-level) and the caller's format/colour space; line 191 on failure).
2. Creates the intermediate render-target bitmap through the realizer's `IRenderTargetCreator` (`(*creator->vt[9])(width, height, …)`; line 193 on failure; the surface's `surfaceOut` gets its IMILBitmapSource-like view through `vt[9]`).
3. `CDrawingContext::Create(composition (from the context's owner, +200), ctxOut)` (line 196 on failure).
4. `CDrawingContext::PushClipRect({0, 0, width, height})` on the new context (line 212 on failure), so that the tile is rendered inside the surface.
Returns the HRESULT; on failure the caller releases the partial results.

## Constants
- Line numbers: 191, 193, 196, 212 (CreateSurfaceAndContext).
- The usage flag passed to the brush realization: 1 (top-level) or 3 (nested), from `*(ctx)` (the byte at ctx+0).

## Relationships
- Subclasses: CViewportAlignedIntermediateRealizer (CViewportAlignedIntermediateRealizer.md), CDeviceAlignedIntermediateRealizer (CDeviceAlignedIntermediateRealizer.md).
- Uses CBrushRealizer (the brush realization of the context), CDrawingContext (Create, PushClipRect), IRenderTargetCreator / IMILRenderTargetBitmap (group 5).
- Cache: CBrushIntermediateCache (CBrushIntermediateCache.md) via the viewport-aligned subclass.

## Open questions
1. The exact `IRenderTargetCreator` vtable slot used for surface creation (the pseudocode shows `vt[9]`) and the meaning of its arguments; confirm in group 5. Address 0x7FF4E153D7C, line 193.
2. The subclass offsets (+0x30..+0x40) are taken from the constructor writes only.

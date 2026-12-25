# CComposeTop

**Base:** none (vptr presumed at +0x00; not enumerated here) · **Implements:** none · **Size:** at least 0xA8 bytes (highest field +0xA0, the lifetime shape pointer); allocation site not in group 4
**Source:** export/classes/CComposeTop.c (7 functions)

## Purpose
A "compose top" holds one piece of top-level content that must be composited over the frame on top of everything else:
an image source (`CMilImageSource`, typically a redirected surface or a bitmap), the geometry that bounds it
(`CMilGeometryDuce`), and the transform from the content space to the device. It renders the content when new content
arrives (`AddNewContent`), keeps a "lifetime" clip (a CShape, accumulated from the content geometry, see `AddClipToLifetime`)
of the area the content has covered, and subtracts areas that were overdrawn by later content (`SubtractOverdraw`). When
the frame is rendered, `Render` draws the content through the drawing context (`FillShapeWithBitmap` with the identity
matrix, after pushing render options and the transform); `FullRender` redraws the whole lifetime area.

Used by the composition for the top layer (e.g. the Aero Peek / Flip3D / desktop-top content that must be drawn above the
window stack). Render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | (presumed) | |
| +0x08 | byte | m_hasNewContent | set by AddNewContent; cleared by Render and FullRender |
| +0x09 | byte | m_contentRendered | set after a successful Render; cleared by AddClipToLifetime |
| +0x10 | CMilImageSource* | m_source | AddRef'd content bitmap source (released when replaced) |
| +0x18 | CMilGeometryDuce* | m_geometry | AddRef'd content geometry (clip) |
| +0x20 | CMILMatrix (64 bytes) | m_transform | content-to-device transform copied from the caller (`AddNewContent`) |
| +0x60 | CBaseMatrix (64 bytes) | m_inverseTransform | `Invert(m_transform)` |
| +0xA0 | CShape* | m_lifetimeShape | accumulated lifetime clip (CShape, 296 bytes) of the covered area; NULL when none |

## Methods
### 0x7FF4E10B638 Render(CDrawingContext *ctx, MilRectF *bounds)
If `m_hasNewContent`: `GetShapeData(m_geometry, &shape)` (line 190 on failure); `RenderWorker(ctx, shape, bounds)` (line 194 on failure); on success `m_contentRendered = 1`, `m_hasNewContent = 0`.

### 0x7FF4E10B690 NewContentRendered()
If `m_contentRendered`: `AddClipToLifetime()`.

### 0x7FF4E10B6C0 SubtractOverdraw(const MilRectF *r)
If m_lifetimeShape is non-NULL: builds a CShape from the rectangle r (`CParallelogramFigure::Set`), then `CShapeBase::Combine(m_lifetimeShape, rectShape, op = 3 (subtract), out, &m_transform, tolerance = 0.25)`; the result replaces m_lifetimeShape (or it is cleared when the result is empty). Allocation failure: E_OUTOFMEMORY.

### 0x7FF4E10EDB0 FullRender(CDrawingContext *ctx)
If `*(WORD*)(this+8)` (the content-dirty word) is set: `AddClipToLifetime()`. Clears `m_hasNewContent`. If m_lifetimeShape: `RenderWorker(ctx, m_lifetimeShape, NULL)`.

### 0x7FF4E11C5E0 AddNewContent(CMilImageSource *src, CMilGeometryDuce *geom, const CMILMatrix &xf)
Replaces m_source (AddRef new, release old), m_geometry (same), copies `xf` into m_transform, `m_inverseTransform = Invert(xf)`, sets m_hasNewContent = 1.

### 0x7FF4E11CCAC AddClipToLifetime()
If m_lifetimeShape is NULL: creates an empty CShape (line 138/144 on failure). `GetShapeData(m_geometry, &shape)` (line 141). Combines the lifetime shape with the content shape (`CShapeBase::Combine(lifetime, shape, op 0 = union, out, NULL matrix, 0.25)`); the result replaces the lifetime shape; m_contentRendered = 0. The content geometry (m_geometry) is released.

### 0x7FF4E11CE30 RenderWorker(CDrawingContext *ctx, CShapeBase *shape, MilRectF *outBounds)
1. `bounds = shape->vt[11](&r, m_transform)` (the shape's bounds under the content transform; line 266 on failure).
2. `m_source->vt[14](&bitmap)` (GetBitmap; line 268 on failure). If no bitmap: returns.
3. `ctx->PushRenderOptions({flags=0x10, interp=0, ...})` (interpolation option, see CDrawingContext.md), line 284 on failure.
4. `ctx->PushTransform(&m_transform, multiply=0)`.
5. `ctx->vt[15]()` (ApplyRenderState), then `ctx->FillShapeWithBitmap(bitmap, &IdentityMatrix, shape, effects=NULL, flags=1, ...)`.
6. `ctx->PopTransform()`; `ctx->PopRenderOptions()`.
Returns the HRESULT; `*outBounds = bounds`.

## Constants
- Line numbers: 138, 141, 144 (AddClipToLifetime), 190, 194 (Render), 266, 268, 284 (RenderWorker).
- Combine tolerance 0.25 for both union and subtract.
- Render option flag 0x10 (interpolation mode present) with value 0.

## Relationships
- Uses CDrawingContext (PushRenderOptions, PushTransform, FillShapeWithBitmap, PopTransform, PopRenderOptions, ApplyRenderState), CShapeBase::Combine and CShape (group 8), CMilImageSource (group 3), CMilGeometryDuce (group 3), CParallelogramFigure.
- Owner: the composition's top-level content code (group 2/3).

## Open questions
1. The vtable: whether CComposeTop has a vtable (the first field is not written by the functions shown). Check the `new` site.
2. The option byte values pushed in RenderWorker (`v15[0]=16`, `v15[1]=0`): read as the MilRenderOptions flags 0x10 (interp present) and interpolation 0 (NearestNeighbor, WPF). Confirm the struct against CDrawingContext::PushRenderOptions.
3. The meaning of the content-dirty WORD at +0x08 in FullRender (the two bytes +0x08 and +0x09 are read together); confirm with the asm at 0x7FF4E10EDB0.

## Re-implementation (layer 9)
The stub of layer 8 is replaced. The bounds in `RenderWorker` are `GetTightBounds(rc, matrix, 0.0, false, true)`. Checked by the `glass` and `glassdirty` scenes against the original on the VM.

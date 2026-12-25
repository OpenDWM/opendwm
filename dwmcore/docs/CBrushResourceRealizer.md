# CBrushResourceRealizer

**Base:** `CBrushRealizer` (CBrushRealizer.md) · **Implements:** the realizer vtable (EnsureRealization, FreeRealizationResources, GetRealizedEffectsNoRef, GetRealizedBrushNoRef) · **Size:** 0x68 bytes (104), from `CBrushRealizer::CreateResourceRealizer` (0x7FF4E0DF610)
**Source:** export/classes/CBrushResourceRealizer.c (6 functions)

## Purpose
Realizes a CMilBrushDuce resource (a brush from the MIL resource graph: solid, gradient, image, tile, visual brush) into
a CMILBrush for one draw call. `EnsureRealization` fills the brush context with the brush's transform and the caller's
parameters, asks the brush to realize itself (`CMilBrushDuce::GetBrushRealizationNoRef`), records the realized brush,
swaps in an internal intermediate if the brush has a meta intermediate, and folds the context's extra matrix into the
brush transform. The realized brush's opacity is applied through an alpha-scale effect list.

## Field layout (adds to CBrushRealizer)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x58 | CMilBrushDuce* | m_brush | the brush resource (not AddRef'd here; it is kept alive by the resource graph) |
| +0x60 | IMILEffectList* | m_effects | opacity effect list (AddRef'd); created on demand by GetRealizedEffectsNoRef |

## Methods
### 0x7FF4E0CBBF8 EnsureRealization(uint display, DisplayId d, BrushContext *ctx, const CContextState *cs, DXGI_FORMAT fmt, bool, ColorSpace cs2, IRenderTargetCreator *creator)
(The pseudocode signature has the brush context in the second parameter; the first parameter is the realizer.)
1. The fifth argument `a5` is a brush data record (a `__m128i` array; `a5[21]` = 16-byte rectangle, `a5[22].u64[0]` = a pointer to an object whose DWORD at +96 is an id, `a5[22].u64[1]` = a 64-byte CBaseMatrix). `ctx->flag00 == 0` (top-level context) → copy the 64-byte matrix to `ctx+4` and the 16-byte rectangle to `ctx+184`. Always `ctx+220 = *(a5[22].u64[0] + 96)`, `ctx+224 = creator (a9)`, `ctx+232 = display`.
2. `ctx+132 = 0`; `ctx+68` = identity (the extra matrix that later gets multiplied into `ctx+4`).
3. `FreeRealizationResources()` (vt slot 5, the previous realization is released).
4. `CMilBrushDuce::GetBrushRealizationNoRef(brush, ctx, display, fmt?, flag, &realized)`; failure line 720 (0x2D0).
5. `SetRealizedBrush(realized, keepMeta=0)`.
6. `ReplaceBrushMetaIntermedateWithInternalIntermediate(ctx, display, d)` (line 729 on failure).
7. If `ctx->flag00 == 0 && ctx->flag132`: `ctx+4 = ctx+4 × ctx+68` (CBaseMatrix::Multiply): the context's extra matrix is applied to the brush transform.
Returns the HRESULT.

### 0x7FF4E0CBDBC FreeRealizationResources()
`CBrushRealizer::FreeRealizationResources()` then `brush->vt[14]` on the owner (CMilBrushDuce "free" call at +0x70).

### 0x7FF4E0CBE50 GetRealizedEffectsNoRef(IMILEffectList **out)
1. `alpha = GetOpacityFromRealizedBrush()` (1.0 for non-bitmap brushes, else the brush opacity).
2. If alpha == 1.0: `*out = NULL`, return S_OK.
3. Else, if m_effects is NULL: `MILCreateEffectList(&m_effects)` (line 802 on failure).
4. `m_effects->vt[5]()` (Clear) then `m_effects->vt[3](CLSID_MILEffectAlphaScale, 4 bytes, &alpha)` (Add; line 828 on failure).
5. `*out = m_effects` (no AddRef).

### 0x7FF4E0DF67C CBrushResourceRealizer(CMilBrushDuce *brush)
`CBrushRealizer()`; m_effects = NULL; m_brush = brush.

### 0x7FF4E0DF5B8 ~CBrushResourceRealizer()
Releases m_effects, then `~CBrushRealizer()`.

### 0x7FF4E0CBAEC GetRealizedBrushNoRef(bool create) (thunk)
Forwards to CBrushRealizer::GetRealizedBrushNoRef.

## Constants
- Line numbers: 720, 729 (EnsureRealization); 802, 828 (effects).
- `CLSID_MILEffectAlphaScale` (single float parameter).

## Relationships
- Created by CBrushRealizer::CreateResourceRealizer (from CDrawingContext::GetBrushRealizer via `GetTypeSpecificResource<CMilBrushDuce>`).
- Uses CMilBrushDuce (group 3: GetBrushRealizationNoRef), CEffectList (CEffectList.md), CBrushRealizer.
- The brush context `ctx` is `CDrawingContext+0x430` (BrushContext, see CDrawingContext.md).

## Open questions
1. The BrushContext field offsets used here (+0, +4, +68, +132, +184, +220, +224, +232) are inferred from this and the intermediate realizers (CBrushIntermediateRealizer.md). Verify with the BrushContext definition (group 3/7).
2. The brush-side offsets (brush+0x…: transform, bounds, id at +96) are not named; check CMilBrushDuce.md.

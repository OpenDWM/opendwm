# CImmediateBrushRealizer

**Base:** `CBrushRealizer` (see CBrushRealizer.md) · **Implements:** `LocalMILObject<CImmediateBrushRealizer>` (vtable with `EnsureRealization`, `RestoreMetaIntermediates`, `GetRealizedEffectsNoRef`) · **Size:** 0x68 bytes (104), from `CreateNullBrush` / the immediate path in CDrawingContext
**Source:** export/classes/CImmediateBrushRealizer.c (10 functions)

## Purpose
A realizer whose brush and effects are set by the caller rather than realized from a resource. It is used for:
- solid colours (`SetSolidColorBrush`, e.g. DrawRectangle(colour), DrawGlass colour path, debug translucency);
- an arbitrary CMILBrush with an optional effect list (`SetMILBrush`, used by FillShapeWithBitmap for bitmap brushes and by DrawLayer);
- the NullBrush of bounds-measuring targets (`CreateNullBrush`, CDrawingContext+0x3E0), which realizes to nothing.

It also re-points the brush's meta intermediate (CMetaBitmapRenderTarget sub-target) to an internal intermediate when the
realization is replayed (`ReplaceEffectMetaIntermedateWithInternalIntermediate`).

## Field layout (adds to CBrushRealizer, which uses +0x00..+0x58)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x58 | object* | m_effectMeta | effect meta intermediate (IMILEffectList-related meta render target entry); put back by PutBackEffectMetaIntermediate |
| +0x60 | IMILEffectList* | m_effects | effect list (AddRef'd, `SetEffect`); `GetRealizedEffectsNoRef` returns it |

The colour holder at +0x30 and the embedded solid at +0x10 are the CBrushRealizer ones.

## Methods
### 0x7FF4E0BE640 CImmediateBrushRealizer()
`CBrushRealizer()`, then m_effectMeta = NULL, m_effects = NULL.

### 0x7FF4E0BA500 ~CImmediateBrushRealizer()
Releases m_effects (vt+0x10 Release), then `~CBrushRealizer()`.

### 0x7FF4E0EC570 SetSolidColorBrush(const D3DCOLORVALUE *c)
Stores the colour into the colour holder (+0x30, vt slot 5); `SetRealizedBrush(embedded solid at +0x10, keepMeta = 1)`; m_effects = NULL (no effect list for solid colours).

### 0x7FF4E0BD9FC SetMILBrush(CMILBrush *brush, IMILEffectList *effects, bool keepMeta)
`SetRealizedBrush(brush, keepMeta)` then `SetEffect(effects, keepMeta)`.

### 0x7FF4E0BDA3C SetEffect(IMILEffectList *e, bool keepMeta)
m_effects = e (AddRef). If `!keepMeta` and `e->vt[14]` (GetTotalResourceCount) returns 1, it fetches resource 0 with `e->vt[15](0, &res)` (GetResource) and queries `IID_CMetaBitmapRenderTarget` on it into m_effectMeta.

### 0x7FF4E0BD9B8 RestoreMetaIntermediates()
`CBrushRealizer::RestoreMetaIntermediates()` then `PutBackEffectMetaIntermediate()`.

### 0x7FF4E0BD9D8 PutBackEffectMetaIntermediate()
If m_effects is set and m_effectMeta is set: `m_effects->vt[16](0, meta_ref)` (hand the meta back), Release m_effectMeta, clear it.

### 0x7FF4E0BAD8C GetRealizedEffectsNoRef(IMILEffectList **out)
`*out = m_effects` (no AddRef), returns S_OK.

### 0x7FF4E0BEF20 EnsureRealization(uint display, DisplayId d, BrushContext *ctx, const CContextState *cs, DXGI_FORMAT, bool, ColorSpace, IRenderTargetCreator *creator)
- `display == -1` → 0.
- `ReplaceBrushMetaIntermedateWithInternalIntermediate(ctx, display, d)` (line 1002 on failure).
- `ReplaceEffectMetaIntermedateWithInternalIntermediate(display, d)` (line 1006 on failure).
The realization itself is done by the caller (solid colour or the brush passed to SetMILBrush); this only swaps the meta intermediates.

### 0x7FF4E0BEFA0 ReplaceEffectMetaIntermedateWithInternalIntermediate(uint display, DisplayId d)
If m_effectMeta: `CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRef(meta, display, d, &rt, &x)`; `rt->vt[12](&bitmap)` (GetBitmap); `m_effects->vt[16](0, bitmap)` (set the internal intermediate on the effect list); on success the meta slot is released. Errors: DoStackCapture with lines from the function.

### 0x7FF4E0BE640 (constructor) and 0x7FF4E0BE674 (base)
See CBrushRealizer.md.

## Constants
- Realization line numbers: 1002, 1006 (EnsureRealization); `IID_CMetaBitmapRenderTarget`.

## Relationships
- Created by CDrawingContext (NullBrush at +0x3E0; FillShapeWithBitmap, DrawLayer, DrawRectangle colour path, DrawGlass colour path, DrawShape translucency).
- Uses CBrushRealizer, CMILBrushSolid, CMetaBitmapRenderTarget (group 5), IMILEffectList / CEffectList (CEffectList.md).

## Open questions
1. The effect-list slots used here are IMILEffectList slots 14-16 (CEffectList.md, vtables.txt): GetTotalResourceCount, GetResource, ReplaceResource. Confirm before implementing the meta swap.
2. SetEffect treats a total resource count of exactly 1 as "realized as a meta target"; the meaning (one meta render target) needs group 5 confirmation.

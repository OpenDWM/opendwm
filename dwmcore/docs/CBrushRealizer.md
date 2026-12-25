# CBrushRealizer

**Base:** `CMILRefCountBase` (vptr +0x00, refcount +0x08) · **Implements:** the realizer interface used by CDrawingContext (`GetRealizedBrushNoRef`, `FreeRealizationResources`, `GetOpacityFromRealizedBrush`, `RestoreMetaIntermediates`, `GetRealizedEffectsNoRef`, `EnsureRealization`) · **Size:** 0x68 bytes (104), from `CreateResourceRealizer` and `CreateNullBrush` (`Alloc(104)`, 0x7FF4E0DF610 / 0x7FF4E0E4B80)
**Source:** export/classes/CBrushRealizer.c (12 functions); the subclasses are in CImmediateBrushRealizer.c, CBrushResourceRealizer.c, CBrushIntermediateRealizer.c

## Purpose
A brush realizer turns a brush (a CMilBrushDuce resource or a plain colour) into a CMILBrush the render target can draw
with, for one draw call. It is the link between CDrawingContext's brush handling (`GetBrushRealizer`) and the realization
machinery: the realized brush (solid, bitmap, gradient, or an intermediate bitmap), the effect list that carries the
brush opacity, and the "meta intermediate" render target entry that caches the realized surface.

Subclasses: CImmediateBrushRealizer (brush and effects set directly; solid colours, layers, the NullBrush of bounds
targets), CBrushResourceRealizer (realizes a CMilBrushDuce resource), and the CBrushIntermediateRealizer family (tile and
device-aligned intermediates). Created per draw call, released through vt+0x08 (Release) after FreeRealizationResources.
Render thread only.

## Field layout (CBrushRealizer part; pseudocode indices converted to bytes)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | CBrushRealizer vtable (see below) |
| +0x08 | uint32 | m_refCount | CMILRefCountBase |
| +0x10 | CMILBrushSolid (embedded, to +0x30) | m_solid | the solid brush used when the realizer carries a colour; constructed with `CMILBrushSolid(0)` |
| +0x30 | colour holder (object with vtable; slot +0x28 = set colour) | m_colour | set by SetSolidColorBrush; constructed as {0,0,0,0} |
| +0x48 | CMILBrush* | m_realizedBrush | AddRef'd realized brush; returned by GetRealizedBrushNoRef |
| +0x50 | CMILBrush* | m_metaIntermediate | "brush meta intermediate" (cached sub-render-target entry); released by PutBackBrushMetaIntermediate |
| +0x58 | subclass | (subclass slot 1) | CImmediateBrushRealizer: effect meta-intermediate; CBrushResourceRealizer: CMilBrushDuce* (not AddRef'd) |
| +0x60 | IMILEffectList* | (subclass slot 2) | effect list carrying the brush opacity (AddRef'd); CImmediateBrushRealizer: its effects; CBrushResourceRealizer: opacity effects |

Size 0x68 covers the subclass slots.

## Vtable
Slots called by CDrawingContext (the realizer is used through its vtable):
| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting destructor |
| 1 | +0x08 | Release (CMILRefCountBase) |
| 2 | +0x10 | EnsureRealization (subclass; CBrushResourceRealizer 0x7FF4E0CBBF8, CImmediateBrushRealizer 0x7FF4E0BEF20) |
| 3 | +0x18 | RestoreMetaIntermediates (CBrushRealizer 0x7FF4E0BC874 → PutBackBrushMetaIntermediate) |
| 4 | +0x20 | (free-resources / restore helper) |
| 5 | +0x28 | FreeRealizationResources (0x7FF4E0CBDE0) |
| 6 | +0x30 | GetRealizedBrushNoRef() (0x7FF4E149B30, no AddRef) |
| 7 | +0x38 | GetRealizedBrushNoRef(bool create) (0x7FF4E0BB1AC) |
| 8 | +0x40 | GetRealizedEffectsNoRef(IMILEffectList **) (subclass) |

The slot numbers 2-8 are read from the pseudocode offsets (`+16`..`+64` of the vtable); the names are from the
functions the vtable points to (see the vtables.txt entries for `CBrushResourceRealizer` and `CImmediateBrushRealizer`).

## Methods
### 0x7FF4E0BE674 CBrushRealizer()
CMILRefCountBase ctor; constructs m_solid = CMILBrushSolid(0); calls `m_colour.SetColour({0,0,0,0})`; m_realizedBrush = NULL, m_metaIntermediate = NULL.

### 0x7FF4E0BA44C ~CBrushRealizer()
Releases the m_metaIntermediate (vt+0x10 of the CMILBrush, line not stated), then destroys m_solid and the CMILRefCountBase.

### 0x7FF4E0BB104 SetRealizedBrush(CMILBrush *brush, bool keepMeta)
Clears m_metaIntermediate (releasing it), stores `brush` (AddRef) into m_realizedBrush (releasing the old one). If `!keepMeta`, `brush` is a bitmap-type brush (`brush->vt[3]() == 3`) and a meta render target creator is available, the meta slot receives the `IID_CMetaBitmapRenderTarget` interface from the owning render target creator (`+0xA8` of the composition, `(creator->vt[?])(IID_CMetaBitmapRenderTarget, +0x50)`).

### 0x7FF4E0BB1AC GetRealizedBrushNoRef(bool create)
Returns m_realizedBrush; if it is NULL and `create` is set, returns the embedded colour brush (`this+0x10` solid, when `this+0x10` is non-null).

### 0x7FF4E0BB1C0 ReplaceBrushMetaIntermedateWithInternalIntermediate(BrushContext *ctx, uint display, DisplayId d)
If m_metaIntermediate is set: `CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRef(meta, display, d, &rt, ctx+68)`, then `rt->vt[12](&bitmap)`; the meta bitmap is swapped for the internal one, and if the context matrix (ctx+68) is not identity, `ctx+132 = 1` (the brush transform must be multiplied into the context later). Errors: DoStackCapture with the function's own line numbers.

### 0x7FF4E0BC874 RestoreMetaIntermediates() / 0x7FF4E0BC87C PutBackBrushMetaIntermediate()
If m_metaIntermediate is set: hands the meta bitmap back to its owning meta render target (`owner+0xA8`-style reference, Release on the owner and `owner[96]` count update), clears m_metaIntermediate.

### 0x7FF4E0CBEF0 GetOpacityFromRealizedBrush()
Returns 1.0 when there is no realized brush or its type (`vt[3]()`) is not 3; otherwise the float at `brush+0xE8` (232), the brush opacity.

### 0x7FF4E0DF610 CreateResourceRealizer(CMilBrushDuce *brush, CBrushRealizer **out) (static)
Allocates 104 bytes, constructs a CBrushResourceRealizer(brush). Failure: E_OUTOFMEMORY, line 0x79 (121).

### 0x7FF4E0E4B80 CreateNullBrush(CBrushRealizer **out) (static)
Allocates 104 bytes and constructs a CImmediateBrushRealizer (`LocalMILObject<CImmediateBrushRealizer>` vtable). Used as the NullBrush of CDrawingContext. Failure line 0xF5 (245).

### 0x7FF4E0CBDE0 FreeRealizationResources()
Calls the subclass's slot-4 cleanup, releases m_realizedBrush and sets it to NULL.

## Constants
- Brush type code 3 (`CMILBrush::GetType`) = bitmap / meta brush; its opacity is the float at brush+0xE8.
- Realizer size 104 bytes.
- E_OUTOFMEMORY 0x8007000E on creation failures.

## Relationships
- Created by CDrawingContext::GetBrushRealizer and by the draw operations (FillShapeWithBitmap, DrawGlyphRun, DrawGlass colour path, DrawLayer, DrawRectangle).
- Subclasses: CImmediateBrushRealizer, CBrushResourceRealizer, CBrushIntermediateRealizer (+ViewportAligned/DeviceAligned).
- Uses CMILBrushSolid (CMILBrushSolid.md), CMetaBitmapRenderTarget (group 5), CMILBrush (group 6/7), CEffectList (CEffectList.md).

## Open questions
1. The vtable slot layout (2-8) is inferred from the pseudocode offsets; confirm with the vtables.txt entries of CBrushResourceRealizer / CImmediateBrushRealizer, which list the overrides.
2. The meaning of the value 3 for the brush type and of brush+0xE8 (232) as the opacity: take the enum from the CMILBrush group (group 7) before re-implementing.
3. The owning render-target-creator offset used by SetRealizedBrush (`+0xA8`) is taken from the composition layout; confirm in group 2.

## Re-implementation (layer 9)
`BrushContext` is 0xF0 bytes, filled by `Init2D` / `Init3D`. `CBrushRealizer::CreateResourceRealizer` lives in `CBrushResourceRealizer.cpp`.

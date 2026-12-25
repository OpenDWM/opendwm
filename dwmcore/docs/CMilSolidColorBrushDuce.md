# CMilSolidColorBrushDuce

**Base:** `CMilBrushDuce` (→ `CMilSlaveResource`); secondary `CMILBrushSolid` (the realisation interface, at +0x40 region) · **Implements:** `CMILBrushSolid` (realised solid brush) · **Size:** 0xA0 bytes (160) (factory type 0x30, `AllocClear(160)`, `CResourceFactory.md`; dtor 0x7FF4E0F1DF4)
**Source:** export/classes/CMilSolidColorBrushDuce.c (8 functions). Command: opcode 139 (`MILCMD_SOLIDCOLORBRUSH`, 48 bytes; udwm `CRectangleInstruction::SetSolidFill`, `CDrawNineGridInstruction`).

## Purpose
A solid colour brush: an RGBA colour (`MilColorF`) with an opacity, each optionally animated, and optional transforms. The factory-level constant brush used by udwm for flat fills and by `CreateFromColor` (used by `EndBoundingFrame` for the white bounding rectangle, `CMilSlaveRenderData.md`).

## Command layout (opcode 139, udwm `MILCMD_SOLIDCOLORBRUSH`)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (139) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `double` | Opacity |
| +0x10 | `MilColorF` (16 B) | Color (r, g, b, a) |
| +0x20 | `HMIL_RESOURCE` | hOpacityAnimations (double value, type 28) |
| +0x24 | `HMIL_RESOURCE` | hTransform (type 38) |
| +0x28 | `HMIL_RESOURCE` | hRelativeTransform (type 38) |
| +0x2C | `HMIL_RESOURCE` | hColorAnimations (colour value, type 29) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | `CMilSlaveResource` (flags +0x18: bit0 realisation dirty) |
| +0x20 | `CMILBrushSolid` (secondary, realisation cache) | | the realised brush object (not traced) |
| +0x30 | `double` | m_opacity | from `cmd+8` |
| +0x38 | `CMilSlaveResource*` | m_pOpacityAnim | double value (type 28), registered |
| +0x40 | `CMilSlaveResource*` | m_pTransform | transform (type 38), registered |
| +0x48 | `CMilSlaveResource*` | m_pRelativeTransform | transform (type 38), registered |
| +0x50 | `float[4]` | m_color | `MilColorF` from `cmd+16` (16 bytes) |
| +0x60 | `CMilSlaveResource*` | m_pColorAnim | colour value (type 29), registered |
| +0x68..+0x9F | | realisation caches | not traced |
| +0xA0 | | (end) | sizeof 0xA0 |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0D3B08; `t == 48 || t == 47`), slot 7 `UnRegisterNotifiers` (0x7FF4E0F1764), slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetRealizer` (base), slot 12 `IsConstantOpaque` (0x7FF4E148CA0), slot 15 `GetBrushRealizationInternal` (0x7FF4E0F2F38).

## Methods
### 0x7FF4E0F3A50 `ProcessUpdate(handles, cmd)` (opcode 139, 48 bytes)
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_opacity = cmd+8`.
3. `hOpacityAnim = cmd+32`: non-zero → `GetResource(handles, h, 28)` (typed); missing → `0x88980403`, error exit. Else NULL.
4. `hTransform = cmd+36` and `hRelativeTransform = cmd+40`: each non-zero → `GetResource(handles, h, 38)` (typed transform category). Missing → error exit.
5. `m_color = cmd+16` (16 bytes).
6. `hColorAnim = cmd+44`: non-zero → `GetResource(handles, h, 29)`. Missing → error exit.
7. `RegisterNotifiers(handles)`; failure → error exit. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0F3B0C `RegisterNotifiers(handles)`: `RegisterNotifier` on the opacity animation, transform, relative transform and colour animation (NULL-safe).
### 0x7FF4E0F1764 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the four sources; NULL.
### 0x7FF4E148CA0 `IsConstantOpaque()`: true when there is no colour animation (`m_pColorAnim == NULL`), `m_opacity == 1.0`, `m_color.a == 1.0` and no transform (`m_pTransform == NULL`). (The opacity animation check is part of the condition in the pseudocode; the pattern is "constant and fully opaque".)
### 0x7FF4E0F2F38 `GetBrushRealizationInternal(ctx, DXGI_FORMAT, bool, ColorSpace, CMILBrush **out)`
Synchronises the animated values (`opacity` and colour from the `TMilSlaveValue` anims, +0x20 values), premultiplies the colour by the opacity, converts to the requested colour space and returns the realised `CMILBrushSolid`. Body not traced in full.
### 0x7FF4E14D7C4 `CreateFromColor(CMilSolidColorBrushDuce **out, CComposition *comp, const D3DCOLORVALUE *color)` (static)
Allocates a brush (`Alloc(160)`, `CMILCOMBase` ctor, the `CMILBrushSolid` secondary constructed with `(0)` ), sets the colour and opacity 1.0, returns it through `*out` with refcount 1. Failure → `E_OUTOFMEMORY`, `DoStackCapture(hr, 0x44)`. Used by the bounding-frame code (`CMilSlaveRenderData::EndBoundingFrame`).
### 0x7FF4E0F1DF4 `~CMilSolidColorBrushDuce()`: release the realisation (`CMILBrushSolid` dtor), `UnRegisterNotifiers`, base dtor.

## Constants
- Opcode 139; payload 48 bytes.
- Types: 28 (double), 29 (colour), 38 (transform category), 47/48 (brush).
- Errors: `0x88980403` (missing animation/transform handles), `E_OUTOFMEMORY` (CreateFromColor), `DoStackCapture` lines 0x44 and the error exits.

## Relationships
- Base: `CMilBrushDuce`.
- Uses: `TMilSlaveValue<double>` and `<D3DCOLORVALUE>` (`TMilSlaveValue.md`), `CMILBrushSolid` (realisation), transforms (`CMilTransformDuce`).
- Used by: `CDrawingContext::DrawRectangle`/`DrawGeometry`/`DrawGlyphRun` (brush argument), `CMilSlaveRenderData::EndBoundingFrame`, udwm `CRectangleInstruction::SetSolidFill`.

## Open questions
1. `GetBrushRealizationInternal`'s colour-space conversion and premultiplication order were not traced.
2. The offset of the `CMILBrushSolid` secondary base (the realisation cache) inside the object is not confirmed; the factory calls the `CMILBrushSolid` ctor for the constant brush (0x30 leaf).

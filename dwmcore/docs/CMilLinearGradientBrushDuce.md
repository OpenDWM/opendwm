# CMilLinearGradientBrushDuce

**Base:** `CMilGradientBrushDuce` (template family, `CMILBrushLinearGradient` interface) → `CMilBrushDuce` → `CMilSlaveResource` · **Implements:** `CMILBrushLinearGradient` (realisation) · **Size:** 0x1E8 bytes (488) (factory type 0x32, `AllocClear(488)`, `CResourceFactory.md`; dtor 0x7FF4E152144)
**Source:** export/classes/CMilLinearGradientBrushDuce.c (11 functions), export/classes/CMilGradientBrushDuce.c (3 functions, template bodies instantiated for the linear brush: `IsConstantOpaqueInternal`, `GetGradientColorData`, `GetSolidColorRealization`). Command: opcode 140 (`MILCMD_LINEARGRADIENTBRUSH`, 0x54-byte header + 24-byte stops; `udwm/docs/udwm.md` §5 table).

## Purpose
A linear gradient brush: start and end points (in the brush's coordinate space), a list of colour stops (`{double offset; MilColorF color}`, 24 bytes each) and spread, interpolation and mapping modes, each optionally animated. udwm uses it for the glass/afterglow fills and the Flip3D reflections.

## Command layout (opcode 140, `MILCMD_LINEARGRADIENTBRUSH`; header 0x54, stops follow)
From `udwm/docs/udwm.md` §5 (WPF names, verified against the code at the offsets noted):

| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (140) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `double` | Opacity (copied to +0x50) |
| +0x10 | `MilPoint2D` (16 B) | StartPoint (copied to +0xA8) |
| +0x20 | `MilPoint2D` (16 B) | EndPoint (copied to +0xC0) |
| +0x30 | `HMIL_RESOURCE` | hOpacityAnimations (type 28) |
| +0x34 | `HMIL_RESOURCE` | hTransform (type 38) |
| +0x38 | `HMIL_RESOURCE` | hRelativeTransform (type 38) |
| +0x3C | `UINT` | ColorInterpolationMode |
| +0x40 | `UINT` | MappingMode |
| +0x44 | `UINT` | SpreadMethod |
| +0x48 | `UINT` | GradientStopsSize (bytes of stop data; multiple of 24) |
| +0x4C | `HMIL_RESOURCE` | hStartPointAnimation (type 30, point) |
| +0x50 | `HMIL_RESOURCE` | hEndPointAnimation (type 30, point) |
| +0x54 | | stop array: `GradientStopsSize` bytes of `{double offset; MilColorF color}` |

## Field layout (from the pseudocode; offsets are byte offsets in the object)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | base (`CMilBrushDuce`) | | |
| +0x50 | `double` | m_opacity | from `cmd+8` |
| +0x58 | `CMilSlaveResource*` | m_pOpacityAnim | double value, registered |
| +0x60 | `CMilSlaveResource*` | m_pTransform | registered |
| +0x68 | `CMilSlaveResource*` | m_pRelativeTransform | registered |
| +0x70 | `DWORD` | m_colorInterpolation | `cmd+0x3C` |
| +0x74 | `DWORD` | m_mappingMode | `cmd+0x40` |
| +0x78 | `DWORD` | m_spreadMethod | `cmd+0x44` |
| +0x7C | `DWORD` | m_stopsSize | `cmd+0x48` (bytes) |
| +0x80 | `BYTE*` | m_pStops | stop array (`HrAlloc`, copied from the stream) |
| +0xA8 | `MilPoint2D` (16 B) | m_startPoint | `cmd+0x10` |
| +0xB8 | `CMilSlaveResource*` | m_pStartPointAnim | point value, registered |
| +0xC0 | `MilPoint2D` (16 B) | m_endPoint | `cmd+0x20` |
| +0xD0 | `CMilSlaveResource*` | m_pEndPointAnim | point value, registered |
| +0x1E8 | | (end) | sizeof 0x1E8 |

The stop-list cache of the realisation (`CGradientColorData`) and the `CMILBrushLinearGradient` realisation are in the 0x1E8 object after +0xD8 (not traced in detail; see open questions).

## Vtable (concrete, selected)
Slot 6 `IsOfType` (0x7FF4E14AA4C; `t == 50 || t == 47`), slot 7 `UnRegisterNotifiers` (0x7FF4E14F100), slot 8 `OnChanged` (base), slot 9 `GetRealizer` (base), `HasRealizationContextChanged(ctx)` (0x7FF4E14AA6C), `IsConstantOpaque()` (0x7FF4E14ABAC), `NeedsBounds(ctx)` (0x7FF4E14ABB8), `GetBrushRealizationInternal` (0x7FF4E152194), `GetLinearGradientRealization(rect, …)` (0x7FF4E152344), `RealizeGradientPoints(rect, …)` (0x7FF4E152410).

## Methods
### 0x7FF4E14ED6C `ProcessUpdate(handles, cmd, data, cbData)` (opcode 140)
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_opacity = cmd+8`; `hOpacityAnim = cmd+0x30` → `GetResource(handles, h)` (missing → `0x88980403`, error exit with `DoStackCapture`).
3. `hTransform = cmd+0x34`, `hRelativeTransform = cmd+0x38` → `GetResource` (missing → error exit).
4. `m_colorInterpolation = cmd+0x3C`, `m_mappingMode = cmd+0x40`, `m_spreadMethod = cmd+0x44`.
5. `m_startPoint = cmd+0x10` (16 bytes); `hStartAnim = cmd+0x4C` → `GetResource` (type 30 category; missing → error exit).
6. `m_endPoint = cmd+0x20` (16 bytes); `hEndAnim = cmd+0x50` → `GetResource` (missing → error exit).
7. `m_stopsSize = cmd+0x48`: must be `≤ cbData` and a multiple of 24, else `0x88980403`; `m_pStops = HrAlloc(stopsSize)` and copy from `data`. Failure → error exit.
8. `RegisterNotifiers(handles)`; failure → error exit. `NotifyOnChanged(this, 0)`.

### 0x7FF4E14EFCC `RegisterNotifiers(handles)`: `RegisterNotifier` on the opacity animation, the two transforms, and the start and end point animations.
### 0x7FF4E14F100 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the same five sources; NULL.
### 0x7FF4E14ABAC `IsConstantOpaque()`: no opacity animation, `m_opacity == 1.0`, and every stop colour's alpha is 1.0 (the stop list is scanned).
### 0x7FF4E14AA6C `HasRealizationContextChanged(ctx)`: compares the context's transform/rect with the cached realisation key.
### 0x7FF4E14ABB8 `NeedsBounds(ctx)`: true when the spread method or the mapping mode requires the geometry bounds.
### 0x7FF4E152194 `GetBrushRealizationInternal(ctx, DXGI_FORMAT, bool, ColorSpace, CMILBrush **out)`: builds the realisation: synchronises the animated values, gets the gradient colour data (`GetGradientColorData<CMilLinearGradientBrushDuce>`, the stop table, from `CMilGradientBrushDuce.c`), realises the points (`RealizeGradientPoints`) and the linear gradient (`GetLinearGradientRealization`). Body not traced in full.
### 0x7FF4E152344 `GetLinearGradientRealization(const MilPointAndSizeD *bounds, CGradientColorData *, …)`: the linear gradient object for the bounds (the start/end points are mapped into the bounds when the mapping mode is relative).
### 0x7FF4E152410 `RealizeGradientPoints(const MilPointAndSizeD *bounds, MilPoint2F *…)`: the start and end points converted to the realisation space.
### Template bodies (`CMilGradientBrushDuce`):
- `GetGradientColorData<CMilLinearGradientBrushDuce>` (0x7FF4E1525E8): builds the `CGradientColorData` (stop offsets and colours; applies the colour interpolation mode).
- `GetSolidColorRealization(CGradientColorData *, CMILBrushSolid *)` (0x7FF4E153CF4): a gradient with one stop realises as a solid colour.
- `IsConstantOpaqueInternal<CMilLinearGradientBrushDuce>` (0x7FF4E14AAD0): the opacity check above.

## Constants
- Opcode 140; header 0x54 bytes; stop record 24 bytes (`double offset`, `MilColorF`).
- Type 50 (0x32) exact; 47 category.
- Animation types: 28 (opacity), 30 (points).
- Errors: `0x88980403` (missing handles, bad stop size), `HrAlloc` failure → `E_OUTOFMEMORY`, `DoStackCapture` at the error exits.

## Relationships
- Base: `CMilGradientBrushDuce` (template), `CMilBrushDuce`.
- Uses: `CGradientColorData` (gradient colour table), `CMILBrushLinearGradient` / `CMILBrushSolid` (realisations), `TMilSlaveValue` values (`TMilSlaveValue.md`), transforms.
- Used by: `CDrawingContext` drawing instructions (fills), udwm glass and reflection effects.

## Open questions
1. The realisation cache offsets (after +0xD8) and the `CGradientColorData` layout are not mapped here; they belong to `CGradientColorData.md` and the realisation classes.
2. The offsets +0x70..+0x7C (interpolation, mapping, spread, stop size) are taken from the pseudocode stores (`this[28]`, `this[29]`, `this[30]`, `this[31]`); confirm the exact order against the udwm table (the udwm table's +0x3C/+0x40/+0x44/+0x48 are the command offsets, not the object offsets).
3. The point animation type (30) is inferred from the `MilPoint2D` value resource; confirm with the udwm writer.

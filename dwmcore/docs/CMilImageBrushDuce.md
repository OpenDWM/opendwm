# CMilImageBrushDuce

**Base:** `CMilTileBrushDuce` (→ `CMilBrushDuce` → `CMilSlaveResource`) · **Implements:** image-brush realisation · **Size:** 0x220 bytes (544) (factory type 0x34, `AllocClear(544)`, constructed through `CMilTileBrushDuce`, `CResourceFactory.md`; dtor 0x7FF4E0E5984)
**Source:** export/classes/CMilImageBrushDuce.c (16 functions). Command: opcode 141 (`MILCMD_IMAGEBRUSH`, 148 bytes; udwm `CBitmapSource::CreateOrUpdateImageBrush`, `CDrawNineGridInstruction::Initialize`, `CCachedVisualImageBrushResource`; field table in `udwm/docs/udwm.md` §5).

## Purpose
A brush that paints an image source (bitmap, cached visual image, glyph or other `CMilImageSource`) tiled or stretched into a viewport, with a viewbox selecting the part of the source. Used for bitmaps in rectangles (nine-grid, `CDrawNineGridInstruction`), for cached visual images and for the desktop wallpaper-style fills. The image is the resource `hImageSource` (type 36 category, `CMilImageSource`).

## Command layout (opcode 141, `MILCMD_IMAGEBRUSH`, 148 bytes; udwm.md §5 table, checked against the code)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (141) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `double` | Opacity |
| +0x10 | `MilPointAndSizeD` (32 B) | Viewport |
| +0x30 | `MilPointAndSizeD` (32 B) | Viewbox |
| +0x50 | `double` | CacheInvalidationThresholdMinimum |
| +0x58 | `double` | CacheInvalidationThresholdMaximum |
| +0x60 | `HMIL_RESOURCE` | hOpacityAnimations (type 28) |
| +0x64 | `HMIL_RESOURCE` | hTransform (type 38) |
| +0x68 | `HMIL_RESOURCE` | hRelativeTransform (type 38) |
| +0x6C | `DWORD` | ViewportUnits (0 absolute, 1 relative to the bounding box) |
| +0x70 | `DWORD` | ViewboxUnits |
| +0x74 | `HMIL_RESOURCE` | hViewportAnimations (type 31) |
| +0x78 | `HMIL_RESOURCE` | hViewboxAnimations (type 31) |
| +0x7C | `DWORD` | Stretch (1 = Fill) |
| +0x80 | `DWORD` | TileMode |
| +0x84 | `DWORD` | AlignmentX (1 = centre) |
| +0x88 | `DWORD` | AlignmentY |
| +0x8C | `DWORD` | CachingHint |
| +0x90 | `HMIL_RESOURCE` | hImageSource (type 36) |

The code reads the same fields; the payload size is checked by the dispatcher (`CComposition`, opcode 141: 148 bytes).

## Field layout (object; the offsets are the pseudocode's)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x21F | `CMilTileBrushDuce` | base | colour key, source modifications at +0x34/+0x44/+0x54 |
| +0x178 | `double` | m_opacity | `cmd+8` (`this[47]`) |
| +0x180 | `CMilSlaveResource*` | m_pOpacityAnim | double value (type 28), registered |
| +0x188 | `CMilSlaveResource*` | m_pTransform | type 38, registered |
| +0x190 | `CMilSlaveResource*` | m_pRelativeTransform | type 38, registered |
| +0x1A0 | `MilPointAndSizeD` (32 B) | m_viewport | `cmd+0x10` |
| +0x1C0 | `CMilSlaveResource*` | m_pViewportAnim | type 31, registered |
| +0x1C8 | `MilPointAndSizeD` (32 B) | m_viewbox | `cmd+0x30` |
| +0x1E8 | `CMilSlaveResource*` | m_pViewboxAnim | type 31, registered |
| +0x208 | `double` | m_cacheMin | `cmd+0x50` (`this[65]`) |
| +0x210 | `double` | m_cacheMax | `cmd+0x58` (`this[66]`) |
| +0x218 | `CMilImageSource*` | m_pImageSource | `cmd+0x90` (type 36), registered (`this[67]`) |
| +0x3E0.. | `DWORD`s | viewport/viewbox units, stretch, tile mode, alignment, caching hint | `this[124..128]` (`+0x3E0`, `+0x3E4`, `+0x3E8`, `+0x3EC`, `+0x3F0`), copied from `cmd+0x6C..+0x8C` (the units pair in `this[124]`/`[125]`, the stretch/tile/align in `[126]`..`[128]`) |
| +0x220 | | (end) | sizeof 0x220 |

Note: the object is the 0x220 tile-brush base with the image-brush fields laid out above; the pseudocode's `this[N]` indices were converted to byte offsets. The DWORD group at +0x3E0 is partly inferred (see open questions).

## Vtable (concrete)
Slot 6 `IsOfType` (0x7FF4E0C7B1C; `t == 52 || t == 51 || t == 47`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E55F0), slot 8 `OnChanged` (base), `FreeRealizationResources` (0x7FF4E0CBE30), `HasRealizationContextChanged(ctx)` (0x7FF4E0CC1FC), `GetContentBounds(ctx, rect*)` (0x7FF4E0E9574), `DoesContainContent(int *)` (0x7FF4E0EE2C8), `GetTilePropertyResources(…)` (0x7FF4E0EE310), `GetContentToViewboxScale` (0x7FF4E0EE424), `GetBaseTile` (0x7FF4E0EE518), `GetBrushRealizationInternal` (0x7FF4E0EED14), `NeedsIntermediateSurfaceRealization` (0x7FF4E0EF340), `IsCachingEnabled()` (0x7FF4E0EF450), `DrawIntoBaseTile(ctx, rect, …)` (0x7FF4E152704).

## Methods
### 0x7FF4E0E56B0 `ProcessUpdate(handles, cmd)` (opcode 141, 148 bytes)
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_opacity = cmd+8`; `hOpacityAnim = cmd+0x60` → `GetResource(handles, h, 28)` (typed; missing → `0x88980403`, error exit).
3. `hTransform = cmd+0x64`, `hRelativeTransform = cmd+0x68` → `GetResource(…, 38)` (typed; missing → error exit).
4. `m_viewport = cmd+0x10`; `hViewportAnim = cmd+0x74` → `GetResource(…, 31)` (missing → error exit).
5. `m_viewbox = cmd+0x30`; `hViewboxAnim = cmd+0x78` → `GetResource(…, 31)` (missing → error exit).
6. Store the units, stretch, tile mode, alignment and caching hint DWORDs (`cmd+0x6C..+0x8C`) into the object's DWORD block.
7. `m_cacheMin = cmd+0x50`, `m_cacheMax = cmd+0x58`.
8. `hImageSource = cmd+0x90` → `GetResource(…, 36)` (missing → error exit).
9. `RegisterNotifiers(handles)`; failure → error exit. `NotifyOnChanged(this, 0)`.

### 0x7FF4E0E5884 `RegisterNotifiers(handles)`: `RegisterNotifier` on the opacity animation, transforms, viewport and viewbox animations and the image source.
### 0x7FF4E0E55F0 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the same sources; NULL.
### 0x7FF4E0CBE30 `FreeRealizationResources()`: releases the cached realisation (tile textures, intermediate surfaces, base tile).
### 0x7FF4E0CC1FC `HasRealizationContextChanged(ctx)`: compares the context's transform, device and DPI key with the last realisation.
### 0x7FF4E0E9574 `GetContentBounds(ctx, MilRectF *out)`: bounds of the content in the brush's space (the image's pixel bounds through the viewbox mapping).
### 0x7FF4E0EE2C8 `DoesContainContent(int *out)`: whether the image source has content in the viewbox.
### 0x7FF4E0EE424 `GetContentToViewboxScale(float *sx, float *sy)` and 0x7FF4E0EE518 `GetBaseTile(...)`: the base tile for tiled fills (the tile rectangle in brush space).
### 0x7FF4E0EED14 `GetBrushRealizationInternal(ctx, DXGI_FORMAT, bool, ColorSpace, CMILBrush **out)`: realises the image into a tile texture (`DrawIntoBaseTile` for the tile content) and returns the realised brush. Body not traced in full.
### 0x7FF4E152704 `DrawIntoBaseTile(ctx, rect, …)`: draws the image source into the base tile using the viewbox mapping.
### 0x7FF4E0EF340 `NeedsIntermediateSurfaceRealization(ctx, …)`: true when the tile must be drawn to an intermediate surface (tiling with a non-identity transform, or a stretch that needs resampling).
### 0x7FF4E0EF450 `IsCachingEnabled()`: whether the caching hint allows caching the realisation.
### 0x7FF4E0C7B1C `IsOfType(t)`: `t == 52 || t == 51 || t == 47`.
### 0x7FF4E0E5984 `~CMilImageBrushDuce()`: releases the realisation resources, `UnRegisterNotifiers`, base dtor.

## Constants
- Opcode 141; payload 148 bytes. Source-image category 36 (`CMilImageSource`).
- Animation types: 28 (opacity), 31 (rectangles), transform category 38.
- Stretch value 1 = Fill; alignment 1 = centre; viewport/viewbox units 0 = absolute, 1 = relative to the bounding box (udwm table).
- Exact type 52 (0x34).
- Errors: `0x88980403` (missing handles), `DoStackCapture` at the error exits.

## Relationships
- Base: `CMilTileBrushDuce`, `CMilBrushDuce`.
- Image: `CMilImageSource` (`CMilImageSource.md`) and the bitmap classes (`CMilSlaveBitmap`, `CMilCachedVisualImageDuce`).
- Used by: `CDrawingContext` (`DrawRectangle`/`DrawGeometry` fills), `CMilSlaveRenderData` (rectangles, instruction 109/110), udwm `CBitmapSource::CreateOrUpdateImageBrush`, `CDrawNineGridInstruction::Initialize`, `CCachedVisualImageBrushResource`.

## Open questions
1. The DWORD block at +0x3E0..+0x3F0 is inferred from `this[124..128]` stores; confirm the exact mapping (units pair, stretch, tile mode, alignment, caching hint) against the asm of `ProcessUpdate` (0x7FF4E0E56B0).
2. Several realisation functions (`GetBrushRealizationInternal`, `DrawIntoBaseTile`, `GetBaseTile`) are only summarised here.
3. The DWORD `this[125]` store from the cmd at +0x6C may be the viewbox units rather than the viewport units; the udwm field order is viewport then viewbox.

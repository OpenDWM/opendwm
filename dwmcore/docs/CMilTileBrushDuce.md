# CMilTileBrushDuce

**Base:** `CMilBrushDuce` → `CMilSlaveResource` · **Implements:** tile-brush realisation (`CBrushRealizer` family) · **Size:** 0x220 bytes (544). This is the **constructor base** of the image brush: the factory (type 0x34, `AllocClear(544)`) calls `CMilTileBrushDuce(CComposition*)` and then installs the `CMilImageBrushDuce` vtable (`CResourceFactory.md`). The tile brush itself is not creatable (type 0x33 → error).
**Source:** export/classes/CMilTileBrushDuce.c (10 functions). Vtable `CMilImageBrushDuce` at run time. Command for the source-modification part: opcode 26 (`MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS`, 20 bytes).

## Purpose
The shared part of tiled brushes: source modifications (colour key, flags), the caching parameters (`SetupCachingParameters`, `GetContentToViewboxScale`), tile property values (`GetTilePropertyCurrentValues`), and the realisation resources (`FreeRealizationResources`). `CMilImageBrushDuce` (`CMilImageBrushDuce.md`) adds the image source and the viewport/viewbox fields.

## Command layout (opcode 26, `MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS`)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (26) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `DWORD` | SourceModifications flags (`MilSourceModification`; bit1 = colour key) |
| +0x0C | `DWORD` | ColorKeyLow (MilColorB sRGB) |
| +0x10 | `DWORD` | ColorKeyHigh (MilColorB sRGB) |

## Field layout (tile-brush part)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | base (`CMilBrushDuce`) | | |
| +0x34 | `D3DCOLORVALUE` (16 B) | m_colorKeyLow | `Convert_MilColorB_sRGB_To_MilColorF_scRGB(cmd+12)` |
| +0x44 | `D3DCOLORVALUE` (16 B) | m_colorKeyHigh | `Convert_…(cmd+16)` |
| +0x54 | `DWORD` | m_sourceModifications | `cmd+8` |
| +0x178..+0x1FF | | image-brush fields | see `CMilImageBrushDuce.md` |
| +0x220 | | (end) | sizeof 0x220 |

## Methods
### 0x7FF4E0E74E0 `ProcessSetSourceModifications(handles, cmd)` (opcode 26)
`m_sourceModifications = cmd+8`; `m_colorKeyLow = sRGB→scRGB(cmd+12)`; `m_colorKeyHigh = sRGB→scRGB(cmd+16)`; return 0. No notification (the realisation is keyed on these values by the caller).

### 0x7FF4E14FB70 `SetupCachingParameters(CMILMatrix &m, MilRectF &bounds, double &scale, double &…)`
Computes the caching parameters for the brush's content-to-tile mapping: transforms the bounds by `m` (`Transform2DBounds`), derives the cache scale (clamped to `[0, 1]` for the minimum threshold, `[0, 1]` for the maximum), and stores the thresholds at `this+0x208` (`CacheInvalidationThresholdMinimum`) and `this+0x210` (`…Maximum`), together with the caching hint at `this+0x3E8` (DWORD index 125) and the tile units (`this+0x3E8/0x3EC`). Returns the pointer to the result.

### 0x7FF4E14FBEC `GetContentToViewboxScale(float *sx, float *sy)`
The scale from the content size to the viewbox (the viewbox from the image brush). Non-trivial when the viewbox is relative. Body not traced in full.

### 0x7FF4E0E9A44 `FreeRealizationResources()`: releases the cached realisation textures and the intermediate surfaces of the brush (the same release as `CMilImageBrushDuce::FreeRealizationResources`).

### 0x7FF4E0EE6E0 `GetTilePropertyCurrentValues(UINT index, float *out, const CMILMatrix **m0, CMILMatrix …)`: reads the current viewport/viewbox values (with animations) and the tile transform matrices for one tile property set.

### 0x7FF4E0EE1A8 `GetDxSharedHandleCurrentValue(UINT, void **)`: the DX shared handle of the source (for DX-backed images), via the source image.

### 0x7FF4E0EED70 `GetBrushRealizationInternal(ctx, DXGI_FORMAT, bool, ColorSpace, CMILBrush **)`: builds the tile realisation (tile texture, source rect, colour key). Body not traced in full.

### 0x7FF4E14A9D4 `NeedsIntermediateSurfaceRealization(ctx, …)` (false by default here; the image brush overrides it).
### 0x7FF4E14A9F0 `IsOfType(t)`: `t == 51 || t == 47` (tile brush exact type 51, the brush category).

## Constants
- Opcode 26; payload 20 bytes.
- Tile brush type 51 (0x33; not creatable), brush category 47.
- `Convert_MilColorB_sRGB_To_MilColorF_scRGB` converts the colour-key colours.

## Relationships
- Base: `CMilBrushDuce`. Derived: `CMilImageBrushDuce`.
- Uses: `CBaseMatrix::Transform2DBounds`, `TMilRect` helpers, the realisation classes (group 2/4).

## Open questions
1. The exact `SetupCachingParameters` argument list and the thresholds' clamp rules were read from the Hex-Rays output; check the asm.
2. The DWORD index 125 (`+0x3E8`) used as the caching hint is inferred; confirm with `CMilImageBrushDuce`'s `ProcessUpdate` (`this[124]`, `this[125]`, `this[126]`).

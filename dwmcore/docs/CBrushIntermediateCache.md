# CBrushIntermediateCache

**Base:** none (vptr at +0x00, `CBrushIntermediateCache::vftable`) · **Implements:** none · **Size:** 0x48 bytes (72), from `CBrushIntermediateCache::Create` (`Alloc(72)`, 0x7FF4E153818)
**Source:** export/classes/CBrushIntermediateCache.c (7 functions)

## Purpose
A one-entry cache of a realized intermediate brush surface. A tiled brush realized by
CViewportAlignedIntermediateRealizer is stored here together with the parameters it was realized with (the
`CachedBrushRealizationState`: transformed tile bounds, the brush and surface matrices); on the next frame, if the
new realization would produce the same surface (same display, the tile dimensions within a caching threshold and the
same effective scale), the stored `IMILBitmapSource` is reused instead of re-rendering the brush. One cache per brush
resource (owned by the brush's CMILBrushBitmap / tile brush). Render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CBrushIntermediateCache::vftable` |
| +0x08 | IMILBitmapSource* | m_intermediate | AddRef'd cached surface (released when replaced) |
| +0x10 | uint32 | m_display | DisplayId the intermediate was made for; `-1` = empty (set by Create) |
| +0x14 | CachedBrushRealizationState (0x30 bytes, to +0x44) | m_state | stored by StoreIntermediate; memcpy of 48 bytes: tile bounds (MilRectF), two transformed rectangles and the scale/offset values used by CanIntermediateBeReused |
| +0x44..+0x48 | - | | padding |

## Methods
### 0x7FF4E153818 Create(CBrushIntermediateCache **out) (static)
Allocates 56 bytes, sets m_display = -1 and m_intermediate = NULL, returns through `out`. Failure: E_OUTOFMEMORY, line 0x? (DoStackCapture in the function).

### 0x7FF4E153880 StoreIntermediate(IMILBitmapSource *src, uint display, const CachedBrushRealizationState &state)
Releases the old m_intermediate, stores `src` (AddRef) and `display`, copies the 48-byte state into +0x14.

### 0x7FF4E1538F0 FindIntermediate(uint display, const BrushCachingParameters *params, const CMILMatrix *brushToSurface, const CMILMatrix &surfaceToWorld, const CMILMatrix &mapping, IMILBitmapSource **out, CachedBrushRealizationState *state)
1. `*out = NULL`.
2. `CalculateCachedBrushRealizationState(brushToSurface + 8 (tile), …, state)`: computes the transformed tile rectangle under `brushToSurface` and under `mapping`, plus the two matrices' transformed bounds, into the state.
3. `FindValidIntermediate(display, out)`: returns the stored intermediate only if `m_display == display` (or m_display == 0 meaning "any") and the intermediate still has valid unrestricted device bitmaps (`CBitmapOfDeviceBitmaps::HasValidUnrestrictedDeviceBitmaps`).
4. If an intermediate was found and `CanIntermediateBeReused(state, stored, params, scale)` is true: the stored state is copied back (`memcpy` of the stored 48 bytes into the caller's state) and the intermediate is AddRef'd and returned; otherwise `*out` is released (NULL).

### 0x7FF4E1539E0 FindValidIntermediate(uint display, IMILBitmapSource **out)
`*out = NULL`; if `m_display == 0` (no display) → returns the stored intermediate; if `m_display == display` → checks valid device bitmaps, returns it AddRef'd; otherwise NULL.

### 0x7FF4E153A48 CalculateCachedBrushRealizationState(...)
Transforms the tile rectangle through the brush matrix (or the given matrix) and the scale matrix, storing both rectangles and the scale components into the state (0x30 bytes, `v7+16`, `v10[2] = …`).

### 0x7FF4E153AB0 CanIntermediateBeReused(const MilRectF &tileNow, const MilRectF &tileStored, float scaleNow, float scaleStored)
`IsDimensionWithinCachingThreshold(stored width, new width, scale...)` and the same for the height; the intermediate is reusable when both dimensions are within the threshold (the caching threshold is taken from the caching parameters and the scale).

## Constants
- m_display = -1 (empty).
- State size 0x30 bytes (CachedBrushRealizationState).

## Relationships
- Used by CViewportAlignedIntermediateRealizer (Realize: FindIntermediate before creating the surface; StoreIntermediate after rendering).
- Holds an IMILBitmapSource (CBitmapOfDeviceBitmaps / CMILBrushBitmap's surface, group 5/7).
- Caching parameters: BrushCachingParameters (group 7).

## Open questions
1. The 0x30-byte state layout is taken from the memcpy size; its fields are computed in CalculateCachedBrushRealizationState (0x7FF4E153A48). Name and type each field before re-implementing (`CachedBrushRealizationState` is a struct in group 7).
2. The threshold function `IsDimensionWithinCachingThreshold` (not in this class's file) decides reuse; find its owner (group 7, CBrushIntermediateCache helper).
3. The `m_display == 0` shortcut in FindValidIntermediate is inferred from the pseudocode; confirm whether 0 really means "any display".

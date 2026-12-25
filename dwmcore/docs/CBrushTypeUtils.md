# CBrushTypeUtils

**Base:** none (static utility class) · **Implements:** none · **Size:** n/a (no instances)
**Source:** export/classes/CBrushTypeUtils.c (2 functions)

## Purpose
Static helpers for brush transforms shared by the brush types: they combine a brush's relative transform (the brush
viewport given as a relative rectangle, `MilPointAndSizeD`) with the brush's own matrix and the caller's matrix to get
an absolute brush transform. Used by CTileBrushUtils::CalculateTileBrushMapping and by the tile/visual brush
realization (CMilTileBrushDuce, CMilImageBrushDuce) before the brush is sampled.

## Methods (all static)
### 0x7FF4E0EEAD0 GetBrushTransform(const CMILMatrix *brushMatrix, const CMILMatrix *callerMatrix, const MilPointAndSizeD *viewport, CMILMatrix *out)
1. `hasAbsolute = false`.
2. If `brushMatrix` is non-NULL and the viewport has a non-zero width and height (`viewport.w != 0`, `viewport.h != 0`): converts the viewport to float (`MilPointAndSizeF` = x, y, w, h), then `ConvertRelativeTransformToAbsolute(viewportF, brushMatrix, out)`; `hasAbsolute = true`.
3. If `callerMatrix` is non-NULL: if `hasAbsolute`, `out = out × callerMatrix` (`CBaseMatrix::Multiply`); else `out = callerMatrix` (memcpy 64 bytes); `hasAbsolute = true`.
4. If neither: `out = identity`.

### 0x7FF4E0EEAD0 / 0x7FF4E152764 ConvertRelativeTransformToAbsolute(const MilPointAndSizeF *viewport, const CMILMatrix *m, CMILMatrix *out)
Builds the absolute transform of a brush whose matrix `m` is expressed in the brush's relative space (0..1 square) for a viewport of size (w, h) at (x, y):
- `sx = w / ...` (the pseudocode computes `k = h / w` and `1/k`), the result's linear part is the input's linear part scaled by these ratios (`out[1] = k·m[1]`, `out[4] = (1/k)·m[4]`, `out[5] = m[5]`, `out[0] = m[0]`);
- translation: `out.dx = w·m.dx - x·m[0] - (y·m[4])·(w/h) + x`, `out.dy = h·m.dy - (x·m[1])·(h/w)... - y·m[5] + y` (exact expression in the pseudocode at 0x7FF4E152764).
In effect the result maps the relative brush space into the absolute viewport, keeping the brush's aspect.

## Constants
- Matrices are 64-byte CMILMatrix (4x4 float); the pseudocode writes the homogeneous column with 1.0 at [10] and [15].

## Relationships
- Used by CTileBrushUtils::CalculateTileBrushMapping (0x7FF4E0EE954 → GetBrushTransform), CMilTileBrushDuce and CMilImageBrushDuce (group 3).
- Uses CBaseMatrix::Multiply (group 8).

## Open questions
1. The exact expressions of ConvertRelativeTransformToAbsolute were read from Hex-Rays output with reused temporaries; verify the translation terms against the asm (0x7FF4E152764) before re-implementing.
2. The degenerate-viewport rule (zero width or height falls back to the caller matrix): confirm the intended behaviour for a zero-size viewport.

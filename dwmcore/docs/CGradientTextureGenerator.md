# CGradientTextureGenerator
**Base:** none · **Implements:** none · **Size:** n/a (static methods only)
**Source:** export/classes/CGradientTextureGenerator.c (18 functions); `/src/CGradientTextureGenerator.{h,cpp}`.
Differential tests: `Diff_GradientTextureSizeAndMapping`, `Diff_GradientTexture` (all wrap and interpolation modes, NaN
stops) in `tests/GradientTests.cpp`.

## Purpose
Builds the 1-D texture of a linear gradient on the CPU (premultiplied 32bpp BGRA texels) and the matrix that maps a
device point to its texel. Used by the HW linear gradient colour source (layer 8) with the brush's
`CGradientColorData` (`CMILBrushGradient`).

**NaN behaviour.** Almost every comparison is a `comiss`/`ucomiss` branch whose NaN path differs from the pseudocode's
`<`/`<=`. `/src` writes each test so that NaN takes the asm's path (`!(a > b)` etc.); the notes below give the
comparisons as the asm evaluates them.

## Records
### MILGradientStop (20 bytes)
| Offset | Type | Name |
|---|---|---|
| +0x00 | `float` | position |
| +0x04 | `D3DCOLORVALUE` | color |

### CGradientSpanInfo (16 bytes)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `UINT` | m_texelCount | power of two, 1..1024; 1 when degenerate |
| +0x04 | `float` | m_spanStart | texel where the gradient starts: 1 for Extend (texel 0 holds the start colour), else 0 |
| +0x08 | `float` | m_spanEnd | texel where it ends |
| +0x0C | `float` | m_gradientLength | device length (doubled for Flip), clamped to [0, 1024] (NaN gives 0); at least 1 for Flip/Tile |

Enums (`milcore.h`, WPF names): `MilGradientWrapMode` Extend 0, Flip 1, Tile 2; `MilColorInterpolationMode`
ScRgbLinearInterpolation 0, SRgbLinearInterpolation 1.

## Constants
- `c_stopEpsilon` = `1.1920929e-6f` (0x35A00000): "about equal" for positions. The test is
  `(float)fabs((double)(x - c)) < eps`, which equals `fabsf(x - c) < eps`.
- `g_fTranslucent_Draw_Scale` (0.5, `.data` 0x7FF4E18CF58) is used for every "half".
- Sub-pixel threshold `0.00390625` (1/256), cap `1024`.
- MILINSTRUMENTATIONHRESULTLIST of GenerateGradientTexture (0x7FF4E182160) = `{ E_INVALIDARG }`.

## Methods
### 0x7FF4E1725EC `static HRESULT CalculateTextureSizeAndMapping(start, end, direction, worldToDevice, wrap, int, info, mapping)`
Transforms the three points in place. `dx = dir.X - start.X`, `ndy = -(dir.Y - start.Y)`;
`len = (float)sqrt((double)(dx² + ndy²))`; zero or `_isnan` → degenerate. Otherwise `u = (dx, ndy) / len`,
`d = (end.Y - start.Y)·u.x + (end.X - start.X)·u.y`, the projected vector `(d·u.y, u.x·d)`; a zero/NaN length of that is
degenerate too, else `pts[1] = start + (d·u.y, u.x·d)`. Then `CalculateTextureSize`,
`CalculateTextureMappingForLinearGradient`, and `mapping.Scale(1/texels, 1/texels)` (the texel count converted as a
64-bit int). The sixth parameter is not read. Always S_OK.

### 0x7FF4E172844 `static CalculateTextureSize(points, degenerate, wrap, info)`
`L = Distance(p0, p1)`, ×2 for Flip; `L > 1024 → 1024`, `!(L >= 0) → 0`.
- Extend: `n = L >= 1 ? (UINT)(int64)floorf(L) : (L >= 1/256)`, `n += 2`; a start and an end texel.
- Flip/Tile: `n = max(1u, (UINT)(int64)floorf(L))`; `if (!(L > 1)) L = 1`.

`texels = n < 1024 ? RoundToPow2(n) : 1024`; `inner = texels - (start texel) - (end texel)`; `spanEnd = (float)inner`.
Extend: `spanStart = 1`, `spanEnd += 1`. Flip with `texels > 1`: `spanEnd *= 0.5`. Degenerate: `{1, 0, 0, 0}`.

### 0x7FF4E1729BC `static CalculateTextureMappingForLinearGradient(points, degenerate, info, mapping)`
Degenerate → `texels = 1`, zero matrix. For `texels > 1`: `dx`, `dy` of p0→p1, `span = spanEnd - spanStart`.
- `1 > L` (sub-pixel; Extend only): `len = (float)sqrt(dy² + dx²)` (zero/NaN → texels 1, zero matrix); `u = d/len`;
  `if (span > 0)` the start moves back by `u·(1 - L)·0.5` (centring), else `span = 1`. `m11 = u.x·span`,
  `m21 = u.y·span`, `dx' = spanStart - (y0·u.y + x0·u.x)·span`.
- else: `lsq = dy² + dx²` (zero/NaN → texels 1, zero matrix), `k = span/lsq`, `m11 = k·dx`, `m21 = k·dy`,
  `dx' = spanStart - (dx·p0.x + dy·p0.y)·k`.

Writes `SetToIdentity`, `m[5] = 0`, `m[0] = m11`, `m[4] = m21`, `m[12] = dx'`. A single texel gets the zero matrix.

### 0x7FF4E173B50 `static HRESULT GenerateGradientTexture<uint>(colors, positions, n, wrap, interp, info, cTexels, texels)`
`cTexels < texelCount` → E_INVALIDARG (576); `n > 0x7FFFFFFB` → E_INVALIDARG (582). `CopyStops` (593),
`PrepareStopsForInterpolation`, `CreateWellFormedGradientArray(sort)`. If `L < 1 && L != 0 && spanStart != 0` (NaN
passes the `!=` tests): `RepositionStopsForSmallGradientSpans` (621) and well-form again without sorting. Then
`FillTexture`. Failures go through `MilInstrumentationCheckHR(5, list, 1, hr, line)`. `n == 0` is not rejected (the
original then reads an uninitialized stop).

### 0x7FF4E172C00 `static HRESULT CopyStops(colors, positions, n, stops)`
`Grow(20, n + 4)` (713; the 4 spare stops are used by SetFirstStop's in-place insert), then `Add` each (725).

### 0x7FF4E172D30 `static PrepareStopsForInterpolation(stops, interp)`
sRGB interpolation converts every colour with `Convert_MilColorF_scRGB_To_MilColorF_sRGB`.

### 0x7FF4E172DA0 `static CreateWellFormedGradientArray(info, stops, interp, fSort, pStart, pEnd)`
Optional `ArrayInsertionSort`, `SetFirstStop(&next)`, `write = 1`, `SetMiddleStops(&next, &write)` when
`next < count`, `SetLastStop(next, write)`, `count = write + 1` (the asm keeps `write` in r8 across SetLastStop).
`info` and `interp` are not read.

### 0x7FF4E173070 `static SetFirstStop(stops, &next, pStart)`
1. `!(0 > p0)` and not about 0 (NaN included): shift all stops up one (memcpy from the end; count + 1), stop 0 = copy at
   position 0; `next = 1`; start colour = its colour.
2. Else skip stops with `0 > p` and not about 0. All skipped: stop 0 = last colour at 0, `next = count`.
3. Stop `i` about 0: start colour = stop i's colour; skip the following stops about 0; stop 0 = colour of the last one,
   `next` = first after them.
4. Else interpolate at 0 between `i-1` and `i`: `t = (0 - p[i-1]) / (p[i] - p[i-1])`, colour `(1-t)c0 + t·c1`.

### 0x7FF4E1732B8 `static SetMiddleStops(stops, &next, &write)`
While `i < count`, `1 > p[i]` and not about 1: `prev = p[i-1]` (the previous *source* stop), `div = (p == 0) ? 1 : p`
(NaN uses p). If `|(prev - p)/div| < eps`, the run of such stops collapses: skip to the last of the run and give it
position `prev` (a hard step). Copy stop `i` to `write`; advance both.

### 0x7FF4E17347C `static SetLastStop(stops, next, write, pEnd)`
`next == count`: `stop[write] = {1, last colour}`. `p[next]` about 1: `stop[write] = {1, colour of stop next}`, end
colour = colour of the last stop about 1. Else interpolate at 1 between `next-1` and `next`.

### 0x7FF4E172E1C `static HRESULT RepositionStopsForSmallGradientSpans(info, pStart, pEnd, stops)`
`{0, start}` is inserted at the front twice when the start colour differs bitwise from stop 0's colour, else once
(920, 926); `{1, end}` appended twice / once likewise (944, 949; the inlined Add's 176/187). Then the inner stops
`1..count-2` get `L·p + (1 - L)·0.5`.

### 0x7FF4E173628 `static AddWeightedStopPairContribution(left, right, t0, t1, n, sum)`
`lo = !(t0 > left.p) ? left.p : t0`, `hi = !(right.p > t1) ? right.p : t1`, `w = hi - lo`; skip when `0 > w` or `w` about
0. Adds `lerp(left, right, ((w·0.5 + lo) - left.p)/(right.p - left.p)) · (w·n)` to every channel of `sum`.

### 0x7FF4E173748 `static BOOL MoveToNextStopPair(&left, &right, last)`
FALSE when `right == last`. Advances both; if their positions are equal (`ucomiss`; NaN counts as different) and
`right != last`, advances once more. TRUE otherwise.

### 0x7FF4E1737F0 `static SetOutputTexel<uint>(color, interp, texel)`
`ClampAndPremultiply`. sRGB (1): `byte(v) = clamp((int)floor(v·255 + 0.5), 0, 255)` (NaN → 0) per channel, packed
`A R G B`. scRGB (0): `Unpremultiply`, alpha as above, each colour channel through `GammaLUT_scRGB_to_sRGB`
(`v > 0` and `1 > v`, index `(UINT)(int64)floor(v·3354 + 0.5)`; ≤0/NaN → 0, ≥1 → 255), then `Premultiply(uint)`. Any other
mode writes nothing.

### 0x7FF4E173DE8 `static FillTexture<uint>(stops, wrap, interp, pStart, pEnd, info, cTexels, texels)`
`span = texelCount`. Flip with `texelCount > 1`: `span /= 2` and mirror afterwards. Extend: start colour in texel 0
(when `texelCount > 1`, `span--`), end colour in the last texel (`span--`). `FillGradientSpan` over `span` texels from
the first free texel; `ReflectTexels(span)` for Flip. `cTexels` is not read.

### 0x7FF4E173EB0 `static FillGradientSpan<uint>(stops, interp, n, texels)`
For the pair (left, right): `end = clamp((int)floorf(right.p · n), 0, n)`; each texel before `end` takes
`lerp(left, right, ((i·(1/n) + 0.5/n) - left.p) / (right.p - left.p))`. The texel holding the next stop is
box-filtered by `FillSingleTexelGradientSpan(i, 1/n, n)`, which also moves the pair on.

### 0x7FF4E1740C4 `static FillSingleTexelGradientSpan<uint>(&left, &right, last, interp, i, width, n, texel)`
`t0 = i·width`, `t1 = (i+1)·width`; while `t1 > right.p`: add the pair's contribution and move on (stop at the end);
add the final pair's contribution unless the end was reached; `SetOutputTexel`.

### 0x7FF4E174094 `static ReflectTexels<uint>(n, texels)`
`texels[n + k] = texels[n - 1 - k]` for `k < n`.

### 0x7FF4E173D20 `ArrayInsertionSort<MILGradientStop>(stops, n)` (free function)
Stable insertion sort by position; an element moves down while `prev.p > key.p` (`comiss`/`ja`), so NaN never moves
and stops the scan.

## Relationships
- Input: `CGradientColorData` (`CMILBrushGradient::m_colorData`). Output used by `CHwLinearGradientColorSource` (layer 8).
- Uses `Distance`, `RoundToPow2`, `CBaseMatrix`, `ClampAndPremultiply`, `Premultiply`/`Unpremultiply`,
  `Convert_MilColorF_scRGB_To_MilColorF_sRGB`, `GammaLUT_scRGB_to_sRGB` (Globals.md §4).

## Open questions
None for the CPU side. Which caller passes which wrap mode, and the radial case (the "direction" point), are layer 8.

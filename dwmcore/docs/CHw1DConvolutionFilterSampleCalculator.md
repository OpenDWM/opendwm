# CHw1DConvolutionFilterSampleCalculator

**Base:** none · **Implements:** none · **Size:** at least 0x34C bytes (fields used up to index 203, i.e. +0x32C; the object is embedded in the blur effect, `CBlurEffect`, group 7)
**Source:** `export/classes/CHw1DConvolutionFilterSampleCalculator.c` (6 functions, 87 lines)

## Purpose
This class turns a **symmetric 1-D convolution kernel** of radius `R` (2R+1 taps, for example a Gaussian for the blur) into **R+1 hardware samples**. Adjacent taps are paired: the bilinear filter of the GPU samples the texture halfway between two texels and returns their weighted average for one fetch, so one fetch replaces two taps. The calculator computes, for each pair, the combined weight and the fractional offset; the blur pass then samples the blurred texture at `centre + offset` with the combined weight.

Usage protocol (see `CBlurEffect` / `CHwBlurShader`):
1. `ResetSamples(R)`.
2. For each tap `t = -R .. R` in order: `GetNextSamplePositionForWeightSetting(&pos)` returns the tap position (`pos = t`), the caller computes the kernel weight `w(t)` and calls `SetInputSampleWeight(w)`.
3. After the last tap, the weights are normalised (`NormalizeHWSampleWeights`) and the results are read from the object.

## Field layout (DWORD indices as the code writes them; byte offsets in brackets)
| Index [byte] | Type | Name | Notes |
|---|---|---|---|
| 0 [+0x000] | `DWORD` | m_radius | `R`, set by `ResetSamples` |
| 1 .. 1+R/2 [+0x004 ..] | `float[]` | m_hwWeight[m] | combined weight of hardware sample `m` (`m = 0..R`); the index written is `(a2>>1)+1` for tap pair starting at `a2` (so entry `m+1` holds pair `m`) |
| 101 .. [+0x194 ..] | `float[]` | m_hwOffset[m] | fractional offset of hardware sample `m` (`(a2 - R) + w2/(w1+w2)`), entry `m+101` |
| 201 [+0x324] | `DWORD` | m_tapCounter | number of taps received; starts at -1 (`ctor`), `ResetSamples` sets 0 |
| 202 [+0x328] | `float` | m_weightSum | sum of all tap weights; `ResetSamples` sets 0 (the constructor sets `FLT_MAX`, but `ResetSamples` must be called before use) |
| 203 [+0x32C] | `float` | m_pendingWeight | weight of the even-indexed tap waiting for its partner |

The layout is fixed: the offset arrays start at index 101 (so the weight array may hold up to 100 samples, i.e. radius up to 99).

## Methods

### CHw1DConvolutionFilterSampleCalculator() `0x7FF4E105920`
`m_tapCounter = -1`; `m_weightSum = FLT_MAX` (0x7F7FFFFF).

### ResetSamples(int R) `0x7FF4E1050B0`
`m_radius = R`; `m_tapCounter = 0`; `m_weightSum = 0`.

### GetNextSamplePositionForWeightSetting(float *pos) `0x7FF4E105490`
Returns false when all `2R+1` taps have been received (`tapCounter == 2R+1`). Otherwise `*pos = tapCounter - R` (the tap position of the next input, from `-R` to `R`) and returns true.

### SetInputSampleWeight(float w) `0x7FF4E1052E0`
Let `c = m_tapCounter`.
- If `c` is even (the test in the code is `(c>>31) ^ (c & 1) == (c>>31)`, i.e. `c >= 0` and even): store `w` as the pending weight (`m_pendingWeight = w`).
- If `c` is odd: `SetHWWeightsForInputSamples(c - 1, m_pendingWeight, w)` (the pair `(c-1, c)` is complete).
Then `c = ++m_tapCounter`. When `c == 2R+1` (the last tap was just stored, an odd count of taps): `SetHWWeightsForInputSamples(c - 1, w, 0)` (a single-tap sample at the end, paired with 0) and `NormalizeHWSampleWeights()`.

### SetHWWeightsForInputSamples(uint a, float w1, float w2) `0x7FF4E10533C`
For the pair starting at tap index `a` (`a` is even; `m = a >> 1`):
- `total = w1 + w2`;
- `hwWeight[m] = total` (entry `m+1`);
- `hwOffset[m] = (float)(a - R) + w2 / total` (entry `m+101`);
- `m_weightSum += total`.
(For the final single tap `w2 = 0`, the offset is `a - R`.)

### NormalizeHWSampleWeights() `0x7FF4E1050C8`
For `m = 0..R`: `hwWeight[m] /= m_weightSum`. (The offsets are not normalised.)

## Interpretation
With a symmetric kernel the caller can use `w(t) = w(-t)`, so the hardware samples are symmetric about the centre: the blur pass samples `centre ± offset[m]` with weight `hwWeight[m]` for `m = 0..R`, plus the centre tap (`m = 0`, `offset = 0` when `R` is even). The first hardware sample covers taps `-R` and `-R+1`; the last covers taps `R-1` and `R` in pairs, starting from the outermost tap.

## Constants
- `FLT_MAX` (`0x7F7FFFFF`) initial sum (not used after `ResetSamples`).
- Radius constraint: `R <= 99` (the offset array starts at index 101).

## Relationships
- Used by `CBlurEffect` (group 7) for the separable Gaussian blur of the glass/blur effect. `CHwBlurShader` (`CHwBlurShader.md`) drives the blur through `CBlurEffect` (`BlurRectsIntoBuffer`, `SetupInitialState`).
- The Gaussian sigma comes from `CCommonRegistryData::m_flBlurSigma` (registry, see `CCommonRegistryData.md`).

## Open questions
1. The radius `R` used by the blur: `CHwBlurShader::BlurFirstStageIntoIntermediate` inflates the dirty rectangles by `ceil(6.8999996f) = 7` texels (`0x40DCCCCC`), which suggests `R = 7` (`2R+1 = 15` taps). Confirm in `CBlurEffect::SetupInitialState` (its `R` argument).
2. Whether `m_weightSum` must be reset before a second kernel (the constructor value `FLT_MAX` is only overwritten by `ResetSamples`).
3. The even/odd test in `SetInputSampleWeight` was read from the expression `((c>>31) ^ (c & 1)) == (c>>31)`; for `c >= 0` it is `c` even. Verify on the asm.

## Re-implementation (layer 7b)
`src/CHw1DConvolutionFilterSampleCalculator.h/.cpp` · tests: Diff_ConvolutionSamples (bit-identical state after random runs).

- 0x330 bytes: radius +0x000, 100 weights +0x004, 100 offsets +0x194, the next input tap +0x324 (-1 until reset), the weight sum +0x328 (FLT_MAX until reset), the pending even tap's weight +0x32C.
- Taps -r..r are paired (2k, 2k+1) into sample k of weight a+b at position (2k - r) + b/(a+b); the last tap pairs with 0. Once all are set the weights are divided by their sum.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

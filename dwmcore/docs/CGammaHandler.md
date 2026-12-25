# CGammaHandler

**Base:** none · **Implements:** none (static helper; the global `g_GammaHandler` holds the 512-byte ramp for the default gamma level) · **Size:** 0x200 bytes for the global ramp (`g_GammaHandler` at 0x7FF4E189900)
**Source:** export/classes/CGammaHandler.c (2 functions); `/src/CGammaHandler.{h,cpp}` (the table is generated into
`src/ImagingTables.inc` as `GAMMA_RATIOS`). Differential test: `Diff_CGammaHandler` (all 13 levels and the global).

## Purpose
Computes the **display gamma ramp** for a display's `GammaLevel` setting (see CDisplaySet). The ramp is a 256-entry table of two bytes per entry, produced from a per-level curve. `CDisplaySet::CompileSettings` caches one table per gamma index (0..12) and points each display's settings at it. The constructor pre-computes level 9 (the default `GammaLevel` 1900) into the global `g_GammaHandler`.

## Field layout
| Address | Type | Name | Notes |
|---|---|---|---|
| 0x7FF4E189900 | 512 bytes | g_GammaHandler | level 9 ramp, written by the constructor |
| 0x7FF4E17E3C0 | `GammaRatios const * const` | sc_gammaRatios | table base (pointer symbol); level records at base + 40*level |

Level record (40 bytes = 10 `float`): only f0..f3 are used by `CalculateGammaTable`; f4..f9 are not referenced in this class.

| Level | Address | f0 | f1 | f2 | f3 |
|---|---|---|---|---|---|
| 0 | 0x7FF4E17E3C0 | 0 | 0 | 0 | 0 (identity first channel, zero second channel) |
| 1 | 0x7FF4E17E3E8 | 0.00415 | -0.020175 | 0.055675 | -0.018775 |
| 2 | 0x7FF4E17E410 | 0.00875 | -0.044 | 0.108125 | -0.034250 |
| 3 | 0x7FF4E17E438 | 0.013575 | -0.070525 | 0.157550 | -0.046900 |
| 4 | 0x7FF4E17E460 | 0.018475 | -0.099075 | 0.204175 | -0.057175 |
| 5 | 0x7FF4E17E488 | 0.023325 | -0.129025 | 0.248150 | -0.065400 |
| 6 | 0x7FF4E17E4B0 | 0.028025 | -0.159875 | 0.289700 | -0.071925 |
| 7 | 0x7FF4E17E4D8 | 0.032500 | -0.191225 | 0.328975 | -0.077000 |
| 8 | 0x7FF4E17E500 | 0.036725 | -0.222775 | 0.366100 | -0.080850 |
| 9 | 0x7FF4E17E528 | 0.040675 | -0.254250 | 0.401275 | -0.083675 |
| 10 | 0x7FF4E17E550 | 0.044325 | -0.285500 | 0.434625 | -0.085650 |
| 11 | 0x7FF4E17E578 | 0.047700 | -0.316300 | 0.466250 | -0.086900 |
| 12 | 0x7FF4E17E5A0 | 0.050775 | -0.346600 | 0.496275 | -0.087525 |

Values as read with `peek.py ... f` (rounded to 6 decimals). Levels 0..12 are the index range (the index is clamped to 12 by `CDisplaySet`).

Constants in the code: `4.0314341` (applied to f0 and f2), `4.0156865` (applied to f1 and f3), `0.0039215689` (= 1/255), `255.0`, and the rounding constant `6291456.25` (= 1.5 * 2^22).

## Vtable
None.

## Methods

### 0x7FF4E10742C `CGammaHandler::CGammaHandler(void)`
`CalculateGammaTable((GammaTable *)&g_GammaHandler, 9)`. Returns the global.

### 0x7FF4E0F7450 `static CalculateGammaTable(GammaTable *table, UINT level)`
With the float index `2*5*level = 10*level` into the table:

    A = f0 * 4.0314341        // sc[10L+0]
    B = f1 * 4.0156865        // sc[10L+1]
    C = f2 * 4.0314341        // sc[10L+2]
    D = f3 * 4.0156865        // sc[10L+3]
    for i in 0..255:
        t  = (float)i * 0.0039215689      // i / 255
        u  = (1 - t) * t
        y1 = ((t*B + D) * u + t) * 255    // first byte of entry i
        y2 = ((t*A + C) * u) * 255        // second byte of entry i
        table[2i]   = nearest(y1) & 0xFF
        table[2i+1] = nearest(y2) & 0xFF

`nearest(x)` adds `6291456.25` in double, rounds to float and reads the low mantissa bits (`(bits << 10) >> 11`):
round to nearest, halves up, for |x| < 2^21. `/src` has it as `CFloatFPU::SmallRound` (also used by
`CGlyphRunMaker::CalculateGlyphPositions`). The table is 512 bytes (256 entries of two bytes). The first byte carries the linear term `t`; the second byte is the correction term only.

## Constants
| Value | Meaning |
|---|---|
| 512 | table size (bytes) |
| 256 | entries |
| 9 | default level (`GammaLevel` 1900) |
| 12 | maximum level |
| 40 | level record stride (bytes) |
| 4.0314341, 4.0156865 | curve scale factors (read from the code) |
| 6291456.25 | 1.5 * 2^22 rounding constant |

## Relationships
- Used by `CDisplaySet::CompileSettings` (one cached table per level). The constructor runs during DLL static initialisation.
- The table is consumed by the display output path outside this class.

The constructor is the dynamic initializer 0x7FF4E10741C of `g_GammaHandler`.

## Open questions
1. Where `g_GammaHandler` (the global level-9 ramp, 0x7FF4E189900) is read: no reference in the layer 1-3 code; check
   the ClearType paths of layer 8 (`CD3DGlyphRunPainter`, `CD3DRenderState`).
2. The purpose of the second channel (`y2`, no linear term) and of level 0 (all zero, so the second channel is zero): confirm from the consumer of the ramp.

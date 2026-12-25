# CHalftone
**Base:** none (helper object owned by `CFormatConverter` for dithered/halftoned conversions) · **Implements:** none · **Size:** 0x11C bytes (fields to +0x118 `m_flag281`, see Field layout; the object is embedded in the converter)
**Source:** export/classes/CHalftone.c (13 functions; 724 lines)

**Coverage note:** the constructor, nearest-colour search (`FindNearestColor`), the nearest-entry accessors and the palette-permutation entry points were read; `Initialize` (about 260 lines of error-diffusion / ordered-dither setup), `BuildNearestEntryTable` (about 80 lines of cube traversal), `AllocPalette`, `GetFixedPalette` (the fixed palette builder), `InitErrorDiffusionBuffers` and `HrCheckFormat` were located and summarised by name.

## Purpose
The **dithering / halftoning engine** of the palette conversion path (`CFormatConverter::Initialize` with a dither type). For an indexed destination format it maps each source colour to a palette entry, either by the nearest colour in the palette (with the palette's **nearest-entry table**, a precomputed lookup over a 5/6-bit colour cube, `BuildNearestEntryTable`) or by **error diffusion** (Floyd-Steinberg-style, `InitErrorDiffusionBuffers`) or **ordered dither** (a threshold matrix). The dither type is `MilBitmapDitherType` (none, solid, ordered, error diffusion). It owns the palette it works with (fixed palettes from `GetFixedPalette` or the client palette), its permutation table (`ComputePalettePermutationTable`) and the error buffers.

## Field layout (as used)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `UINT` | m_nearestCount? (DWORD index 0) | cleared in ctor; the nearest-entry table size bookkeeping |
| +0x08 | `BYTE*` | m_nearestTable | lookup table built by `BuildNearestEntryTable` (indexed by the reduced RGB cube index); freed in `Cleanup` |
| +0x10 | `ColorPalette*` | m_palette | the working palette (`ColorPalette`: `count` at +0x04, entries of 4 bytes from +0x08) |
| +0x18 | `UINT` * (x3) | m_bitsR/G/B | the cube resolution per channel (set to 2 in the ctor, i.e. the default 2x2x2 cube); used by `GetNearestEntry(r, g, b)` |
| +0x20..+0x38 | `void*` x4 | m_buffers | error-diffusion row buffers and permutation table (`InitErrorDiffusionBuffers`, `ComputePalettePermutationTable`) |
| +0x118 | `BYTE` | m_flag281 | 0 in the ctor; set once the nearest table is valid |

Cube counts (DWORD index 71..73, +0x11C..+0x124 in the decompile) are 2 by default.

## Methods
### 0x7FF4E166974 `CHalftone(void)` (ctor)
All pointers NULL; the three cube-resolution fields (index 71..73) = 2; the table counters zero; `m_flag281 = 0`.

### 0x7FF4E1669E0 `Cleanup(void)` and 0x7FF4E1669D8 `~CHalftone()` (thunk to `Cleanup`)
Frees the nearest-entry table, the error buffers and the permutation table (`GpFree`); resets the flags.

### 0x7FF4E166AA4 `char FindNearestColor(ColorPalette const *pal, UINT colour)`
Linear search over the palette entries (`pal->count` at +0x04): for each entry `e` compute the squared distance `dA^2 + dR^2 + dG^2 + dB^2` between the 8-bit channels of `colour` (`BYTE3` alpha, `BYTE2` red, `BYTE1` green, `BYTE0` blue) and the entry's channels (entry byte offsets +8 blue, +9 green, +10 red, +11 alpha in the decompile's layout); keep the minimum; stop early on an exact match. Returns the index of the nearest entry as a byte.

### 0x7FF4E166B58 `CalcNearestEntry(int r, int g, int b, ColorPalette *pal)` and 0x7FF4E166BF0 `GetNearestEntry(int r, int g, int b)`
`CalcNearestEntry` computes the nearest entry for a cube point (the centre of the cube cell) by `FindNearestColor` on the packed colour; `GetNearestEntry` reads the precomputed table at the cube index `((r * bitsG) + g) * bitsB + b` (the cube resolution of the three fields).

### 0x7FF4E166B80 `ComputePalettePermutationTable(ColorPalette const *a, ColorPalette const *b, BYTE *perm)`
For each entry of `a` finds the nearest entry of `b` (`FindNearestColor`), storing the index in `perm[i]`. Used when a palette has to be mapped onto another (the "palette permutation" for re-indexing a source bitmap).

### 0x7FF4E166C20 `BYTE *BuildNearestEntryTable(ColorPalette *pal)`
Builds the cube lookup: for every cube cell, the centre colour is taken (the cube is `bitsR x bitsG x bitsB`, default 2x2x2 when no better resolution was requested), `CalcNearestEntry` is evaluated and the index stored in the table; the table is cached in `m_nearestTable` and `m_flag281 = 1`. Returns the table.

### 0x7FF4E166D8C `AllocPalette(ColorPalette **out, int count)` (summary)
Allocates a `ColorPalette` with `count` entries (`GpMalloc`, 4 bytes per entry, header 8 bytes).

### 0x7FF4E166E2C `GetFixedPalette(ColorPalette *pal, MilBitmapPaletteType type)` (summary)
Fills `pal` with the fixed palette of the type (the same predefined sets as `CPalette::InitializePredefined`, see `CPalette.md`), used as the dither target when the caller asks for a predefined palette.

### 0x7FF4E1670C8 `HRESULT Initialize(MilBitmapPaletteType paletteType, MilBitmapDitherType dither, BYTE alphaThreshold, ColorPalette *pal)` (summary)
Chooses the palette (fixed or the given one), allocates the nearest table if the dither type needs it (`BuildNearestEntryTable`), initialises the error-diffusion buffers (`InitErrorDiffusionBuffers(width)`) for `MilBitmapDitherType` error-diffusion, and stores the alpha threshold (the byte `alphaThreshold`: pixels with alpha below it become transparent in the indexed output). Not read in full.

### 0x7FF4E167F70 `HRESULT InitErrorDiffusionBuffers(int width)` (summary)
Allocates two rows of error terms (`3` channels, `width + 2` entries each) for Floyd-Steinberg-style diffusion. Not read in full.

### 0x7FF4E1680B4 `HRESULT HrCheckFormat(MilPixelFormat fmt)` (summary)
Accepts the source formats the halftone path can read (the same range as `CFormatConverter::HrCheckSrcPixelFormat`); otherwise `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` (`0x88982F80`).

## Constants
- Default cube resolution 2 per channel (fields index 71..73).
- Packed colour layout for the search: `BYTE3` alpha, `BYTE2` red, `BYTE1` green, `BYTE0` blue (32-bit `0xAARRGGBB`).
- `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` `0x88982F80`.
- `DoStackCapture` lines were not collected in this pass.

## Relationships
- Owned by `CFormatConverter` (`CFormatConverter.md`) for dithered conversions; uses `CPalette` predefined sets (`CPalette.md`) and `CColorReduceMC` only indirectly (through the palette it is given).
- Helpers: `GpMalloc`/`GpFree`, `MilBitmapDitherType`, `MilBitmapPaletteType` (Globals enums).

## Open questions
1. `Initialize` and `BuildNearestEntryTable` need a second pass: the exact dither matrices (ordered dither thresholds) and error-diffusion weights (Floyd-Steinberg 7/16, 3/16, 5/16, 1/16 is the expected set; confirm), and the cube-cell centre rule.
2. The layout of the cube resolution fields (index 71..73 vs the `GetNearestEntry` multiplication order): check the asm before fixing the index formula.
3. The field offsets above (m_palette +0x10, m_nearestTable +0x08) are from the decompile's `this + N` reads on the first 0x20 bytes; treat them as provisional.

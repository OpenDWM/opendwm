# CGlyphRunMaker
**Base:** `GLYPH_BITMAP_REQUEST` (its first 0x20 bytes; `CMilSlaveGlyphCache::GetBitmaps` is passed `this`) ·
**Implements:** none · **Size:** 0x70 bytes (the constructor zeroes 0x70; `CBaseGlyphRunPainter` derives from it and
starts its own fields at +0x70)
**Source:** export/classes/CGlyphRunMaker.c (11 functions); `/src/CGlyphRunMaker.{h,cpp}`. Differential test:
`Diff_CGlyphRunMaker` (positions, boxes, composition, every thickening amount, FilterBox for 1 and 5 rows).

## Purpose
Rasterises a glyph run into coverage. udwm renders each glyph into a 1bpp bitmap at 6x horizontal resolution and sends
it to the glyph cache (`MILGLYPHBITMAP`, below). The maker places the run's glyphs, ORs their bitmaps into one 1bpp
bitmap, emboldens it (`ThickenBitmap`), and `FilterBox` turns it into one coverage byte per subpixel (a third of a
pixel = two subsamples), counting the set subsamples in a 6-subsample window (the subpixel and half of each neighbour).

## Records
### MILGLYPHBITMAP (glyph cache record: 40-byte header, then `height` rows of `stride` bytes)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x08 | `int` | originX | added to the glyph's x (0 from udwm; name (guess)) |
| +0x0C | `int` | originY | the bitmap's top row is at `-originY` from the baseline |
| +0x10 | `int` | blackBoxX | subtracted from the glyph's x (0 from udwm; name (guess)) |
| +0x1C | `UINT` | width | in subsamples |
| +0x20 | `UINT` | height | 0 for an empty glyph |
| +0x24 | `UINT` | stride | bytes; whole DWORDs are read (`ComposeGlyphs`) |
| +0x28 | `BYTE[]` | bits | first pixel in the least significant bit |

(udwm side: `MILGLYPHBITMAP_METRICS` in `../udwm/src/CGlyphCache.cpp`.)

### GLYPH_BITMAP_REQUEST (+0x00..+0x1F of the maker)
| Offset | Type | Name |
|---|---|---|
| +0x00 | `UINT` | faceIndex (painter +0x100) |
| +0x08 | `const WORD *` | pGlyphIndices (run storage) |
| +0x10 | `const MILGLYPHBITMAP **` | ppBitmaps (filled by GetBitmaps) |
| +0x18 | `WORD` | glyphCount |

## Field layout (after the request)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x20 | `CBaseGlyphRunPainter *` | m_pPainter | the painter this maker is the base of |
| +0x28 | `int[2] *` | m_pPositions | per glyph {x subsamples, y rows}, in memory block 0 |
| +0x30 | `BYTE *` | m_pCoverage | composed 1bpp bitmap, block 2 |
| +0x38 | `UINT` | m_coverageStride | bytes, multiple of 4 |
| +0x3C | `UINT` | m_thickening | 0..6 |
| +0x40 | `int` | m_overscaleX | 6 (set by GetBitmaps) |
| +0x44 | `int` | m_overscaleY | 1 (set by GetBitmaps); FilterBox and CalculateAlphaBox also handle 5 |
| +0x48 | `RECT` | m_rcBitmap | composed box, subsamples × rows |
| +0x58 | `RECT` | m_rcAlpha | alpha box, subpixels × pixels (MakeBitmap's output) |
| +0x68 | `CGlyphPainterMemory *` | m_pMemory | |

## Methods
### 0x7FF4E0D3B24 `CGlyphRunMaker()` — `memset(this, 0, 0x70)`.

### 0x7FF4E0D3B50 `void Init(CBaseGlyphRunPainter *painter)`
Stores the painter and its memory. With a context state: `m_thickening = clamp(TextContrastLevel + run.m_boldStrength,
0, 6)`, where TextContrastLevel is the `DisplaySettings` DWORD at +0x0C of `*(context + 0x1B0)` (`CDisplaySet.md`);
without one (precomputed runs) 6.

### 0x7FF4E0F1F0C `HRESULT ComposeBitmapRequest()`
Fills the request from the painter and run, gets `8 · count` bytes for the positions (E_OUTOFMEMORY, 181) and for the
bitmap pointers (184), zeroes the pointers.

### 0x7FF4E0F20E0 `HRESULT GetBitmaps()`
`run->m_pGlyphCache->GetBitmaps(this)` (255); on success overscale 6 × 1.

### 0x7FF4E0F1FB0 `void CalculateGlyphPositions()`
`sx = (float)overscaleX · painter.m_glyphScaleX`; glyph `i`:
`x = SmallRound((float)((double)pos[i-1] · sx + originX - blackBoxX))` (pos 0 for the first glyph, all in double),
`y = SmallRound((float)(baseline - originY))` where `baseline = (double)((float)overscaleY · painter +0xFC) · 0.0` (the
run's y is multiplied by zero in the binary). `SmallRound` is the 6291456.25 trick (`CFloatFPU::SmallRound`).

### 0x7FF4E0F212C `bool CalculateBitmapBox()`
Union of the glyphs with a non-zero height (`min x`, `max x + width`, `min y`, `max y + height`; signed);
`left &= ~1`, `right = (thickening + right + 1) & ~1`. FALSE when `left >= right || top >= bottom`.

### 0x7FF4E0F2378 `HRESULT ComposeGlyphs()`
`stride = 4 · ceil(width / 32)`; `stride · height > 100000000` → `MILERR_MALFORMEDGLYPHCACHE` (406). Gets
`size + 4` bytes (E_OUTOFMEMORY, 417), zeroes them, and ORs each glyph in at `(x - left, y - top)`: aligned copies DWORD
by DWORD; otherwise `d[0] |= s[0] << sh`, `d[n] |= s[n-1] >> (32-sh)`, `d[j+1] |= s[j+1] << sh | s[j] >> (32-sh)`.

### 0x7FF4E0F2DA8 `void ThickenBitmap()`
For every row, from the last DWORD to the second: `v = cur:prev` (64-bit, the previous DWORD unmodified),
`cur = (v | v<<1 | … | v<<k) >> 32`; the first DWORD ORs `cur << 1..k` in. One unrolled loop per amount 1..5; the loop
for 6 handles every other value (0 included — `MakeBitmap` does not call it for 0).

### 0x7FF4E0F2214 `void CalculateAlphaBox()`
`left = bitmap.left/2 - 1`, `right = bitmap.right/2 + 1`. Overscale 1: rows unchanged; otherwise
`top = floor(top/5)` (`-((4 - top)/5)` for negative), `bottom = ceil(bottom/5)` (`(bottom + 4)/5` for non-negative,
truncation otherwise).

### 0x7FF4E0F2ABC `void FilterBox(BYTE *alpha, int alphaStride)`
`subpixels = (right - left)/2`; each output row has `subpixels + 2` bytes. Each source row is read from the end in
16-bit words: a word gives 8 outputs, output `k` uses the 6 bits from bit `2k - 4` (`table[(bits >> s) & 0x3F]`, the
previous word supplying the high bits); the remainder `subpixels & 7` is handled first, the two leading outputs last
(`table[4·(bits & 0xF)]`, `table[16·(bits & 3)]`).
- Overscale 1: stored with `GLYPH_FILTER_1ROW` (0x7FF4E17E8C0: `round(255 · popcount / 6)`).
- Overscale 5: the alpha rows `m_rcAlpha.top..bottom` are cleared, then each source row adds (byte wrap)
  `GLYPH_FILTER_5ROWS` (0x7FF4E180E80: `51 · popcount / 6`) into output row `(row - 5·alpha.top) / 5`.

### 0x7FF4E0F2D10 `HRESULT MakeBitmap(RECT *prcAlpha)`
`ComposeBitmapRequest` (118), `GetBitmaps` (119), `CalculateGlyphPositions`, `CalculateBitmapBox` (S_FALSE when empty),
`ComposeGlyphs` (136), `ThickenBitmap` when `m_thickening`, `CalculateAlphaBox`, `*prcAlpha = m_rcAlpha`.

## Relationships
- Base of `CBaseGlyphRunPainter` (layer 8; `/src/CBaseGlyphRunPainter.h` holds only the fields read here:
  +0x70 run, +0x90 context state, +0xF8/+0xFC scales, +0x100 face, +0x118 memory).
- `CMilSlaveGlyphCache::GetBitmaps` (layer 5, stubbed), `CGlyphRunStorage`, `CGlyphPainterMemory`.

## Open questions
1. The aliased/grayscale/ClearType outputs of the plan's exit criteria are produced from `FilterBox`'s coverage by the
   painter (layer 8); test them there.
2. When the overscale is 5 (GetBitmaps always sets 1): look for another writer of +0x44 in layer 8.

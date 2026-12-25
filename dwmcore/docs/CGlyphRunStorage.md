# CGlyphRunStorage
**Base:** none · **Implements:** none · **Size:** 0x18 bytes (embedded in `CGlyphRunResource` at +0x20)
**Source:** export/classes/CGlyphRunStorage.c (3 functions); `/src/CGlyphRunStorage.{h,cpp}`. Differential test:
`Diff_CGlyphRunStorage`.

## Purpose
The glyphs of a glyph run, copied from `MILCMD_GLYPHRUN_CREATE` into one heap block: the x positions of glyphs
1..n-1 (glyph 0 is at 0) and the n glyph indices, plus a per-run emboldening term.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `WORD` | m_glyphCount | 1..0xFFFF; 0 after a failed InitStorage |
| +0x04 | `int` | m_boldStrength | command +0x10; `CGlyphRunMaker::Init` adds it to the text contrast level (name (guess)) |
| +0x08 | `float *` | m_pGlyphPositions | the heap block: `n - 1` floats |
| +0x10 | `WORD *` | m_pGlyphIndices | in the same block, after the positions |

## Command (as read by InitStorage)
`+0x0C` glyph count, `+0x10` bold strength, `+0x14` the positions then the indices; `cbCmd` covers the header and the data.

## Methods
### 0x7FF4E0F33C0 `HRESULT InitStorage(const MILCMD_GLYPHRUN_CREATE *cmd, UINT cbCmd)`
`cbCmd < 0x14` or count 0 → `UCEERR_MALFORMEDPACKET` (0x88980403) (58); count > 0xFFFF → same (72). Stores the count
and bold strength, then checks the pointers `cmd < cmd+0x14 <= indices <= end <= cmd + cbCmd` (99). Allocates
`6n - 4` bytes from the process heap (E_OUTOFMEMORY, 107), copies, `SecurityCheck` (117). Every failure:
`DoStackCapture`, count 0 (an allocated block is kept; the destructor frees it).

### 0x7FF4E0F34C4 `HRESULT SecurityCheck()`
For each position (in double): `!(5368709.11875 >= |x|)` → `UCEERR_MALFORMEDPACKET` (170; NaN fails); tracks
`if (min > x) min = x; else if (x > max) max = x` from 0. Then `!(1250 >= (max - min + 4) · (0 - 0 + 4))` → failure
(201): the run's bounding area, with 4 pixels of slack, must stay within 1250 square units (the height term is the
literal `0 - 0 + 4`).

### 0x7FF4E0F1A44 `~CGlyphRunStorage()`
Frees the block and `InterlockedDecrement(&g_uiCMILGlyphRunCount)` (0x7FF4E189048; incremented by the resource, layer 5).

## Relationships
Embedded in `CGlyphRunResource` (layer 5, `/src/CGlyphRunResource.h` is a partial layout until then); read by
`CGlyphRunMaker`.

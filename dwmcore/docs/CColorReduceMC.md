# CColorReduceMC
**Base:** `CColorReduce` (interface base: IUnknown-style refcount at +0x08, see `CColorReduce.md`) · **Implements:** the colour-reduction interface of `CColorReduce` (vtable slots 3-6 are pure in the base and implemented here) · **Size:** not known here (fields used below reach +0x50; allocation at the palette-generation call site)
**Source:** export/classes/CColorReduceMC.c (9 functions; 607 lines, about 250 read in this pass)

**Coverage note:** `Init`, `ReallyAddUniqueColor`, `AddPixels`, `AddPixelCounts` (partly) were read; `ShrinkBox`, `SplitBestBox`, `SortBoxes`, `GenerateLOGPALETTE`, `Reset` are summarised from their names and the median-cut structure implied by the fields. The class is the **median-cut** colour quantiser used to build an optimised palette from a set of pixels (for 8-bit indexed output of `CPalette`/`CFormatConverter`, see those docs).

## Purpose
Reduces the colours of a set of RGB pixels to at most N palette entries with the median-cut algorithm: a 3-D histogram of 5-bit-per-channel colours is built from the pixels (`AddPixels`/`AddPixelCounts`), boxes of histogram cells are split along their widest axis (`SplitBestBox`) until N boxes exist, and each box's mean colour becomes a palette entry (`GenerateLOGPALETTE`). `ReallyAddUniqueColor` keeps the list of distinct 24-bit colours seen so far (up to a cap) so that small images can be palettised exactly.

## Field layout (as read)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CColorReduceMC` vtable (its `CColorReduce` base slots 0-2 are IUnknown, slot 3+ the reduction interface) |
| +0x08 | `int` | m_cRef | `CColorReduce` refcount (`Release` calls vt[7] at 0 refs) |
| +0x10 | `UINT` | m_bitsR | 5 (histogram bits per channel, set by `Init`) |
| +0x14 | `UINT` | m_bitsG | 5 |
| +0x18 | `UINT` | m_bitsB | 5 |
| +0x1C | `UINT` | m_shiftR | 3 (8 - 5: right shift of each 8-bit channel to a histogram index) |
| +0x20 | `UINT` | m_shiftG | 3 |
| +0x24 | `UINT` | m_shiftB | 3 |
| +0x28 | `UINT` | m_histGranularity | 32 (cells per channel = 1 << 5; `Init`) |
| +0x2C | `UINT` | m_histGranularityG | 32 |
| +0x30 | `UINT` | m_histGranularityB | 32 |
| +0x34 | `UINT` | m_uniqueCount | number of distinct colours recorded by `ReallyAddUniqueColor` |
| +0x38 | `UINT` | m_maxColours | palette capacity N (the `Init` argument); the unique list has N+1 entries (`4*(N+1)` bytes allocated) |
| +0x40 | `UINT*` | m_histogram | `GpMalloc` histogram of `1 << (5*3)` = 32768 cells (the decompile's index mask `0x1FFFFF` suggests a 21-bit saturating counter) |
| +0x48 | `UINT*` | m_uniqueColors | `GpMalloc` array of `N+1` 24-bit colours (`ReallyAddUniqueColor`) |

## Methods
### 0x7FF4E168830 `HRESULT Init(UINT maxColours, ...)`
Sets the bit/shift/granularity fields (above), `m_maxColours = maxColours`. Allocates the histogram (`GpMalloc`, `DoStackCapture` 156 (0x9C) on overflow), allocates the unique-colour array (`4*(N+1)`, `DoStackCapture` 157 (0x9D)), and finally calls `vt[6]` (the `Reset` slot) to clear the state. On allocation failure returns `E_OUTOFMEMORY` (`0x8007000E`, the decompile's `2147942414`).

### 0x7FF4E16890C `ReallyAddUniqueColor(UINT rgb)` (static search)
Linear search of the unique-colour list for `rgb` (packed `R<<16 | G<<8 | B`); if not present and the list is not full, appends it (`m_uniqueCount++`). Called from `AddPixels` only while `m_uniqueCount <= m_maxColours` (so the list saturates at N+1 entries and the rest is histogram-only).

### 0x7FF4E168944 `AddPixels(BYTE *bgr, INT count)`
For each pixel (3 bytes, B G R order in the decompile's `v4[0..2]`): if the unique list is not full, `ReallyAddUniqueColor(packed)`; then the histogram cell index is `(R >> shiftR) | ((G >> shiftG) << 5) | ((B >> shiftB) << 10)`-style (the decompile's index expression), and `histogram[index]++` (saturating at `0x1FFFFF`).

### 0x7FF4E1689DC `AddPixelCounts(BYTE *bgr, USHORT *counts, INT count)`
Same as `AddPixels` but with a per-pixel weight `counts[i]` (the decompile adds the count instead of 1). Not read in full.

### 0x7FF4E168A90 `ShrinkBox(Box *b)`, 0x7FF4E168D1C `SplitBestBox(Box *b, int)`, 0x7FF4E168EB8 `SortBoxes(Box *, UINT)`
Median-cut core (not read in this pass): `ShrinkBox` tightens a box to the populated histogram cells; `SplitBestBox` splits the box with the largest population x extent along its longest axis at the median cell; `SortBoxes` orders the boxes by population.

### 0x7FF4E168F70 `GenerateLOGPALETTE(void)`
Produces one palette entry per box: the mean colour of the box's cells (weighted by population) scaled back to 8 bits; fills a `LOGPALETTE` (`palVersion 0x300`, `palNumEntries`) for the caller (not read in full).

### 0x7FF4E1691D4 `Reset(void)` (vt slot 6)
Clears the histogram and the unique list (`m_uniqueCount = 0`) and the box state, so the object can be reused for another image.

## Constants
- Histogram: 5 bits per channel (`shift = 3`), 32 cells per channel, 32768 cells total.
- Saturation mask `0x1FFFFF` for the histogram counters.
- `DoStackCapture` lines: 156 (0x9C), 157 (0x9D).
- `E_OUTOFMEMORY` `0x8007000E`.
- `GpMalloc` / `GpFree` (WPF allocator for the histogram and lists).

## Relationships
- Base: `CColorReduce` (`CColorReduce.md`).
- Used by palette generation (`CPalette`, `CPalette.md`) and by the indexed-format conversion path (`CFormatConverter`, `CFormatConverter.md`) when the destination is 8-bit indexed.
- Output is a `LOGPALETTE` consumed by `CPalette`.

## Open questions
1. The histogram index expression (which channel is the most significant bits and the exact `shift` per channel) should be taken from the asm (`disasm/CColorReduceMC.asm`, `AddPixels` at `0x7FF4E168944`): the decompile merges the three shifts with a long `|` chain.
2. `ShrinkBox`, `SplitBestBox`, `SortBoxes`, `GenerateLOGPALETTE` need a second pass: the box representation (`Box` struct), the split rule and the palette mean computation are not documented here.
3. Field `+0x34`: the decompile uses two different offsets for the unique count and the capacity; verify the exact layout.

# CGlyphRunRealization
**Base:** none (embedded in the glyph run resource; per-run device realization) · **Implements:** none · **Size:** 0x50 bytes (the pointer array `DynArrayImpl<0>` at +0x20 has 2 inline 8-byte slots at +0x40..+0x50; the constructor's `DynArrayImpl<0>(this+32, this+64, 2)`)
**Source:** export/classes/CGlyphRunRealization.c (5 functions; 273 lines)

**Coverage note:** `GetD3DGlyphRun` (first part), the constructor, `SetD3DGlyphRun` and the destructor were read in outline; `CalculateBoundingRect` (about 150 lines) was not read in detail.

## Purpose
The **device-side realization of a glyph run**: for each glyph run of a `CGlyphRunResource` (a run of glyphs drawn with one transform and one colour/brush), it keeps one `CD3DGlyphRun` per device (the D3D geometry and the atlas references, see `CD3DGlyphRun.md`), indexed by the run index. It also stores the run's origin (the first two floats) and the flags, and computes the bounding rectangle of the run (`CalculateBoundingRect`) for clipping and dirty-region purposes.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `float` | m_originX | first float: horizontal origin of the realization (ctor argument `a2`) |
| +0x04 | `float` | m_originY | vertical origin (ctor argument `a3`) |
| +0x08 | `UINT` | m_flags | the realization flags (ctor argument `a4`) |
| +0x20 | `CD3DGlyphRun**` | m_runs | `DynArrayImpl<0>` data: one 8-byte pointer per glyph run index |
| +0x34 (DWORD index 13) | `UINT` | m_runCapacity | capacity of the array |
| +0x38 (DWORD index 14) | `UINT` | m_runCount | number of run slots in use (grows through `GetD3DGlyphRun`) |
| +0x40 | `void*[2]` | (inline storage) | initial storage of the run array |

## Methods
### 0x7FF4E0F3594 `CGlyphRunRealization(float originX, float originY, UINT flags)` (ctor)
`DynArrayImpl<0>::DynArrayImpl(this+0x20, this+0x40, 2)` (inline storage of two run slots); `m_flags = flags`; `m_originX`, `m_originY` set from the arguments.

### 0x7FF4E0F1BCC `~CGlyphRunRealization(void)`
Releases every non-null `CD3DGlyphRun` in the array (its `Release`), then frees the array (`DynArrayImpl<1>` dtor).

### 0x7FF4E0D50E0 `HRESULT GetD3DGlyphRun(UINT index, CD3DGlyphRun **out)`
```
*out = NULL
if (index < m_runCount) { *out = m_runs[index]; return S_OK }   // (the decompile returns the entry through the array)
// otherwise grow the array to index+1, zero the new slots (AddMultipleAndSet of 8-byte NULLs), DoStackCapture 187 (0xBB) on failure
m_runCount = index + 1 ...
```
(The decompile's loop grows one slot at a time; the caller then creates the run and calls `SetD3DGlyphRun`.)

### 0x7FF4E0F31FC `HRESULT SetD3DGlyphRun(UINT index, CD3DGlyphRun *run)`
Stores `run` at `m_runs[index]` (AddRef-ing it, releasing the previous occupant).

### 0x7FF4E0F3D50 `CalculateBoundingRect(CGlyphRunResource *res)` (not read in full)
Computes the run's bounding rectangle from the glyph positions and the run's bounds (the `CGlyphRunStorage` offsets and the glyph metrics) and stores it for clipping.

## Constants
- `DoStackCapture` line 187 (0xBB, grow failure).
- `E_OUTOFMEMORY` on allocation failure.

## Relationships
- Holds `CD3DGlyphRun` objects (`CD3DGlyphRun.md`); the run data comes from `CGlyphRunStorage` (`CGlyphRunStorage.md`) and the bitmaps from `CGlyphRunMaker` (`CGlyphRunMaker.md`).
- Its realization is painted by `CD3DGlyphRunPainter` (`CD3DGlyphRunPainter.md`).

## Open questions
1. `CalculateBoundingRect` (0x7FF4E0F3D50) needs a read: it determines the dirty rectangles for glyph runs.
2. The meaning of the flags word (`m_flags`, +0x08) for realization: compare with the run flags checked by the painter (`0x10`, `0x20`, `0x40`).

## Re-implementation (layer 7b)
`src/CGlyphRunRealization.h/.cpp` · tests: Glyph_Run (bounds equal to the original's).

- The destructor frees the devices' `CD3DGlyphRun`s and their sub-glyphs. `CalculateBoundingRect` composes the glyph bitmaps with a scratch painter and memory (`InitForPrecomp`) and maps the alpha box (x / 3) through the alpha-map-to-world transform; no bitmap gives an empty rectangle.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

# CBaseGlyphRunPainter
**Base:** `CGlyphRunMaker` (the glyph-bitmap maker; see `CGlyphRunMaker.md`) · **Implements:** none · **Size:** not known here (fields used reach +0x128 (`this[37]`) and the storage pointers at +0x118..+0x128; `CD3DGlyphRunPainter` adds its own fields after it)
**Source:** export/classes/CBaseGlyphRunPainter.c (4 functions; 266 lines)

**Coverage note:** `Init` (first 60 lines), `PrepareTransforms` (header, the transform algebra), `MakeAlphaMap` (header) and `InitForPrecomp` (the field setup) were read; the details of the alpha-map generation are in `CGlyphRunMaker`.

## Purpose
The **device-independent part of glyph painting**: it prepares a glyph run for painting with a transform and a context. `Init` binds the run resource, the painter memory (`CGlyphPainterMemory`) and the context state; `PrepareTransforms` decomposes the glyph transform (the 2x2 part of the run's matrix and the origin) into the scale and skew used to place glyphs and to choose the bitmap size (the glyph bitmaps are rasterised at the device scale); `MakeAlphaMap` produces the coverage (alpha) map of the run (through `CGlyphRunMaker`). `InitForPrecomp` sets up a painter for a precomputed run (scale and origin from the caller, no context).

## Field layout (as used)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x78 (DWORD 30) | `float` | m_scaleX | 1.0 in `InitForPrecomp` |
| +0x7C (DWORD 31) | `UINT` | (zeroed) | |
| +0x84 (DWORD 33) | `float` | m_scaleY | 1.0 in `InitForPrecomp` |
| +0x88 .. | `float[]` | m_matrix2x2 | the 2x2 transform part (`a`, `b`, `c`, `d` at +0xB8..+0xC4 after `PrepareTransforms`), `det = a*d - b*c` |
| +0x90 (QWORD 18) | `CContextState*` | m_context | from `Init` (`a4` = `CContextState`), NULL in `InitForPrecomp` |
| +0x70 (QWORD 14) | `CGlyphRunResource*` | m_pRun | the run (confirmed by `CGlyphRunMaker`, which reads its storage at run+0x20 and glyph cache at run+0x38) |
| +0xF8 | `float` | m_glyphScaleX | multiplied by the x overscale in `CGlyphRunMaker::CalculateGlyphPositions` (name (guess)) |
| +0xFC | `float` | m_glyphScaleY | likewise for y (the result is multiplied by 0) |
| +0x100 | `UINT` | m_faceIndex | the glyph cache face (`GLYPH_BITMAP_REQUEST::faceIndex`) |
| +0x118 (QWORD 35) | `CGlyphPainterMemory*` | m_pMemory | confirmed: `CGlyphRunMaker::Init` copies it to the maker's +0x68 and uses it as the lazy blocks |
| +0x120 (QWORD 36) | `CD3DGlyphBank`-side / alpha map pointer | m_alphaMap | zeroed by `InitForPrecomp`; `EnsureAlphaMap` checks it |
| +0x128 (DWORD 38) | `float` | m_alphaScale | 1.0 in `InitForPrecomp` |

(Offsets are the decompile's `this + N` reads; the base object of `CGlyphRunMaker` occupies the first part.)

## Methods
### 0x7FF4E0D564C `bool Init(CGlyphPainterMemory *mem, CGlyphRunResource *run, CContextState *ctx)`
Stores `mem` (+0x118 = `this[35]`? the decompile sets `this[35] = a2` = memory? see Open questions), `run` (+0x110, `this[14]`?), and `ctx` (`this[18]`); copies the run's and context's DWORD parameters (`a4+364..412`: flags, scale and origin terms) into the painter's `m_matrix` block; sets the identity 2x3 values (`1, 0, 0, 1, 0, 0`); computes the determinant-based inverse used by the glyph mapping (`v8 = 1/(a*d - b*c)`). Returns true when the matrix is invertible (the decompile's `bool` result).

### 0x7FF4E0D5F4C `HRESULT PrepareTransforms(CBaseGlyphRun *run)`
Calls `CGlyphRunMaker::Init(this, this)` (maker setup), copies the run's scale and skew terms (`this[63]`, `this[62]`) into the painter's matrix block, computes `v8 = 1 / (a*d - b*c)` (the inverse determinant), and stores the 2x3 transform (`v14[0] = a*v8` etc.) used to place the glyphs in the rasterised bitmap. No error path.

### 0x7FF4E0F2A10 `HRESULT MakeAlphaMap(CBaseGlyphRun *run)`
Produces the run's alpha map through `CGlyphRunMaker`: `ComposeBitmapRequest`, `GetBitmaps`, `CalculateGlyphPositions`, `CalculateBitmapBox`, `ComposeGlyphs`, `ThickenBitmap` (if emboldening), `CalculateAlphaBox` (see `CGlyphRunMaker.md`). The result is the coverage bitmap stored in the run's alpha map, `CGlyphPainterMemory` provides the scratch memory (`CleanHuge` releases big blocks, `CGlyphPainterMemory.md`).

### 0x7FF4E0F3218 `bool InitForPrecomp(CGlyphPainterMemory *mem, CGlyphRunResource *run, float scaleX, float scaleY, UINT flags)`
Sets the run and memory, clears the context and the alpha map pointer, sets the scales to `scaleX`/`scaleY` (the decompile's constants `1.0` at `+0x78`, `+0x84`, `+0x128` are the defaults used when the caller passes 1), and the flags.

## Constants
- Float `1.0` (`0x3F800000`) as the default scale in `InitForPrecomp`.
- `DoStackCapture` lines: not collected in this pass.

## Relationships
- Base of `CD3DGlyphRunPainter` (`CD3DGlyphRunPainter.md`) through `CGlyphRunMaker`.
- Uses `CGlyphRunMaker` (`CGlyphRunMaker.md`), `CGlyphPainterMemory` (`CGlyphPainterMemory.md`), `CContextState` (outside group), `CGlyphRunResource` (outside group; its storage is `CGlyphRunStorage.md`).

## Open questions
1. Answered in layer 3: +0x118 is the memory and +0x70 the run (`CGlyphRunMaker`). `/src/CBaseGlyphRunPainter.h` is a
   partial layout with only the fields the maker reads; layer 8 completes it.
2. The 2x2 matrix block layout (`+0xB8..+0xC4`) and `PrepareTransforms`'s use of `this[63]`/`this[62]`: confirm with the matrix class (`CBaseMatrix`/`CMILMatrix`).

## Re-implementation (layer 7b)
`src/CBaseGlyphRunPainter.h/.cpp` · tests: Glyph_Run, Diff_GlyphPainterTransforms.

- 0x130 bytes: `CGlyphRunMaker`, the run +0x70, the world transform (2-D part of `CContextState` +0x168) +0x78, the context +0x90, world-to-device +0x98 (a copy), the realization's scale matrix +0xB0, the render transform (alpha map to device: inverse(scale) * world) +0xC8, its inverse +0xE0, the scale +0xF8/+0xFC, face +0x100, face flags +0x104, signature +0x108, the realization +0x110, the painter memory +0x118 (the device's glyph bank +0x30), the alpha map +0x120, the small-scale flag +0x128 (det < 0.45: no ClearType).
- `Init` fails below |det| 1.1920929e-6; the x scale is |m11| when m12 is 0 and |m22| > |m21|, else the x axis' length; y is |det| / x. `CBaseGlyphRun` (0x20): alpha box +0x00, flags +0x10 (0x08 geometry made, 0x10 empty, 0x20 persistent, 0x40 several sub-glyphs).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

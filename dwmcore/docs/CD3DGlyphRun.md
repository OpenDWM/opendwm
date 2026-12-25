# CD3DGlyphRun
**Base:** none (device-side record of one glyph run; owned by `CGlyphRunRealization`) · **Implements:** none · **Size:** not known here (fields used reach +0x20; the object is allocated in the run's realization code)
**Source:** export/classes/CD3DGlyphRun.c (2 functions; 144 lines)

**Coverage note:** only the two method headers and their main loops were read: `ValidateGeometry` and `MakeGeometry` are summarised from their structure and call sites, not decoded line by line.

## Purpose
The D3D-side geometry of a glyph run on one device: the list of sub-glyphs (`CD3DSubGlyph`, one per glyph, each with its alpha-map rectangle in an atlas tank, see `CD3DSubGlyph.md`) and the vertex geometry that places them. `ValidateGeometry` makes sure the geometry matches the current transform and run state; `MakeGeometry` builds it. The painter (`CD3DGlyphRunPainter::Paint`) calls `ValidateGeometry` on the run before drawing it (the decompile's `CD3DGlyphRun::ValidateGeometry(run)` call with the run at `painter+312`).

## Field layout (as used)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x10 | `UINT` | m_flags | glyph run flags; bit `0x10` and `0x20` are tested by the painter (`0x10`: geometry is needed, `0x20`: keep alpha maps) |
| +0x20 | `void*` | m_pGeometry | the vertex geometry (a `CHwTVertexBuffer`-style object or an allocated vertex array); checked for NULL by `ValidateGeometry` |
| +0x20 array | `CD3DSubGlyph*` list | m_subGlyphs | the sub-glyph list (`while (*(this+32))` walk in `MakeGeometry`) |

## Methods
### 0x7FF4E0D5EFC `HRESULT ValidateGeometry(CD3DGlyphRunPainter *painter)`
Ensures that the geometry object exists and is valid for the painter's transform; if the geometry is missing or stale (`flags & 0x10`), calls `MakeGeometry(painter)`. Returns the status (`DoStackCapture` on failure, not read in detail).

### 0x7FF4E0F3060 `HRESULT MakeGeometry(CD3DGlyphRunPainter *painter)`
Walks the sub-glyph list; for each glyph (`while (1)` loops over the glyph and its alpha map), computes the glyph quad (position from the run's origin and the glyph offsets, the alpha rectangle in the tank as texture coordinates) and writes the vertices into a newly allocated buffer (`GpMalloc`/`Alloc` with `DoStackCapture` 216 (0xD8) on allocation failure with `E_OUTOFMEMORY`). The result replaces `m_pGeometry`.

## Constants
- `DoStackCapture` line 216 (0xD8, allocation).
- Run flags: `0x10` geometry must be rebuilt, `0x20` keep alpha maps.

## Relationships
- Owned by `CGlyphRunRealization` (`CGlyphRunRealization.md`) per device; uses `CD3DSubGlyph` (`CD3DSubGlyph.md`) and the atlas tanks (`CD3DGlyphTank.md`, `CD3DGlyphBank.md`).
- Driven by `CD3DGlyphRunPainter` (`CD3DGlyphRunPainter.md`).

## Open questions
1. The vertex format of the glyph quads (position + texcoord + colour?) and the geometry object type at +0x20: read `MakeGeometry` fully.
2. The object size and the exact list layout of the sub-glyphs.

## Re-implementation (layer 7b)
`src/CD3DGlyphRun.h/.cpp` · tests: Diff_GlyphGeometry.

- 0x30 bytes (AllocClear): `CBaseGlyphRun`, the sub-glyph list +0x20. `MakeGeometry` tiles the alpha box padded by 3 subpixels and 1 row into tiles of at most (width limit - 3) by (maximum tank height - 1), overlapping by the padding, built from the last tile backwards; it sets 0x08 and 0x40 (more than one tile).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

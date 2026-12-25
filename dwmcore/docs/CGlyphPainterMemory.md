# CGlyphPainterMemory
**Base:** none · **Implements:** none · **Size:** 0x40 bytes (four `CLazyMemBlock`s)
**Source:** export/classes/CGlyphPainterMemory.c (1 function); `/src/CGlyphPainterMemory.{h,cpp}`.

## Purpose
The scratch buffers of the glyph painters, kept between glyph runs. `CBaseGlyphRunPainter` +0x118 points at one;
`CGlyphRunMaker::Init` copies the pointer to its +0x68.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CLazyMemBlock` | m_positions | `CGlyphRunMaker`: 8 bytes per glyph |
| +0x10 | `CLazyMemBlock` | m_bitmaps | `CGlyphRunMaker`: the glyph bitmap pointers |
| +0x20 | `CLazyMemBlock` | m_coverage | `CGlyphRunMaker::ComposeGlyphs`: the 1bpp bitmap |
| +0x30 | `CLazyMemBlock` | m_alphaMap | the painter's filtered alpha map (layer 8; its size is the DWORD at +0x38) |

## Methods
### 0x7FF4E0C2A5C `void CleanHuge()`
Frees `m_alphaMap` when it has grown past 0x4000 bytes.

## Open questions
1. Who calls CleanHuge (layer 8).

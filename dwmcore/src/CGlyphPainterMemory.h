#pragma once

// docs/CGlyphPainterMemory.md: the scratch buffers of the glyph painters, kept between runs (CBaseGlyphRunPainter
// +0x118; CGlyphRunMaker uses the first three).

#include "CLazyMemBlock.h"

class CGlyphPainterMemory
{
public:
    void CleanHuge();

    CLazyMemBlock m_positions;      // +0x00 CGlyphRunMaker: the glyph positions (8 bytes per glyph)
    CLazyMemBlock m_bitmaps;        // +0x10 CGlyphRunMaker: the glyph bitmap pointers
    CLazyMemBlock m_coverage;       // +0x20 CGlyphRunMaker: the composed 1bpp coverage
    CLazyMemBlock m_alphaMap;       // +0x30 the painter's filtered alpha map (layer 8)
};
static_assert(sizeof(CGlyphPainterMemory) == 0x40, "CGlyphPainterMemory layout");

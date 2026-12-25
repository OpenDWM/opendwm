#pragma once

// docs/CGlyphRunMaker.md: rasterises a glyph run into coverage. The glyph bitmaps come from the glyph cache as 1bpp
// images at 6x horizontal resolution (udwm renders them that way); ComposeGlyphs ORs them into one 1bpp bitmap,
// ThickenBitmap emboldens it, and FilterBox turns it into one byte of coverage per subpixel (a third of a pixel), with
// a box filter over each subpixel and its neighbours. CBaseGlyphRunPainter (layer 8) derives from it.

#include "dwmcore.h"

class CBaseGlyphRunPainter;
class CGlyphPainterMemory;

// A glyph bitmap of the glyph cache, as sent by udwm (MILGLYPHBITMAP_METRICS in udwm's CGlyphCache.cpp), followed by
// its bits (rows of `stride` bytes, the first pixel in the least significant bit of each DWORD).
struct MILGLYPHBITMAP
{
    UINT reserved0[2];          // +0x00
    int originX;                // +0x08 added to the glyph's x (name (guess); 0 from udwm)
    int originY;                // +0x0C subtracted from the baseline: the bitmap's top is at -originY
    int blackBoxX;              // +0x10 subtracted from the glyph's x (name (guess); 0 from udwm)
    UINT reserved14[2];         // +0x14
    UINT width;                 // +0x1C in subsamples (6 per pixel)
    UINT height;                // +0x20 rows; 0 for an empty glyph
    UINT stride;                // +0x24 bytes per row
    BYTE bits[1];               // +0x28
};
static_assert(offsetof(MILGLYPHBITMAP, width) == 0x1C, "MILGLYPHBITMAP layout");
static_assert(offsetof(MILGLYPHBITMAP, bits) == 0x28, "MILGLYPHBITMAP layout");

// The request CMilSlaveGlyphCache::GetBitmaps answers: the bitmaps of `glyphCount` glyphs of one face.
struct GLYPH_BITMAP_REQUEST
{
    UINT faceIndex;                     // +0x00
    const WORD *pGlyphIndices;          // +0x08
    const MILGLYPHBITMAP **ppBitmaps;   // +0x10 filled by GetBitmaps (NULL for a glyph without a bitmap)
    WORD glyphCount;                    // +0x18
    WORD faceFlags;                     // +0x1A set by GetBitmaps (the face's flags)
};
static_assert(sizeof(GLYPH_BITMAP_REQUEST) == 0x20, "GLYPH_BITMAP_REQUEST layout");

// One glyph's position in the composed bitmap: x in subsamples, y in rows.
struct GlyphPosition
{
    int x;
    int y;
};

class CGlyphRunMaker : public GLYPH_BITMAP_REQUEST
{
public:
    CGlyphRunMaker();

    void Init(CBaseGlyphRunPainter *pPainter);
    HRESULT ComposeBitmapRequest();
    HRESULT GetBitmaps();
    void CalculateGlyphPositions();
    bool CalculateBitmapBox();
    void CalculateAlphaBox();
    void FilterBox(BYTE *pAlpha, int alphaStride);
    HRESULT MakeBitmap(RECT *prcAlpha);

    // (private in the original; public for the tests)
    HRESULT ComposeGlyphs();
    void ThickenBitmap();

public:
    CBaseGlyphRunPainter *m_pPainter;   // +0x20 the painter this maker is the base of
    GlyphPosition *m_pPositions;        // +0x28 per glyph (in m_pMemory->m_positions)
    BYTE *m_pCoverage;                  // +0x30 the composed 1bpp bitmap (in m_pMemory->m_coverage)
    UINT m_coverageStride;              // +0x38 bytes, a multiple of 4
    UINT m_thickening;                  // +0x3C extra subsamples ORed in to the right (0..6)
    int m_overscaleX;                   // +0x40 subsamples per pixel: 6 (set by GetBitmaps)
    int m_overscaleY;                   // +0x44 rows per pixel: 1 (set by GetBitmaps; FilterBox also handles 5)
    RECT m_rcBitmap;                    // +0x48 the composed bitmap's box, in subsamples and rows
    RECT m_rcAlpha;                     // +0x58 the alpha map's box, in subpixels and pixels
    CGlyphPainterMemory *m_pMemory;     // +0x68
};
static_assert(offsetof(CGlyphRunMaker, m_pPainter) == 0x20, "CGlyphRunMaker layout");
static_assert(offsetof(CGlyphRunMaker, m_rcBitmap) == 0x48, "CGlyphRunMaker layout");
static_assert(offsetof(CGlyphRunMaker, m_pMemory) == 0x68, "CGlyphRunMaker layout");
static_assert(sizeof(CGlyphRunMaker) == 0x70, "CGlyphRunMaker layout");

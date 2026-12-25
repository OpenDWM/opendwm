#pragma once

// docs/CD3DGlyphRun.md, docs/CD3DSubGlyph.md: a glyph run realization's geometry on one device: its alpha map cut
// into sub-glyphs (tiles that fit a glyph tank, overlapping by the filter's reach), each with its place in a tank.
// Owned by the CGlyphRunRealization (by device index), which frees them.

#include "CBaseGlyphRunPainter.h"

class CD3DGlyphTank;
class CD3DGlyphRunPainter;

class CD3DSubGlyph
{
public:
    ~CD3DSubGlyph();

    HRESULT ValidateAlphaMap(CD3DGlyphRunPainter *pPainter);
    void FreeAlphaMap();

    CD3DSubGlyph *m_pNext;      // +0x00
    CD3DGlyphTank *m_pTank;     // +0x08 AddRef'd while the alpha map is uploaded
    RECT m_rc;                  // +0x10 the tile in the alpha map's space
    POINT m_ptOffset;           // +0x20 its texel position in the tank minus its top-left
};
static_assert(offsetof(CD3DSubGlyph, m_rc) == 0x10, "CD3DSubGlyph layout");
static_assert(sizeof(CD3DSubGlyph) == 0x28, "CD3DSubGlyph layout");

class CD3DGlyphRun : public CBaseGlyphRun
{
public:
    HRESULT ValidateGeometry(CD3DGlyphRunPainter *pPainter);

    // Frees the sub-glyphs (inlined in ~CGlyphRunRealization and MakeGeometry's failure path).
    void FreeSubGlyphs();

private:
    HRESULT MakeGeometry(CD3DGlyphRunPainter *pPainter);

public:
    CD3DSubGlyph *m_pSubGlyphs;     // +0x20
    void *m_pReserved28;            // +0x28 not used
};
static_assert(offsetof(CD3DGlyphRun, m_pSubGlyphs) == 0x20, "CD3DGlyphRun layout");
static_assert(sizeof(CD3DGlyphRun) == 0x30, "CD3DGlyphRun layout");

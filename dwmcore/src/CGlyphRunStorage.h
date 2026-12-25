#pragma once

// docs/CGlyphRunStorage.md: the glyphs of a glyph run (CGlyphRunResource +0x20), copied from MILCMD_GLYPHRUN_CREATE:
// the x positions of the glyphs after the first, and the glyph indices.

#include "dwmcore.h"

struct MILCMD_GLYPHRUN_CREATE;

extern volatile LONG g_uiCMILGlyphRunCount;     // 0x7FF4E189048 live glyph runs (decremented by the destructor)

class CGlyphRunStorage
{
public:
    ~CGlyphRunStorage();

    HRESULT InitStorage(const MILCMD_GLYPHRUN_CREATE *pCmd, UINT cbCmd);

    WORD m_glyphCount;          // +0x00 1..0xFFFF (0 after a failed InitStorage)
    int m_boldStrength;         // +0x04 added to the text contrast level as the emboldening, CGlyphRunMaker::Init (name (guess))
    float *m_pGlyphPositions;   // +0x08 m_glyphCount - 1 x positions (glyph 0 is at 0); the heap block
    WORD *m_pGlyphIndices;      // +0x10 m_glyphCount glyph indices, in the same block

private:
    HRESULT SecurityCheck();
};
static_assert(offsetof(CGlyphRunStorage, m_pGlyphPositions) == 0x08, "CGlyphRunStorage layout");
static_assert(sizeof(CGlyphRunStorage) == 0x18, "CGlyphRunStorage layout");

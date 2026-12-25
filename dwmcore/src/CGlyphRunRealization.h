#pragma once

// docs/CGlyphRunRealization.md: one realization of a glyph run (a scale and a face of its glyph cache): its bounds and
// the D3D glyph runs of the devices that drew it (layer 7).

#include "DynArray.h"
#include "TMilRect.h"

class CD3DGlyphRun;
class CGlyphRunResource;

class CGlyphRunRealization
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CGlyphRunRealization(float scaleX, float scaleY, UINT faceIndex);
    ~CGlyphRunRealization();

    HRESULT CalculateBoundingRect(CGlyphRunResource *pGlyphRun);
    HRESULT GetD3DGlyphRun(UINT index, CD3DGlyphRun **ppGlyphRun);
    void SetD3DGlyphRun(UINT index, CD3DGlyphRun *pGlyphRun);

    float m_scaleX;                             // +0x00
    float m_scaleY;                             // +0x04
    UINT m_faceIndex;                           // +0x08
    MilRectF m_rcBounds;                        // +0x0C
    DynArray<CD3DGlyphRun *, 0> m_d3dGlyphRuns;  // +0x20 by device index; inline storage for 2
    CD3DGlyphRun *m_rgpInlineGlyphRuns[2];      // +0x40
};
static_assert(offsetof(CGlyphRunRealization, m_rcBounds) == 0x0C, "CGlyphRunRealization layout");
static_assert(offsetof(CGlyphRunRealization, m_d3dGlyphRuns) == 0x20, "CGlyphRunRealization layout");
static_assert(sizeof(CGlyphRunRealization) == 0x50, "CGlyphRunRealization layout");

#pragma once

// docs/CD3DGlyphRunPainter.md: draws a glyph run with a solid brush on a device: the run's realization gets a
// CD3DGlyphRun per device, its alpha map is cut into sub-glyphs uploaded to glyph tanks, and each sub-glyph is drawn
// as a quad (triangle strip) through the text shaders (grayscale or ClearType). Constructed on the stack by
// CHwSurfaceRenderTarget::DrawGlyphs.

#include "CBaseGlyphRunPainter.h"
#include "DisplayId.h"
#include "MilImaging.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class CD3DGlyphRun;
class CD3DSubGlyph;
class CD3DSurface;
class CBrushRealizer;
struct BrushContext;

// What the render target's DrawGlyphs passes (the fields the painter reads; layer 8/9 complete it).
struct DrawGlyphsParameters
{
    CContextState *pContextState;       // +0x00 its +0x1B0 is the target's DisplaySettings
    BrushContext *pBrushContext;        // +0x08
    CGlyphRunResource *pGlyphRun;       // +0x10
    CBrushRealizer *pBrushRealizer;     // +0x18 a solid brush
    MilRectF rcBounds;                  // +0x20 the run's device bounds
    bool fClearType;                    // +0x30 the caller allows ClearType
};
static_assert(offsetof(DrawGlyphsParameters, rcBounds) == 0x20, "DrawGlyphsParameters layout");

class CD3DGlyphRunPainter : public CBaseGlyphRunPainter
{
    friend class CD3DSubGlyph;
    friend class CD3DGlyphRun;

public:
    CD3DGlyphRunPainter();

    HRESULT Paint(DrawGlyphsParameters &parameters, bool fClearType, CD3DDeviceLevel1 *pDevice, DXGI_FORMAT fmtTarget,
                  bool fTargetHasAlpha, ColorSpace colorSpace, DisplayId displayId);
    HRESULT EnsureAlphaMap();

private:
    HRESULT ValidateGlyphRun();
    void FillQuad(void *pvVertices) const;
    HRESULT DrawRectangle();
    HRESULT DrawClearTypeRectangle();

public:
    CD3DDeviceLevel1 *m_pDevice;            // +0x130
    CD3DGlyphRun *m_pGlyphRun;              // +0x138 the realization's run on this device
    CD3DSubGlyph *m_pSubGlyph;              // +0x140 the one being drawn
    const MILMatrix3x2 *m_pmatRender;       // +0x148 (&m_matRender)
    float m_rUScale;                        // +0x150 texture u per alpha map pixel (3 subpixels)
    float m_rVScale;                        // +0x154
    float m_rUOffset;                       // +0x158
    float m_rVOffset;                       // +0x15C
    CD3DSurface *m_pTankSurface;            // +0x160 not AddRef'd
    float m_rClearTypeOffsetX;              // +0x168 the subpixel tap offsets (pixel shader c1)
    float m_rClearTypeOffsetY;              // +0x16C
    D3DCOLORVALUE m_color;                  // +0x170 the brush colour in the target's colour space
    float m_rLeft;                          // +0x180 the sub-glyph's quad in the alpha map's space (pixels)
    float m_rRight;                         // +0x184
    float m_rTop;                           // +0x188
    float m_rBottom;                        // +0x18C
};
static_assert(offsetof(CD3DGlyphRunPainter, m_pDevice) == 0x130, "CD3DGlyphRunPainter layout");
static_assert(offsetof(CD3DGlyphRunPainter, m_rUScale) == 0x150, "CD3DGlyphRunPainter layout");
static_assert(offsetof(CD3DGlyphRunPainter, m_color) == 0x170, "CD3DGlyphRunPainter layout");
static_assert(offsetof(CD3DGlyphRunPainter, m_rLeft) == 0x180, "CD3DGlyphRunPainter layout");
static_assert(sizeof(CD3DGlyphRunPainter) == 0x190, "CD3DGlyphRunPainter layout");

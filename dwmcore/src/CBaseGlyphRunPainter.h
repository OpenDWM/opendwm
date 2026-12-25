#pragma once

// docs/CBaseGlyphRunPainter.md: the transforms and the alpha map of one glyph run drawn under one context: the
// world transform split into the glyph cache's scale (a realization of the run) and the remaining render transform,
// and the run's coverage filtered into an alpha map (one byte per subpixel). CD3DGlyphRunPainter draws it; the glyph
// run realization uses it on the stack to compute bounds (InitForPrecomp).

#include "CGlyphRunMaker.h"
#include "MILMatrix3x2.h"

class CGlyphRunResource;
class CGlyphRunRealization;
struct CContextState;

// The part of a device's glyph run that the painter fills (CD3DGlyphRun derives from it).
class CBaseGlyphRun
{
public:
    // m_flags
    static const DWORD c_fGeometryValid = 0x08;     // the sub-glyphs are made
    static const DWORD c_fEmpty = 0x10;             // the alpha map is empty: nothing to draw
    static const DWORD c_fPersistent = 0x20;        // drawn before: keep its alpha maps in the glyph tanks
    static const DWORD c_fMultipleSubGlyphs = 0x40; // more than one sub-glyph: cull each against the clip

    RECT m_rcAlpha;             // +0x00 the alpha map's box (subpixels horizontally, pixels vertically)
    DWORD m_flags;              // +0x10
    BYTE m_reserved14[0xC];     // +0x14 not used
};
static_assert(sizeof(CBaseGlyphRun) == 0x20, "CBaseGlyphRun layout");

class CBaseGlyphRunPainter : public CGlyphRunMaker
{
public:
    bool Init(CGlyphPainterMemory *pMemory, CGlyphRunResource *pRun, CContextState *pContextState);
    const MILMatrix3x2 &InitForPrecomp(CGlyphPainterMemory *pMemory, CGlyphRunResource *pRun, float scaleX,
                                       float scaleY, UINT uFaceIndex);
    HRESULT PrepareTransforms(CBaseGlyphRun *pRun);
    HRESULT MakeAlphaMap(CBaseGlyphRun *pRun);

public:
    CGlyphRunResource *m_pRun;          // +0x070
    MILMatrix3x2 m_matWorld;            // +0x078 the context's world transform (2-D part)
    CContextState *m_pContextState;     // +0x090 NULL for a precomputed run
    MILMatrix3x2 m_matWorldToDevice;    // +0x098 (a copy of m_matWorld)
    MILMatrix3x2 m_matScale;            // +0x0B0 (scaleX, 0, 0, scaleY, 0, 0): the realization's scale
    MILMatrix3x2 m_matRender;           // +0x0C8 the alpha map's space to device: inverse(m_matScale) * world
    MILMatrix3x2 m_matRenderInverse;    // +0x0E0
    float m_glyphScaleX;                // +0x0F8 the realization's scale (from the world transform's scale)
    float m_glyphScaleY;                // +0x0FC
    UINT m_faceIndex;                   // +0x100 the glyph cache face of the realization
    UINT m_faceFlags;                   // +0x104
    UINT64 m_signature;                 // +0x108
    CGlyphRunRealization *m_pRealization;   // +0x110
    CGlyphPainterMemory *m_pMemory;     // +0x118
    BYTE *m_pAlphaMap;                  // +0x120 the filtered coverage (in m_pMemory->m_alphaMap), NULL until made
    bool m_fSmallScale;                 // +0x128 det(m_matRender) < 0.45: no ClearType
};
static_assert(offsetof(CBaseGlyphRunPainter, m_matWorld) == 0x78, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_pContextState) == 0x90, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_matRender) == 0xC8, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_glyphScaleX) == 0xF8, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_pRealization) == 0x110, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_pMemory) == 0x118, "CBaseGlyphRunPainter layout");
static_assert(offsetof(CBaseGlyphRunPainter, m_fSmallScale) == 0x128, "CBaseGlyphRunPainter layout");
static_assert(sizeof(CBaseGlyphRunPainter) == 0x130, "CBaseGlyphRunPainter layout");

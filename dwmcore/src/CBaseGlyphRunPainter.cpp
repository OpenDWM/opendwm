// docs/CBaseGlyphRunPainter.md

#include "CBaseGlyphRunPainter.h"
#include "CGlyphPainterMemory.h"
#include "CGlyphRunResource.h"
#include "Instrumentation.h"
#include <math.h>

// The 2-D part of CContextState's world transform (a CMILMatrix at +0x168; CContextState is a layer-9 class, read
// by offset like CHwBrushContext does).
static void GetWorldTransform2D(const CContextState *pContextState, MILMatrix3x2 *pMatrix)
{
    const float *m = reinterpret_cast<const float *>(reinterpret_cast<const BYTE *>(pContextState) + 0x168);
    pMatrix->m_11 = m[0];
    pMatrix->m_12 = m[1];
    pMatrix->m_21 = m[4];
    pMatrix->m_22 = m[5];
    pMatrix->m_dx = m[12];
    pMatrix->m_dy = m[13];
}

// The inverse of (scaleX, b, c, scaleY, dx, dy) as PrepareTransforms and InitForPrecomp compute it.
static void InvertScale(const MILMatrix3x2 &s, MILMatrix3x2 *pInverse)
{
    float inv = 1.0f / ((s.m_11 * s.m_22) - (s.m_12 * s.m_21));
    pInverse->m_11 = s.m_22 * inv;
    pInverse->m_12 = -(s.m_12 * inv);
    pInverse->m_21 = -(s.m_21 * inv);
    pInverse->m_22 = s.m_11 * inv;
    pInverse->m_dx = ((s.m_dy * s.m_21) - (s.m_dx * s.m_22)) * inv;
    pInverse->m_dy = ((s.m_dx * s.m_12) - (s.m_dy * s.m_11)) * inv;
}

// 0x7FF4E0D564C CBaseGlyphRunPainter::Init
// Splits the world transform: the realization's scale is the length of the transformed x axis (|m11| when the
// transform has no shear in x and y dominates), and det / scaleX vertically. False when the transform is degenerate
// or the run has no realization.
bool CBaseGlyphRunPainter::Init(CGlyphPainterMemory *pMemory, CGlyphRunResource *pRun, CContextState *pContextState)
{
    m_pRun = pRun;
    m_pMemory = pMemory;
    m_pContextState = pContextState;
    GetWorldTransform2D(pContextState, &m_matWorld);
    m_pAlphaMap = nullptr;

    MILMatrix3x2 identity = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    m_matWorldToDevice.SetProduct(identity, m_matWorld);

    const MILMatrix3x2 &m = m_matWorldToDevice;
    float det = fabsf((m.m_22 * m.m_11) - (m.m_21 * m.m_12));
    if (1.1920929e-6f > det)
        return false;

    float scaleX;
    if (m.m_12 == 0.0f && fabsf(m.m_22) > fabsf(m.m_21))
        scaleX = fabsf(m.m_11);
    else
        scaleX = sqrtf((m.m_11 * m.m_11) + (m.m_12 * m.m_12));
    m_glyphScaleX = scaleX;

    float scaleY = 0.0f;
    if (scaleX != 0.0f)
        scaleY = fabsf((m.m_22 * m.m_11) - (m.m_21 * m.m_12)) / scaleX;
    m_glyphScaleY = scaleY;

    return m_pRun->GetAvailableScale(&m_glyphScaleX, &m_glyphScaleY, &m_faceIndex, &m_faceFlags, &m_signature,
                                     &m_pRealization);
}

// 0x7FF4E0F3218 CBaseGlyphRunPainter::InitForPrecomp
// A painter without a context, at a realization's scale: returns the alpha map's space to world transform.
const MILMatrix3x2 &CBaseGlyphRunPainter::InitForPrecomp(CGlyphPainterMemory *pMemory, CGlyphRunResource *pRun,
                                                         float scaleX, float scaleY, UINT uFaceIndex)
{
    m_pMemory = pMemory;
    m_pRun = pRun;
    m_pContextState = nullptr;
    m_matWorld = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    m_pAlphaMap = nullptr;
    m_matWorldToDevice = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    m_faceIndex = uFaceIndex;
    m_glyphScaleY = scaleY;
    m_glyphScaleX = scaleX;
    m_matScale = { scaleX, 0.0f, 0.0f, scaleY, 0.0f, 0.0f };

    MILMatrix3x2 inverse;
    InvertScale(m_matScale, &inverse);
    m_matRender.SetProduct(inverse, m_matWorldToDevice);
    return m_matRender;
}

// 0x7FF4E0D5F4C CBaseGlyphRunPainter::PrepareTransforms
// The render transform (alpha map to device) and its inverse; small scales (det < 0.45) draw without ClearType.
HRESULT CBaseGlyphRunPainter::PrepareTransforms(CBaseGlyphRun *)
{
    CGlyphRunMaker::Init(this);
    m_matScale = { m_glyphScaleX, 0.0f, 0.0f, m_glyphScaleY, 0.0f, 0.0f };

    MILMatrix3x2 inverse;
    InvertScale(m_matScale, &inverse);
    m_matRender.SetProduct(inverse, m_matWorldToDevice);

    const MILMatrix3x2 &r = m_matRender;
    m_fSmallScale = ((r.m_22 * r.m_11) - (r.m_21 * r.m_12)) < 0.44999999f;

    float inv = 1.0f / ((r.m_22 * r.m_11) - (r.m_12 * r.m_21));
    m_matRenderInverse.m_11 = r.m_22 * inv;
    m_matRenderInverse.m_12 = -(inv * r.m_12);
    m_matRenderInverse.m_21 = -(inv * r.m_21);
    m_matRenderInverse.m_22 = inv * r.m_11;
    m_matRenderInverse.m_dx = ((r.m_dy * r.m_21) - (r.m_dx * r.m_22)) * inv;
    m_matRenderInverse.m_dy = ((r.m_dx * r.m_12) - (r.m_dy * r.m_11)) * inv;
    return S_OK;
}

// 0x7FF4E0F2A10 CBaseGlyphRunPainter::MakeAlphaMap
// Rasterizes the run (MakeBitmap fills the run's alpha box) and filters it into the memory's alpha map block.
HRESULT CBaseGlyphRunPainter::MakeAlphaMap(CBaseGlyphRun *pRun)
{
    if (CGlyphRunMaker::MakeBitmap(&pRun->m_rcAlpha) == S_FALSE)
    {
        pRun->m_flags |= CBaseGlyphRun::c_fEmpty;
        return S_OK;
    }
    pRun->m_flags &= ~CBaseGlyphRun::c_fEmpty;

    HRESULT hr = S_OK;
    UINT width = (UINT)(pRun->m_rcAlpha.right - pRun->m_rcAlpha.left);
    UINT64 cb64 = (UINT64)width * (UINT)(pRun->m_rcAlpha.bottom - pRun->m_rcAlpha.top);
    UINT cb = (UINT)cb64;
    if (cb64 > 0xFFFFFFFF)
    {
        cb = 0xFFFFFFFF;
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    if (FAILED(hr))
    {
        DoStackCapture(hr, 262);
        return hr;
    }

    m_pAlphaMap = static_cast<BYTE *>(m_pMemory->m_alphaMap.GetMem(cb));
    if (!m_pAlphaMap)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 266);
        return hr;
    }
    CGlyphRunMaker::FilterBox(m_pAlphaMap, (int)width);
    return hr;
}

// docs/CGlyphRunRealization.md

#include "CGlyphRunRealization.h"
#include "CBaseGlyphRunPainter.h"
#include "CD3DGlyphRun.h"
#include "CGlyphPainterMemory.h"
#include "Instrumentation.h"

// 0x7FF4E0F3594 CGlyphRunRealization::CGlyphRunRealization
CGlyphRunRealization::CGlyphRunRealization(float scaleX, float scaleY, UINT faceIndex)
    : m_d3dGlyphRuns(m_rgpInlineGlyphRuns, 2)
{
    m_faceIndex = faceIndex;
    m_scaleX = scaleX;
    m_scaleY = scaleY;
}

// 0x7FF4E0F1BCC CGlyphRunRealization::~CGlyphRunRealization
// Frees the D3D glyph runs of the devices, with their sub-glyphs (which give back their tank rectangles).
CGlyphRunRealization::~CGlyphRunRealization()
{
    for (int i = (int)m_d3dGlyphRuns.GetCount() - 1; i >= 0; i--)
    {
        CD3DGlyphRun *pRun = m_d3dGlyphRuns[i];
        if (pRun)
        {
            pRun->FreeSubGlyphs();
            GpFree(pRun);
        }
    }
}

// 0x7FF4E0D50E0 CGlyphRunRealization::GetD3DGlyphRun
// The glyph run of a device; the list grows (with NULL slots) to cover the index.
HRESULT CGlyphRunRealization::GetD3DGlyphRun(UINT index, CD3DGlyphRun **ppGlyphRun)
{
    HRESULT hr = S_OK;
    if (index < m_d3dGlyphRuns.GetCount())
    {
        *ppGlyphRun = m_d3dGlyphRuns[index];
        return hr;
    }

    *ppGlyphRun = nullptr;
    while (index >= m_d3dGlyphRuns.GetCount())
    {
        hr = m_d3dGlyphRuns.Add(nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 618);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0F31FC CGlyphRunRealization::SetD3DGlyphRun
void CGlyphRunRealization::SetD3DGlyphRun(UINT index, CD3DGlyphRun *pGlyphRun)
{
    m_d3dGlyphRuns[index] = pGlyphRun;
}

// 0x7FF4E0F3D50 CGlyphRunRealization::CalculateBoundingRect
// The world bounds of the run at this realization: the alpha box of the composed glyph bitmaps (in a scratch
// painter with its own memory) through the alpha map to world transform; empty when there is no bitmap.
HRESULT CGlyphRunRealization::CalculateBoundingRect(CGlyphRunResource *pGlyphRun)
{
    CGlyphPainterMemory memory;
    CBaseGlyphRunPainter painter;
    CGlyphRunMaker maker;
    const MILMatrix3x2 &m = painter.InitForPrecomp(&memory, pGlyphRun, m_scaleX, m_scaleY, m_faceIndex);
    maker.Init(&painter);

    HRESULT hr = maker.ComposeBitmapRequest();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 539);
        return hr;
    }
    hr = maker.GetBitmaps();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 540);
        return hr;
    }
    maker.CalculateGlyphPositions();
    if (!maker.CalculateBitmapBox())
    {
        m_rcBounds.bottom = 0.0f;
        m_rcBounds.right = 0.0f;
        m_rcBounds.top = 0.0f;
        m_rcBounds.left = 0.0f;
        return hr;
    }
    maker.CalculateAlphaBox();

    // The alpha box is in subpixels horizontally.
    float left = (float)((double)maker.m_rcAlpha.left * 0.3333333333333333);
    float right = (float)((double)maker.m_rcAlpha.right * 0.3333333333333333);
    float top = (float)maker.m_rcAlpha.top;
    float bottom = (float)maker.m_rcAlpha.bottom;

    const float rgPX[4] = { left, right, right, left };
    const float rgPY[4] = { top, top, bottom, bottom };
    float minX = 0.0f, maxX = 0.0f, minY = 0.0f, maxY = 0.0f;
    for (UINT i = 0; i < 4; i++)
    {
        float x = ((m.m_11 * rgPX[i]) + (rgPY[i] * m.m_21)) + m.m_dx;
        float y = ((m.m_12 * rgPX[i]) + (rgPY[i] * m.m_22)) + m.m_dy;
        if (i == 0)
        {
            minX = maxX = x;
            minY = maxY = y;
            continue;
        }
        if (minX > x)
            minX = x;
        else if (x > maxX)
            maxX = x;
        if (minY > y)
            minY = y;
        else if (y > maxY)
            maxY = y;
    }
    m_rcBounds.left = minX;
    m_rcBounds.top = minY;
    m_rcBounds.right = maxX;
    m_rcBounds.bottom = maxY;
    return hr;
}

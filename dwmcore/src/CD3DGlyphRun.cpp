// docs/CD3DGlyphRun.md, docs/CD3DSubGlyph.md

#include "CD3DGlyphRun.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DGlyphBank.h"
#include "CD3DGlyphRunPainter.h"
#include "CD3DGlyphTank.h"
#include "Instrumentation.h"

// 0x7FF4E0F1F00 CD3DSubGlyph::~CD3DSubGlyph (a thunk to FreeAlphaMap)
CD3DSubGlyph::~CD3DSubGlyph()
{
    FreeAlphaMap();
}

// 0x7FF4E0F1560 CD3DSubGlyph::FreeAlphaMap
void CD3DSubGlyph::FreeAlphaMap()
{
    if (m_pTank)
    {
        POINT ptLocation = { m_rc.left + m_ptOffset.x, m_rc.top + m_ptOffset.y };
        m_pTank->FreeRect(m_rc.right - m_rc.left, m_rc.bottom - m_rc.top, ptLocation);
        m_pTank->Release();
        m_pTank = nullptr;
    }
}

// 0x7FF4E0F2530 CD3DSubGlyph::ValidateAlphaMap
// Places the tile in a tank (persistent runs in the shared tanks) and uploads its part of the alpha map.
HRESULT CD3DSubGlyph::ValidateAlphaMap(CD3DGlyphRunPainter *pPainter)
{
    if (m_pTank)
        FreeAlphaMap();

    UINT uLine;
    HRESULT hr = pPainter->EnsureAlphaMap();
    if (FAILED(hr))
    {
        uLine = 65;
        goto Failed;
    }

    {
        CD3DGlyphBank *pBank = pPainter->m_pDevice->GetGlyphBank();
        const CD3DGlyphRun *pRun = pPainter->m_pGlyphRun;
        POINT ptLocation;
        hr = pBank->AllocRect(m_rc.right - m_rc.left, m_rc.bottom - m_rc.top,
                              (pRun->m_flags & CBaseGlyphRun::c_fPersistent) != 0, &m_pTank, &ptLocation);
        if (FAILED(hr))
        {
            uLine = 81;
            goto Failed;
        }
        m_pTank->AddRef();
        m_ptOffset.x = ptLocation.x - m_rc.left;
        m_ptOffset.y = ptLocation.y - m_rc.top;
        hr = pBank->RectFillAlpha(m_pTank, ptLocation, pPainter->m_pAlphaMap, pRun->m_rcAlpha, m_rc);
        if (FAILED(hr))
        {
            uLine = 94;
            goto Failed;
        }
    }
    return hr;

Failed:
    DoStackCapture(hr, uLine);
    FreeAlphaMap();
    return hr;
}

// (inlined) frees the sub-glyph list
void CD3DGlyphRun::FreeSubGlyphs()
{
    while (m_pSubGlyphs)
    {
        CD3DSubGlyph *pSubGlyph = m_pSubGlyphs;
        m_pSubGlyphs = pSubGlyph->m_pNext;
        pSubGlyph->~CD3DSubGlyph();
        GpFree(pSubGlyph);
    }
}

// 0x7FF4E0D5EFC CD3DGlyphRun::ValidateGeometry
HRESULT CD3DGlyphRun::ValidateGeometry(CD3DGlyphRunPainter *pPainter)
{
    HRESULT hr = pPainter->PrepareTransforms(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 146);
        return hr;
    }
    if (m_flags & c_fGeometryValid)
        return hr;
    hr = pPainter->EnsureAlphaMap();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 150);
        return hr;
    }
    if (!(m_flags & c_fEmpty))
    {
        hr = MakeGeometry(pPainter);
        if (FAILED(hr))
            DoStackCapture(hr, 153);
    }
    return hr;
}

// 0x7FF4E0F3060 CD3DGlyphRun::MakeGeometry
// Tiles the alpha map, padded by 3 subpixels and 1 row on each side, into sub-glyphs at most the bank's width limit
// by its maximum tank height; neighbours overlap by the padding. The list is built from the last tile backwards.
HRESULT CD3DGlyphRun::MakeGeometry(CD3DGlyphRunPainter *pPainter)
{
    CD3DGlyphBank *pBank = pPainter->m_pDevice->GetGlyphBank();
    int stepY = (int)pBank->GetMaxTankHeight() - 1;
    int stepX = (int)pBank->GetSubGlyphWidthLimit() - 3;
    int right = m_rcAlpha.right + 3;
    int top = m_rcAlpha.top - 1;
    int left = m_rcAlpha.left - 3;
    int bottom = m_rcAlpha.bottom + 1;

    int cColumns = ((int)pBank->GetSubGlyphWidthLimit() - m_rcAlpha.left + right - 4) / stepX;
    int cRows = (stepY - top + bottom - 2) / stepY;
    int cSubGlyphs = cColumns * cRows;

    int rowTop = top + stepY * (cRows - 1);
    int rowBottom = bottom;
    int firstColumnLeft = left + stepX * (cColumns - 1);
    while (rowTop >= top)
    {
        int columnLeft = firstColumnLeft;
        int columnRight = right;
        while (columnLeft >= left)
        {
            CD3DSubGlyph *pSubGlyph = static_cast<CD3DSubGlyph *>(WPF::g_pProcessHeap->AllocClear(sizeof(CD3DSubGlyph)));
            if (!pSubGlyph)
            {
                HRESULT hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 216);
                FreeSubGlyphs();
                return hr;
            }
            pSubGlyph->m_pNext = m_pSubGlyphs;
            m_pSubGlyphs = pSubGlyph;
            pSubGlyph->m_rc.left = columnLeft;
            pSubGlyph->m_rc.top = rowTop;
            pSubGlyph->m_rc.right = columnRight;
            pSubGlyph->m_rc.bottom = rowBottom;
            columnRight = columnLeft + 3;
            columnLeft -= stepX;
        }
        rowBottom = rowTop + 1;
        rowTop -= stepY;
    }

    m_flags |= c_fGeometryValid;
    if (cSubGlyphs > 1)
        m_flags |= c_fMultipleSubGlyphs;
    else
        m_flags &= ~c_fMultipleSubGlyphs;
    return S_OK;
}

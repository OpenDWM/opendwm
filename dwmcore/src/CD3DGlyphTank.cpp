// docs/CD3DGlyphTank.md

#include "CD3DGlyphTank.h"
#include "CD3DSurface.h"

// 0x7FF4E0FA348 CD3DGlyphTank::CD3DGlyphTank
// Allocated with AllocClear (the list link and the row state start at 0).
CD3DGlyphTank::CD3DGlyphTank(CD3DSurface *pSurface, UINT uWidth, UINT uHeight, IMILPoolManager *pManager)
{
    m_pSurface = pSurface;
    pSurface->AddRef();
    m_uWidth = uWidth;
    m_uHeight = uHeight;
    m_rInvWidth = 1.0f / (float)uWidth;
    m_rInvHeight = 1.0f / (float)uHeight;
    InitResource(pManager);
}

// 0x7FF4E0FA438 CD3DGlyphTank::`vector deleting destructor'
CD3DGlyphTank::~CD3DGlyphTank()
{
    ReleaseD3DResources();
}

// 0x7FF4E0FA3DC CD3DGlyphTank::InitResource
void CD3DGlyphTank::InitResource(IMILPoolManager *pManager)
{
    CD3DResource::Init(pManager, m_uWidth * m_uHeight);
}

// 0x7FF4E0FA3F0 CD3DGlyphTank::ReleaseD3DResources
void CD3DGlyphTank::ReleaseD3DResources()
{
    if (m_pSurface)
    {
        m_pSurface->Release();
        m_pSurface = nullptr;
    }
}

// 0x7FF4E0F295C CD3DGlyphTank::AllocRect
// E_FAIL when the rectangle does not fit what is left.
HRESULT CD3DGlyphTank::AllocRect(UINT uWidth, UINT uHeight, POINT *pptLocation)
{
    if (uWidth > m_uWidth || uHeight > m_uHeight)
        return E_FAIL;

    if (m_uRowHeight)
    {
        UINT uRowX = m_uRowX;
        UINT uLeft = m_uWidth - uRowX;
        if (uLeft >= uWidth)
        {
            // Grow the row for a taller rectangle when the space it wastes above the row's rectangles is less than
            // what the rest of the row would hold.
            if (m_uRowHeight < uHeight && m_uHeight - m_uRowY >= uHeight &&
                m_uRowHeight * uLeft > uRowX * (uHeight - m_uRowHeight))
                m_uRowHeight = uHeight;
            if (m_uRowHeight >= uHeight)
            {
                pptLocation->x = (LONG)uRowX;
                pptLocation->y = (LONG)m_uRowY;
                m_uRowX = uRowX + uWidth;
                m_uAllocatedArea += uHeight * uWidth;
                return S_OK;
            }
        }
        m_uRowY += m_uRowHeight;
        m_uRowHeight = 0;
        m_uRowX = 0;
    }

    if (m_uHeight - m_uRowY >= uHeight)
    {
        m_uRowHeight = uHeight;
        pptLocation->y = (LONG)m_uRowY;
        pptLocation->x = (LONG)m_uRowX;
        m_uRowX = uWidth + m_uRowX;
        m_uAllocatedArea += uHeight * uWidth;
        return S_OK;
    }
    return E_FAIL;
}

// 0x7FF4E0F15C4 CD3DGlyphTank::FreeRect
// The row's last rectangle is given back to the row; any other is only counted as freed (thread-safe: the glyph
// run realizations are freed on other threads).
void CD3DGlyphTank::FreeRect(UINT uWidth, UINT uHeight, POINT ptLocation)
{
    if ((UINT)ptLocation.x + uWidth == m_uRowX && (UINT)ptLocation.y == m_uRowY)
    {
        m_uRowX -= uWidth;
        if (!m_uRowX)
            m_uRowHeight = 0;
        m_uAllocatedArea -= uHeight * uWidth;
    }
    else
    {
        InterlockedExchangeAdd(&m_uFreedArea, (LONG)(uHeight * uWidth));
    }
}

// 0x7FF4E157810 CD3DGlyphTank::StubifyForReuseAndRelease
// A new, empty tank on the same surface (when it is still valid), then this one goes.
CD3DGlyphTank *CD3DGlyphTank::StubifyForReuseAndRelease()
{
    CD3DGlyphTank *pNew = nullptr;
    if (IsValid())
        pNew = HeapNewClear<CD3DGlyphTank>(m_pSurface, m_uWidth, m_uHeight, m_pManager);
    DestroyAndRelease();
    return pNew;
}

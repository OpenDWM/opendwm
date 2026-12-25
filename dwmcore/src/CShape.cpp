// docs/CShape.md: the editable shape.

#include "CShape.h"
#include "Instrumentation.h"

// 0x7FF4E189500 CShape::s_emptyShape (constructed by a static initializer; destroyed by 0x7FF4E174D04)
const CShape CShape::s_emptyShape;

// 0x7FF4E0BA9E0 CShape::CShape
CShape::CShape() : m_figures(m_rgInlineFigures, 2)
{
    m_fillMode = MilFillMode::Winding;
    m_fNewFiguresFillable = true;
    m_wCacheFlags = 1;
    m_rcCachedBounds.bottom = 0;
    m_rcCachedBounds.top = 0;
    m_rcCachedBounds.right = 0;
    m_rcCachedBounds.left = 0;
}

// 0x7FF4E0BA534 CShape::~CShape
CShape::~CShape()
{
    for (UINT i = 0; i < m_figures.GetCount(); i++)
    {
        CFigureData *pFigure = m_figures[i];
        if (pFigure != &m_firstFigure && pFigure)
            delete pFigure;
    }
}

// 0x7FF4E115A30 CShape::HasGaps
bool CShape::HasGaps() const
{
    if (!GetFigureCount())
        return false;
    for (UINT i = 0; !m_figures[i]->HasGaps();)
    {
        if (++i >= GetFigureCount())
            return false;
    }
    return true;
}

// 0x7FF4E0CCEA0 CShape::HasHollows
// A figure that is not fillable is a hole.
bool CShape::HasHollows() const
{
    if (!GetFigureCount())
        return false;
    for (UINT i = 0; m_figures[i]->IsFillable();)
    {
        if (++i >= GetFigureCount())
            return false;
    }
    return true;
}

// 0x7FF4E11DC98 CShape::IsEmpty
bool CShape::IsEmpty() const
{
    bool fEmpty = true;
    for (UINT i = 0; i < GetFigureCount(); i++)
    {
        fEmpty = m_figures[i]->IsEmpty();
        if (!fEmpty)
            break;
    }
    return fEmpty;
}

// 0x7FF4E0C7654 CShape::GetFigureCount
UINT CShape::GetFigureCount() const
{
    return m_figures.GetCount();
}

// 0x7FF4E0CCB30 CShape::GetFigure
const IFigureData &CShape::GetFigure(UINT index) const
{
    return *m_figures[index];
}

// 0x7FF4E0CCF1C CShape::GetFillMode
MilFillMode::Enum CShape::GetFillMode() const
{
    return m_fillMode;
}

// 0x7FF4E0CDE40 CShape::IsAxisAlignedRectangle
bool CShape::IsAxisAlignedRectangle() const
{
    if (GetFigureCount() != 1)
        return false;
    return GetFigure(0).IsAxisAlignedRectangle();
}

// 0x7FF4E0CCF04 CShape::GetCachedBoundsCore
bool CShape::GetCachedBoundsCore(MilRectF &rc) const
{
    bool fValid = (m_wCacheFlags & 1) != 0;
    if (fValid)
        rc = m_rcCachedBounds;
    return fValid;
}

// 0x7FF4E0CCFE0 CShape::SetCachedBounds
void CShape::SetCachedBounds(const MilRectF &rc) const
{
    m_wCacheFlags |= 1;
    static_cast<MilRectF &>(m_rcCachedBounds) = rc;
}

// 0x7FF4E0CCCD0 CShape::InvalidateCache
void CShape::InvalidateCache()
{
    m_wCacheFlags = 0;
}

// 0x7FF4E0CCC10 CShape::AddFigure
// The first figure reuses the embedded one; later ones come from the process heap.
HRESULT CShape::AddFigure(CFigureData *&pFigureOut)
{
    HRESULT hr;
    CFigureData *pFigure;
    if (m_figures.GetCount())
    {
        pFigure = HeapNew<CFigureData>();
        if (!pFigure)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 160);
            goto Cleanup;
        }
    }
    else
    {
        pFigure = &m_firstFigure;
        m_firstFigure.ResetCounts();
    }

    hr = m_figures.Add(pFigure);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 163);
        goto Cleanup;
    }
    InvalidateCache();
    static_cast<IFigureBuilder *>(pFigure)->SetFillable(m_fNewFiguresFillable);
    pFigureOut = pFigure;
    pFigure = nullptr;

Cleanup:
    if (pFigure != &m_firstFigure && pFigure)
        delete pFigure;
    return hr;
}

// 0x7FF4E16D074 CShape::Abort
// Removes the last figure.
void CShape::Abort()
{
    CFigureData *pFigure = m_figures[m_figures.GetCount() - 1];
    if (pFigure != &m_firstFigure && pFigure)
        delete pFigure;
    m_figures.SetCount(m_figures.GetCount() - 1);
}

// 0x7FF4E0D20AC CShape::AddNewFigure
HRESULT CShape::AddNewFigure(IFigureBuilder *&pFigureOut)
{
    CFigureData *pFigure = nullptr;
    HRESULT hr = AddFigure(pFigure);
    if (FAILED(hr))
        DoStackCapture(hr, 201);
    else
        pFigureOut = pFigure ? static_cast<IFigureBuilder *>(pFigure) : nullptr;
    return hr;
}

// 0x7FF4E0CCCE0 CShape::AddRect
HRESULT CShape::AddRect(const MilRectF &rc, const CMILMatrix *pMatrix)
{
    CFigureData *pFigure = nullptr;
    HRESULT hr = AddFigure(pFigure);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 832);
    }
    else
    {
        CMilRectF rcCopy(rc.left, rc.top, rc.right, rc.bottom);
        hr = pFigure->InitAsRectangle(rcCopy);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 835);
        }
        else
        {
            if (pMatrix)
                pFigure->Transform(*pMatrix);
            pFigure = nullptr;
        }
    }
    if (pFigure)
        Abort();
    return hr;
}

// 0x7FF4E16D0BC CShape::AddRectangle
HRESULT CShape::AddRectangle(float x, float y, float width, float height)
{
    MilRectF rc;
    rc.top = y;
    rc.left = x;
    rc.bottom = y + height;
    rc.right = x + width;
    return AddRect(rc, nullptr);
}

// 0x7FF4E0CE09C CShape::AddShapeData
// Copies the figures of another shape (transformed by pMatrix when given).
HRESULT CShape::AddShapeData(const CShapeBase &shape, const CBaseMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    CFigureData *pFigure = nullptr;
    for (UINT i = 0; i < shape.GetFigureCount(); i++)
    {
        hr = AddFigure(pFigure);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1164);
            return hr;
        }
        hr = pFigure->SetFrom(shape.GetFigure(i), pMatrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1168);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E16CFE4 CShape::GetModifyFigure
CFigureData &CShape::GetModifyFigure(UINT index)
{
    InvalidateCache();
    return *m_figures[index];
}

// 0x7FF4E16D004 CShape::Transform
void CShape::Transform(const CBaseMatrix *pMatrix)
{
    if (pMatrix && !pMatrix->IsIdentity() && GetFigureCount())
    {
        UINT i = 0;
        do
        {
            GetModifyFigure(i).Transform(*pMatrix);
            ++i;
        } while (i < GetFigureCount());
    }
}

// 0x7FF4E0D3020 CShape::Reset
// Empties the shape (the embedded figure is kept); fShrink also releases the arrays' heap storage.
void CShape::Reset(bool fShrink)
{
    m_fillMode = MilFillMode::Winding;
    m_firstFigure.m_wFlags = 0;
    m_firstFigure.m_points.SetCount(0);
    if (fShrink)
        m_firstFigure.m_points.ShrinkToSize(sizeof(MilPoint2F));
    m_firstFigure.m_types.SetCount(0);
    if (fShrink)
        m_firstFigure.m_types.ShrinkToSize(1);
    for (UINT i = 0; i < m_figures.GetCount(); i++)
    {
        CFigureData *pFigure = m_figures[i];
        if (pFigure != &m_firstFigure)
        {
            if (pFigure)
                delete pFigure;
            m_figures[i] = nullptr;
        }
    }
    m_figures.SetCount(0);
    if (fShrink)
        m_figures.ShrinkToSize(sizeof(CFigureData *));
    InvalidateCache();
}

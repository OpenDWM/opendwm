// docs/CRectangle.md, CParallelogram.md: the single-figure shapes.

#include "CRectangle.h"
#include "Instrumentation.h"

// 0x7FF4E0C4000 (the folded `return this + 8`) as CRectangle::GetFigure
const IFigureData &CRectangle::GetFigure(UINT index) const
{
    UNREFERENCED_PARAMETER(index);
    return m_figure;
}

// 0x7FF4E0C3F80 (CParallelogram::IsAxisAlignedRectangle, folded) as CRectangle::IsAxisAlignedRectangle
bool CRectangle::IsAxisAlignedRectangle() const
{
    return m_figure.IsAxisAlignedRectangle();
}

// 0x7FF4E149F4C CRectangle::GetCachedBoundsCore
bool CRectangle::GetCachedBoundsCore(MilRectF &rc) const
{
    m_figure.GetBounds(rc);
    return true;
}

// 0x7FF4E0B44CC (the folded no-op) as CRectangle::SetCachedBounds
void CRectangle::SetCachedBounds(const MilRectF &rc) const
{
    UNREFERENCED_PARAMETER(rc);
}

// 0x7FF4E0D697C CRectangle::GetTightBounds
HRESULT CRectangle::GetTightBounds(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance, bool fRelative,
                                   bool fFillableOnly) const
{
    HRESULT hr = S_OK;
    if (!pMatrix || pMatrix->Is2DAxisAlignedPreserving())
    {
        m_figure.GetBounds(rc);
        if (pMatrix)
            pMatrix->Transform2DBounds(rc, rc);
    }
    else
    {
        hr = CShapeBase::GetTightBounds(rc, pMatrix, rTolerance, fRelative, fFillableOnly);
        if (FAILED(hr))
            DoStackCapture(hr, 433);
    }
    return hr;
}

// 0x7FF4E0D6A50 CRectangle::GetTightBounds
HRESULT CRectangle::GetTightBounds(CMilRectF &rc) const
{
    m_figure.GetBounds(rc);
    return S_OK;
}

// 0x7FF4E0C4000 (the folded `return this + 8`) as CParallelogram::GetFigure
const IFigureData &CParallelogram::GetFigure(UINT index) const
{
    UNREFERENCED_PARAMETER(index);
    return m_figure;
}

// 0x7FF4E0C3F80 CParallelogram::IsAxisAlignedRectangle
bool CParallelogram::IsAxisAlignedRectangle() const
{
    return m_figure.IsAxisAlignedRectangle();
}

// 0x7FF4E0BC71C CParallelogram::GetCachedBoundsCore
bool CParallelogram::GetCachedBoundsCore(MilRectF &rc) const
{
    m_figure.GetBounds(rc);
    return true;
}

// 0x7FF4E0B44CC (the folded no-op) as CParallelogram::SetCachedBounds
void CParallelogram::SetCachedBounds(const MilRectF &rc) const
{
    UNREFERENCED_PARAMETER(rc);
}

// 0x7FF4E0C3FA0 CParallelogram::GetTightBounds
HRESULT CParallelogram::GetTightBounds(CMilRectF &rc) const
{
    m_figure.GetBounds(rc);
    return S_OK;
}

// 0x7FF4E149EBC CParallelogram::GetRectangleCorners
void CParallelogram::GetRectangleCorners(MilPoint2F *prgCorners) const
{
    m_figure.GetRectangleCorners(prgCorners);
}

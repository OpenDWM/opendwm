// docs/CCompoundShapeNoRef.md: several shapes as one.

#include "CCompoundShapeNoRef.h"
#include "Instrumentation.h"

// 0x7FF4E0CC930 CCompoundShapeNoRef::SetShapeDatasNoRef
// Adds the non-NULL shapes, then computes the properties.
HRESULT CCompoundShapeNoRef::SetShapeDatasNoRef(CShapeBase **rgpShapes, UINT cShapes)
{
    HRESULT hr;
    for (UINT i = 0; i < cShapes; i++)
    {
        if (!rgpShapes[i])
            continue;
        hr = m_shapes.Add(rgpShapes[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 388);
            return hr;
        }
    }
    hr = WalkShapesAndPrecomputeProperties();
    if (FAILED(hr))
        DoStackCapture(hr, 392);
    return hr;
}

// 0x7FF4E0CC9E0 CCompoundShapeNoRef::WalkShapesAndPrecomputeProperties
HRESULT CCompoundShapeNoRef::WalkShapesAndPrecomputeProperties()
{
    m_cFigures = GetFigureCountInternal();
    m_fHasGaps = HasGapsInternal();
    m_fHasHollows = HasHollowsInternal();
    m_fIsEmpty = IsEmptyInternal();
    m_fIsAxisAlignedRectangle = IsAxisAlignedRectangleInternal();
    m_fIsARegion = IsARegionInternal();
    HRESULT hr = GetFillBoundsInternal(&m_rcBounds);
    if (FAILED(hr))
        DoStackCapture(hr, 422);
    else
        m_fBoundsValid = true;
    return hr;
}

// 0x7FF4E0CC714 CCompoundShapeNoRef::GetFigureCountInternal
UINT CCompoundShapeNoRef::GetFigureCountInternal() const
{
    UINT c = 0;
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
        c += m_shapes[i]->GetFigureCount();
    return c;
}

// 0x7FF4E0CC770 CCompoundShapeNoRef::HasGapsInternal
bool CCompoundShapeNoRef::HasGapsInternal() const
{
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
    {
        if (m_shapes[i]->HasGaps())
            return true;
    }
    return false;
}

// 0x7FF4E0CC7D4 CCompoundShapeNoRef::HasHollowsInternal
bool CCompoundShapeNoRef::HasHollowsInternal() const
{
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
    {
        if (m_shapes[i]->HasHollows())
            return true;
    }
    return false;
}

// 0x7FF4E0CC838 CCompoundShapeNoRef::IsEmptyInternal
bool CCompoundShapeNoRef::IsEmptyInternal() const
{
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
    {
        if (!m_shapes[i]->IsEmpty())
            return false;
    }
    return true;
}

// 0x7FF4E0CC900 CCompoundShapeNoRef::IsAxisAlignedRectangleInternal
bool CCompoundShapeNoRef::IsAxisAlignedRectangleInternal() const
{
    if (m_shapes.GetCount() == 1)
        return m_shapes[0]->IsAxisAlignedRectangle();
    return false;
}

// 0x7FF4E0CC898 CCompoundShapeNoRef::IsARegionInternal
bool CCompoundShapeNoRef::IsARegionInternal() const
{
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
    {
        if (!m_shapes[i]->IsARegion())
            return false;
    }
    return true;
}

// 0x7FF4E0CCA5C CCompoundShapeNoRef::GetFillBoundsInternal
// The union of the shapes' tight bounds (left empty on failure).
HRESULT CCompoundShapeNoRef::GetFillBoundsInternal(MilRectF *prc) const
{
    HRESULT hr = S_OK;
    CMilRectF rcUnion(0, 0, 0, 0);
    *prc = rcUnion;
    for (UINT i = 0; i < m_shapes.GetCount(); i++)
    {
        CMilRectF rc;
        hr = m_shapes[i]->GetTightBounds(rc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 485);
            return hr;
        }
        rcUnion.Union(rc);
    }
    *prc = rcUnion;
    return hr;
}

// 0x7FF4E0D3870 CCompoundShapeNoRef::HasGaps
bool CCompoundShapeNoRef::HasGaps() const
{
    return m_fHasGaps;
}

// 0x7FF4E0C7764 CCompoundShapeNoRef::HasHollows
bool CCompoundShapeNoRef::HasHollows() const
{
    return m_fHasHollows;
}

// 0x7FF4E0D387C CCompoundShapeNoRef::IsEmpty
bool CCompoundShapeNoRef::IsEmpty() const
{
    return m_fIsEmpty;
}

// 0x7FF4E0CC688 CCompoundShapeNoRef::GetFigureCount
UINT CCompoundShapeNoRef::GetFigureCount() const
{
    return m_cFigures;
}

// 0x7FF4E0CC6AC CCompoundShapeNoRef::GetFigure
// The shape holding the figure, and the figure's index in it.
const IFigureData &CCompoundShapeNoRef::GetFigure(UINT index) const
{
    UINT i = 0;
    for (;; i++)
    {
        UINT c = m_shapes[i]->GetFigureCount();
        if (c > index)
            break;
        index -= c;
    }
    return m_shapes[i]->GetFigure(index);
}

// 0x7FF4E115864 (the folded `return [rcx+6Ch]`) as CCompoundShapeNoRef::GetFillMode
MilFillMode::Enum CCompoundShapeNoRef::GetFillMode() const
{
    return m_fillMode;
}

// 0x7FF4E10B810 CCompoundShapeNoRef::IsAxisAlignedRectangle
bool CCompoundShapeNoRef::IsAxisAlignedRectangle() const
{
    return m_fIsAxisAlignedRectangle;
}

// 0x7FF4E0C7770 CCompoundShapeNoRef::GetCachedBoundsCore
bool CCompoundShapeNoRef::GetCachedBoundsCore(MilRectF &rc) const
{
    rc = m_rcBounds;
    return true;
}

// 0x7FF4E0B44CC (the folded no-op) as CCompoundShapeNoRef::SetCachedBounds
void CCompoundShapeNoRef::SetCachedBounds(const MilRectF &rc) const
{
    UNREFERENCED_PARAMETER(rc);
}

// 0x7FF4E0CC6A0 CCompoundShapeNoRef::IsARegion
bool CCompoundShapeNoRef::IsARegion() const
{
    return m_fIsARegion;
}

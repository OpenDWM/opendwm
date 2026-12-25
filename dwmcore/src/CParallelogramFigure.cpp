// docs/CParallelogramFigure.md: the parallelogram figure.

#include "CParallelogramFigure.h"
#include "Instrumentation.h"
#include "CMILMatrix.h"

// 0x7FF4E0BBDC0 CParallelogramFigure::Set
// The rectangle's corners clockwise from {left, top}.
void CParallelogramFigure::Set(const MilRectF &rc)
{
    m_rgPoints[3].X = rc.left;
    m_rgPoints[0].X = rc.left;
    m_rgPoints[1].Y = rc.top;
    m_rgPoints[0].Y = rc.top;
    m_rgPoints[2].X = rc.right;
    m_rgPoints[1].X = rc.right;
    m_uCurrentSegment = 0;
    m_rgPoints[3].Y = rc.bottom;
    m_rgPoints[2].Y = rc.bottom;
}

// 0x7FF4E0BC738 CParallelogramFigure::GetBounds
void CParallelogramFigure::GetBounds(MilRectF &rc) const
{
    ComputeBoundsOfPoints(m_rgPoints, 4, rc);
}

// 0x7FF4E0BD83C CParallelogramFigure::Transform
void CParallelogramFigure::Transform(const CBaseMatrix *pMatrix)
{
    if (pMatrix && !pMatrix->IsIdentity())
        pMatrix->Transform(m_rgPoints, m_rgPoints, 4);
}

// 0x7FF4E149ED0 CParallelogramFigure::GetCountsEstimate
HRESULT CParallelogramFigure::GetCountsEstimate(UINT &cSegments, UINT &cPoints) const
{
    cSegments = 4;
    cPoints = 5;
    return S_OK;
}

// 0x7FF4E0C3FBC CParallelogramFigure::IsAxisAlignedRectangle
bool CParallelogramFigure::IsAxisAlignedRectangle() const
{
    const MilPoint2F *p = m_rgPoints;
    return (p[0].X == p[3].X && p[0].Y == p[1].Y) || (p[0].Y == p[3].Y && p[0].X == p[1].X);
}

// 0x7FF4E149EE8 CParallelogramFigure::GetAsWellOrderedRectangle
void CParallelogramFigure::GetAsWellOrderedRectangle(MilRectF &rc) const
{
    GetBounds(rc);
}

// 0x7FF4E0C40B4 CParallelogramFigure::GetParallelogramVertices
void CParallelogramFigure::GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const
{
    if (pMatrix)
    {
        for (int i = 0; i < 4; i++)
            pMatrix->Transform(&m_rgPoints[i], &prgPoints[i], 1);
    }
    else
    {
        for (int i = 0; i < 4; i++)
            prgPoints[i] = m_rgPoints[i];
    }
}

// 0x7FF4E16C5CC (folded with CRectangleFigure's) as CParallelogramFigure::GetRectangleCorners
void CParallelogramFigure::GetRectangleCorners(MilPoint2F *prgCorners) const
{
    prgCorners[0] = m_rgPoints[0];
    prgCorners[1] = m_rgPoints[2];
}

// 0x7FF4E117468 CParallelogramFigure::SetToFirstSegment
bool CParallelogramFigure::SetToFirstSegment() const
{
    m_uCurrentSegment = 0;
    return true;
}

// 0x7FF4E1175C0 CParallelogramFigure::GetCurrentSegment
bool CParallelogramFigure::GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const
{
    type = MilCoreSeg::TypeLine;
    if (m_uCurrentSegment >= 3)
        pPoints = &m_rgPoints[0];
    else
        pPoints = &m_rgPoints[m_uCurrentSegment + 1];
    return false;
}

// 0x7FF4E1175A4 CParallelogramFigure::SetToNextSegment
bool CParallelogramFigure::SetToNextSegment() const
{
    if (m_uCurrentSegment == 3)
        return false;
    m_uCurrentSegment++;
    return true;
}

// 0x7FF4E149EF4 CParallelogramFigure::GetCurrentSegmentStart
const MilPoint2F &CParallelogramFigure::GetCurrentSegmentStart() const
{
    return m_rgPoints[m_uCurrentSegment];
}

// 0x7FF4E0C4000 CParallelogramFigure::GetEndPoint (also GetStartPoint, folded)
const MilPoint2F &CParallelogramFigure::GetStartPoint() const
{
    return m_rgPoints[0];
}

// 0x7FF4E0C4000 CParallelogramFigure::GetEndPoint
const MilPoint2F &CParallelogramFigure::GetEndPoint() const
{
    return m_rgPoints[0];
}

// 0x7FF4E149F04 CParallelogramFigure::SetToLastSegment
bool CParallelogramFigure::SetToLastSegment() const
{
    m_uCurrentSegment = 3;
    return true;
}

// 0x7FF4E16C5B4 CParallelogramFigure::SetToPreviousSegment
bool CParallelogramFigure::SetToPreviousSegment() const
{
    if (!m_uCurrentSegment)
        return false;
    m_uCurrentSegment--;
    return true;
}

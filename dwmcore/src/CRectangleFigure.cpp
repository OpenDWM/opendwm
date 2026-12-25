// docs/CRectangleFigure.md: the rectangle and rounded rectangle figure.

#include "CRectangleFigure.h"
#include "Instrumentation.h"
#include "CFigureData.h"
#include "CMILMatrix.h"

// 0x7FF4E0D691C CRectangleFigure::Set
HRESULT CRectangleFigure::Set(const MilRectF &rc, float rRadius)
{
    float r = (float)fabs((double)rRadius);
    m_rRadius = r;
    m_fSquare = r == 0.0f;
    if (m_fSquare)
    {
        CFigureData::InitBufferWithRectanglePoints(m_rgPoints, rc);
    }
    else
    {
        CMilRectF rcCopy(rc.left, rc.top, rc.right, rc.bottom);
        CFigureData::InitBufferWithRoundedRectanglePoints(m_rgPoints, rcCopy, r, r);
    }
    return S_OK;
}

// 0x7FF4E0D6A10 CRectangleFigure::GetBounds
// From the corners, or from the extreme points of the rounded outline.
void CRectangleFigure::GetBounds(MilRectF &rc) const
{
    rc.left = m_rgPoints[0].X;
    if (!m_fSquare)
    {
        rc.top = m_rgPoints[3].Y;
        rc.right = m_rgPoints[7].X;
        rc.bottom = m_rgPoints[11].Y;
    }
    else
    {
        rc.top = m_rgPoints[0].Y;
        rc.right = m_rgPoints[2].X;
        rc.bottom = m_rgPoints[2].Y;
    }
}

// 0x7FF4E149F68 CRectangleFigure::GetCountsEstimate
HRESULT CRectangleFigure::GetCountsEstimate(UINT &cSegments, UINT &cPoints) const
{
    if (IsAxisAlignedRectangle())
    {
        cSegments = 4;
        cPoints = 5;
    }
    else
    {
        cSegments = 8;
        cPoints = 17;
    }
    return S_OK;
}

// 0x7FF4E149FB0 CRectangleFigure::IsAtASmoothJoin
// The rounded corners (even segments) join their sides smoothly.
bool CRectangleFigure::IsAtASmoothJoin() const
{
    return !IsAxisAlignedRectangle() && (m_uCurrentSegment & 1) == 0;
}

// 0x7FF4E0D6A6C CRectangleFigure::IsAxisAlignedRectangle
bool CRectangleFigure::IsAxisAlignedRectangle() const
{
    return m_fSquare;
}

// 0x7FF4E149FE0 CRectangleFigure::GetAsWellOrderedRectangle
void CRectangleFigure::GetAsWellOrderedRectangle(MilRectF &rc) const
{
    GetBounds(rc);
}

// 0x7FF4E0C40B4 (folded with CParallelogramFigure's) as CRectangleFigure::GetParallelogramVertices
void CRectangleFigure::GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const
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

// 0x7FF4E16C5CC CRectangleFigure::GetRectangleCorners
void CRectangleFigure::GetRectangleCorners(MilPoint2F *prgCorners) const
{
    prgCorners[0] = m_rgPoints[0];
    prgCorners[1] = m_rgPoints[2];
}

// 0x7FF4E149FF0 CRectangleFigure::SetToFirstSegment
bool CRectangleFigure::SetToFirstSegment() const
{
    m_uCurrentSegment = 0;
    return true;
}

// 0x7FF4E16C528 CRectangleFigure::GetCurrentSegment
// Square: 4 lines to points 1, 2, 3 and back to 0. Rounded: Bezier corners (even segments, 3 points) and lines.
bool CRectangleFigure::GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const
{
    if (!m_fSquare)
    {
        type = (BYTE)(((m_uCurrentSegment & 1) == 0) + 1);
        if (m_uCurrentSegment < 7)
            pPoints = &m_rgPoints[1 + 3 * (m_uCurrentSegment & 1) + 4 * (m_uCurrentSegment >> 1)];
        else
            pPoints = &m_rgPoints[0];
        return false;
    }
    type = MilCoreSeg::TypeLine;
    if (m_uCurrentSegment >= 3)
        pPoints = &m_rgPoints[0];
    else
        pPoints = &m_rgPoints[m_uCurrentSegment + 1];
    return false;
}

// 0x7FF4E16C4C0 CRectangleFigure::SetToNextSegment
bool CRectangleFigure::SetToNextSegment() const
{
    UINT uSegment = m_uCurrentSegment;
    if (m_fSquare ? uSegment == 3 : uSegment == 7)
        return false;
    m_uCurrentSegment = uSegment + 1;
    return true;
}

// 0x7FF4E14A000 CRectangleFigure::SetToLastSegment
bool CRectangleFigure::SetToLastSegment() const
{
    m_uCurrentSegment = IsAxisAlignedRectangle() ? 3 : 7;
    return true;
}

// 0x7FF4E16C4F0 CRectangleFigure::GetCurrentSegmentStart
const MilPoint2F &CRectangleFigure::GetCurrentSegmentStart() const
{
    if (m_fSquare)
        return m_rgPoints[m_uCurrentSegment];
    return m_rgPoints[4 * (m_uCurrentSegment >> 1) + 3 * (m_uCurrentSegment & 1)];
}

// 0x7FF4E16C594 CRectangleFigure::SetToPreviousSegment
bool CRectangleFigure::SetToPreviousSegment() const
{
    if (!m_uCurrentSegment)
        return false;
    m_uCurrentSegment--;
    return true;
}

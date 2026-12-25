// docs/PathFigureData.md: the figure view over a MilPathFigure.

#include "PathFigureData.h"
#include "Instrumentation.h"
#include "CMILMatrix.h"
#include "MilMath.h"

static const MilSegment *SegmentAfter(const MilSegment *pSegment, UINT cb)
{
    return (const MilSegment *)((const BYTE *)pSegment + cb);
}

static const MilSegment *FirstSegment(const MilPathFigure *pFigure)
{
    return (const MilSegment *)(pFigure + 1);
}

static const MilPoint2D *SegmentPoints(const MilSegment *pSegment)
{
    return (const MilPoint2D *)(pSegment + 1);
}

// The point in float, transformed by the figure's matrix.
void PathFigureData::ToFloat(const MilPoint2D &pt, MilPoint2F &ptOut) const
{
    ptOut.X = (float)pt.X;
    ptOut.Y = (float)pt.Y;
    if (m_pMatrix)
        TransformPoint(*m_pMatrix, ptOut);
}

// 0x7FF4E0E0F80 PathFigureData::PathFigureData
PathFigureData::PathFigureData()
{
    SetFigureData(nullptr, 0, nullptr);
    m_pResources = nullptr;
}

// 0x7FF4E0C80A8 PathFigureData::PathFigureData
PathFigureData::PathFigureData(MilPathFigure *pFigure, UINT cbFigure, const CMILMatrix *pMatrix)
{
    SetFigureData(pFigure, cbFigure, pMatrix);
}

// 0x7FF4E0B5804 PathFigureData::SetFigureData
// An identity matrix is dropped.
void PathFigureData::SetFigureData(MilPathFigure *pFigure, UINT cbFigure, const CMILMatrix *pMatrix)
{
    m_cbFigure = cbFigure;
    m_pFigure = pFigure;
    if (!pMatrix || !pMatrix->IsIdentity())
        m_pMatrix = pMatrix;
    else
        m_pMatrix = nullptr;
    m_uPointIndex = 0;
    m_fEndPointValid = false;
    m_pSegment = (const MilSegment *)((BYTE *)pFigure + sizeof(MilPathFigure));
    m_uUnused = 0;
    m_uStopPoint = (UINT)-1;
    m_uStopSegment = (UINT)-1;
    m_uSegmentIndex = (UINT)-1;
}

// 0x7FF4E0B441C (the folded `return false`) as PathFigureData::IsEmpty
bool PathFigureData::IsEmpty() const
{
    return false;
}

// 0x7FF4E115C00 PathFigureData::HasNoSegments
bool PathFigureData::HasNoSegments() const
{
    return m_pFigure->Count == 0;
}

// 0x7FF4E151DDC PathFigureData::GetCountsEstimate
// Counts every MIL point as a segment, plus one per segment when the figure is closed (an over-estimate).
HRESULT PathFigureData::GetCountsEstimate(UINT &cSegments, UINT &cPoints) const
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    UINT line;
    cPoints = 1;
    cSegments = 0;
    const MilSegment *pSegment = (const MilSegment *)((BYTE *)m_pFigure + sizeof(MilPathFigure));
    if (!pSegment || m_pFigure->Count == 0)
        return S_OK;

    for (UINT i = 0; i < m_pFigure->Count; i++)
    {
        if (pSegment->Type == MilSegmentType::Line)
        {
            if (cSegments == (UINT)-1)
            {
                line = 486;
                goto Overflow;
            }
            cSegments++;
            if (cPoints == (UINT)-1)
            {
                line = 487;
                goto Overflow;
            }
            cPoints++;
            pSegment = SegmentAfter(pSegment, sizeof(MilSegment) + sizeof(MilPoint2D));
        }
        else if (pSegment->Type == MilSegmentType::PolyLine)
        {
            UINT c = cSegments + pSegment->Count;
            if (c < cSegments)
            {
                line = 496;
                goto Overflow;
            }
            cSegments = c;
            c = cPoints + pSegment->Count;
            if (c < cPoints)
            {
                line = 497;
                goto Overflow;
            }
            cPoints = c;
            pSegment = SegmentAfter(pSegment, sizeof(MilSegment) + pSegment->Count * sizeof(MilPoint2D));
        }
        if (IsClosed())
        {
            if (cSegments == (UINT)-1)
            {
                line = 515;
                goto Overflow;
            }
            cSegments++;
            if (cPoints == (UINT)-1)
            {
                line = 516;
                goto Overflow;
            }
            cPoints++;
        }
    }
    return S_OK;

Overflow:
    DoStackCapture(hrOverflow, line);
    return hrOverflow;
}

// 0x7FF4E0C80EC PathFigureData::IsClosed
bool PathFigureData::IsClosed() const
{
    return (m_pFigure->Flags & MilPathFigureFlags::IsClosed) != 0;
}

// 0x7FF4E115C14 PathFigureData::IsAtASmoothJoin
bool PathFigureData::IsAtASmoothJoin() const
{
    return (m_pSegment->Flags & 0x8) != 0;
}

// 0x7FF4E151D78 PathFigureData::HasGaps
bool PathFigureData::HasGaps() const
{
    return (m_pFigure->Flags & MilPathFigureFlags::HasGaps) != 0;
}

// 0x7FF4E115DC0 PathFigureData::IsAtAGap
bool PathFigureData::IsAtAGap() const
{
    return m_uSegmentIndex < m_pFigure->Count && (m_pSegment->Flags & 0x4);
}

// 0x7FF4E0B7970 (folded with PathGeometryData::HasHollows: bit 3 of [this+8]+4) as PathFigureData::IsFillable
bool PathFigureData::IsFillable() const
{
    return (m_pFigure->Flags & MilPathFigureFlags::IsFillable) != 0;
}

// 0x7FF4E0B7AD0 (folded with PathGeometryData::IsARegion: bit 4) as PathFigureData::IsAParallelogram
bool PathFigureData::IsAParallelogram() const
{
    return (m_pFigure->Flags & MilPathFigureFlags::IsRectangleData) != 0;
}

// 0x7FF4E0B93CC PathFigureData::IsAxisAlignedRectangle
bool PathFigureData::IsAxisAlignedRectangle() const
{
    if (!IsAParallelogram())
        return false;
    MilPoint2F rgPoints[4];
    GetParallelogramVertices(rgPoints, nullptr);
    return RectF_RBFromParallelogramPointsF(rgPoints, nullptr) == 1;
}

// 0x7FF4E151D8C PathFigureData::GetAsRectangle
void PathFigureData::GetAsRectangle(MilRectF &rc) const
{
    MilPoint2F rgPoints[4];
    GetParallelogramVertices(rgPoints, nullptr);
    rc.top = rgPoints[0].Y;
    rc.left = rgPoints[0].X;
    rc.bottom = rgPoints[2].Y;
    rc.right = rgPoints[2].X;
}

// 0x7FF4E0D37F8 PathFigureData::GetAsWellOrderedRectangle
void PathFigureData::GetAsWellOrderedRectangle(MilRectF &rc) const
{
    MilPoint2F rgPoints[4];
    GetParallelogramVertices(rgPoints, nullptr);
    RectF_RBFromParallelogramPointsF(rgPoints, &rc);
}

// 0x7FF4E0B7984 PathFigureData::GetParallelogramVertices
// The start point and the first segment's first three points (a rectangle figure is one poly line), transformed by the
// figure's matrix and then pMatrix.
void PathFigureData::GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const
{
    const MilPoint2D *pPoints = SegmentPoints(FirstSegment(m_pFigure));
    prgPoints[0].X = (float)m_pFigure->StartPoint.X;
    prgPoints[0].Y = (float)m_pFigure->StartPoint.Y;
    for (int i = 0; i < 3; i++)
    {
        prgPoints[i + 1].X = (float)pPoints[i].X;
        prgPoints[i + 1].Y = (float)pPoints[i].Y;
    }

    const CBaseMatrix *pTransform = pMatrix;
    CBaseMatrix combined;
    if (m_pMatrix)
    {
        if (pMatrix)
        {
            memcpy(&combined, m_pMatrix, sizeof(combined));
            combined.Multiply(*pMatrix);
            pTransform = &combined;
        }
        else
        {
            pTransform = m_pMatrix;
        }
    }
    if (!pTransform)
        return;
    for (int i = 0; i < 4; i++)
        TransformPoint(*pTransform, prgPoints[i]);
}

// 0x7FF4E0B44CC (the folded no-op) as PathFigureData::GetRectangleCorners
// BUG FIX (dwmcore.md §16.41): the original's is empty and leaves the corners unset, so CFigureBase::UpdateBounds gives
// a rectangle figure the bounds of whatever was on the stack. (The original gets by: a path geometry comes with its
// bounds.) Points 0 and 2 here, as the other figures do.
void PathFigureData::GetRectangleCorners(MilPoint2F *prgCorners) const
{
    MilPoint2F rgPoints[4];
    GetParallelogramVertices(rgPoints, nullptr);
    prgCorners[0] = rgPoints[0];
    prgCorners[1] = rgPoints[2];
}

// 0x7FF4E115C80 PathFigureData::SetToFirstSegment
bool PathFigureData::SetToFirstSegment() const
{
    if (m_pFigure->Count == 0)
        return false;
    m_uSegmentIndex = 0;
    m_uPointIndex = 0;
    m_pSegment = FirstSegment(m_pFigure);
    return true;
}

// 0x7FF4E115DE4 PathFigureData::GetCurrentSegment
// Always a line: to the current point, or to the start point for the implicit closing segment. Returns whether the
// cursor is at the stop.
bool PathFigureData::GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const
{
    if (m_uSegmentIndex >= m_pFigure->Count)
    {
        type = MilCoreSeg::TypeLine;
        m_ptCurrent = GetStartPoint();
    }
    else
    {
        type = MilCoreSeg::TypeLine;
        if (m_pSegment->Type == MilSegmentType::Line)
            ToFloat(SegmentPoints(m_pSegment)[0], m_ptCurrent);
        else if (m_pSegment->Type == MilSegmentType::PolyLine)
            ToFloat(SegmentPoints(m_pSegment)[m_uPointIndex], m_ptCurrent);
    }
    pPoints = &m_ptCurrent;
    return m_uSegmentIndex == m_uStopSegment && m_uPointIndex == m_uStopPoint;
}

// 0x7FF4E115CF0 PathFigureData::SetToNextSegment
// The next point of the poly line, or the next segment; after the last one, a closed figure whose last point is not
// its start has one more (closing) segment.
bool PathFigureData::SetToNextSegment() const
{
    const MilSegment *pSegment = m_pSegment;
    bool fMore;
    if (pSegment->Type == MilSegmentType::Line)
    {
        fMore = m_uSegmentIndex < m_pFigure->Count - 1;
        if (fMore)
        {
            m_uPointIndex = 0;
            m_pSegment = SegmentAfter(pSegment, sizeof(MilSegment) + sizeof(MilPoint2D));
            m_uSegmentIndex++;
            return fMore;
        }
    }
    else if (pSegment->Type == MilSegmentType::PolyLine)
    {
        UINT c = pSegment->Count;
        fMore = m_uPointIndex < c - 1;
        if (fMore)
        {
            m_uPointIndex++;
            return fMore;
        }
        fMore = m_uSegmentIndex < m_pFigure->Count - 1;
        if (fMore)
        {
            m_uPointIndex = 0;
            m_pSegment = SegmentAfter(pSegment, sizeof(MilSegment) + c * sizeof(MilPoint2D));
            m_uSegmentIndex++;
            return fMore;
        }
    }
    else
    {
        fMore = false;
    }

    if (IsClosed() && m_uSegmentIndex < m_pFigure->Count)
    {
        const MilPoint2D *pLast = GetSegmentLastPoint(m_pSegment);
        const MilPoint2D &ptStart = m_pFigure->StartPoint;
        fMore = !(ptStart.X == pLast->X && ptStart.Y == pLast->Y);
        m_uSegmentIndex++;
    }
    return fMore;
}

// 0x7FF4E152018 PathFigureData::GetCurrentSegmentStartD
// The start point, or the last point of the previous segment.
const MilPoint2D *PathFigureData::GetCurrentSegmentStartD() const
{
    if (m_uSegmentIndex == 0)
        return &m_pFigure->StartPoint;
    const MilSegment *pSegment = m_pSegment;
    if (m_uSegmentIndex < m_pFigure->Count)
        pSegment = (const MilSegment *)((const BYTE *)pSegment - pSegment->BackSize);
    return GetSegmentLastPoint(pSegment);
}

// 0x7FF4E151F20 PathFigureData::GetCurrentSegmentStart
const MilPoint2F &PathFigureData::GetCurrentSegmentStart() const
{
    ToFloat(*GetCurrentSegmentStartD(), m_ptStart);
    return m_ptStart;
}

// 0x7FF4E152130 PathFigureData::SetStop
void PathFigureData::SetStop() const
{
    m_uStopSegment = m_uSegmentIndex;
    m_uStopPoint = m_uPointIndex;
}

// 0x7FF4E152120 PathFigureData::ResetStop
void PathFigureData::ResetStop() const
{
    m_uStopPoint = (UINT)-1;
    m_uStopSegment = (UINT)-1;
}

// 0x7FF4E152104 PathFigureData::IsStopSet
bool PathFigureData::IsStopSet() const
{
    return m_uStopSegment != (UINT)-1 || m_uStopPoint != (UINT)-1;
}

// 0x7FF4E115C28 PathFigureData::GetStartPoint
const MilPoint2F &PathFigureData::GetStartPoint() const
{
    ToFloat(m_pFigure->StartPoint, m_ptStart);
    return m_ptStart;
}

// 0x7FF4E151F7C PathFigureData::GetEndPoint
// The start point for a closed figure; else the last segment's last point (cached).
const MilPoint2F &PathFigureData::GetEndPoint() const
{
    if (IsClosed())
        return GetStartPoint();
    if (m_fEndPointValid)
        return m_ptEnd;
    const MilSegment *pLastSegment = (const MilSegment *)((BYTE *)m_pFigure + m_pFigure->OffsetToLastSegment);
    ToFloat(*GetSegmentLastPoint(pLastSegment), m_ptEnd);
    m_fEndPointValid = true;
    return m_ptEnd;
}

// 0x7FF4E0B441C (the folded `return false`) as PathFigureData::SetToLastSegment
bool PathFigureData::SetToLastSegment() const
{
    return false;
}

// 0x7FF4E0B441C (the folded `return false`) as PathFigureData::SetToPreviousSegment
bool PathFigureData::SetToPreviousSegment() const
{
    return false;
}

// 0x7FF4E115CAC PathFigureData::GetSegmentLastPoint
const MilPoint2D *PathFigureData::GetSegmentLastPoint(const MilSegment *pSegment) const
{
    if (pSegment->Type == MilSegmentType::Line)
        return SegmentPoints(pSegment);
    if (pSegment->Type == MilSegmentType::PolyLine)
        return SegmentPoints(pSegment) + (pSegment->Count - 1);
    return nullptr;
}

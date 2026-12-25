// docs/CFigureData.md: the editable figure.

#include "CFigureData.h"
#include "Instrumentation.h"
#include "CMILMatrix.h"
#include "MilMath.h"

// Appends points like the inlined DynArray::Add (lines 176 and 187).
static HRESULT AppendPoints(DynArray<MilPoint2F, 0> &points, const MilPoint2F *prgPoints, UINT cPoints)
{
    HRESULT hr = S_OK;
    UINT cNew = points.GetCount() + cPoints;
    if (cNew < points.GetCount())
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 176);
    }
    else if (cNew <= points.GetCapacity())
    {
        memcpy(points.GetDataBuffer() + points.GetCount(), prgPoints, cPoints * sizeof(MilPoint2F));
        points.SetCount(cNew);
    }
    else
    {
        hr = points.AddMultipleAndSet(prgPoints, cPoints);
        if (FAILED(hr))
            DoStackCapture(hr, 187);
    }
    return hr;
}

// 0x7FF4E0BAA60 CFigureData::CFigureData
CFigureData::CFigureData() : m_points(m_rgInlinePoints, 13), m_types(m_rgInlineTypes, 4)
{
    m_uStopSegment = (UINT)-1;
    m_wFlags = 0;
    m_uCurrentPoint = 0;
    m_uCurrentSegment = 0;
}

// 0x7FF4E0CCF28 CFigureData::IsEmpty
bool CFigureData::IsEmpty() const
{
    return m_points.GetCount() == 0;
}

// 0x7FF4E0D135C CFigureData::HasNoSegments
bool CFigureData::HasNoSegments() const
{
    return m_types.GetCount() == 0;
}

// 0x7FF4E149D54 CFigureData::GetCountsEstimate
HRESULT CFigureData::GetCountsEstimate(UINT &cSegments, UINT &cPoints) const
{
    cSegments = m_types.GetCount();
    cPoints = m_points.GetCount();
    return S_OK;
}

// 0x7FF4E0CCF40 CFigureData::IsClosed
bool CFigureData::IsClosed() const
{
    return (m_wFlags & FLAG_CLOSED) != 0;
}

// 0x7FF4E0CCF54 CFigureData::IsAtASmoothJoin
bool CFigureData::IsAtASmoothJoin() const
{
    return (m_types[m_uCurrentSegment] & MilCoreSeg::SmoothJoin) != 0;
}

// 0x7FF4E115850 CFigureData::HasGaps
bool CFigureData::HasGaps() const
{
    return (m_wFlags & FLAG_HAS_GAPS) != 0;
}

// 0x7FF4E0CCF74 CFigureData::IsAtAGap
bool CFigureData::IsAtAGap() const
{
    return (m_types[m_uCurrentSegment] & MilCoreSeg::IsAGap) != 0;
}

// 0x7FF4E0CCB44 CFigureData::IsFillable
bool CFigureData::IsFillable() const
{
    return !(m_wFlags & FLAG_NOT_FILLABLE);
}

// 0x7FF4E0CD56C CFigureData::IsAParallelogram
bool CFigureData::IsAParallelogram() const
{
    return (m_wFlags & FLAG_PARALLELOGRAM) != 0;
}

// 0x7FF4E0CD080 CFigureData::IsAxisAlignedRectangle
// A closed figure of 4 lines whose sides are horizontal and vertical (in either order).
bool CFigureData::IsAxisAlignedRectangle() const
{
    if (IsClosed() && m_points.GetCount() == 5 && m_types.GetCount() == 4)
    {
        const MilPoint2F *p = m_points.GetDataBuffer();
        if (p[0].Y == p[1].Y && p[0].X == p[3].X && p[1].X == p[2].X && p[2].Y == p[3].Y)
            return true;
        if (p[0].X == p[1].X && p[0].Y == p[3].Y && p[1].Y == p[2].Y && p[2].X == p[3].X)
            return true;
    }
    return false;
}

// 0x7FF4E16D110 CFigureData::GetAsRectangle
// Points 0 and 2, as they are.
void CFigureData::GetAsRectangle(MilRectF &rc) const
{
    const MilPoint2F *p = m_points.GetDataBuffer();
    rc.left = p[0].X;
    rc.top = p[0].Y;
    rc.right = p[2].X;
    rc.bottom = p[2].Y;
}

// 0x7FF4E0CE320 CFigureData::GetAsWellOrderedRectangle
void CFigureData::GetAsWellOrderedRectangle(MilRectF &rc) const
{
    const MilPoint2F *p = m_points.GetDataBuffer();
    if (p[0].X > p[2].X)
    {
        rc.left = p[2].X;
        rc.right = p[0].X;
    }
    else
    {
        rc.left = p[0].X;
        rc.right = p[2].X;
    }
    if (p[0].Y > p[2].Y)
    {
        rc.top = p[2].Y;
        rc.bottom = p[0].Y;
    }
    else
    {
        rc.top = p[0].Y;
        rc.bottom = p[2].Y;
    }
}

// 0x7FF4E11CFA0 CFigureData::GetParallelogramVertices
void CFigureData::GetParallelogramVertices(MilPoint2F *prgPoints, const CMILMatrix *pMatrix) const
{
    const MilPoint2F *p = m_points.GetDataBuffer();
    if (pMatrix)
    {
        for (int i = 0; i < 4; i++)
            pMatrix->Transform(&p[i], &prgPoints[i], 1);
    }
    else
    {
        prgPoints[0] = p[0];
        prgPoints[1] = p[1];
        prgPoints[2] = p[2];
        prgPoints[3] = p[3];
    }
}

// 0x7FF4E0CD120 CFigureData::GetRectangleCorners
void CFigureData::GetRectangleCorners(MilPoint2F *prgCorners) const
{
    prgCorners[0] = m_points[0];
    prgCorners[1] = m_points[2];
}

// 0x7FF4E0CD000 CFigureData::SetToFirstSegment
bool CFigureData::SetToFirstSegment() const
{
    if (m_types.GetCount() == 0)
        return false;
    m_uCurrentSegment = 0;
    m_uCurrentPoint = 1;
    return true;
}

// 0x7FF4E0CD030 CFigureData::GetCurrentSegment
// Returns whether the segment is at or past the stop.
bool CFigureData::GetCurrentSegment(BYTE &type, const MilPoint2F *&pPoints) const
{
    type = m_types[m_uCurrentSegment] & MilCoreSeg::TypeMask;
    pPoints = m_points.GetDataBuffer() + m_uCurrentPoint;
    return m_uCurrentSegment >= m_uStopSegment;
}

// 0x7FF4E0CD270 CFigureData::SetToNextSegment
bool CFigureData::SetToNextSegment() const
{
    UINT uSegment = m_uCurrentSegment;
    UINT uLast = m_types.GetCount() - 1;
    if (uSegment < uLast)
    {
        if ((m_types[uSegment] & MilCoreSeg::TypeMask) == MilCoreSeg::TypeLine)
            m_uCurrentPoint++;
        else
            m_uCurrentPoint += 3;
        m_uCurrentSegment = uSegment + 1;
    }
    return uSegment < uLast;
}

// 0x7FF4E149D70 CFigureData::GetCurrentSegmentStart
const MilPoint2F &CFigureData::GetCurrentSegmentStart() const
{
    return m_points[m_uCurrentPoint - 1];
}

// 0x7FF4E149D88 CFigureData::SetStop
void CFigureData::SetStop() const
{
    m_uStopSegment = m_uCurrentSegment;
}

// 0x7FF4E149D9C CFigureData::ResetStop
void CFigureData::ResetStop() const
{
    m_uStopSegment = (UINT)-1;
}

// 0x7FF4E149DAC CFigureData::IsStopSet
bool CFigureData::IsStopSet() const
{
    return m_uStopSegment != (UINT)-1;
}

// 0x7FF4E0B4750 (the folded `return [rcx+10h]`) as CFigureData::GetStartPoint
const MilPoint2F &CFigureData::GetStartPoint() const
{
    return *m_points.GetDataBuffer();
}

// 0x7FF4E0D1370 CFigureData::GetEndPoint
const MilPoint2F &CFigureData::GetEndPoint() const
{
    return m_points[m_points.GetCount() - 1];
}

// 0x7FF4E16D100 CFigureData::SetToLastSegment
bool CFigureData::SetToLastSegment() const
{
    return false;
}

// 0x7FF4E16D100 (folded with SetToLastSegment) as CFigureData::SetToPreviousSegment
bool CFigureData::SetToPreviousSegment() const
{
    return false;
}

// 0x7FF4E149DC0 CFigureData::HasCurve
bool CFigureData::HasCurve() const
{
    return (m_wFlags & FLAG_HAS_CURVES) != 0;
}

// 0x7FF4E0D2100 CFigureData::StartAt (the IFigureBuilder entry: this - 8, then the body below)
// 0x7FF4E0C7B90 (the folded body of CWindowManager::AddEntry) as CFigureData::StartAt
// Appends the point (the figure is expected to be empty).
HRESULT CFigureData::StartAt(float x, float y)
{
    MilPoint2F pt = {x, y};
    return m_points.Add(pt);
}

// 0x7FF4E0D2120 CFigureData::LineTo
HRESULT CFigureData::LineTo(float x, float y, bool fSmoothJoin)
{
    MilPoint2F pt = {x, y};
    if (IsEmpty() || IsClosed())
    {
        DoStackCapture(E_UNEXPECTED, 86);
        return E_UNEXPECTED;
    }
    HRESULT hr = AppendPoints(m_points, &pt, 1);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 90);
        return hr;
    }
    hr = AddAndSetTypes(1, MilCoreSeg::TypeLine, fSmoothJoin);
    if (FAILED(hr))
        DoStackCapture(hr, 91);
    return hr;
}

// 0x7FF4E149DD4 CFigureData::SetStrokeState
void CFigureData::SetStrokeState(int fStroked)
{
    if (fStroked)
        m_wFlags &= ~FLAG_PEN_UP;
    else
        m_wFlags |= FLAG_PEN_UP;
}

// 0x7FF4E0D21F0 CFigureData::Close
// Adds the closing line when the figure does not already end at its start.
HRESULT CFigureData::Close()
{
    HRESULT hr = S_OK;
    if (m_points.GetCount() <= 1)
        return hr;
    if (!IsClosed())
    {
        MilPoint2F ptStart = GetStartPoint();
        MilPoint2F ptEnd = GetEndPoint();
        if (ptStart.X != ptEnd.X || ptStart.Y != ptEnd.Y)
        {
            hr = LineTo(ptStart.X, ptStart.Y, false);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 121);
                return hr;
            }
        }
        m_wFlags |= FLAG_CLOSED;
    }
    return hr;
}

// 0x7FF4E0CCB58 CFigureData::SetFillable
void CFigureData::SetFillable(int fFillable)
{
    if (fFillable)
        m_wFlags &= ~FLAG_NOT_FILLABLE;
    else
        m_wFlags |= FLAG_NOT_FILLABLE;
}

// 0x7FF4E0CCB80 CFigureData::AddAndSetTypes
// cSegments segments of one type; the pen state adds the gap bit.
HRESULT CFigureData::AddAndSetTypes(int cSegments, BYTE type, bool fSmoothJoin)
{
    if (m_wFlags & FLAG_PEN_UP)
    {
        type |= MilCoreSeg::IsAGap;
        m_wFlags |= FLAG_HAS_GAPS;
    }
    if (fSmoothJoin)
        type |= MilCoreSeg::SmoothJoin;

    BYTE *pTypes;
    HRESULT hr = m_types.AddMultiple((UINT)cSegments, &pTypes);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 224);
        return hr;
    }
    if (cSegments)
        memset(pTypes, type, (UINT)cSegments);
    return hr;
}

// 0x7FF4E0CCE10 CFigureData::AddSegments
// Specialized in the binary for its one caller (InitAsRectangle: 5 points, 4 line segments).
HRESULT CFigureData::AddSegments(int cPoints, int cSegments, const MilPoint2F *prgPoints, BYTE type,
                                 bool fSmoothJoin)
{
    HRESULT hr = AppendPoints(m_points, prgPoints, (UINT)cPoints);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 675);
        return hr;
    }
    return AddAndSetTypes(cSegments, type, fSmoothJoin);
}

// 0x7FF4E0C7880 CFigureData::InitBufferWithRectanglePoints
// The corners clockwise from {left, top}.
void CFigureData::InitBufferWithRectanglePoints(MilPoint2F *prgPoints, const MilRectF &rc)
{
    prgPoints[0].X = rc.left;
    prgPoints[0].Y = rc.top;
    prgPoints[1].X = rc.right;
    prgPoints[1].Y = rc.top;
    prgPoints[2].X = rc.right;
    prgPoints[2].Y = rc.bottom;
    prgPoints[3].X = rc.left;
    prgPoints[3].Y = rc.bottom;
}

// 0x7FF4E16D180 CFigureData::InitBufferWithRoundedRectanglePoints
// 16 points: four quarter ellipses (Bezier control points at 1 - 0.4477... of the radius, kappa = 0.5523) joined by
// the straight sides, starting on the left side below the top-left corner. The radii are clamped to half the size.
void CFigureData::InitBufferWithRoundedRectanglePoints(MilPoint2F *p, const CMilRectF &rc, float rRadiusX,
                                                       float rRadiusY)
{
    const double c_rOneMinusKappa = 0.4477152501692065;
    ClampRoundedRectangleRadius(rc.right - rc.left, rRadiusX);
    ClampRoundedRectangleRadius(rc.bottom - rc.top, rRadiusY);
    float rx = rRadiusX, ry = rRadiusY;
    float left = rc.left;
    float kx = (float)((double)rx * c_rOneMinusKappa);
    float ky = (float)((double)ry * c_rOneMinusKappa);

    p[14].X = left;
    p[15].X = left;
    p[0].X = left;
    p[1].X = left;
    p[13].X = p[2].X = kx + rc.left;
    p[12].X = p[3].X = rx + rc.left;
    p[11].X = p[4].X = rc.right - rx;
    p[10].X = p[5].X = rc.right - kx;
    p[9].X = p[8].X = p[7].X = p[6].X = rc.right;
    p[5].Y = p[4].Y = p[3].Y = p[2].Y = rc.top;
    p[6].Y = p[1].Y = ky + rc.top;
    p[7].Y = p[0].Y = ry + rc.top;
    p[8].Y = p[15].Y = rc.bottom - ry;
    p[9].Y = p[14].Y = rc.bottom - ky;
    p[10].Y = p[11].Y = p[12].Y = p[13].Y = rc.bottom;
}

// 0x7FF4E0CCD90 CFigureData::InitAsRectangle
// A closed rectangle of 4 lines (5 points, the last repeats the first); the figure is cleared on failure.
HRESULT CFigureData::InitAsRectangle(const CMilRectF &rc)
{
    MilPoint2F rgPoints[5];
    InitBufferWithRectanglePoints(rgPoints, rc);
    rgPoints[4] = rgPoints[0];
    HRESULT hr = AddSegments(5, 4, rgPoints, MilCoreSeg::TypeLine, false);
    if (FAILED(hr))
        DoStackCapture(hr, 899);
    else
        m_wFlags |= FLAG_CLOSED | FLAG_PARALLELOGRAM;
    if (FAILED(hr))
    {
        m_wFlags = 0;
        m_points.SetCount(0);
        m_types.SetCount(0);
    }
    return hr;
}

// 0x7FF4E0CE140 CFigureData::SetFrom
// Copies another figure (its points transformed by pMatrix when given), with its flags.
HRESULT CFigureData::SetFrom(const IFigureData &source, const CBaseMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    if (source.IsAParallelogram())
        m_wFlags |= FLAG_PARALLELOGRAM;
    if (!source.IsFillable())
        m_wFlags |= FLAG_NOT_FILLABLE;
    m_points.SetCount(0);
    m_types.SetCount(0);
    if (source.IsEmpty())
        return hr;

    MilPoint2F rgTransformed[3];
    if (pMatrix)
    {
        pMatrix->Transform(&source.GetStartPoint(), rgTransformed, 1);
        hr = AppendPoints(m_points, rgTransformed, 1);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 517);
            return hr;
        }
    }
    else
    {
        hr = AppendPoints(m_points, &source.GetStartPoint(), 1);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 521);
            return hr;
        }
    }

    if (!source.SetToFirstSegment())
        return hr;
    for (;;)
    {
        BYTE type;
        const MilPoint2F *pPoints;
        source.GetCurrentSegment(type, pPoints);
        if (type == MilCoreSeg::TypeLine)
        {
            if (pMatrix)
            {
                pMatrix->Transform(pPoints, rgTransformed, 1);
                hr = AppendPoints(m_points, rgTransformed, 1);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 538);
                    return hr;
                }
            }
            else
            {
                hr = AppendPoints(m_points, pPoints, 1);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 542);
                    return hr;
                }
            }
        }
        else
        {
            if (pMatrix)
            {
                pMatrix->Transform(pPoints, rgTransformed, 3);
                hr = AppendPoints(m_points, rgTransformed, 3);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 552);
                    return hr;
                }
            }
            else
            {
                hr = AppendPoints(m_points, pPoints, 3);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 556);
                    return hr;
                }
            }
            m_wFlags |= FLAG_HAS_CURVES;
        }
        if (source.IsAtASmoothJoin())
            type |= MilCoreSeg::SmoothJoin;
        if (source.IsAtAGap())
        {
            type |= MilCoreSeg::IsAGap;
            m_wFlags |= FLAG_HAS_GAPS;
        }

        BYTE *pType;
        hr = m_types.AddMultiple(1, &pType);
        if (FAILED(hr))
            DoStackCapture(hr, 224);
        else
            *pType = type;
        if (FAILED(hr))
        {
            DoStackCapture(hr, 574);
            return hr;
        }
        if (!source.SetToNextSegment())
            break;
    }
    if (source.IsClosed())
        m_wFlags |= FLAG_CLOSED;
    return hr;
}

// 0x7FF4E16D140 CFigureData::Transform
void CFigureData::Transform(const CBaseMatrix &matrix)
{
    matrix.Transform(m_points.GetDataBuffer(), m_points.GetDataBuffer(), m_points.GetCount());
}

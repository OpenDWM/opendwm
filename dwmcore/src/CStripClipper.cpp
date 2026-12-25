// docs/CStripClipper.md, CAxisAlignedStripClipper.md: clipping figures to a strip.

#include "CStripClipper.h"
#include "Instrumentation.h"

// Built inline by CShapeBase::ClipWithRect (the bounds sorted there).
CStripClipper::CStripClipper(IPopulationSink *pSink, double rTolerance, double rA, double rB, double rBound1,
                             double rBound2)
    : m_fFigureStarted(false), m_ptStart(0.0, 0.0), m_ptPrevious(0.0, 0.0),
      m_regionPrevious((PointRegion)3), m_pSink(pSink), m_rTolerance(rTolerance), m_rA(rA), m_rB(rB),
      m_rLower(rBound1), m_rUpper(rBound2)
{
    if (rBound1 > rBound2)
    {
        m_rLower = rBound2;
        m_rUpper = rBound1;
    }
}

// 0x7FF4E16D990 CStripClipper::GetPointRegion
PointRegion CStripClipper::GetPointRegion(const GpPointR &pt)
{
    double v = m_rB * pt.Y + m_rA * pt.X;
    if (m_rLower > v)
        return PointRegion_Below;
    if (m_rUpper < v)
        return PointRegion_Above;
    return PointRegion_Inside;
}

// 0x7FF4E16D9E0 CStripClipper::AddPoint
// The first point of a clipped figure starts it in the sink.
HRESULT CStripClipper::AddPoint(const GpPointR &pt)
{
    HRESULT hr;
    if (m_fFigureStarted)
    {
        hr = m_pSink->AddLine(pt);
        if (FAILED(hr))
            DoStackCapture(hr, 257);
    }
    else
    {
        m_fFigureStarted = true;
        hr = m_pSink->StartFigure(pt);
        if (FAILED(hr))
            DoStackCapture(hr, 262);
    }
    return hr;
}

// 0x7FF4E16DA34 CStripClipper::AddIntersectionPointsOnSegment
// The part of the segment A-B inside the strip: the crossings of the bounds, and B itself when fAddEnd and it is
// inside.
HRESULT CStripClipper::AddIntersectionPointsOnSegment(const GpPointR &ptA, PointRegion regionA, const GpPointR &ptB,
                                                      PointRegion regionB, bool fAddEnd)
{
    HRESULT hr = S_OK;
    if (regionA == PointRegion_Inside)
    {
        if (regionB == PointRegion_Inside)
        {
            if (fAddEnd)
            {
                hr = AddPoint(ptB);
                if (FAILED(hr))
                    DoStackCapture(hr, 301);
            }
        }
        else
        {
            GpPointR pt = GetIntersectionWithBound(ptA, ptB, regionB);
            hr = AddPoint(pt);
            if (FAILED(hr))
                DoStackCapture(hr, 306);
        }
    }
    else if (regionB == PointRegion_Inside)
    {
        GpPointR pt = GetIntersectionWithBound(ptA, ptB, regionA);
        hr = AddPoint(pt);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 313);
            return hr;
        }
        if (fAddEnd)
        {
            hr = AddPoint(ptB);
            if (FAILED(hr))
                DoStackCapture(hr, 317);
        }
    }
    else if (regionA != regionB)
    {
        GpPointR pt = GetIntersectionWithBound(ptA, ptB, regionA);
        hr = AddPoint(pt);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 322);
            return hr;
        }
        pt = GetIntersectionWithBound(ptA, ptB, regionB);
        hr = AddPoint(pt);
        if (FAILED(hr))
            DoStackCapture(hr, 323);
    }
    return hr;
}

// 0x7FF4E16D7CC CStripClipper::StartFigure
HRESULT CStripClipper::StartFigure(const GpPointR &pt)
{
    HRESULT hr = S_OK;
    PointRegion region = GetPointRegion(pt);
    m_fFigureStarted = false;
    if (region == PointRegion_Inside)
    {
        hr = AddPoint(pt);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 49);
            return hr;
        }
    }
    m_ptStart = pt;
    m_ptPrevious = pt;
    m_regionPrevious = region;
    return hr;
}

// 0x7FF4E16D84C CStripClipper::AddLine
HRESULT CStripClipper::AddLine(const GpPointR &pt)
{
    PointRegion region = GetPointRegion(pt);
    HRESULT hr = AddIntersectionPointsOnSegment(m_ptPrevious, m_regionPrevious, pt, region, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 82);
        return hr;
    }
    m_ptPrevious = pt;
    m_regionPrevious = region;
    return hr;
}

// 0x7FF4E16CC20 CStripClipper::SetCurrentVertexSmooth
// Passed on only for a point that went to the sink.
void CStripClipper::SetCurrentVertexSmooth(bool fSmooth)
{
    if (GetPointRegion(m_ptPrevious) == PointRegion_Inside)
        m_pSink->SetCurrentVertexSmooth(fSmooth);
}

// 0x7FF4E16CC50 CStripClipper::SetStrokeState
void CStripClipper::SetStrokeState(bool fStroked)
{
    m_pSink->SetStrokeState(fStroked);
}

// 0x7FF4E16D8D8 CStripClipper::EndFigure
// The closing segment back to the start is clipped too (without adding the start point).
HRESULT CStripClipper::EndFigure(bool fClosed)
{
    HRESULT hr = S_OK;
    if (!m_fFigureStarted)
        return hr;
    PointRegion region = GetPointRegion(m_ptStart);
    hr = AddIntersectionPointsOnSegment(m_ptPrevious, m_regionPrevious, m_ptStart, region, false);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 119);
        return hr;
    }
    hr = m_pSink->EndFigure(fClosed);
    if (FAILED(hr))
        DoStackCapture(hr, 122);
    return hr;
}

// 0x7FF4E16CC64 CStripClipper::SetFillMode
void CStripClipper::SetFillMode(MilFillMode::Enum fillMode)
{
    m_pSink->SetFillMode(fillMode);
}

// 0x7FF4E16D95C CStripClipper::AcceptPoint
HRESULT CStripClipper::AcceptPoint(const GpPointR &pt, double t, bool &fAborted)
{
    UNREFERENCED_PARAMETER(t);
    fAborted = false;
    HRESULT hr = AddLine(pt);
    if (FAILED(hr))
        DoStackCapture(hr, 151);
    return hr;
}

// 0x7FF4E16DBA0 CAxisAlignedStripClipper::GetIntersectionWithBound
// Where the line A-B crosses the bound of the region (the upper bound for region 1 or 2, else the lower).
GpPointR CAxisAlignedStripClipper::GetIntersectionWithBound(const GpPointR &ptA, const GpPointR &ptB,
                                                            PointRegion region)
{
    double rBound = region ? m_rUpper : m_rLower;
    GpPointR pt;
    if (m_fVertical)
    {
        pt.X = rBound;
        pt.Y = ((rBound - ptB.X) * ptA.Y - (rBound - ptA.X) * ptB.Y) / (ptA.X - ptB.X);
    }
    else
    {
        pt.X = ((rBound - ptB.Y) * ptA.X - (rBound - ptA.Y) * ptB.X) / (ptA.Y - ptB.Y);
        pt.Y = rBound;
    }
    return pt;
}

// docs/CFigureBase.md: population and bounds of one figure.

#include "CFigureBase.h"
#include "Instrumentation.h"
#include "CFigureTask.h"
#include "CBounds.h"
#include "CMILMatrix.h"
#include "MilMath.h"

// 0x7FF4E0D09C0 CFigureBase::Populate
// The start point, then the first point of every segment (a Bezier is treated as a line to its first control point);
// the stroke state precedes each line and the smooth flag follows it.
HRESULT CFigureBase::Populate(IPopulationSink *pSink, const CMILMatrix *pMatrix) const
{
    HRESULT hr = S_OK;
    if (m_pFigure->HasNoSegments())
        return hr;

    hr = pSink->StartFigure(GpPointR(m_pFigure->GetStartPoint(), pMatrix));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 106);
        return hr;
    }
    if (!m_pFigure->SetToFirstSegment())
        return hr;
    do
    {
        BYTE type;
        const MilPoint2F *pPoints;
        m_pFigure->GetCurrentSegment(type, pPoints);
        pSink->SetStrokeState(!m_pFigure->IsAtAGap());
        hr = pSink->AddLine(GpPointR(*pPoints, pMatrix));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 122);
            return hr;
        }
        pSink->SetCurrentVertexSmooth(m_pFigure->IsAtASmoothJoin());
    } while (m_pFigure->SetToNextSegment());

    hr = pSink->EndFigure(m_pFigure->IsClosed());
    if (FAILED(hr))
        DoStackCapture(hr, 129);
    return hr;
}

// 0x7FF4E0CD1A0 CFigureBase::UpdateBounds
// An axis-aligned rectangle (without a matrix) adds its two corners; any other figure its start point and the first
// point of every segment.
HRESULT CFigureBase::UpdateBounds(CBounds &bounds, const CMILMatrix *pMatrix) const
{
    if (m_pFigure->IsEmpty())
        return S_OK;
    if (!pMatrix && m_pFigure->IsAxisAlignedRectangle())
    {
        MilPoint2F rgCorners[2];
        m_pFigure->GetRectangleCorners(rgCorners);
        GpPointR pt(rgCorners[0].X, rgCorners[0].Y);
        bounds.UpdateWithPoint(pt);
        pt = GpPointR(rgCorners[1].X, rgCorners[1].Y);
        bounds.UpdateWithPoint(pt);
        return S_OK;
    }

    const MilPoint2F &ptStart = m_pFigure->GetStartPoint();
    CBoundsTask task(&bounds, pMatrix);
    task.DoLineNoHRESULT(ptStart);
    HRESULT hr = task.TraverseForward(*m_pFigure);
    if (FAILED(hr))
        DoStackCapture(hr, 65);
    return hr;
}

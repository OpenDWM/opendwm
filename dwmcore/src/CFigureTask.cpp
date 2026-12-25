// docs/CFigureTask.md, CBoundsTask.md: the figure visitor and the bounds task.

#include "CFigureTask.h"
#include "Instrumentation.h"
#include "CBounds.h"
#include "CMILMatrix.h"
#include "MilMath.h"

// 0x7FF4E0D8C00 CFigureTask::TraverseForward
HRESULT CFigureTask::TraverseForward(const IFigureData &figure)
{
    m_fAborted = false;
    if (!figure.SetToFirstSegment())
        return S_OK;
    for (;;)
    {
        BYTE type;
        const MilPoint2F *pPoints;
        figure.GetCurrentSegment(type, pPoints);
        HRESULT hr = DoLine(*pPoints);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 322);
            return hr;
        }
        if (m_fAborted)
            return hr;
        if (!figure.SetToNextSegment())
            return hr;
    }
}

// 0x7FF4E0D8C90 CBoundsTask::DoLine
HRESULT CBoundsTask::DoLine(const MilPoint2F &pt)
{
    DoLineNoHRESULT(pt);
    return S_OK;
}

// 0x7FF4E0D8CB0 CBoundsTask::DoLineNoHRESULT
void CBoundsTask::DoLineNoHRESULT(const MilPoint2F &pt)
{
    if (m_pMatrix)
    {
        TransformPoint(*m_pMatrix, pt, m_pt);
        m_pBounds->UpdateWithPoint(m_pt);
    }
    else
    {
        m_pt.X = pt.X;
        m_pt.Y = pt.Y;
        m_pBounds->UpdateWithPoint(m_pt);
    }
}

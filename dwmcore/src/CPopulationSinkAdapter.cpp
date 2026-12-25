// docs/CPopulationSinkAdapter.md: population into a CShape.

#include "CPopulationSinkAdapter.h"
#include "Instrumentation.h"
#include "CShape.h"

// Inlined in AddLine and EndFigure: the held-back point goes to the figure with its smooth flag, then a changed stroke
// state is applied (to the segments that follow).
HRESULT CPopulationSinkAdapter::FlushPendingPoint()
{
    HRESULT hr = S_OK;
    if (m_state == 1)
    {
        hr = m_pFigure->LineTo((float)m_ptPending.X, (float)m_ptPending.Y, m_fSmooth);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 150);
            return hr;
        }
    }
    if (m_fStrokeStateChanged)
    {
        m_pFigure->SetStrokeState(m_fStroked);
        m_fStrokeStateChanged = false;
    }
    return hr;
}

// 0x7FF4E16CDA8 CPopulationSinkAdapter::StartFigure
HRESULT CPopulationSinkAdapter::StartFigure(const GpPointR &pt)
{
    HRESULT hr = m_pShape->AddNewFigure(m_pFigure);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 71);
        return hr;
    }
    hr = m_pFigure->StartAt((float)pt.X, (float)pt.Y);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 72);
        return hr;
    }
    m_state = 0;
    return hr;
}

// 0x7FF4E16CE24 CPopulationSinkAdapter::AddLine
HRESULT CPopulationSinkAdapter::AddLine(const GpPointR &pt)
{
    HRESULT hr = FlushPendingPoint();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 87);
        return hr;
    }
    m_ptPending = pt;
    m_state = 1;
    m_fSmooth = false;
    return hr;
}

// 0x7FF4E16CECC CPopulationSinkAdapter::SetCurrentVertexSmooth
void CPopulationSinkAdapter::SetCurrentVertexSmooth(bool fSmooth)
{
    m_fSmooth = fSmooth;
}

// 0x7FF4E16CED8 CPopulationSinkAdapter::SetStrokeState
void CPopulationSinkAdapter::SetStrokeState(bool fStroked)
{
    if (fStroked != m_fStroked)
    {
        m_fStrokeStateChanged = true;
        m_fStroked = fStroked;
    }
}

// 0x7FF4E16CEEC CPopulationSinkAdapter::EndFigure
HRESULT CPopulationSinkAdapter::EndFigure(bool fClosed)
{
    HRESULT hr = FlushPendingPoint();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 120);
        return hr;
    }
    if (fClosed)
    {
        hr = m_pFigure->Close();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 124);
            return hr;
        }
    }
    m_pFigure = nullptr;
    return hr;
}

// 0x7FF4E16CF9C CPopulationSinkAdapter::SetFillMode
void CPopulationSinkAdapter::SetFillMode(MilFillMode::Enum fillMode)
{
    m_pShape->m_fillMode = fillMode;
}

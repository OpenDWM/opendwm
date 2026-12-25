// docs/CMilBrushDuce.md

#include "CMilBrushDuce.h"
#include "TMilSlaveValue.h"

// 0x7FF4E0DF540 CMilBrushDuce::~CMilBrushDuce
CMilBrushDuce::~CMilBrushDuce()
{
    if (m_pRealizer)
        m_pRealizer->Release();
}

// 0x7FF4E148C84 CMilBrushDuce::IsOfType
bool CMilBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_BRUSH;
}

// 0x7FF4E0D7290 CMilBrushDuce::OnChanged (the body of CMilGeometryDuce::OnChanged, folded)
BOOL CMilBrushDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    SetDirty();
    return TRUE;
}

// 0x7FF4E0B44B4 CMilBrushDuce::HasRealizationContextChanged (the folded `return 1`)
BOOL CMilBrushDuce::HasRealizationContextChanged(const BrushContext *pContext) const
{
    UNREFERENCED_PARAMETER(pContext);
    return TRUE;
}

// 0x7FF4E0CBAA4 CMilBrushDuce::GetRealizer
HRESULT CMilBrushDuce::GetRealizer(const BrushContext *pContext, CBrushRealizer **ppRealizer)
{
    UNREFERENCED_PARAMETER(pContext);
    HRESULT hr = S_OK;
    if (!m_pRealizer)
    {
        hr = CBrushRealizer::CreateResourceRealizer(this, &m_pRealizer);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 55);
            return hr;
        }
    }
    *ppRealizer = m_pRealizer;
    m_pRealizer->AddRef();
    return hr;
}

// 0x7FF4E0CBD20 CMilBrushDuce::GetBrushRealizationNoRef
// The last realization serves until the brush or its context changes. A brush that is transparent is no brush, unless
// the compositing mode copies its alpha.
HRESULT CMilBrushDuce::GetBrushRealizationNoRef(const BrushContext *pContext, DXGI_FORMAT format, bool fFlag,
                                                ColorSpace colorSpace, CMILBrush **ppBrush)
{
    HRESULT hr = S_OK;
    if (IsDirty() || HasRealizationContextChanged(pContext))
    {
        hr = GetBrushRealizationInternal(pContext, format, fFlag, colorSpace, &m_pCurrentRealization);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 105);
            *ppBrush = nullptr;
            SetDirty();
            return hr;
        }
        ClearDirty();
    }

    CMILBrush *pBrush = m_pCurrentRealization;
    if (pBrush && (pContext->compositingMode || !pBrush->ObviouslyHasZeroAlpha()))
        *ppBrush = pBrush;
    else
        *ppBrush = nullptr;
    return hr;
}

// (inlined in CMilSolidColorBrushDuce::GetBrushRealizationInternal, the gradient and tile brushes)
HRESULT GetBrushOpacity(double opacity, CMilSlaveResource *pOpacityAnimations, float *pOpacity)
{
    double value;
    HRESULT hr = GetDoubleCurrentValue(&opacity, pOpacityAnimations, &value);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 150);
        return hr;
    }

    // comisd/ja for the upper bound, comisd/jb for the lower one: NaN gives 0.
    double clamped;
    if (value > 1.0)
        clamped = 1.0;
    else if (!(value >= 0.0))
        clamped = 0.0;
    else
        clamped = value;
    *pOpacity = static_cast<float>(clamped);
    return hr;
}

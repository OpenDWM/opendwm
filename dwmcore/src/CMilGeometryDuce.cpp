// docs/CMilGeometryDuce.md

#include "CMilGeometryDuce.h"

// 0x7FF4E14AD28 CMilGeometryDuce::IsOfType
bool CMilGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GEOMETRY;
}

// 0x7FF4E0D7290 CMilGeometryDuce::OnChanged
// Also the OnChanged of the transforms and brushes (folded).
BOOL CMilGeometryDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    SetDirty();
    return TRUE;
}

// 0x7FF4E0B792C CMilGeometryDuce::GetShapeData
// The cached shape, rebuilt first when it is dirty. NULL on a failure.
HRESULT CMilGeometryDuce::GetShapeData(CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    *ppShape = nullptr;
    if (IsDirty())
    {
        m_pShape = nullptr;
        hr = GetShapeDataCore(&m_pShape);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 93);
            return hr;
        }
        ClearDirty();
    }
    *ppShape = m_pShape;
    return hr;
}

// 0x7FF4E1517A8 CMilGeometryDuce::GetBoundsSafe
// The shape's tight bounds; infinite bounds (and S_OK) when they overflow (MILERR_BADNUMBER).
HRESULT CMilGeometryDuce::GetBoundsSafe(CMilRectF *prcBounds)
{
    CShapeBase *pShape = nullptr;
    HRESULT hr = GetShapeData(&pShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 56);
    }
    else
    {
        hr = pShape->GetTightBounds(*prcBounds);
        if (FAILED(hr))
            DoStackCapture(hr, 59);
    }

    if (hr == MILERR_BADNUMBER)
    {
        hr = S_OK;
        *prcBounds = CMilRectF::sc_rcInfinite;
    }
    return hr;
}

// 0x7FF4E0B9B9C GetGeometryCurrentValue
HRESULT GetGeometryCurrentValue(CMilGeometryDuce *pGeometry, CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    *ppShape = nullptr;
    if (pGeometry)
    {
        hr = pGeometry->GetShapeData(ppShape);
        if (FAILED(hr))
            DoStackCapture(hr, 77);
    }
    return hr;
}

// docs/CMilTransformDuce.md

#include "CMilTransformDuce.h"

// 0x7FF4E14AE38 CMilTransformDuce::IsOfType
bool CMilTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TRANSFORM;
}

// 0x7FF4E0D7290 CMilTransformDuce::OnChanged (the body of CMilGeometryDuce::OnChanged, folded)
BOOL CMilTransformDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    SetDirty();
    return TRUE;
}

// 0x7FF4E10F808 CMilTransformDuce::GetMatrix
// The cached matrix, recomputed first when it is dirty. NULL on a failure.
HRESULT CMilTransformDuce::GetMatrix(const CMILMatrix **ppMatrix)
{
    HRESULT hr = S_OK;
    *ppMatrix = nullptr;
    if (IsDirty())
    {
        hr = GetMatrixCore(&m_matrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 39);
            return hr;
        }
        ClearDirty();
    }
    *ppMatrix = &m_matrix;
    return hr;
}

// 0x7FF4E0EE930 GetMatrixCurrentValue
HRESULT GetMatrixCurrentValue(CMilTransformDuce *pTransform, const CMILMatrix **ppMatrix)
{
    HRESULT hr = S_OK;
    *ppMatrix = nullptr;
    if (pTransform)
    {
        hr = pTransform->GetMatrix(ppMatrix);
        if (FAILED(hr))
            DoStackCapture(hr, 43);
    }
    return hr;
}

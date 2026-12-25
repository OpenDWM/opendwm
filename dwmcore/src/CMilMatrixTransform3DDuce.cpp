// docs/CMilMatrixTransform3DDuce.md

#include "CMilMatrixTransform3DDuce.h"
#include "Instrumentation.h"

// 0x7FF4E0E60C0 CMilMatrixTransform3DDuce::IsOfType
bool CMilMatrixTransform3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MATRIXTRANSFORM3D || type == TYPE_TRANSFORM3D;
}

// 0x7FF4E0E6294 CMilMatrixTransform3DDuce::ProcessUpdate
HRESULT CMilMatrixTransform3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXTRANSFORM3D *pCmd)
{
    MILCMD_MATRIXTRANSFORM3D cmd = *pCmd;
    UnRegisterNotifiers();
    memcpy(&m_matrix, &cmd.matrix, sizeof(m_matrix));
    // RegisterNotifiers is the folded `return S_OK` (0x7FF4E0B44A8).
    HRESULT hr = RegisterNotifiers(pTable);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1306);
        UnRegisterNotifiers();
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// OpenDWM: 10240's CMatrixTransform3D::SetProperty (0x18011C480): element (id / 4, id % 4) of the matrix, a float.
HRESULT CMilMatrixTransform3DDuce::SetProperty(UINT property, float value)
{
    if (property > MilAnimatedProperty::Matrix3DM44)
        return TraceHR(E_INVALIDARG, 44031);
    if (m_matrix.m[property] != value)
    {
        m_matrix.m[property] = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 0x7FF4E0E7968 CMilMatrixTransform3DDuce::GetRealization
HRESULT CMilMatrixTransform3DDuce::GetRealization(CMILMatrix *pMatrix)
{
    *pMatrix = m_matrix;
    return S_OK;
}

// 0x7FF4E1519F0 CMilMatrixTransform3DDuce::Append
HRESULT CMilMatrixTransform3DDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m = m_matrix;
    pMatrix->Multiply(m);
    return S_OK;
}

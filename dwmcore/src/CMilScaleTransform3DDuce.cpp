// docs/CMilScaleTransform3DDuce.md (OpenDWM; 10240's CScaleTransform3D)

#include "CMilScaleTransform3DDuce.h"

bool CMilScaleTransform3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SCALETRANSFORM3D || type == TYPE_TRANSFORM3D;
}

// 10240's CScaleTransform3D::ProcessUpdate (0x180118CE8): {scale x, y, z, center x, y, z}.
HRESULT CMilScaleTransform3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCALETRANSFORM3D *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_scaleX = pCmd->scaleX;
    m_scaleY = pCmd->scaleY;
    m_scaleZ = pCmd->scaleZ;
    m_centerX = pCmd->centerX;
    m_centerY = pCmd->centerY;
    m_centerZ = pCmd->centerZ;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CScaleTransform3D::SetProperty (0x180119150): the scales, then the center.
HRESULT CMilScaleTransform3DDuce::SetProperty(UINT property, float value)
{
    double *pField;
    switch (property)
    {
    case MilAnimatedProperty::Scale3DX:
        pField = &m_scaleX;
        break;
    case MilAnimatedProperty::Scale3DY:
        pField = &m_scaleY;
        break;
    case MilAnimatedProperty::Scale3DZ:
        pField = &m_scaleZ;
        break;
    case MilAnimatedProperty::Scale3DCenterX:
        pField = &m_centerX;
        break;
    case MilAnimatedProperty::Scale3DCenterY:
        pField = &m_centerY;
        break;
    case MilAnimatedProperty::Scale3DCenterZ:
        pField = &m_centerZ;
        break;
    default:
        return TraceHR(E_INVALIDARG, 41741);
    }
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CScaleTransform3D::GetRealization (0x18011EBA0): the scales, as floats, on the diagonal; about a center that is
// not 0, the center less the scaled center in the last row.
HRESULT CMilScaleTransform3DDuce::GetRealization(CMILMatrix *pMatrix)
{
    float sx = static_cast<float>(m_scaleX);
    float sy = static_cast<float>(m_scaleY);
    float sz = static_cast<float>(m_scaleZ);
    pMatrix->SetToIdentity();
    pMatrix->m[0] = sx;
    pMatrix->m[5] = sy;
    pMatrix->m[10] = sz;
    if (m_centerX != 0.0 || m_centerY != 0.0 || m_centerZ != 0.0)
    {
        float cx = static_cast<float>(m_centerX);
        float cy = static_cast<float>(m_centerY);
        float cz = static_cast<float>(m_centerZ);
        pMatrix->m[12] = cx - cx * sx;
        pMatrix->m[13] = cy - cy * sy;
        pMatrix->m[14] = cz - cz * sz;
    }
    return S_OK;
}

HRESULT CMilScaleTransform3DDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m;
    GetRealization(&m);
    pMatrix->Multiply(m);
    return S_OK;
}

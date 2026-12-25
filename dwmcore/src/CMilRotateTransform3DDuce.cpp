// docs/CMilRotateTransform3DDuce.md (OpenDWM; 10240's CRotateTransform3D)

#include "CMilRotateTransform3DDuce.h"
#include "CMilExpressionValue.h"
#include "MilMath.h"

bool CMilRotateTransform3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_ROTATETRANSFORM3D || type == TYPE_TRANSFORM3D;
}

// 10240's CRotateTransform3D::ProcessUpdate (0x180118C20): {angle, axis x, y, z, center x, y, z}.
HRESULT CMilRotateTransform3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_ROTATETRANSFORM3D *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_angle = pCmd->angle;
    m_axisX = pCmd->axisX;
    m_axisY = pCmd->axisY;
    m_axisZ = pCmd->axisZ;
    m_centerX = pCmd->centerX;
    m_centerY = pCmd->centerY;
    m_centerZ = pCmd->centerZ;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// The field a property id names (10240's CRotateTransform3D::SetProperty 0x180119080): the angle, the center, then the
// axis; nullptr for another id.
double *CMilRotateTransform3DDuce::Field(UINT property)
{
    switch (property)
    {
    case MilAnimatedProperty::Rotate3DAngle:
        return &m_angle;
    case MilAnimatedProperty::Rotate3DCenterX:
        return &m_centerX;
    case MilAnimatedProperty::Rotate3DCenterY:
        return &m_centerY;
    case MilAnimatedProperty::Rotate3DCenterZ:
        return &m_centerZ;
    case MilAnimatedProperty::Rotate3DAxisX:
        return &m_axisX;
    case MilAnimatedProperty::Rotate3DAxisY:
        return &m_axisY;
    case MilAnimatedProperty::Rotate3DAxisZ:
        return &m_axisZ;
    default:
        return nullptr;
    }
}

// 10240's CRotateTransform3D::SetProperty (0x180119080).
HRESULT CMilRotateTransform3DDuce::SetProperty(UINT property, float value)
{
    double *pField = Field(property);
    if (!pField)
        return TraceHR(E_INVALIDARG, 40991);
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CRotateTransform3D::GetSourcePropertyValue (0x18011EE70): the same fields, as floats.
HRESULT CMilRotateTransform3DDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue)
{
    double *pField = Field(property);
    if (!pField)
        return TraceHR(E_INVALIDARG, 40992);
    pValue->SetScalar(static_cast<float>(*pField));
    return S_OK;
}

// 10240's CRotateTransform3D::GetRealization (0x18011ECB0): the rotation, about the center when it is not 0:
// translate(-center) · rotation · translate(center).
HRESULT CMilRotateTransform3DDuce::GetRealization(CMILMatrix *pMatrix)
{
    D2DMatrixRotationAxis(pMatrix, static_cast<float>(m_axisX), static_cast<float>(m_axisY),
                          static_cast<float>(m_axisZ), static_cast<float>(m_angle) * 0.017453292f);
    float cx = static_cast<float>(m_centerX);
    float cy = static_cast<float>(m_centerY);
    float cz = static_cast<float>(m_centerZ);
    if (cx != 0.0f || cy != 0.0f || cz != 0.0f)
    {
        CMILMatrix toCenter, fromCenter;
        toCenter.SetToIdentity();
        toCenter.m[12] = -cx;
        toCenter.m[13] = -cy;
        toCenter.m[14] = -cz;
        fromCenter.SetToIdentity();
        fromCenter.m[12] = cx;
        fromCenter.m[13] = cy;
        fromCenter.m[14] = cz;
        pMatrix->PreMultiply(toCenter);
        pMatrix->Multiply(fromCenter);
    }
    return S_OK;
}

HRESULT CMilRotateTransform3DDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m;
    GetRealization(&m);
    pMatrix->Multiply(m);
    return S_OK;
}

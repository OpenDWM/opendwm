// docs/CMilRotateTransformDuce.md (OpenDWM; 10240's CRotateTransform)

#include "CMilRotateTransformDuce.h"
#include "MilMath.h"

#include <math.h>

bool CMilRotateTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_ROTATETRANSFORM || type == TYPE_TRANSFORM;
}

// 10240's CRotateTransform::ProcessUpdate (0x180080428): {angle, center x, center y}.
HRESULT CMilRotateTransformDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_ROTATETRANSFORM *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_angle = pCmd->angle;
    m_centerX = pCmd->centerX;
    m_centerY = pCmd->centerY;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CRotateTransform::SetProperty (0x180080280): the angle, then the center.
HRESULT CMilRotateTransformDuce::SetProperty(UINT property, float value)
{
    double *pField;
    switch (property)
    {
    case MilAnimatedProperty::RotateAngle:
        pField = &m_angle;
        break;
    case MilAnimatedProperty::RotateCenterX:
        pField = &m_centerX;
        break;
    case MilAnimatedProperty::RotateCenterY:
        pField = &m_centerY;
        break;
    default:
        return TraceHR(E_INVALIDARG, 41781);
    }
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CRotateTransform::GetRealization (0x1800800C0): Translate(-center) * Rotation * Translate(center), the angle
// taken modulo 360 degrees and turned into radians in doubles, its sine and cosine in floats.
HRESULT CMilRotateTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    const float angle = static_cast<float>(fmod(m_angle, 360.0) * 0.01745329238474369);
    D2DMatrix m;
    D2DMatrixTranslation(pMatrix, static_cast<float>(-m_centerX), static_cast<float>(-m_centerY), 0.0f);
    D2DMatrixRotationZ(&m, angle);
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    D2DMatrixTranslation(&m, static_cast<float>(m_centerX), static_cast<float>(m_centerY), 0.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    return S_OK;
}

// docs/CMilSkewTransformDuce.md (OpenDWM; 10240's CSkewTransform)

#include "CMilSkewTransformDuce.h"
#include "MilMath.h"

#include <math.h>

bool CMilSkewTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SKEWTRANSFORM || type == TYPE_TRANSFORM;
}

// 10240's CSkewTransform::ProcessUpdate (0x18007F598): {angle x, angle y, center x, center y}.
HRESULT CMilSkewTransformDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SKEWTRANSFORM *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_angleX = pCmd->angleX;
    m_angleY = pCmd->angleY;
    m_centerX = pCmd->centerX;
    m_centerY = pCmd->centerY;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CSkewTransform::SetProperty (0x180119210): the angles, then the center.
HRESULT CMilSkewTransformDuce::SetProperty(UINT property, float value)
{
    double *pField;
    switch (property)
    {
    case MilAnimatedProperty::SkewAngleX:
        pField = &m_angleX;
        break;
    case MilAnimatedProperty::SkewAngleY:
        pField = &m_angleY;
        break;
    case MilAnimatedProperty::SkewCenterX:
        pField = &m_centerX;
        break;
    case MilAnimatedProperty::SkewCenterY:
        pField = &m_centerY;
        break;
    default:
        return TraceHR(E_INVALIDARG, 41791);
    }
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CSkewTransform::GetRealization (0x18011FA40): Translate(-center) * Skew * Translate(center), where Skew has
// tan(angle y) at m12 and tan(angle x) at m21 (D2D's Matrix3x2F::Skew), each angle taken modulo 360 degrees and its
// tangent computed in doubles.
HRESULT CMilSkewTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    const double c_radiansPerDegree = 0.01745329238474369;
    D2DMatrix m;
    D2DMatrixTranslation(pMatrix, static_cast<float>(-m_centerX), static_cast<float>(-m_centerY), 0.0f);
    D2DMatrixIdentity(&m);
    m.m[1] = static_cast<float>(tan(fmod(m_angleY, 360.0) * c_radiansPerDegree));
    m.m[4] = static_cast<float>(tan(fmod(m_angleX, 360.0) * c_radiansPerDegree));
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    D2DMatrixTranslation(&m, static_cast<float>(m_centerX), static_cast<float>(m_centerY), 0.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    return S_OK;
}

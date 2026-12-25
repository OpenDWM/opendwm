// docs/CMilComponentTransform3DDuce.md (OpenDWM; 10240's CComponentTransform3D)

#include "CMilComponentTransform3DDuce.h"
#include "CMilExpressionValue.h"
#include "MilMath.h"

#include <string.h>

CMilComponentTransform3DDuce::CMilComponentTransform3DDuce(CComposition *pComposition)
{
    UNREFERENCED_PARAMETER(pComposition);
    m_rgOrientation[3] = 1.0;
    m_rgAxis[2] = 1.0;
    m_rgScale[0] = m_rgScale[1] = m_rgScale[2] = 1.0;
    D2DMatrixIdentity(&m_matrix);
}

bool CMilComponentTransform3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COMPONENTTRANSFORM3D || type == TYPE_TRANSFORM3D;
}

// 10240's CComponentTransform3D::ProcessUpdate (0x180118204): every component.
HRESULT CMilComponentTransform3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_COMPONENTTRANSFORM3D *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    memcpy(m_rgCenter, pCmd->rgCenter, sizeof(m_rgCenter));
    memcpy(m_rgOrientation, pCmd->rgOrientation, sizeof(m_rgOrientation));
    memcpy(m_rgAxis, pCmd->rgAxis, sizeof(m_rgAxis));
    m_angle = pCmd->angle;
    memcpy(m_rgScale, pCmd->rgScale, sizeof(m_rgScale));
    memcpy(m_matrix.m, pCmd->rgMatrix, sizeof(m_matrix.m));
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CComponentTransform3D::SetProperty (0x18011F780) for a float: the rotation angle (SetRotationAngle
// 0x18011F8D0).
HRESULT CMilComponentTransform3DDuce::SetProperty(UINT property, float value)
{
    // PORT10: 19041's are radians too.
    if (property == MilAnimatedProperty::ComponentRotationAngleInRadians)
        value *= 57.295776f;
    else if (property != MilAnimatedProperty::ComponentRotationAngle)
        return TraceHR(E_INVALIDARG, 41801);
    if (m_angle != value)
    {
        m_angle = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

namespace
{
// 10240's CComponentTransform3D::SetCenter (0x18011F624), SetRotationAxis (0x18011F914), SetScale (0x18011F9A8) and
// SetOrientation (0x18011F6AC): the floats into the doubles, a change when one differs.
bool SetDoubles(double *rgd, const float *pValue, UINT c)
{
    bool fChanged = false;
    for (UINT i = 0; i < c; ++i)
        fChanged = fChanged || rgd[i] != pValue[i];
    if (fChanged)
    {
        for (UINT i = 0; i < c; ++i)
            rgd[i] = pValue[i];
    }
    return fChanged;
}

HRESULT GetDoubles(const double *rgd, UINT valueType, CMilExpressionValue *pValue)
{
    float rg[4];
    for (UINT i = 0; i < GetExpressionTypeChannelCount(valueType); ++i)
        rg[i] = static_cast<float>(rgd[i]);
    return pValue->Set(valueType, rg);
}
}

// 10240's CComponentTransform3D::SetProperty (0x18011F780) for any type. BUG FIX: to 10240 the matrix is a change whatever
// its value, so an expression on it draws its visuals again at every frame: all of 19041's Start at each while the caret
// of the search box blinks.
HRESULT CMilComponentTransform3DDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    bool fChanged;
    if (valueType == MilExpressionType::Scalar)
        return SetProperty(property, *pValue);
    if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::ComponentCenter)
        fChanged = SetDoubles(m_rgCenter, pValue, 3);
    else if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::ComponentRotationAxis)
        fChanged = SetDoubles(m_rgAxis, pValue, 3);
    else if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::ComponentScale)
        fChanged = SetDoubles(m_rgScale, pValue, 3);
    else if (valueType == MilExpressionType::Vector3 && property == MilAnimatedProperty::ComponentOffset)
        fChanged = SetDoubles(m_rgOffset, pValue, 3);
    else if (valueType == MilExpressionType::Vector2 && property == MilAnimatedProperty::ComponentAnchorPoint)
        fChanged = SetDoubles(m_rgAnchorPoint, pValue, 2);
    else if (valueType == MilExpressionType::Vector4 && property == MilAnimatedProperty::ComponentOrientation)
        fChanged = SetDoubles(m_rgOrientation, pValue, 4);
    else if (valueType == MilExpressionType::Matrix4x4 && property == MilAnimatedProperty::ComponentMatrix)
    {
        fChanged = memcmp(m_matrix.m, pValue, sizeof(m_matrix.m)) != 0;
        memcpy(m_matrix.m, pValue, sizeof(m_matrix.m));
    }
    else
        return TraceHR(E_INVALIDARG, 41805);
    if (fChanged)
        NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CComponentTransform3D::GetSourcePropertyValue (0x18011F470).
HRESULT CMilComponentTransform3DDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    switch (property)
    {
    case MilAnimatedProperty::ComponentRotationAngle:
        pValue->SetScalar(static_cast<float>(m_angle));
        return S_OK;
    case MilAnimatedProperty::ComponentRotationAngleInRadians:
        pValue->SetScalar(static_cast<float>(m_angle) * 0.017453292f);
        return S_OK;
    case MilAnimatedProperty::ComponentMatrix:
        return pValue->Set(MilExpressionType::Matrix4x4, m_matrix.m);
    case MilAnimatedProperty::ComponentCenter:
        return GetDoubles(m_rgCenter, MilExpressionType::Vector3, pValue);
    case MilAnimatedProperty::ComponentOrientation:
        GetDoubles(m_rgOrientation, MilExpressionType::Vector4, pValue);
        pValue->fQuaternion = true;
        return S_OK;
    case MilAnimatedProperty::ComponentRotationAxis:
        return GetDoubles(m_rgAxis, MilExpressionType::Vector3, pValue);
    case MilAnimatedProperty::ComponentScale:
        return GetDoubles(m_rgScale, MilExpressionType::Vector3, pValue);
    case MilAnimatedProperty::ComponentOffset:
        return GetDoubles(m_rgOffset, MilExpressionType::Vector3, pValue);
    case MilAnimatedProperty::ComponentAnchorPoint:
        return GetDoubles(m_rgAnchorPoint, MilExpressionType::Vector2, pValue);
    default:
        return TraceHR(E_INVALIDARG, 41806);
    }
}

// 10240's CComponentTransform3D::GetRealization (0x18011EFA0): the matrix, then, each when it is not neutral (as
// floats): Translate(-center), the scale, the rotation by the angle about the axis, the orientation, Translate(center).
HRESULT CMilComponentTransform3DDuce::GetRealization(CMILMatrix *pMatrix)
{
    return GetRealization(0.0f, 0.0f, pMatrix);
}

// PORT10: 19041's (0x1800C30E0), which moves by the offset and the anchor point's part of the size too.
HRESULT CMilComponentTransform3DDuce::GetRealization(float width, float height, CMILMatrix *pMatrix)
{
    const float cx = static_cast<float>(m_rgCenter[0]);
    const float cy = static_cast<float>(m_rgCenter[1]);
    const float cz = static_cast<float>(m_rgCenter[2]);
    const float ox = static_cast<float>(m_rgOffset[0]);
    const float oy = static_cast<float>(m_rgOffset[1]);
    const float oz = static_cast<float>(m_rgOffset[2]);
    const float sx = static_cast<float>(m_rgScale[0]);
    const float sy = static_cast<float>(m_rgScale[1]);
    const float sz = static_cast<float>(m_rgScale[2]);
    const float angle = static_cast<float>(m_angle);
    const float qx = static_cast<float>(m_rgOrientation[0]);
    const float qy = static_cast<float>(m_rgOrientation[1]);
    const float qz = static_cast<float>(m_rgOrientation[2]);
    const float qw = static_cast<float>(m_rgOrientation[3]);
    const float ax = static_cast<float>(m_rgAnchorPoint[0]) * width;
    const float ay = static_cast<float>(m_rgAnchorPoint[1]) * height;
    const bool fCenter = cx != 0.0f || cy != 0.0f || cz != 0.0f || ax != 0.0f || ay != 0.0f;
    D2DMatrix m;

    memcpy(pMatrix->m, m_matrix.m, sizeof(m_matrix.m));
    if (fCenter)
        D2DMatrixMultiply(pMatrix, pMatrix, D2DMatrixTranslation(&m, -(cx + ax), -(cy + ay), -cz));
    if (ox != 0.0f || oy != 0.0f || oz != 0.0f)
        D2DMatrixMultiply(pMatrix, pMatrix, D2DMatrixTranslation(&m, ox, oy, oz));
    if (sx != 1.0f || sy != 1.0f || sz != 1.0f)
        D2DMatrixMultiply(pMatrix, pMatrix, D2DMatrixScaling(&m, sx, sy, sz));
    if (angle != 0.0f)
    {
        D2DMatrixRotationAxis(&m, static_cast<float>(m_rgAxis[0]), static_cast<float>(m_rgAxis[1]),
                              static_cast<float>(m_rgAxis[2]), angle * 0.017453292f);
        D2DMatrixMultiply(pMatrix, pMatrix, &m);
    }
    if (qx != 0.0f || qy != 0.0f || qz != 0.0f || qw != 1.0f)
        D2DMatrixMultiply(pMatrix, pMatrix, D2DMatrixRotationQuaternion(&m, qx, qy, qz, qw));
    if (fCenter)
        D2DMatrixMultiply(pMatrix, pMatrix, D2DMatrixTranslation(&m, cx, cy, cz));
    return S_OK;
}

HRESULT CMilComponentTransform3DDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m;
    GetRealization(&m);
    pMatrix->Multiply(m);
    return S_OK;
}

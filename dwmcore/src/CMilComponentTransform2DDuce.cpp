// OpenDWM: 19041's CComponentTransform2D (0x1800815C0, 0x1800BDA40).

#include "CMilComponentTransform2DDuce.h"

#include <math.h>
#include <string.h>

#include "CMilExpressionValue.h"
#include "Instrumentation.h"

CMilComponentTransform2DDuce::CMilComponentTransform2DDuce(CComposition *pComposition)
    : CMilTransformDuce(pComposition)
{
    m_anchor[0] = m_anchor[1] = 0.0f;
    m_center[0] = m_center[1] = 0.0f;
    m_offset[0] = m_offset[1] = 0.0f;
    m_rotationAngle = 0.0f;
    m_scale[0] = m_scale[1] = 1.0f;
    m_matrix[0] = 1.0f; m_matrix[1] = 0.0f;
    m_matrix[2] = 0.0f; m_matrix[3] = 1.0f;
    m_matrix[4] = 0.0f; m_matrix[5] = 0.0f;
    SetDirty();
}

bool CMilComponentTransform2DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COMPONENTTRANSFORM2D || type == TYPE_TRANSFORM;
}

// 19041 CComponentTransform2D::GetRealization (0x1800815C0):
// Translate(-anchor * size) * Scale(scale about center) * Rotate(angle about center) * Translate(offset) * Matrix3x2.
void CMilComponentTransform2DDuce::GetMatrixForSize(float width, float height, CMILMatrix *pMatrix) const
{
    pMatrix->SetToIdentity();
    pMatrix->m[12] = -m_anchor[0] * width;
    pMatrix->m[13] = -m_anchor[1] * height;

    const float cx = m_center[0], cy = m_center[1];
    if (m_scale[0] != 1.0f || m_scale[1] != 1.0f)
    {
        CMILMatrix s;
        s.SetToIdentity();
        s.m[0] = m_scale[0];
        s.m[5] = m_scale[1];
        s.m[12] = cx - m_scale[0] * cx;
        s.m[13] = cy - m_scale[1] * cy;
        pMatrix->Multiply(s);
    }
    if (m_rotationAngle != 0.0f)
    {
        const float rad = m_rotationAngle * 0.0174532925f;
        const float c = cosf(rad), sn = sinf(rad);
        CMILMatrix r;
        r.SetToIdentity();
        r.m[0] = c;  r.m[1] = sn;
        r.m[4] = -sn; r.m[5] = c;
        r.m[12] = cx - (cx * c - cy * sn);
        r.m[13] = cy - (cx * sn + cy * c);
        pMatrix->Multiply(r);
    }
    pMatrix->m[12] += m_offset[0];
    pMatrix->m[13] += m_offset[1];

    if (m_matrix[0] != 1.0f || m_matrix[1] != 0.0f || m_matrix[2] != 0.0f ||
        m_matrix[3] != 1.0f || m_matrix[4] != 0.0f || m_matrix[5] != 0.0f)
    {
        CMILMatrix m;
        m.SetToIdentity();
        m.m[0] = m_matrix[0]; m.m[1] = m_matrix[1];
        m.m[4] = m_matrix[2]; m.m[5] = m_matrix[3];
        m.m[12] = m_matrix[4]; m.m[13] = m_matrix[5];
        pMatrix->Multiply(m);
    }
}

HRESULT CMilComponentTransform2DDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    GetMatrixForSize(0.0f, 0.0f, pMatrix);
    return S_OK;
}

HRESULT CMilComponentTransform2DDuce::SetProperty(UINT property, float value)
{
    if (property == MilAnimatedProperty::Component2DRotationAngle ||
        property == MilAnimatedProperty::Component2DRotationAngleInDegrees)
    {
        if (m_rotationAngle != value)
        {
            m_rotationAngle = value;
            NotifyOnChanged(NotificationEventArgs::None);
        }
        return S_OK;
    }
    return TraceHR(E_INVALIDARG, 44261);
}

HRESULT CMilComponentTransform2DDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    if (valueType == MilExpressionType::Scalar)
        return SetProperty(property, *pValue);

    bool fChanged = false;
    if (valueType == MilExpressionType::Vector2)
    {
        float *pDst = nullptr;
        switch (property)
        {
        case MilAnimatedProperty::Component2DAnchorPoint: pDst = m_anchor; break;
        case MilAnimatedProperty::Component2DCenterPoint: pDst = m_center; break;
        case MilAnimatedProperty::Component2DOffset:      pDst = m_offset; break;
        case MilAnimatedProperty::Component2DScale:       pDst = m_scale;  break;
        default: return TraceHR(E_INVALIDARG, 44262);
        }
        if (pDst[0] != pValue[0] || pDst[1] != pValue[1])
        {
            pDst[0] = pValue[0];
            pDst[1] = pValue[1];
            fChanged = true;
        }
    }
    else if (valueType == MilExpressionType::Matrix3x2 && property == MilAnimatedProperty::Component2DTransformMatrix)
    {
        if (memcmp(m_matrix, pValue, sizeof(m_matrix)) != 0)
        {
            memcpy(m_matrix, pValue, sizeof(m_matrix));
            fChanged = true;
        }
    }
    else
    {
        return TraceHR(E_INVALIDARG, 44263);
    }
    if (fChanged)
        NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

HRESULT CMilComponentTransform2DDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    switch (property)
    {
    case MilAnimatedProperty::Component2DAnchorPoint:
        return pValue->Set(MilExpressionType::Vector2, m_anchor);
    case MilAnimatedProperty::Component2DCenterPoint:
        return pValue->Set(MilExpressionType::Vector2, m_center);
    case MilAnimatedProperty::Component2DOffset:
        return pValue->Set(MilExpressionType::Vector2, m_offset);
    case MilAnimatedProperty::Component2DRotationAngle:
        pValue->SetScalar(m_rotationAngle * 0.0174532925f);
        return S_OK;
    case MilAnimatedProperty::Component2DRotationAngleInDegrees:
        pValue->SetScalar(m_rotationAngle);
        return S_OK;
    case MilAnimatedProperty::Component2DScale:
        return pValue->Set(MilExpressionType::Vector2, m_scale);
    case MilAnimatedProperty::Component2DTransformMatrix:
        return pValue->Set(MilExpressionType::Matrix3x2, m_matrix);
    default:
        return TraceHR(E_INVALIDARG, 44264);
    }
}

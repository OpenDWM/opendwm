// docs/CMilManipulationTransformDuce.md (OpenDWM; 10240's CManipulationTransform)

#include "CMilManipulationTransformDuce.h"

#include <string.h>

#include "CMilExpressionValue.h"
#include "Instrumentation.h"
#include "MilMath.h"

namespace
{
// 10240's WithinEpsilon (0x180081194): a - b in [-FLT_EPSILON, FLT_EPSILON]; NaN is not.
bool WithinEpsilon(float a, float b)
{
    float d = a - b;
    return d >= -1.1920929e-07f && d <= 1.1920929e-07f;
}

bool AllWithinEpsilon(const float (&rg)[3], float b)
{
    return WithinEpsilon(rg[0], b) && WithinEpsilon(rg[1], b) && WithinEpsilon(rg[2], b);
}
}

bool CMilManipulationTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MANIPULATIONTRANSFORM || type == TYPE_TRANSFORM;
}

// 10240's CManipulationTransform::ProcessSetComponents (0x18007F1CC): four vector3 properties through its SetProperty
// (0x18007F070): the translation, the second component, the scale, the center.
HRESULT CMilManipulationTransformDuce::ProcessSetComponents(CMilSlaveHandleTable *pTable,
                                                            const MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (memcmp(m_rgTranslation, pCmd->rgTranslation, sizeof(m_rgTranslation)) != 0 ||
        memcmp(m_rgComponent1, pCmd->rgComponent1, sizeof(m_rgComponent1)) != 0 ||
        memcmp(m_rgScale, pCmd->rgScale, sizeof(m_rgScale)) != 0 ||
        memcmp(m_rgCenter, pCmd->rgCenter, sizeof(m_rgCenter)) != 0)
    {
        memcpy(m_rgTranslation, pCmd->rgTranslation, sizeof(m_rgTranslation));
        memcpy(m_rgComponent1, pCmd->rgComponent1, sizeof(m_rgComponent1));
        memcpy(m_rgScale, pCmd->rgScale, sizeof(m_rgScale));
        memcpy(m_rgCenter, pCmd->rgCenter, sizeof(m_rgCenter));
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// The component a property id names (10240's CManipulationTransform::SetProperty 0x18007F070), or nullptr.
float *CMilManipulationTransformDuce::Component(UINT property)
{
    switch (property)
    {
    case MilAnimatedProperty::ManipulationTranslation:
        return m_rgTranslation;
    case MilAnimatedProperty::ManipulationComponent1:
        return m_rgComponent1;
    case MilAnimatedProperty::ManipulationScale:
        return m_rgScale;
    case MilAnimatedProperty::ManipulationCenter:
        return m_rgCenter;
    default:
        return nullptr;
    }
}

// 10240's CManipulationTransform::SetProperty (0x18007F070): a vector3 into a component; a change makes the matrix out of
// date.
HRESULT CMilManipulationTransformDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    float *pComponent = Component(property);
    if (valueType != MilExpressionType::Vector3 || !pComponent)
        return TraceHR(E_INVALIDARG, 41821);
    if (memcmp(pComponent, pValue, 3 * sizeof(float)) != 0)
    {
        memcpy(pComponent, pValue, 3 * sizeof(float));
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CManipulationTransform::GetSourcePropertyValue (0x180111960): a component, or the matrix (computed when out of
// date, CalculateMatrix 0x18007EEF8).
HRESULT CMilManipulationTransformDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue)
{
    if (property == MilAnimatedProperty::ManipulationMatrix)
    {
        const CMILMatrix *pMatrix = nullptr;
        HRESULT hr = GetMatrix(&pMatrix);
        if (FAILED(hr))
            return TraceHR(hr, 41822);
        return pValue->Set(MilExpressionType::Matrix4x4, pMatrix->m);
    }
    float *pComponent = Component(property);
    if (!pComponent)
        return TraceHR(E_INVALIDARG, 41823);
    return pValue->Set(MilExpressionType::Vector3, pComponent);
}

// 10240's CManipulationTransform::CalculateMatrix (0x18007EEF8): the scale about the center, then the translation, each
// left out when it is the identity within FLT_EPSILON.
HRESULT CMilManipulationTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    bool fTranslate = !AllWithinEpsilon(m_rgTranslation, 0.0f);
    bool fScale = !AllWithinEpsilon(m_rgScale, 1.0f);
    bool fCenter = !AllWithinEpsilon(m_rgCenter, 0.0f);
    pMatrix->SetToIdentity();
    D2DMatrix m;
    if (fScale)
    {
        if (fCenter)
            D2DMatrixTranslation(pMatrix, -m_rgCenter[0], -m_rgCenter[1], -m_rgCenter[2]);
        D2DMatrixScaling(&m, m_rgScale[0], m_rgScale[1], m_rgScale[2]);
        D2DMatrixMultiply(pMatrix, pMatrix, &m);
        if (fCenter)
        {
            D2DMatrixTranslation(&m, m_rgCenter[0], m_rgCenter[1], m_rgCenter[2]);
            D2DMatrixMultiply(pMatrix, pMatrix, &m);
        }
    }
    if (fTranslate)
    {
        D2DMatrixTranslation(&m, m_rgTranslation[0], m_rgTranslation[1], m_rgTranslation[2]);
        D2DMatrixMultiply(pMatrix, pMatrix, &m);
    }
    return S_OK;
}

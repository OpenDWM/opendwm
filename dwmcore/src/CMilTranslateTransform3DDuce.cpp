// docs/CMilTranslateTransform3DDuce.md (OpenDWM; 10240's CTranslateTransform3D)

#include "CMilTranslateTransform3DDuce.h"
#include "CMilExpressionValue.h"

bool CMilTranslateTransform3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TRANSLATETRANSFORM3D || type == TYPE_TRANSFORM3D;
}

// 10240's CTranslateTransform3D::ProcessUpdate (0x180006D20): {x, y, z}.
HRESULT CMilTranslateTransform3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_TRANSLATETRANSFORM3D *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_x = pCmd->x;
    m_y = pCmd->y;
    m_z = pCmd->z;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// The field a property id names (10240's CTranslateTransform3D::SetProperty 0x180006C70), or nullptr.
double *CMilTranslateTransform3DDuce::Field(UINT property)
{
    switch (property)
    {
    case MilAnimatedProperty::Translate3DX:
        return &m_x;
    case MilAnimatedProperty::Translate3DY:
        return &m_y;
    case MilAnimatedProperty::Translate3DZ:
        return &m_z;
    default:
        return nullptr;
    }
}

// 10240's CTranslateTransform3D::SetProperty (0x180006C70).
HRESULT CMilTranslateTransform3DDuce::SetProperty(UINT property, float value)
{
    double *pField = Field(property);
    if (!pField)
        return TraceHR(E_INVALIDARG, 40971);
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CTranslateTransform3D::GetSourcePropertyValue (0x18011EB10): the offsets, as floats.
HRESULT CMilTranslateTransform3DDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue)
{
    double *pField = Field(property);
    if (!pField)
        return TraceHR(E_INVALIDARG, 40972);
    pValue->SetScalar(static_cast<float>(*pField));
    return S_OK;
}

// 10240's CTranslateTransform3D::GetRealization (0x180080FD0): the identity with the offsets, as floats, in the last row.
HRESULT CMilTranslateTransform3DDuce::GetRealization(CMILMatrix *pMatrix)
{
    pMatrix->SetToIdentity();
    pMatrix->m[12] = static_cast<float>(m_x);
    pMatrix->m[13] = static_cast<float>(m_y);
    pMatrix->m[14] = static_cast<float>(m_z);
    return S_OK;
}

HRESULT CMilTranslateTransform3DDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m;
    GetRealization(&m);
    pMatrix->Multiply(m);
    return S_OK;
}

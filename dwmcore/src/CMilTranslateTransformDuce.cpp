// docs/CMilTranslateTransformDuce.md

#include "CMilTranslateTransformDuce.h"
#include "CMilSlaveHandleTable.h"
#include "MilMath.h"

// 0x7FF4E10FBE8 CMilTranslateTransformDuce::~CMilTranslateTransformDuce
CMilTranslateTransformDuce::~CMilTranslateTransformDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E10FA4C CMilTranslateTransformDuce::IsOfType
bool CMilTranslateTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TRANSLATETRANSFORM || type == TYPE_TRANSFORM;
}

// 0x7FF4E10FA18 CMilTranslateTransformDuce::UnRegisterNotifiers
void CMilTranslateTransformDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pXAnimations);
    UnRegisterNotifier(m_pYAnimations);
}

// 0x7FF4E10FAC4 CMilTranslateTransformDuce::ProcessUpdate
HRESULT CMilTranslateTransformDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSLATETRANSFORM *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_TRANSLATETRANSFORM cmd = *pCmd;

    UnRegisterNotifiers();

    m_x = cmd.x;
    if (cmd.hXAnimations)
    {
        m_pXAnimations = static_cast<CMilSlaveDouble *>(pTable->GetResource(cmd.hXAnimations, TYPE_DOUBLERESOURCE));
        if (!m_pXAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1580);
    }
    else
    {
        m_pXAnimations = nullptr;
    }

    m_y = cmd.y;
    if (cmd.hYAnimations)
    {
        m_pYAnimations = static_cast<CMilSlaveDouble *>(pTable->GetResource(cmd.hYAnimations, TYPE_DOUBLERESOURCE));
        if (!m_pYAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1600);
    }
    else
    {
        m_pYAnimations = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 1610);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// OpenDWM: 10240's CTranslateTransform::SetProperty (0x18007FB20).
HRESULT CMilTranslateTransformDuce::SetProperty(UINT property, float value)
{
    double *pField;
    if (property == MilAnimatedProperty::TranslateX)
        pField = &m_x;
    else if (property == MilAnimatedProperty::TranslateY)
        pField = &m_y;
    else
        return TraceHR(E_INVALIDARG, 40951);
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 0x7FF4E10FB5C CMilTranslateTransformDuce::RegisterNotifiers
HRESULT CMilTranslateTransformDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pXAnimations), 1634);
    IFC(RegisterNotifier(m_pYAnimations), 1635);
Cleanup:
    return hr;
}

// 0x7FF4E10FC40 CMilTranslateTransformDuce::SynchronizeAnimatedFields
HRESULT CMilTranslateTransformDuce::SynchronizeAnimatedFields()
{
    if (m_pXAnimations)
        m_x = m_pXAnimations->m_value;
    if (m_pYAnimations)
        m_y = m_pYAnimations->m_value;
    return S_OK;
}

// 0x7FF4E10FC80 CMilTranslateTransformDuce::GetMatrixCore
HRESULT CMilTranslateTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    HRESULT hr = SynchronizeAnimatedFields();
    if (FAILED(hr))
        DoStackCapture(hr, 43);
    else
        D2DMatrixTranslation(pMatrix, static_cast<float>(m_x), static_cast<float>(m_y), 0.0f);
    return hr;
}

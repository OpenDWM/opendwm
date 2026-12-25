// docs/CMilScaleTransformDuce.md

#include "CMilScaleTransformDuce.h"
#include "CMilSlaveHandleTable.h"
#include "MilMath.h"

// 0x7FF4E151B4C CMilScaleTransformDuce::~CMilScaleTransformDuce
CMilScaleTransformDuce::~CMilScaleTransformDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14ADDC CMilScaleTransformDuce::IsOfType
bool CMilScaleTransformDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SCALETRANSFORM || type == TYPE_TRANSFORM;
}

// 0x7FF4E14EB84 CMilScaleTransformDuce::UnRegisterNotifiers
void CMilScaleTransformDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pScaleXAnimations);
    UnRegisterNotifier(m_pScaleYAnimations);
    UnRegisterNotifier(m_pCenterXAnimations);
    UnRegisterNotifier(m_pCenterYAnimations);
}

// One animated field of the command: the value, and the double resource of its handle (0: none).
static HRESULT SetAnimatedField(CMilSlaveHandleTable *pTable, double value, HMIL_RESOURCE hAnimations, double *pValue,
                                CMilSlaveDouble **ppAnimations, UINT line)
{
    *pValue = value;
    if (!hAnimations)
    {
        *ppAnimations = nullptr;
        return S_OK;
    }
    *ppAnimations = static_cast<CMilSlaveDouble *>(pTable->GetResource(hAnimations, TYPE_DOUBLERESOURCE));
    if (!*ppAnimations)
    {
        DoStackCapture(UCEERR_MALFORMEDPACKET, line);
        return UCEERR_MALFORMEDPACKET;
    }
    return S_OK;
}

// 0x7FF4E14E97C CMilScaleTransformDuce::ProcessUpdate
HRESULT CMilScaleTransformDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCALETRANSFORM *pCmd)
{
    HRESULT hr;
    MILCMD_SCALETRANSFORM cmd = *pCmd;

    UnRegisterNotifiers();

    hr = SetAnimatedField(pTable, cmd.scaleX, cmd.hScaleXAnimations, &m_scaleX, &m_pScaleXAnimations, 1696);
    if (SUCCEEDED(hr))
        hr = SetAnimatedField(pTable, cmd.scaleY, cmd.hScaleYAnimations, &m_scaleY, &m_pScaleYAnimations, 1716);
    if (SUCCEEDED(hr))
        hr = SetAnimatedField(pTable, cmd.centerX, cmd.hCenterXAnimations, &m_centerX, &m_pCenterXAnimations, 1736);
    if (SUCCEEDED(hr))
        hr = SetAnimatedField(pTable, cmd.centerY, cmd.hCenterYAnimations, &m_centerY, &m_pCenterYAnimations, 1756);
    if (SUCCEEDED(hr))
    {
        hr = RegisterNotifiers(pTable);
        if (FAILED(hr))
            DoStackCapture(hr, 1766);
    }

    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14EAF8 CMilScaleTransformDuce::RegisterNotifiers
HRESULT CMilScaleTransformDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pScaleXAnimations), 1790);
    IFC(RegisterNotifier(m_pScaleYAnimations), 1791);
    IFC(RegisterNotifier(m_pCenterXAnimations), 1792);
    IFC(RegisterNotifier(m_pCenterYAnimations), 1793);
Cleanup:
    return hr;
}

// 0x7FF4E14EBE8 CMilScaleTransformDuce::SynchronizeAnimatedFields
HRESULT CMilScaleTransformDuce::SynchronizeAnimatedFields()
{
    if (m_pScaleXAnimations)
        m_scaleX = m_pScaleXAnimations->m_value;
    if (m_pScaleYAnimations)
        m_scaleY = m_pScaleYAnimations->m_value;
    if (m_pCenterXAnimations)
        m_centerX = m_pCenterXAnimations->m_value;
    if (m_pCenterYAnimations)
        m_centerY = m_pCenterYAnimations->m_value;
    return S_OK;
}

// OpenDWM: 10240's CScaleTransform::SetProperty (0x18007F500).
HRESULT CMilScaleTransformDuce::SetProperty(UINT property, float value)
{
    double *pField;
    switch (property)
    {
    case MilAnimatedProperty::ScaleX:
        pField = &m_scaleX;
        break;
    case MilAnimatedProperty::ScaleY:
        pField = &m_scaleY;
        break;
    case MilAnimatedProperty::ScaleCenterX:
        pField = &m_centerX;
        break;
    case MilAnimatedProperty::ScaleCenterY:
        pField = &m_centerY;
        break;
    default:
        return TraceHR(E_INVALIDARG, 40961);
    }
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 0x7FF4E151B78 CMilScaleTransformDuce::GetMatrixCore
// Translate(-centre) * Scale * Translate(centre), in floats.
HRESULT CMilScaleTransformDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    HRESULT hr = SynchronizeAnimatedFields();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 40);
        return hr;
    }

    D2DMatrix m;
    D2DMatrixTranslation(pMatrix, static_cast<float>(-m_centerX), static_cast<float>(-m_centerY), 0.0f);
    D2DMatrixScaling(&m, static_cast<float>(m_scaleX), static_cast<float>(m_scaleY), 1.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    D2DMatrixTranslation(&m, static_cast<float>(m_centerX), static_cast<float>(m_centerY), 0.0f);
    D2DMatrixMultiply(pMatrix, pMatrix, &m);
    return hr;
}

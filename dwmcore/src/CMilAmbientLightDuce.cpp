// docs/CMilAmbientLightDuce.md

#include "CMilAmbientLightDuce.h"
#include "CModelWalker.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E119530 CMilAmbientLightDuce::~CMilAmbientLightDuce
CMilAmbientLightDuce::~CMilAmbientLightDuce()
{
    CMilAmbientLightDuce::UnRegisterNotifiers();
}

// 0x7FF4E0E5690 CMilAmbientLightDuce::IsOfType
bool CMilAmbientLightDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_AMBIENTLIGHT || type == TYPE_LIGHT || type == TYPE_MODEL3D;
}

// 0x7FF4E0FA198 CMilAmbientLightDuce::UnRegisterNotifiers
void CMilAmbientLightDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pColorAnimations);
}

// 0x7FF4E0FB600 CMilAmbientLightDuce::ProcessUpdate
HRESULT CMilAmbientLightDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_AMBIENTLIGHT *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_AMBIENTLIGHT cmd = *pCmd;

    UnRegisterNotifiers();
    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransform3DDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM3D));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 526);
    }
    else
    {
        m_pTransform = nullptr;
    }

    m_color = cmd.color;
    if (cmd.hColorAnimations)
    {
        m_pColorAnimations =
            static_cast<CMilSlaveColor *>(pTable->GetResource(cmd.hColorAnimations, TYPE_COLORRESOURCE));
        if (!m_pColorAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 546);
    }
    else
    {
        m_pColorAnimations = nullptr;
    }
    IFC(RegisterNotifiers(pTable), 556);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0FB68C CMilAmbientLightDuce::RegisterNotifiers
HRESULT CMilAmbientLightDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 580);
    IFC(RegisterNotifier(m_pColorAnimations), 581);
Cleanup:
    return hr;
}

// 0x7FF4E0E7620 CMilAmbientLightDuce::SynchronizeAnimatedFields
HRESULT CMilAmbientLightDuce::SynchronizeAnimatedFields()
{
    if (m_pColorAnimations)
        m_color = m_pColorAnimations->m_value;
    return S_OK;
}

// 0x7FF4E0E8FE4 CMilAmbientLightDuce::GetRealization
HRESULT CMilAmbientLightDuce::GetRealization(CMILLightAmbient **ppLight)
{
    *ppLight = nullptr;
    HRESULT hr = SynchronizeAnimatedFields();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 62);
    }
    else
    {
        m_light.Set(&m_color);
        *ppLight = &m_light;
    }
    return hr;
}

// 0x7FF4E0E8F5C CMilAmbientLightDuce::PreRender
HRESULT CMilAmbientLightDuce::PreRender(CPrerenderWalker *pWalker, CMILMatrix *pTransform)
{
    UNREFERENCED_PARAMETER(pTransform);
    CMILLightAmbient *pLight = nullptr;
    HRESULT hr = GetRealization(&pLight);
    if (FAILED(hr))
        DoStackCapture(hr, 39);
    else
        pWalker->m_pLightData->AddAmbientLight(pLight);
    return hr;
}

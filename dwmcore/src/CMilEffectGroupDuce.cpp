// docs/CMilEffectGroupDuce.md (OpenDWM; 10240's CEffectGroup)

#include "CMilEffectGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilTransform3DDuce.h"
#include "Instrumentation.h"

CMilEffectGroupDuce::~CMilEffectGroupDuce()
{
    UnRegisterNotifiers();
}

bool CMilEffectGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_EFFECTGROUP;
}

void CMilEffectGroupDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    m_pTransform = nullptr;
}

// 10240's CEffectGroup::ProcessUpdate (0x180023FB0): {opacity, flags, 3D transform}. Its failure line is OpenDWM's.
HRESULT CMilEffectGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTGROUP *pCmd)
{
    HRESULT hr = S_OK;
    m_opacity = pCmd->opacity;
    m_flags = pCmd->flags;
    CMilSlaveResource *pTransform = pCmd->hTransform3D ? CMilTransform3DDuce::Find(pTable, pCmd->hTransform3D) : nullptr;
    if (pTransform != m_pTransform)
    {
        IFC(RegisterNotifier(pTransform), 40601);
        UnRegisterNotifier(m_pTransform);
        m_pTransform = pTransform;
    }
Cleanup:
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

HRESULT CMilEffectGroupDuce::ProcessSetTransform3D(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_EFFECTGROUP_SETTRANSFORM3D *pCmd)
{
    HRESULT hr = S_OK;
    CMilSlaveResource *pTransform = nullptr;
    if (pCmd->hTransform3D)
    {
        pTransform = CMilTransform3DDuce::Find(pTable, pCmd->hTransform3D);
        if (!pTransform)
            return TraceHR(UCEERR_MALFORMEDPACKET, 40603);
    }
    if (pTransform != m_pTransform)
    {
        IFC(RegisterNotifier(pTransform), 40604);
        UnRegisterNotifier(m_pTransform);
        m_pTransform = pTransform;
        NotifyOnChanged(NotificationEventArgs::None);
    }
Cleanup:
    return hr;
}

HRESULT CMilEffectGroupDuce::ProcessSetFlags(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTGROUP_SETFLAGS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_flags != pCmd->flags)
    {
        m_flags = pCmd->flags;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CEffectGroup::SetProperty (0x180023EF0).
HRESULT CMilEffectGroupDuce::SetProperty(UINT property, float value)
{
    if (property != MilAnimatedProperty::EffectGroupOpacity)
        return TraceHR(E_INVALIDARG, 40602);
    if (m_opacity != value)
    {
        m_opacity = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CVisual::GetEffectAlpha (0x1800DD3A8).
float CMilEffectGroupDuce::GetOpacity() const
{
    float opacity = static_cast<float>(m_opacity);
    if (opacity <= 1.0f)
        return opacity >= 0.0f ? opacity : 0.0f;
    return 1.0f;
}

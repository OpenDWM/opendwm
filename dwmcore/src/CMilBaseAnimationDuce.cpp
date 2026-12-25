// docs/CMilBaseAnimationDuce.md (OpenDWM; 10240's CBaseAnimation)

#include "CMilBaseAnimationDuce.h"

#include "CComposition.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "MilProperties.h"

// 10240's CBaseAnimation::~CBaseAnimation (0x180082F80); each derived destructor releases the bindings there (CScalar
// 0x180108058, CAnimation 0x180023464).
CMilBaseAnimationDuce::~CMilBaseAnimationDuce()
{
    ReleaseBindings();
    UnregisterAnimateResource();
}

// 10240's CBaseAnimation::IsOfType (0x180082F70).
bool CMilBaseAnimationDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_BASEANIMATION;
}

// 10240's CBaseAnimation::ProcessAddBinding (0x180082FBC): a resource of any type. Its property is checked only when the
// value is set.
HRESULT CMilBaseAnimationDuce::ProcessAddBinding(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_ADDBINDING *pCmd)
{
    MIL_RESOURCE_TYPE type = pTable->GetObjectType(pCmd->hTarget);
    CMilSlaveResource *pTarget = type != TYPE_NULL ? pTable->GetResource(pCmd->hTarget, type) : nullptr;
    if (!pTarget)
        return TraceHR(UCEERR_MALFORMEDPACKET, 40901);
    Binding binding = {pTarget, pCmd->property, type};
    HRESULT hr = m_bindings.Add(binding);
    if (FAILED(hr))
        return TraceHR(hr, 40902);
    pTarget->AddRef();
    OnAddBinding();
    return S_OK;
}

// 10240's CBaseAnimation::ProcessRemoveBinding (0x1800830CC): one that has not ended sets the property once more first.
HRESULT CMilBaseAnimationDuce::ProcessRemoveBinding(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_ANIMATION_REMOVEBINDING *pCmd)
{
    MIL_RESOURCE_TYPE type = pTable->GetObjectType(pCmd->hTarget);
    CMilSlaveResource *pTarget = type != TYPE_NULL ? pTable->GetResource(pCmd->hTarget, type) : nullptr;
    if (!pTarget)
        return TraceHR(UCEERR_MALFORMEDPACKET, 40911);
    UINT i = 0;
    while (i < m_bindings.GetCount() && !(m_bindings[i].pTarget == pTarget && m_bindings[i].property == pCmd->property))
        ++i;
    if (i == m_bindings.GetCount())
        return S_OK;
    if (!HasEnded())
        UpdateAnimateValues();
    // An animation may have ended there, which released every binding.
    if (i < m_bindings.GetCount())
    {
        m_bindings.RemoveAt(i);
        pTarget->Release();
    }
    return S_OK;
}

// 10240's UpdateAnimateValues loops of CAnimation (0x1800228A0) and CScalar (0x1801081A0): SetProperty (CResource's
// vtable +80) of every binding; one that fails does not stop the others.
void CMilBaseAnimationDuce::SetBoundProperties(UINT valueType, const float *pValue)
{
    for (UINT i = 0; i < m_bindings.GetCount(); ++i)
    {
        const Binding &binding = m_bindings[i];
        MilProperties::Set(binding.pTarget, binding.type, binding.property, valueType, pValue);
    }
}

void CMilBaseAnimationDuce::ReleaseBindings()
{
    for (UINT i = 0; i < m_bindings.GetCount(); ++i)
        m_bindings[i].pTarget->Release();
    m_bindings.Reset();
}

// 10240's CBaseAnimation::RegisterAnimateResource (0x18008322C).
void CMilBaseAnimationDuce::RegisterAnimateResource()
{
    if (m_fRegistered)
        return;
    HRESULT hr = m_pComposition->RegisterAnimation(this);
    if (FAILED(hr))
        DoStackCapture(hr, 40931);
    else
        m_fRegistered = true;
}

// 10240's CBaseAnimation::UnregisterAnimateResource (0x1800831E8).
void CMilBaseAnimationDuce::UnregisterAnimateResource()
{
    if (!m_fRegistered)
        return;
    m_pComposition->UnregisterAnimation(this);
    m_fRegistered = false;
}

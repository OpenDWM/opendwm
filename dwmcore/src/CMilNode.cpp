// docs/CMilNode.md (OpenDWM)

#include "CMilNode.h"
#include "CMilExpressionValue.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "Lighting.h"
#include "WPF.h"

#include <string.h>

void CMilNode::Init(const MilNodeSchema &schema, CMilSlaveResource *pOwner)
{
    memset(this, 0, sizeof(*this));
    m_pSchema = &schema;
    m_pOwner = pOwner;
    memcpy(m_rgFloats, schema.rgFloats, sizeof(m_rgFloats));
    memcpy(m_rgUInts, schema.rgUInts, sizeof(m_rgUInts));
}

void CMilNode::UnRegisterNotifiers()
{
    for (CMilSlaveResource *&pReference : m_rgpReferences)
    {
        m_pOwner->UnRegisterNotifierInternal(pReference);
        pReference = nullptr;
    }
    for (UINT i = 0; i < MilNodeSchema::c_cMaxArrays; ++i)
        ClearArray(i);
}

void CMilNode::ClearArray(UINT slot)
{
    Array &array = m_rgArrays[slot];
    if (m_pSchema->rgArrayTypes[slot] != TYPE_NULL)
    {
        if (m_pSchema->baseType == TYPE_COMPOSITIONLIGHT)
        {
            for (UINT i = 0; i < array.c; ++i)
                array.ppResources[i]->NotifyOnChanged(NotificationEventArgs::None);
        }
        for (UINT i = 0; i < array.c; ++i)
            m_pOwner->UnRegisterNotifierInternal(array.ppResources[i]);
    }
    if (array.pb)
        WPF::g_pProcessHeap->Free(array.pb);
    array.pb = nullptr;
    array.c = 0;
}

void CMilNode::Changed()
{
    if (m_pSchema->baseType == TYPE_COMPOSITIONLIGHT)
        Lighting::NotifyVisuals(m_pOwner);
    else
        m_pOwner->NotifyOnChanged(NotificationEventArgs::None);
}

const MilNodeProperty *CMilNode::FindProperty(UINT id) const
{
    for (const MilNodeProperty &property : m_pSchema->rgProperties)
    {
        if (property.valueType == MilExpressionType::None)
            break;
        if (property.id == id)
            return &property;
    }
    return nullptr;
}

HRESULT CMilNode::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    const MilNodeProperty *pProperty = FindProperty(property);
    if (!pProperty || pProperty->valueType != valueType)
        return TraceHR(E_INVALIDARG, 44630);
    const UINT cb = (valueType & 0xF) * sizeof(float);
    if (memcmp(&m_rgFloats[pProperty->iFloat], pValue, cb) != 0)
    {
        memcpy(&m_rgFloats[pProperty->iFloat], pValue, cb);
        Changed();
    }
    return S_OK;
}

HRESULT CMilNode::GetProperty(UINT property, CMilExpressionValue *pValue) const
{
    const MilNodeProperty *pProperty = FindProperty(property);
    if (!pProperty)
        return TraceHR(E_INVALIDARG, 44631);
    return pValue->Set(pProperty->valueType, &m_rgFloats[pProperty->iFloat]);
}

HRESULT CMilNode::ProcessSetUInt(const MILCMD_RESOURCE_SETUINT *pCmd)
{
    if (pCmd->slot >= MilNodeSchema::c_cMaxUInts)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44632);
    if (m_rgUInts[pCmd->slot] != pCmd->value)
    {
        m_rgUInts[pCmd->slot] = pCmd->value;
        Changed();
    }
    return S_OK;
}

HRESULT CMilNode::ProcessSetReference(CMilSlaveHandleTable *pTable, const MILCMD_RESOURCE_SETREFERENCE *pCmd)
{
    if (pCmd->slot >= MilNodeSchema::c_cMaxReferences || m_pSchema->rgReferenceTypes[pCmd->slot] == TYPE_NULL)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44633);
    CMilSlaveResource *pReference =
        pCmd->hReference ? pTable->GetResource(pCmd->hReference, m_pSchema->rgReferenceTypes[pCmd->slot]) : nullptr;
    CMilSlaveResource *&pCurrent = m_rgpReferences[pCmd->slot];
    if (pReference != pCurrent)
    {
        if (pReference)
        {
            HRESULT hr = m_pOwner->RegisterNotifier(pReference);
            if (FAILED(hr))
                return TraceHR(hr, 44634);
        }
        m_pOwner->UnRegisterNotifierInternal(pCurrent);
        pCurrent = pReference;
        if (pReference && m_pSchema->type == TYPE_SHADOWRECEIVER && pReference->IsOfType(TYPE_VISUAL) &&
            pReference->GetMilNode())
            pReference->GetMilNode()->m_rgUInts[MilNodeSlots::Visual::Receives] = 1;
        Changed();
    }
    return S_OK;
}

HRESULT CMilNode::ProcessSetArray(CMilSlaveHandleTable *pTable, const MILCMD_RESOURCE_SETARRAY *pCmd,
                                  const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    BYTE *pbAll = nullptr;
    if (pCmd->slot >= MilNodeSchema::c_cMaxArrays || pCmd->cbArray > cbData)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44635);

    Array &array = m_rgArrays[pCmd->slot];
    const MIL_RESOURCE_TYPE type = m_pSchema->rgArrayTypes[pCmd->slot];
    const bool fResources = type != TYPE_NULL;
    const UINT cbElement = fResources ? sizeof(CMilSlaveResource *) : 1;
    const UINT cAdd = fResources ? pCmd->cbArray / sizeof(UINT) : pCmd->cbArray;
    if (!pCmd->fAppend)
        ClearArray(pCmd->slot);
    if (!cAdd)
    {
        Changed();
        return S_OK;
    }

    IFC(WPF::HrMalloc(0, cbElement, static_cast<SIZE_T>(array.c) + cAdd, &pbAll), 44636);
    if (array.c)
        memcpy(pbAll, array.pb, static_cast<SIZE_T>(array.c) * cbElement);
    if (array.pb)
        WPF::g_pProcessHeap->Free(array.pb);
    array.pb = pbAll;
    if (fResources)
    {
        for (UINT i = 0; i < cAdd; ++i)
        {
            CMilSlaveResource *pResource =
                pTable->GetResource(static_cast<const UNALIGNED UINT *>(pvData)[i], type);
            if (!pResource)
                continue;
            IFC(m_pOwner->RegisterNotifier(pResource), 44637);
            array.ppResources[array.c++] = pResource;
            CMilNode *pNode = m_pSchema->baseType == TYPE_COMPOSITIONLIGHT ? pResource->GetMilNode() : nullptr;
            if (pNode)
                pNode->m_rgUInts[MilNodeSlots::Visual::Lit] = 1;
        }
    }
    else
    {
        memcpy(pbAll + array.c, pvData, cAdd);
        array.c += cAdd;
    }
Cleanup:
    Changed();
    return hr;
}

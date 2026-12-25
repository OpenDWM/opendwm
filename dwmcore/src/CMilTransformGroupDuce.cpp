// docs/CMilTransformGroupDuce.md

#include "CMilTransformGroupDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E151A2C CMilTransformGroupDuce::~CMilTransformGroupDuce
CMilTransformGroupDuce::~CMilTransformGroupDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14AE48 CMilTransformGroupDuce::IsOfType
bool CMilTransformGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TRANSFORMGROUP || type == TYPE_TRANSFORM;
}

// 0x7FF4E14E970 CMilTransformGroupDuce::GetResource
CMilSlaveResource *CMilTransformGroupDuce::GetResource()
{
    return static_cast<CMilTransformDuce *>(this);
}

// 0x7FF4E14E920 CMilTransformGroupDuce::UnRegisterNotifiers
void CMilTransformGroupDuce::UnRegisterNotifiers()
{
    if (m_rgpChildren)
    {
        UnRegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren);
        WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = nullptr;
    }
    m_cChildren = 0;
}

// 0x7FF4E14E808 CMilTransformGroupDuce::ProcessUpdate
HRESULT CMilTransformGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORMGROUP *pCmd,
                                              const void *pvData, UINT cbData)
{
    HRESULT hr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    UINT cbChildren = pCmd->cbChildren;
    CMilSlaveResource **ppChildren;

    UnRegisterNotifiers();

    hr = UnmarshalResourceArray(pbData, cbData, cbChildren, TYPE_TRANSFORM, 0, m_cChildren, ppChildren, pTable, false);
    m_rgpChildren = reinterpret_cast<CMilTransformDuce **>(ppChildren);
    IFC(hr, 1499);
    IFC(RegisterNotifiers(pTable), 1502);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 19041's TRANSFORMGROUP_APPENDCHILDREN (0x29D): appends child transforms to the existing list.
HRESULT CMilTransformGroupDuce::ProcessAppend(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORMGROUP_APPEND *pCmd,
                                              const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    CMilSlaveResource **ppAdded = nullptr;
    UINT cAdded = 0;
    CMilTransformDuce **rgpAll = nullptr;

    hr = UnmarshalResourceArray(pbData, cbData, pCmd->cbChildren, TYPE_TRANSFORM, 0, cAdded, ppAdded, pTable, false);
    IFC(hr, 40511);
    if (cAdded)
    {
        IFC(RegisterNNotifiersInternal(ppAdded, cAdded), 40512);
        hr = WPF::HrMalloc(0, sizeof(CMilTransformDuce *), static_cast<SIZE_T>(m_cChildren) + cAdded, &rgpAll);
        if (FAILED(hr))
        {
            UnRegisterNNotifiersInternal(ppAdded, cAdded);
            IFC(hr, 40513);
        }
        if (m_cChildren)
            memcpy(rgpAll, m_rgpChildren, m_cChildren * sizeof(CMilTransformDuce *));
        memcpy(rgpAll + m_cChildren, ppAdded, cAdded * sizeof(CMilTransformDuce *));
        if (m_rgpChildren)
            WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = rgpAll;
        m_cChildren += cAdded;
    }

Cleanup:
    if (ppAdded)
        WPF::g_pProcessHeap->Free(ppAdded);
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14E8E8 CMilTransformGroupDuce::RegisterNotifiers
HRESULT CMilTransformGroupDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return TraceHR(RegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren),
                   1526);
}

// 0x7FF4E151A80 CMilTransformGroupDuce::GetMatrixCore
// The product of the children's matrices, in order. A group in a cycle is entered once: the inner entry is identity.
HRESULT CMilTransformGroupDuce::GetMatrixCore(CMILMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    pMatrix->SetToIdentity();

    if (EnterResource())
    {
        for (UINT i = 0; i < m_cChildren; i++)
        {
            const CMILMatrix *pChild;
            if (!m_rgpChildren[i])
                IFCFAIL(E_INVALIDARG, 61);
            IFC(GetMatrixCurrentValue(m_rgpChildren[i], &pChild), 55);
            pMatrix->Multiply(*pChild);
        }
    }

Cleanup:
    LeaveResource();
    return hr;
}

// docs/CMilTransform3DGroupDuce.md (OpenDWM; 10240's CTransform3DGroup)

#include "CMilTransform3DGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "WPF.h"

CMilTransform3DGroupDuce::~CMilTransform3DGroupDuce()
{
    UnRegisterNotifiers();
}

bool CMilTransform3DGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_TRANSFORM3DGROUP || type == TYPE_TRANSFORM3D;
}

void CMilTransform3DGroupDuce::UnRegisterNotifiers()
{
    if (m_rgpChildren)
    {
        UnRegisterNNotifiersInternal(m_rgpChildren, m_cChildren);
        WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = nullptr;
    }
    m_cChildren = 0;
}

// 10240's CTransform3DGroup::ProcessUpdate (0x180081358): the children, 3D or 2D transforms, replace the old ones. Its
// failure lines are OpenDWM's.
HRESULT CMilTransform3DGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORM3DGROUP *pCmd,
                                                const void *pvData, UINT cbData)
{
    HRESULT hr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    CMilSlaveResource **ppChildren;

    UnRegisterNotifiers();
    hr = UnmarshalResourceArray(pbData, cbData, pCmd->cbChildren, TYPE_TRANSFORM3D, 0, m_cChildren, ppChildren, pTable,
                                false, TYPE_TRANSFORM);
    m_rgpChildren = ppChildren;
    IFC(hr, 40501);
    IFC(RegisterNNotifiersInternal(ppChildren, m_cChildren), 40502);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 19041's TRANSFORM3DGROUP_APPENDCHILDREN (0x29B): appends 3D or 2D child transforms to the existing list.
HRESULT CMilTransform3DGroupDuce::ProcessAppend(CMilSlaveHandleTable *pTable,
                                                const MILCMD_TRANSFORM3DGROUP_APPEND *pCmd,
                                                const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    CMilSlaveResource **ppAdded = nullptr;
    UINT cAdded = 0;
    CMilSlaveResource **rgpAll = nullptr;

    hr = UnmarshalResourceArray(pbData, cbData, pCmd->cbChildren, TYPE_TRANSFORM3D, 0, cAdded, ppAdded, pTable,
                                false, TYPE_TRANSFORM);
    IFC(hr, 40521);
    if (cAdded)
    {
        IFC(RegisterNNotifiersInternal(ppAdded, cAdded), 40522);
        hr = WPF::HrMalloc(0, sizeof(CMilSlaveResource *), static_cast<SIZE_T>(m_cChildren) + cAdded, &rgpAll);
        if (FAILED(hr))
        {
            UnRegisterNNotifiersInternal(ppAdded, cAdded);
            IFC(hr, 40523);
        }
        if (m_cChildren)
            memcpy(rgpAll, m_rgpChildren, m_cChildren * sizeof(CMilSlaveResource *));
        memcpy(rgpAll + m_cChildren, ppAdded, cAdded * sizeof(CMilSlaveResource *));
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

// 10240's CTransform3DGroup::GetRealization (0x1800088A0): the product of the children's, in order. A group in a cycle
// is entered once: the inner entry is the identity.
HRESULT CMilTransform3DGroupDuce::GetRealization(CMILMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    pMatrix->SetToIdentity();
    if (EnterResource())
    {
        for (UINT i = 0; i < m_cChildren && SUCCEEDED(hr); i++)
        {
            CMILMatrix child;
            hr = CMilTransform3DDuce::GetMatrixOf(m_rgpChildren[i], &child);
            if (SUCCEEDED(hr))
                pMatrix->Multiply(child);
        }
    }
    LeaveResource();
    return hr;
}

HRESULT CMilTransform3DGroupDuce::Append(CMILMatrix *pMatrix)
{
    CMILMatrix m;
    HRESULT hr = GetRealization(&m);
    if (SUCCEEDED(hr))
        pMatrix->Multiply(m);
    return hr;
}

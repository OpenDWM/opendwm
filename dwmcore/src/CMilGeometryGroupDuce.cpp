// docs/CMilGeometryGroupDuce.md (OpenDWM; 10240's CGeometryGroup)

#include "CMilGeometryGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CShape.h"
#include "WPF.h"

#include <string.h>

CMilGeometryGroupDuce::~CMilGeometryGroupDuce()
{
    UnRegisterNotifiers();
    if (m_pOwnedShape)
        delete m_pOwnedShape;
}

// 10240's CGeometryGroup::IsOfType (0x1800F9F90): 62 and its clip base, 61.
bool CMilGeometryGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GEOMETRYGROUP || type == TYPE_GEOMETRY;
}

CMilSlaveResource *CMilGeometryGroupDuce::GetResource()
{
    return static_cast<CMilGeometryDuce *>(this);
}

// 10240's CGeometryGroup::UnRegisterNotifiers (0x180119360).
void CMilGeometryGroupDuce::UnRegisterNotifiers()
{
    UnRegisterChildren();
    m_transform.UnRegister(this);
}

void CMilGeometryGroupDuce::UnRegisterChildren()
{
    if (m_rgpChildren)
    {
        UnRegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren);
        WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = nullptr;
    }
    m_cChildren = 0;
}

// 10240's CGeometryGroup::ProcessUpdate (0x1801184D0) and ProcessAppend (0x180117BD8): the clips replace the group's,
// or follow them when fAppend. Its failure lines are OpenDWM's.
HRESULT CMilGeometryGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRYGROUP *pCmd,
                                             const void *pvData, UINT cbData)
{
    HRESULT hr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    CMilSlaveResource **ppChildren = nullptr;
    UINT cChildren = 0;

    if (!pCmd->fAppend)
        UnRegisterChildren();
    hr = UnmarshalResourceArray(pbData, cbData, pCmd->cbChildren, TYPE_GEOMETRY, 0, cChildren, ppChildren, pTable,
                                false);
    IFC(hr, 41821);
    IFC(RegisterNNotifiersInternal(ppChildren, cChildren), 41822);
    hr = Append(reinterpret_cast<CMilGeometryDuce **>(ppChildren), cChildren);
    if (FAILED(hr))
    {
        UnRegisterNNotifiersInternal(ppChildren, cChildren);
        IFC(hr, 41823);
    }

Cleanup:
    if (ppChildren)
        WPF::g_pProcessHeap->Free(ppChildren);
    if (FAILED(hr) && !pCmd->fAppend)
        UnRegisterChildren();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// The registered clips after the group's.
HRESULT CMilGeometryGroupDuce::Append(CMilGeometryDuce **rgpChildren, UINT cChildren)
{
    HRESULT hr = S_OK;
    CMilGeometryDuce **rgpAll = nullptr;
    if (!cChildren)
        return S_OK;
    IFC(WPF::HrMalloc(0, sizeof(CMilGeometryDuce *), static_cast<SIZE_T>(m_cChildren) + cChildren, &rgpAll), 41824);
    if (m_cChildren)
        memcpy(rgpAll, m_rgpChildren, m_cChildren * sizeof(CMilGeometryDuce *));
    memcpy(rgpAll + m_cChildren, rgpChildren, cChildren * sizeof(CMilGeometryDuce *));
    if (m_rgpChildren)
        WPF::g_pProcessHeap->Free(m_rgpChildren);
    m_rgpChildren = rgpAll;
    m_cChildren += cChildren;
Cleanup:
    return hr;
}

// 10240's CGeometry::ProcessSetTransform (0x180107A8C).
HRESULT CMilGeometryGroupDuce::ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORM *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_transform.Set(this, *pCmd);
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 19041's CGeometry::ProcessSetTransform (0x1800D52F0).
HRESULT CMilGeometryGroupDuce::ProcessSetTransformResource(CMilSlaveHandleTable *pTable,
                                                           const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd)
{
    HRESULT hr = m_transform.SetResource(pTable, this, *pCmd);
    if (SUCCEEDED(hr))
        NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 10240's CGeometryGroup::GetShapeDataCoreNoRef (0x18011FD50), then CGeometry::GetShapeDataNoRef's transform: the first
// clip's shape intersected with each next one's (CShape::Combine, intersect), an empty rectangle without clips; under
// the group's transform. In a cycle the inner entry leaves the result NULL.
HRESULT CMilGeometryGroupDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    CShape *pResult = nullptr;
    CShape *pNext = nullptr;
    CShape *pTransformed = nullptr;
    *ppShape = nullptr;

    if (EnterResource())
    {
        pResult = HeapNew<CShape>();
        if (!pResult)
            IFCFAIL(E_OUTOFMEMORY, 41825);
        if (!m_cChildren)
        {
            IFC(pResult->AddRectangle(0.0f, 0.0f, 0.0f, 0.0f), 41826);
        }
        else
        {
            CShapeBase *pChild = nullptr;
            IFC(GetGeometryCurrentValue(m_rgpChildren[0], &pChild), 41827);
            if (pChild)
            {
                IFC(pResult->AddShapeData(*pChild, nullptr), 41828);
                pResult->m_fillMode = pChild->GetFillMode();
            }
            for (UINT i = 1; i < m_cChildren; ++i)
            {
                IFC(GetGeometryCurrentValue(m_rgpChildren[i], &pChild), 41829);
                pNext = HeapNew<CShape>();
                if (!pNext)
                    IFCFAIL(E_OUTOFMEMORY, 41830);
                IFC(CShapeBase::Combine(pResult, pChild ? pChild : &CShape::s_emptyShape, MilCombineMode::Intersect,
                                        pNext, nullptr, nullptr, 0.25, false),
                    41831);
                delete pResult;
                pResult = pNext;
                pNext = nullptr;
            }
        }
        IFC(m_transform.Apply(*pResult, &pTransformed), 41832);
        if (pTransformed)
        {
            delete pResult;
            pResult = pTransformed;
            pTransformed = nullptr;
        }
        if (m_pOwnedShape)
            delete m_pOwnedShape;
        m_pOwnedShape = pResult;
        *ppShape = pResult;
        pResult = nullptr;
    }

Cleanup:
    if (pResult)
        delete pResult;
    if (pNext)
        delete pNext;
    LeaveResource();
    return hr;
}

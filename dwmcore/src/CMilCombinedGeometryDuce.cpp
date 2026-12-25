// docs/CMilCombinedGeometryDuce.md

#include "CMilCombinedGeometryDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E115BA0 CMilCombinedGeometryDuce::~CMilCombinedGeometryDuce
CMilCombinedGeometryDuce::~CMilCombinedGeometryDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E115AFC CMilCombinedGeometryDuce::IsOfType
bool CMilCombinedGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_COMBINEDGEOMETRY || type == TYPE_GEOMETRY;
}

// 0x7FF4E14ED60 CMilCombinedGeometryDuce::GetResource
CMilSlaveResource *CMilCombinedGeometryDuce::GetResource()
{
    return static_cast<CMilGeometryDuce *>(this);
}

// 0x7FF4E115B14 CMilCombinedGeometryDuce::UnRegisterNotifiers
void CMilCombinedGeometryDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pGeometry1);
    UnRegisterNotifier(m_pGeometry2);
}

// 0x7FF4E116188 CMilCombinedGeometryDuce::ProcessUpdate
HRESULT CMilCombinedGeometryDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_COMBINEDGEOMETRY *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_COMBINEDGEOMETRY cmd = *pCmd;

    UnRegisterNotifiers();

    m_combineMode = static_cast<MilCombineMode::Enum>(cmd.geometryCombineMode);
    if (cmd.hGeometry1)
    {
        m_pGeometry1 = static_cast<CMilGeometryDuce *>(pTable->GetResource(cmd.hGeometry1, TYPE_GEOMETRY));
        if (!m_pGeometry1)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2017);
    }
    else
    {
        m_pGeometry1 = nullptr;
    }

    if (cmd.hGeometry2)
    {
        m_pGeometry2 = static_cast<CMilGeometryDuce *>(pTable->GetResource(cmd.hGeometry2, TYPE_GEOMETRY));
        if (!m_pGeometry2)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2037);
    }
    else
    {
        m_pGeometry2 = nullptr;
    }

    IFC(RegisterNotifiers(pTable), 2047);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E116250 CMilCombinedGeometryDuce::RegisterNotifiers
HRESULT CMilCombinedGeometryDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pGeometry1), 2071);
    IFC(RegisterNotifier(m_pGeometry2), 2072);
Cleanup:
    return hr;
}

// 0x7FF4E115F24 CMilCombinedGeometryDuce::GetShapeDataCore
// Combines the two shapes into m_shape (a missing geometry is an empty shape). In a cycle the inner entry leaves the
// result NULL.
HRESULT CMilCombinedGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    CShapeBase *pShape1 = nullptr;
    CShapeBase *pShape2 = nullptr;
    bool fOwnShape1 = false;
    bool fOwnShape2 = false;
    *ppShape = nullptr;

    if (EnterResource())
    {
        m_shape.Reset(false);

        IFC(GetGeometryCurrentValue(m_pGeometry1, &pShape1), 72);
        if (!pShape1)
        {
            pShape1 = HeapNew<CShape>();
            if (!pShape1)
                IFCFAIL(E_OUTOFMEMORY, 75);
            fOwnShape1 = true;
        }

        IFC(GetGeometryCurrentValue(m_pGeometry2, &pShape2), 83);
        if (!pShape2)
        {
            pShape2 = HeapNew<CShape>();
            if (!pShape2)
                IFCFAIL(E_OUTOFMEMORY, 86);
            fOwnShape2 = true;
        }

        IFC(CShapeBase::Combine(pShape1, pShape2, m_combineMode, &m_shape, nullptr, nullptr, 0.25, false), 101);
        *ppShape = &m_shape;
    }

Cleanup:
    if (fOwnShape1 && pShape1)
        delete pShape1;
    if (fOwnShape2 && pShape2)
        delete pShape2;
    LeaveResource();
    return hr;
}

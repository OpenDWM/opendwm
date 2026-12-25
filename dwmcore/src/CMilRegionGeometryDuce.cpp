// OpenDWM: 19041's CRegionGeometry (0x1800D4200).

#include "CMilRegionGeometryDuce.h"

#include "CShape.h"
#include "Instrumentation.h"
#include "WPF.h"

CMilRegionGeometryDuce::~CMilRegionGeometryDuce()
{
    UnRegisterNotifiers();
    if (m_pOwnedShape)
        delete m_pOwnedShape;
}

bool CMilRegionGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_REGIONGEOMETRY || type == TYPE_GEOMETRY;
}

void CMilRegionGeometryDuce::UnRegisterNotifiers()
{
    m_transform.UnRegister(this);
}

HRESULT CMilRegionGeometryDuce::ProcessSetRects(CMilSlaveHandleTable *pTable,
                                                const MILCMD_REGIONGEOMETRY_SETRECTS *pCmd,
                                                const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    if (!pCmd->fAppend)
        m_rects.Reset();
    UINT cRects = cbData / sizeof(MilRectF);
    if (cRects)
    {
        HRESULT hr = m_rects.AddMultipleAndSet(static_cast<const MilRectF *>(pvData), cRects);
        if (FAILED(hr))
            return TraceHR(hr, 44271);
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

HRESULT CMilRegionGeometryDuce::ProcessSetTransform(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_GEOMETRY_SETTRANSFORM *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_transform.Set(this, *pCmd);
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

HRESULT CMilRegionGeometryDuce::ProcessSetTransformResource(CMilSlaveHandleTable *pTable,
                                                            const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd)
{
    HRESULT hr = m_transform.SetResource(pTable, this, *pCmd);
    if (SUCCEEDED(hr))
        NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

HRESULT CMilRegionGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    CShape *pShape = HeapNew<CShape>();
    CShape *pTransformed = nullptr;
    *ppShape = nullptr;
    if (!pShape)
        IFCFAIL(E_OUTOFMEMORY, 44272);
    for (UINT i = 0; i < m_rects.GetCount(); ++i)
    {
        const MilRectF &rc = m_rects[i];
        if (rc.right > rc.left && rc.bottom > rc.top)
            IFC(pShape->AddRectangle(rc.left, rc.top, rc.right, rc.bottom), 44273);
    }
    IFC(m_transform.Apply(*pShape, &pTransformed), 44274);
    if (pTransformed)
    {
        delete pShape;
        pShape = pTransformed;
    }
    if (m_pOwnedShape)
        delete m_pOwnedShape;
    m_pOwnedShape = pShape;
    *ppShape = pShape;
    pShape = nullptr;

Cleanup:
    if (pShape)
        delete pShape;
    return hr;
}

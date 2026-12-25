// docs/CMilNode.md (OpenDWM)

#include "CMilNodeGeometryDuce.h"
#include "CShape.h"
#include "VectorShape.h"

CMilNodeGeometryDuce::~CMilNodeGeometryDuce()
{
    CMilNodeGeometryDuce::UnRegisterNotifiers();
    if (m_pOwnedShape)
        delete m_pOwnedShape;
}

void CMilNodeGeometryDuce::UnRegisterNotifiers()
{
    m_node.UnRegisterNotifiers();
    m_transform.UnRegister(this);
}

// 19041's CGeometry::ProcessSetTransform (0x1800D52F0).
HRESULT CMilNodeGeometryDuce::ProcessSetTransformResource(CMilSlaveHandleTable *pTable,
                                                          const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd)
{
    HRESULT hr = m_transform.SetResource(pTable, this, *pCmd);
    if (SUCCEEDED(hr))
        NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

HRESULT CMilNodeGeometryDuce::BuildOutline(CShape **ppShape)
{
    namespace Slots = MilNodeSlots::Geometry;
    HRESULT hr = S_OK;
    *ppShape = nullptr;
    CShape *pShape = HeapNew<CShape>();
    if (!pShape)
        IFCFAIL(E_OUTOFMEMORY, 44680);
    switch (m_node.GetSchema().type)
    {
    case TYPE_ELLIPSEGEOMETRY:
    {
        const float *pCenter = m_node.Floats(Slots::Center), *pRadius = m_node.Floats(Slots::Radius);
        IFC(VectorShape::AddEllipse(pShape, pCenter[0], pCenter[1], pRadius[0], pRadius[1]), 44681);
        break;
    }
    case TYPE_LINEGEOMETRY:
    {
        const float *pStart = m_node.Floats(Slots::Start), *pEnd = m_node.Floats(Slots::End);
        IFC(VectorShape::AddLine(pShape, pStart[0], pStart[1], pEnd[0], pEnd[1]), 44682);
        break;
    }
    default:
        IFC(VectorShape::AddPath(pShape, m_node.ArrayBytes(Slots::PathData), m_node.ArrayCount(Slots::PathData)),
            44683);
        break;
    }
    IFC(VectorShape::Finish(&pShape, m_transform, m_node.Float(Slots::TrimStart), m_node.Float(Slots::TrimEnd),
                            m_node.Float(Slots::TrimOffset)),
        44684);
    *ppShape = pShape;
    pShape = nullptr;
Cleanup:
    if (pShape)
        delete pShape;
    return hr;
}

// The outline as a clip takes it: Windows 7's rasterizer takes lines only (CMilRectangleGeometryDuce.cpp).
HRESULT CMilNodeGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    CShape *pOutline = nullptr;
    CShape *pFlat = nullptr;
    *ppShape = nullptr;
    HRESULT hr = BuildOutline(&pOutline);
    if (SUCCEEDED(hr))
        hr = VectorShape::Flatten(*pOutline, &pFlat);
    if (pOutline)
        delete pOutline;
    if (FAILED(hr))
        return TraceHR(hr, 44685);
    if (m_pOwnedShape)
        delete m_pOwnedShape;
    m_pOwnedShape = pFlat;
    *ppShape = pFlat;
    return S_OK;
}

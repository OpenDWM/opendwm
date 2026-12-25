// docs/CMilProxyGeometryDuce.md (OpenDWM; 19041's CProxyGeometry)

#include "CMilProxyGeometryDuce.h"
#include "CMILMatrix.h"
#include "CShape.h"
#include "ShapeTree.h"

// 19041's CProxyGeometry::IsOfType (0x18016F4D0).
bool CMilProxyGeometryDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PROXYGEOMETRY || CMilGeometryGroupDuce::IsOfType(type);
}

// 19041's CProxyGeometry::GetShapeDataCore (0x1801E6090): the geometry's shape, or an infinite rectangle without one.
// Ours is finite, far past any desktop, so that the visuals' transforms do not overflow it; the clip's own transform,
// which leaves an infinite rectangle as it is, is not applied.
HRESULT CMilProxyGeometryDuce::GetShapeDataCore(CShapeBase **ppShape)
{
    HRESULT hr;
    if (m_cChildren)
    {
        // Its view box (0x149) lies over the geometry's own transform.
        CMilSlaveResource *pViewBox = m_node.Reference(MilNodeSlots::ProxyGeometry::ViewBox);
        CMILMatrix matrix;
        hr = CMilGeometryGroupDuce::GetShapeDataCore(ppShape);
        if (FAILED(hr) || !pViewBox || !*ppShape)
            return hr;
        ShapeTree::GetViewBoxMatrix(pViewBox->GetMilNode(), m_layoutWidth, m_layoutHeight, &matrix);
        if (matrix.IsIdentity())
            return hr;
        CShape *pMapped = HeapNew<CShape>();
        if (!pMapped)
            return TraceHR(E_OUTOFMEMORY, 44785);
        hr = pMapped->AddShapeData(**ppShape, &matrix);
        if (FAILED(hr))
        {
            delete pMapped;
            return TraceHR(hr, 44786);
        }
        pMapped->m_fillMode = (*ppShape)->GetFillMode();
        if (m_pOwnedShape)
            delete m_pOwnedShape;
        m_pOwnedShape = pMapped;
        *ppShape = pMapped;
        return S_OK;
    }

    const float c_rFar = 1000000.0f;
    *ppShape = nullptr;
    CShape *pEverything = HeapNew<CShape>();
    if (!pEverything)
        IFCFAIL(E_OUTOFMEMORY, 41833);
    IFC(pEverything->AddRectangle(-c_rFar, -c_rFar, 2.0f * c_rFar, 2.0f * c_rFar), 41834);
    if (m_pOwnedShape)
        delete m_pOwnedShape;
    m_pOwnedShape = pEverything;
    *ppShape = pEverything;
    pEverything = nullptr;
Cleanup:
    if (pEverything)
        delete pEverything;
    return hr;
}

void CMilProxyGeometryDuce::SetLayoutSize(float width, float height)
{
    if (m_layoutWidth == width && m_layoutHeight == height)
        return;
    m_layoutWidth = width;
    m_layoutHeight = height;
    if (m_node.Reference(MilNodeSlots::ProxyGeometry::ViewBox))
        SetDirty();
}

// docs/CMilGeometry2DGroupDuce.md

#include "CMilGeometry2DGroupDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0DEF30 CMilGeometry2DGroupDuce::~CMilGeometry2DGroupDuce
CMilGeometry2DGroupDuce::~CMilGeometry2DGroupDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E0DEED4 CMilGeometry2DGroupDuce::IsOfType
bool CMilGeometry2DGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GEOMETRY2DGROUP || type == TYPE_GEOMETRY2D;
}

// 0x7FF4E14E7FC CMilGeometry2DGroupDuce::GetResource
CMilSlaveResource *CMilGeometry2DGroupDuce::GetResource()
{
    return static_cast<CMilGeometry2DDuce *>(this);
}

// 0x7FF4E0DEE4C CMilGeometry2DGroupDuce::UnRegisterNotifiers
void CMilGeometry2DGroupDuce::UnRegisterNotifiers()
{
    if (m_rgpChildren)
    {
        UnRegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren);
        WPF::g_pProcessHeap->Free(m_rgpChildren);
        m_rgpChildren = nullptr;
    }
    m_cChildren = 0;
}

// 0x7FF4E0DF714 CMilGeometry2DGroupDuce::OnChanged
BOOL CMilGeometry2DGroupDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    m_dirtyFlags |= DirtyTextureBounds | DirtyGeometryBounds | DirtyIndexCount | DirtyVertexCount;
    return CMilGeometry2DDuce::OnChanged(flags);
}

// 0x7FF4E0DF74C CMilGeometry2DGroupDuce::ProcessUpdate
HRESULT CMilGeometry2DGroupDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY2DGROUP *pCmd,
                                               const void *pvData, UINT cbData)
{
    HRESULT hr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    UINT cbChildren = pCmd->cbChildren;
    CMilSlaveResource **ppChildren;

    UnRegisterNotifiers();

    hr = UnmarshalResourceArray(pbData, cbData, cbChildren, TYPE_GEOMETRY2D, 0, m_cChildren, ppChildren, pTable, true);
    m_rgpChildren = reinterpret_cast<CMilGeometry2DDuce **>(ppChildren);
    IFC(hr, 1234);
    IFC(RegisterNotifiers(pTable), 1237);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0DF814 CMilGeometry2DGroupDuce::RegisterNotifiers
HRESULT CMilGeometry2DGroupDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return TraceHR(RegisterNNotifiersInternal(reinterpret_cast<CMilSlaveResource **>(m_rgpChildren), m_cChildren),
                   1261);
}

// 0x7FF4E0D3D98 CMilGeometry2DGroupDuce::GetVertexCount
// The children's counts, cached; 0 inside a cycle.
UINT CMilGeometry2DGroupDuce::GetVertexCount()
{
    UINT c = 0;
    if (EnterResource())
    {
        if (m_dirtyFlags & DirtyVertexCount)
        {
            UINT cTotal = 0;
            for (UINT i = 0; i < m_cChildren; i++)
            {
                if (m_rgpChildren[i])
                    cTotal += m_rgpChildren[i]->GetVertexCount();
            }
            m_dirtyFlags &= ~DirtyVertexCount;
            m_cVertices = cTotal;
        }
        c = m_cVertices;
    }
    LeaveResource();
    return c;
}

// 0x7FF4E0D3E1C CMilGeometry2DGroupDuce::GetIndexCount
UINT CMilGeometry2DGroupDuce::GetIndexCount()
{
    UINT c = 0;
    if (EnterResource())
    {
        if (m_dirtyFlags & DirtyIndexCount)
        {
            UINT cTotal = 0;
            for (UINT i = 0; i < m_cChildren; i++)
            {
                if (m_rgpChildren[i])
                    cTotal += m_rgpChildren[i]->GetIndexCount();
            }
            m_dirtyFlags &= ~DirtyIndexCount;
            m_cIndices = cTotal;
        }
        c = m_cIndices;
    }
    LeaveResource();
    return c;
}

// 0x7FF4E0DFA94 CMilGeometry2DGroupDuce::GetGeometryBounds
// The union of the children's bounds, cached; empty inside a cycle.
void CMilGeometry2DGroupDuce::GetGeometryBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds)
{
    if (EnterResource())
    {
        if (m_dirtyFlags & DirtyGeometryBounds)
        {
            CMilRectF rcUnion(0, 0, 0, 0);
            for (UINT i = 0; i < m_cChildren; i++)
            {
                if (m_rgpChildren[i])
                {
                    CRectF<CoordinateSpace::LocalRenderingHPC> rc;
                    m_rgpChildren[i]->GetGeometryBounds(&rc);
                    rcUnion.Union(rc);
                }
            }
            m_dirtyFlags &= ~DirtyGeometryBounds;
            m_rcGeometryBounds = rcUnion;
        }
        *static_cast<CMilRectF *>(prcBounds) = m_rcGeometryBounds;
    }
    else
    {
        prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0;
    }
    LeaveResource();
}

// 0x7FF4E0D4100 CMilGeometry2DGroupDuce::GetTextureBounds
void CMilGeometry2DGroupDuce::GetTextureBounds(CRectF<CoordinateSpace::BaseSampling> *prcBounds)
{
    if (EnterResource())
    {
        if (m_dirtyFlags & DirtyTextureBounds)
        {
            CMilRectF rcUnion(0, 0, 0, 0);
            for (UINT i = 0; i < m_cChildren; i++)
            {
                if (m_rgpChildren[i])
                {
                    CRectF<CoordinateSpace::BaseSampling> rc;
                    m_rgpChildren[i]->GetTextureBounds(&rc);
                    rcUnion.Union(rc);
                }
            }
            m_dirtyFlags &= ~DirtyTextureBounds;
            m_rcTextureBounds = rcUnion;
        }
        *static_cast<CMilRectF *>(prcBounds) = m_rcTextureBounds;
    }
    else
    {
        prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0;
    }
    LeaveResource();
}

// 0x7FF4E0E0094 CMilGeometry2DGroupDuce::GetIndicesCore
// Each child's indices, offset by the vertices before it.
HRESULT CMilGeometry2DGroupDuce::GetIndicesCore(UINT baseVertex, UINT *pIndices, UINT cIndices)
{
    HRESULT hr = S_OK;
    if (EnterResource())
    {
        for (UINT i = 0; i < m_cChildren; i++)
        {
            CMilGeometry2DDuce *pChild = m_rgpChildren[i];
            if (pChild)
            {
                UINT cChildIndices = pChild->GetIndexCount();
                hr = pChild->GetIndicesCore(baseVertex, pIndices, cIndices);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 386);
                    break;
                }
                cIndices -= cChildIndices;
                pIndices += cChildIndices;
                baseVertex += pChild->GetVertexCount();
            }
        }
    }
    LeaveResource();
    return hr;
}

// 0x7FF4E0E0180 CMilGeometry2DGroupDuce::GetVerticesCore
HRESULT CMilGeometry2DGroupDuce::GetVerticesCore(MilVertexXYZDUV2 *pVertices, UINT cVertices)
{
    HRESULT hr = S_OK;
    if (EnterResource())
    {
        for (UINT i = 0; i < m_cChildren; i++)
        {
            CMilGeometry2DDuce *pChild = m_rgpChildren[i];
            if (pChild)
            {
                UINT cChildVertices = pChild->GetVertexCount();
                hr = pChild->GetVerticesCore(pVertices, cVertices);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 454);
                    break;
                }
                pVertices += cChildVertices;
                cVertices -= cChildVertices;
            }
        }
    }
    LeaveResource();
    return hr;
}

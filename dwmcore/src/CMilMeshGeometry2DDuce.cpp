// docs/CMilMeshGeometry2DDuce.md

#include "CMilMeshGeometry2DDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E303C CMilMeshGeometry2DDuce::CMilMeshGeometry2DDuce
CMilMeshGeometry2DDuce::CMilMeshGeometry2DDuce(CComposition *pComposition) : CMilGeometry2DDuce(pComposition)
{
    m_cbPositions = 0;
    m_cbTextureCoordinates = 0;
    m_cbIndices = 0;
    m_cbColors = 0;
    m_pPositions = nullptr;
    m_pTextureCoordinates = nullptr;
    m_pColors = nullptr;
    m_pIndices = nullptr;
}

// 0x7FF4E0F0CA0 CMilMeshGeometry2DDuce::~CMilMeshGeometry2DDuce
CMilMeshGeometry2DDuce::~CMilMeshGeometry2DDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E0DEE74 CMilMeshGeometry2DDuce::IsOfType
bool CMilMeshGeometry2DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MESHGEOMETRY2D || type == TYPE_GEOMETRY2D;
}

// 0x7FF4E0DEFA0 CMilMeshGeometry2DDuce::UnRegisterNotifiers
// Frees the arrays (the mesh refers to no other resource).
void CMilMeshGeometry2DDuce::UnRegisterNotifiers()
{
    if (m_pPositions)
    {
        WPF::g_pProcessHeap->Free(m_pPositions);
        m_pPositions = nullptr;
    }
    m_cbPositions = 0;
    if (m_pTextureCoordinates)
    {
        WPF::g_pProcessHeap->Free(m_pTextureCoordinates);
        m_pTextureCoordinates = nullptr;
    }
    m_cbTextureCoordinates = 0;
    if (m_pColors)
    {
        WPF::g_pProcessHeap->Free(m_pColors);
        m_pColors = nullptr;
    }
    m_cbColors = 0;
    if (m_pIndices)
    {
        WPF::g_pProcessHeap->Free(m_pIndices);
        m_pIndices = nullptr;
    }
    m_cbIndices = 0;
}

// 0x7FF4E0DF840 CMilMeshGeometry2DDuce::OnChanged
BOOL CMilMeshGeometry2DDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    m_dirtyFlags |= DirtyGeometryBounds | DirtyTextureBounds | DirtyVertexCount;
    return CMilGeometry2DDuce::OnChanged(flags);
}

// One array of the command: cb bytes (a multiple of cbElement, at most what is left) copied to the heap.
static HRESULT CopyMeshArray(UINT cb, UINT cbElementMask, UINT cbElement, const BYTE *&pbData, UINT &cbLeft,
                             UINT *pcbField, void **ppField, UINT lineMalformed, UINT lineAlloc)
{
    *pcbField = cb;
    if (!cb)
        return S_OK;

    bool fMisaligned = cbElementMask ? (cb & cbElementMask) != 0 : cb % cbElement != 0;
    if (cb > cbLeft || fMisaligned)
    {
        DoStackCapture(UCEERR_MALFORMEDPACKET, lineMalformed);
        return UCEERR_MALFORMEDPACKET;
    }
    HRESULT hr = WPF::HrAlloc(0, cb, ppField);
    if (FAILED(hr))
    {
        DoStackCapture(hr, lineAlloc);
        return hr;
    }
    memcpy(*ppField, pbData, cb);
    cbLeft -= cb;
    pbData += cb;
    return S_OK;
}

// 0x7FF4E0DF850 CMilMeshGeometry2DDuce::ProcessUpdate
// The arrays follow the command in order; every index must name a vertex.
HRESULT CMilMeshGeometry2DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MESHGEOMETRY2D *pCmd,
                                              const void *pvData, UINT cbData)
{
    HRESULT hr;
    MILCMD_MESHGEOMETRY2D cmd = *pCmd;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    UINT cbLeft = cbData;

    UnRegisterNotifiers();

    hr = CopyMeshArray(cmd.cbPositions, 0, 12, pbData, cbLeft, &m_cbPositions, reinterpret_cast<void **>(&m_pPositions),
                      988, 996);
    if (FAILED(hr))
        goto Cleanup;
    hr = CopyMeshArray(cmd.cbTextureCoordinates, 0xF, 16, pbData, cbLeft, &m_cbTextureCoordinates,
                      reinterpret_cast<void **>(&m_pTextureCoordinates), 1021, 1029);
    if (FAILED(hr))
        goto Cleanup;
    hr = CopyMeshArray(cmd.cbColors, 3, 4, pbData, cbLeft, &m_cbColors, reinterpret_cast<void **>(&m_pColors), 1054,
                      1062);
    if (FAILED(hr))
        goto Cleanup;
    hr = CopyMeshArray(cmd.cbIndices, 3, 4, pbData, cbLeft, &m_cbIndices, reinterpret_cast<void **>(&m_pIndices), 1087,
                      1095);
    if (FAILED(hr))
        goto Cleanup;

    {
        UINT cVertices = m_cbTextureCoordinates >> 4;
        UINT cByColor = m_cbColors >> 2;
        if (m_cbPositions / 12 < cByColor)
            cByColor = m_cbPositions / 12;
        if (cByColor < cVertices)
            cVertices = cByColor;
        UINT cIndices = m_cbIndices >> 2;
        for (UINT i = 0; i < cIndices; i++)
        {
            if (m_pIndices[i] >= cVertices)
                IFCFAIL(UCEERR_MALFORMEDPACKET, 1125);
        }
    }

    IFC(RegisterNotifiers(pTable), 1131);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0B44A8 CMilMeshGeometry2DDuce::RegisterNotifiers (the folded `return S_OK`: the mesh has no resources)
HRESULT CMilMeshGeometry2DDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return S_OK;
}

// 0x7FF4E0DE790 CMilMeshGeometry2DDuce::ProcessSetConstantOpacity
// Gives every vertex the colour; the mesh must have a colour per vertex.
HRESULT CMilMeshGeometry2DDuce::ProcessSetConstantOpacity(CMilSlaveHandleTable *pTable,
                                                          const MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT cVertices = GetVertexCount();
    if (cVertices != m_cbColors >> 2)
    {
        DoStackCapture(UCEERR_MALFORMEDPACKET, 58);
        return UCEERR_MALFORMEDPACKET;
    }
    for (UINT i = 0; i < cVertices; i++)
        m_pColors[i] = pCmd->color;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 0x7FF4E0DEAC4 CMilMeshGeometry2DDuce::GetVertexCount
UINT CMilMeshGeometry2DDuce::GetVertexCount()
{
    if (m_dirtyFlags & DirtyVertexCount)
    {
        UINT cByPosition = m_cbPositions / 12;
        UINT cVertices = m_cbTextureCoordinates >> 4;
        m_cVertices = cByPosition;
        UINT cByColor = m_cbColors >> 2;
        if (cByPosition < cByColor)
            cByColor = cByPosition;
        if (cByColor < cVertices)
            cVertices = cByColor;
        m_dirtyFlags &= ~DirtyVertexCount;
        m_cVertices = cVertices;
    }
    return m_cVertices;
}

// 0x7FF4E0DFC74 CMilMeshGeometry2DDuce::GetIndexCount
UINT CMilMeshGeometry2DDuce::GetIndexCount()
{
    return m_cbIndices >> 2;
}

// 0x7FF4E0DFBC4 CMilMeshGeometry2DDuce::GetGeometryBounds
// comiss/jbe: a NaN coordinate becomes the bound.
void CMilMeshGeometry2DDuce::GetGeometryBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds)
{
    if (m_dirtyFlags & DirtyGeometryBounds)
    {
        UINT cVertices = GetVertexCount();
        if (cVertices)
        {
            const float *p = m_pPositions;
            float right = p[0];
            float bottom = p[1];
            float left = p[0];
            float top = bottom;
            for (UINT i = 1; i < cVertices; i++)
            {
                p += 3;
                if (!(p[0] > left))
                    left = p[0];
                if (!(right > p[0]))
                    right = p[0];
                if (!(p[1] > top))
                    top = p[1];
                if (!(bottom > p[1]))
                    bottom = p[1];
            }
            m_rcGeometryBounds.left = left;
            m_rcGeometryBounds.right = right;
            m_rcGeometryBounds.top = top;
            m_rcGeometryBounds.bottom = bottom;
        }
        else
        {
            m_rcGeometryBounds.left = m_rcGeometryBounds.top = m_rcGeometryBounds.right = m_rcGeometryBounds.bottom = 0;
        }
        m_dirtyFlags &= ~DirtyGeometryBounds;
    }
    prcBounds->left = m_rcGeometryBounds.left;
    prcBounds->top = m_rcGeometryBounds.top;
    prcBounds->right = m_rcGeometryBounds.right;
    prcBounds->bottom = m_rcGeometryBounds.bottom;
}

// 0x7FF4E0DFD58 CMilMeshGeometry2DDuce::GetTextureBounds
// In doubles, stored as floats.
void CMilMeshGeometry2DDuce::GetTextureBounds(CRectF<CoordinateSpace::BaseSampling> *prcBounds)
{
    if (m_dirtyFlags & DirtyTextureBounds)
    {
        UINT cVertices = GetVertexCount();
        if (cVertices)
        {
            const MilPoint2D *p = m_pTextureCoordinates;
            double right = p[0].X;
            double bottom = p[0].Y;
            double left = p[0].X;
            double top = bottom;
            for (UINT i = 1; i < cVertices; i++)
            {
                p++;
                if (!(p->X > left))
                    left = p->X;
                if (!(right > p->X))
                    right = p->X;
                if (!(p->Y > top))
                    top = p->Y;
                if (!(bottom > p->Y))
                    bottom = p->Y;
            }
            m_rcTextureBounds.top = static_cast<float>(top);
            m_rcTextureBounds.left = static_cast<float>(left);
            m_rcTextureBounds.bottom = static_cast<float>(bottom);
            m_rcTextureBounds.right = static_cast<float>(right);
        }
        else
        {
            m_rcTextureBounds.left = m_rcTextureBounds.top = m_rcTextureBounds.right = m_rcTextureBounds.bottom = 0;
        }
        m_dirtyFlags &= ~DirtyTextureBounds;
    }
    prcBounds->left = m_rcTextureBounds.left;
    prcBounds->top = m_rcTextureBounds.top;
    prcBounds->right = m_rcTextureBounds.right;
    prcBounds->bottom = m_rcTextureBounds.bottom;
}

// 0x7FF4E0DFE24 CMilMeshGeometry2DDuce::GetIndicesCore
HRESULT CMilMeshGeometry2DDuce::GetIndicesCore(UINT baseVertex, UINT *pIndices, UINT cIndices)
{
    UINT c = GetIndexCount();
    if (cIndices < c)
    {
        DoStackCapture(E_INVALIDARG, 248);
        return E_INVALIDARG;
    }
    for (UINT i = 0; i < c; i++)
        pIndices[i] = baseVertex + m_pIndices[i];
    return S_OK;
}

// 0x7FF4E0DFEA4 CMilMeshGeometry2DDuce::GetVerticesCore
HRESULT CMilMeshGeometry2DDuce::GetVerticesCore(MilVertexXYZDUV2 *pVertices, UINT cVertices)
{
    UINT c = GetVertexCount();
    if (cVertices < c)
    {
        DoStackCapture(E_INVALIDARG, 300);
        return E_INVALIDARG;
    }
    for (UINT i = 0; i < c; i++)
    {
        memcpy(&pVertices[i].x, &m_pPositions[3 * i], 3 * sizeof(float));
        pVertices[i].diffuse = m_pColors[i];
        pVertices[i].u = static_cast<float>(m_pTextureCoordinates[i].X);
        pVertices[i].u2 = 0.0f;
        pVertices[i].v2 = 0.0f;
        pVertices[i].v = static_cast<float>(m_pTextureCoordinates[i].Y);
    }
    return S_OK;
}

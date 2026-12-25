// docs/CMilMeshGeometry3DDuce.md

#include "CMilMeshGeometry3DDuce.h"
#include "CMILMesh3D.h"

// 0x7FF4E0E6740 CMilMeshGeometry3DDuce::~CMilMeshGeometry3DDuce
CMilMeshGeometry3DDuce::~CMilMeshGeometry3DDuce()
{
    CMilMeshGeometry3DDuce::UnRegisterNotifiers();
    ClearRealization();
}

// 0x7FF4E0E603C CMilMeshGeometry3DDuce::IsOfType
bool CMilMeshGeometry3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MESHGEOMETRY3D || type == TYPE_GEOMETRY3D;
}

template <typename T>
static void FreeMeshArray(T *&pArray, UINT &cb)
{
    if (pArray)
    {
        WPF::g_pProcessHeap->Free(pArray);
        pArray = nullptr;
    }
    cb = 0;
}

// 0x7FF4E0E61E4 CMilMeshGeometry3DDuce::UnRegisterNotifiers
// Frees the arrays (the mesh refers to no other resource).
void CMilMeshGeometry3DDuce::UnRegisterNotifiers()
{
    FreeMeshArray(m_pPositions, m_cbPositions);
    FreeMeshArray(m_pTextureCoordinates, m_cbTextureCoordinates);
    FreeMeshArray(m_pIndices, m_cbIndices);
    FreeMeshArray(m_pColors, m_cbColors);
}

// 0x7FF4E0E6270 CMilMeshGeometry3DDuce::ClearRealization
void CMilMeshGeometry3DDuce::ClearRealization()
{
    if (m_pRealization)
    {
        m_pRealization->Release();
        m_pRealization = nullptr;
    }
}

// One array of the command: cb bytes (cb & cbAlignMask == 0, or a multiple of 12 when cbAlignMask is 0, at most what is
// left) copied to the heap. The size is stored before it is checked.
static HRESULT CopyMesh3DArray(UINT cb, UINT cbAlignMask, const BYTE *&pbData, UINT &cbLeft, UINT *pcbField,
                               void **ppField, UINT lineMalformed, UINT lineAlloc)
{
    *pcbField = cb;
    if (!cb)
        return S_OK;

    bool fMisaligned = cbAlignMask ? (cb & cbAlignMask) != 0 : cb % 12 != 0;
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

// 0x7FF4E0E6F84 CMilMeshGeometry3DDuce::ProcessUpdate
// The four arrays follow the command in order.
HRESULT CMilMeshGeometry3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MESHGEOMETRY3D *pCmd,
                                              const void *pvData, UINT cbData)
{
    HRESULT hr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);

    ClearRealization();
    MILCMD_MESHGEOMETRY3D cmd = *pCmd;
    UnRegisterNotifiers();

    hr = CopyMesh3DArray(cmd.cbPositions, 0, pbData, cbData, &m_cbPositions,
                         reinterpret_cast<void **>(&m_pPositions), 765, 773);
    if (SUCCEEDED(hr))
        hr = CopyMesh3DArray(cmd.cbTextureCoordinates, 0xF, pbData, cbData, &m_cbTextureCoordinates,
                             reinterpret_cast<void **>(&m_pTextureCoordinates), 798, 806);
    if (SUCCEEDED(hr))
        hr = CopyMesh3DArray(cmd.cbIndices, 3, pbData, cbData, &m_cbIndices, reinterpret_cast<void **>(&m_pIndices),
                             831, 839);
    if (SUCCEEDED(hr))
        hr = CopyMesh3DArray(cmd.cbColors, 3, pbData, cbData, &m_cbColors, reinterpret_cast<void **>(&m_pColors),
                             864, 872);
    if (SUCCEEDED(hr))
    {
        hr = RegisterNotifiers(pTable);
        if (FAILED(hr))
            DoStackCapture(hr, 883);
    }

    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E7914 CMilMeshGeometry3DDuce::GetRealization
HRESULT CMilMeshGeometry3DDuce::GetRealization(CMILMesh3D **ppMesh)
{
    HRESULT hr = S_OK;
    *ppMesh = nullptr;
    if (!m_pRealization)
    {
        hr = Realize(&m_pRealization);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 47);
            return hr;
        }
    }
    *ppMesh = m_pRealization;
    if (m_pRealization)
        m_pRealization->AddRef();
    return hr;
}

// 0x7FF4E0ECEC0 CMilMeshGeometry3DDuce::Realize
// No positions: no mesh. With indices, only the leading run of indices that name a vertex is used, cut to whole
// triangles (none: no mesh); without, the vertices are cut to whole triangles.
HRESULT CMilMeshGeometry3DDuce::Realize(CMILMesh3D **ppMesh)
{
    HRESULT hr = S_OK;
    *ppMesh = nullptr;
    IMILMesh3D *pIMesh = nullptr;

    UINT cPositions = m_cbPositions / 12;
    if (!m_cbPositions)
        return S_OK;

    UINT cVertices;
    UINT cIndices;
    if (!m_cbIndices)
    {
        cIndices = 0;
        cVertices = 3 * (cPositions / 3);
    }
    else
    {
        UINT cValid = 0;
        UINT cAll = m_cbIndices >> 2;
        while (cValid < cAll && m_pIndices[cValid] < cPositions)
            ++cValid;
        cIndices = 3 * (cValid / 3);
        if (!cIndices)
            return S_OK;
        cVertices = cPositions;
    }

    CMILMesh3D *pMesh = nullptr;
    IFC(CMILMesh3D::Create(nullptr, cVertices, cIndices, &pIMesh), 130);
    pMesh = static_cast<CMILMesh3D *>(pIMesh);
    IFC(pMesh->CopyTextureCoordinatesFromDoubles(m_pTextureCoordinates, m_cbTextureCoordinates), 136);
    IFC(pMesh->CopyPositionsFrom(m_pPositions, 12 * static_cast<size_t>(cVertices)), 146);
    if (cIndices)
        IFC(pMesh->CopyIndicesFrom(m_pIndices, 4 * static_cast<size_t>(cIndices)), 158);
    IFC(pMesh->CopyBlendColorsFrom(m_pColors, m_cbColors), 164);
    *ppMesh = pMesh;
    pMesh = nullptr;

Cleanup:
    // BUG FIX (dwmcore.md §16.19): the original leaks the new mesh when a copy fails.
    if (pMesh)
        pMesh->Release();
    return hr;
}

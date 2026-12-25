// docs/CMilGeometry2DDuce.md

#include "CMilGeometry2DDuce.h"

// (the base part of the subclasses' destructors)
CMilGeometry2DDuce::~CMilGeometry2DDuce()
{
    FreeCaches();
}

// 0x7FF4E14AEB4 CMilGeometry2DDuce::IsOfType
bool CMilGeometry2DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GEOMETRY2D;
}

// 0x7FF4E0DF730 CMilGeometry2DDuce::OnChanged
BOOL CMilGeometry2DDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    UNREFERENCED_PARAMETER(flags);
    FreeCaches();
    return TRUE;
}

// 0x7FF4E0DEE90 CMilGeometry2DDuce::FreeCaches
void CMilGeometry2DDuce::FreeCaches()
{
    WPF::g_pProcessHeap->Free(m_pVertexCache);
    m_pVertexCache = nullptr;
    WPF::g_pProcessHeap->Free(m_pIndexCache);
    m_pIndexCache = nullptr;
}

// 0x7FF4E0D4B40 CMilGeometry2DDuce::GetMeshData
// Builds the vertex and index caches when they are gone; a failure drops both.
HRESULT CMilGeometry2DDuce::GetMeshData(const MilVertexXYZDUV2 **ppVertices, UINT *pcVertices, const UINT **ppIndices,
                                        UINT *pcIndices)
{
    HRESULT hr = S_OK;
    if (!m_pVertexCache)
    {
        UINT cVertices = GetVertexCount();
        unsigned __int64 cbVertices = 32ull * cVertices;
        if (cbVertices > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 47);
        m_pVertexCache = static_cast<MilVertexXYZDUV2 *>(WPF::g_pProcessHeap->Alloc(static_cast<SIZE_T>(cbVertices)));
        if (!m_pVertexCache)
            IFCFAIL(E_OUTOFMEMORY, 49);
        IFC(GetVerticesCore(m_pVertexCache, cVertices), 50);

        UINT cIndices = GetIndexCount();
        unsigned __int64 cbIndices = 4ull * cIndices;
        if (cbIndices > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 56);
        m_pIndexCache = static_cast<UINT *>(WPF::g_pProcessHeap->Alloc(static_cast<SIZE_T>(cbIndices)));
        if (!m_pIndexCache)
            IFCFAIL(E_OUTOFMEMORY, 58);
        IFC(GetIndicesCore(0, m_pIndexCache, cIndices), 59);
    }

    *ppVertices = m_pVertexCache;
    *pcVertices = GetVertexCount();
    *ppIndices = m_pIndexCache;
    *pcIndices = GetIndexCount();

Cleanup:
    if (FAILED(hr))
        FreeCaches();
    return hr;
}

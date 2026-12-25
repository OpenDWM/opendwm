// docs/CHw3DGeometryRenderer.md

#include "CHw3DGeometryRenderer.h"
#include "CD3DDeviceLevel1.h"
#include "CHwColorComponentSource.h"
#include "CHwD3DIndexBuffer.h"
#include "CHwD3DVertexBuffer.h"
#include "CHwPipelineBuilder.h"
#include "CHwRenderStateManager.h"
#include "CHwVertexBuffer.h"
#include "CMILMesh3D.h"
#include "Instrumentation.h"

// The vertex the mesh is copied into (CD3DVertexXYZDUV2's layout).
struct Mesh3DVertex
{
    float x, y, z;          // +0x00
    DWORD dwDiffuse;        // +0x0C
    D2DVector2 uv;          // +0x10
    float reserved[2];      // +0x18 not written
};
static_assert(sizeof(Mesh3DVertex) == 0x20, "Mesh3DVertex layout");

// 0x7FF4E0E9E90 CHw3DGeometryRenderer::CHw3DGeometryRenderer
CHw3DGeometryRenderer::CHw3DGeometryRenderer(CD3DDeviceLevel1 *const pDevice, bool fUseDiffuse)
    : m_pPositions(nullptr), m_pDiffuse(nullptr), m_pTextureCoordinates(nullptr), m_pIndices(nullptr),
      m_pDevice(pDevice), m_dwDiffuse(0), m_cVertices(0), m_cIndices(0), m_cIndicesDone(0), m_fUseDiffuse(fUseDiffuse)
{
}

// 0x7FF4E0D4004 (folded with CMesh2DGeometryGenerator::GetPerVertexDataType)
void CHw3DGeometryRenderer::GetPerVertexDataType(ULONG &vertexType) const
{
    vertexType = MILVFAttrXYZ | MILVFAttrDiffuse | MILVFAttrUV1;    // 0x10B
}

// 0x7FF4E0B44A8 (folded: S_OK) CHw3DGeometryRenderer::SendGeometry. Render copies the mesh instead.
HRESULT CHw3DGeometryRenderer::SendGeometry(IGeometrySink *)
{
    return S_OK;
}

// 0x7FF4E0E9FD8 CHw3DGeometryRenderer::SendGeometryModifiers
// A mesh with blend colours multiplies the colour by the diffuse component (the device's colour component source).
HRESULT CHw3DGeometryRenderer::SendGeometryModifiers(CHwPipelineBuilder *pBuilder)
{
    HRESULT hr = S_OK;
    CHwColorComponentSource *pComponent = nullptr;
    if (m_fUseDiffuse)
    {
        m_pDevice->GetColorComponentSource(&pComponent);
        hr = pBuilder->Set_AAColorSource(pComponent);
        if (FAILED(hr))
            DoStackCapture(hr, 1358);
        if (pComponent)
            pComponent->Release();
    }
    return hr;
}

// 0x7FF4E0E9EF0 CHw3DGeometryRenderer::SetArrays
void CHw3DGeometryRenderer::SetArrays(const D2DVector3 *pPositions, const DWORD *pDiffuse,
                                      const D2DVector2 *pTextureCoordinates, UINT cVertices, const UINT *pIndices,
                                      UINT cIndices)
{
    m_cIndicesDone = 0;
    m_pPositions = pPositions;
    m_cVertices = cVertices;
    m_pDiffuse = pDiffuse;
    m_pIndices = pIndices;
    m_pTextureCoordinates = pTextureCoordinates;
    m_cIndices = cIndices;
}

// 0x7FF4E0E9F20 CHw3DGeometryRenderer::CopyVerticesIntoBuffer
// The diffuse colour is copied only with m_fUseDiffuse and blend colours; otherwise it is left as the buffer had it
// (the non-indexed path writes m_dwDiffuse instead).
void CHw3DGeometryRenderer::CopyVerticesIntoBuffer(void *const pvBuffer, UINT cVertices)
{
    Mesh3DVertex *pVertex = static_cast<Mesh3DVertex *>(pvBuffer);
    bool fDiffuse = m_fUseDiffuse && m_pDiffuse;
    for (UINT i = 0; i < cVertices; i++, pVertex++)
    {
        pVertex->x = m_pPositions[i].x;
        pVertex->y = m_pPositions[i].y;
        pVertex->z = m_pPositions[i].z;
        pVertex->uv = m_pTextureCoordinates[i];
        if (fDiffuse)
            pVertex->dwDiffuse = m_pDiffuse[i];
    }
}

// 0x7FF4E157AB8 CHw3DGeometryRenderer::CopyIndexOrderedVerticesIntoBuffer
// Expands the indices: vertex i of the chunk is the mesh's vertex m_pIndices[uFirstIndex + i] (or uFirstIndex + i
// without indices). Without blend colours every vertex gets m_dwDiffuse.
void CHw3DGeometryRenderer::CopyIndexOrderedVerticesIntoBuffer(void *const pvBuffer, UINT uFirstIndex, UINT cVertices)
{
    const DWORD *pDiffuse = m_pDiffuse;
    UINT uDiffuseStride = 1;
    if (!pDiffuse)
    {
        pDiffuse = &m_dwDiffuse;
        uDiffuseStride = 0;
    }

    Mesh3DVertex *pVertex = static_cast<Mesh3DVertex *>(pvBuffer);
    for (UINT i = 0; i < cVertices; i++, pVertex++)
    {
        UINT uVertex = m_pIndices ? m_pIndices[uFirstIndex + i] : i + uFirstIndex;
        pVertex->x = m_pPositions[uVertex].x;
        pVertex->y = m_pPositions[uVertex].y;
        pVertex->z = m_pPositions[uVertex].z;
        pVertex->dwDiffuse = pDiffuse[uDiffuseStride * uVertex];
        pVertex->uv = m_pTextureCoordinates[uVertex];
    }
}

// 0x7FF4E0E9FA8 CHw3DGeometryRenderer::SendDeviceState
void CHw3DGeometryRenderer::SendDeviceState(bool, CD3DDeviceLevel1 *pDevice, const CHwD3DVertexBuffer *,
                                            const CHwD3DIndexBuffer *)
{
    ID3D10InputLayout *pLayout = pDevice->GetInputLayout(GetVertexType());
    CHwRenderStateManager *pManager = pDevice->GetRenderStateManager();
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);
}

// 0x7FF4E0EA38C CHw3DGeometryRenderer::PrepareIndexed
// The first call copies all the vertices into the vertex buffer (they fit); each call then copies the next chunk of
// indices. The chunk size is the index buffer's free space counted in 32-byte elements (the binary passes the
// vertex size to the index buffer's locator).
HRESULT CHw3DGeometryRenderer::PrepareIndexed(UINT *const puBaseVertex, UINT *const puStartIndex,
                                              UINT *const pcTriangles, bool *const pfDraw,
                                              CHwD3DVertexBuffer *pVertexBuffer, CHwD3DIndexBuffer *pIndexBuffer)
{
    HRESULT hr = S_OK;
    void *pvData = nullptr;
    *pfDraw = true;

    if (m_cIndicesDone == 0)
    {
        hr = pVertexBuffer->Lock(m_cVertices, sizeof(Mesh3DVertex), &pvData, puBaseVertex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 769);
            goto Cleanup;
        }
        CopyVerticesIntoBuffer(pvData, m_cVertices);
    }

    {
        UINT cIndices = pIndexBuffer->GetNextUsableNumberOfElements(sizeof(Mesh3DVertex));
        UINT cLeft = m_cIndices - m_cIndicesDone;
        if (cIndices > cLeft)
        {
            cIndices = cLeft;
            if (cLeft == 0)
            {
                *pfDraw = false;
                goto Cleanup;
            }
        }
        hr = pIndexBuffer->CopyFromInputBuffer(m_pIndices + m_cIndicesDone, cIndices, puStartIndex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 811);
            goto Cleanup;
        }
        m_cIndicesDone += cIndices;
        *pcTriangles = cIndices / 3;
    }

Cleanup:
    if (pVertexBuffer->IsLocked())
        pVertexBuffer->Unlock(m_cVertices);
    return hr;
}

// 0x7FF4E1579E8 CHw3DGeometryRenderer::PrepareNonIndexed
// Each call expands the next chunk of indices (or vertices) into the vertex buffer.
HRESULT CHw3DGeometryRenderer::PrepareNonIndexed(UINT *const puStartVertex, UINT *const pcTriangles,
                                                 bool *const pfDraw, CHwD3DVertexBuffer *pVertexBuffer)
{
    HRESULT hr = S_OK;
    void *pvData = nullptr;
    *pfDraw = true;

    UINT cVertices = pVertexBuffer->GetNextUsableNumberOfElements(sizeof(Mesh3DVertex));
    UINT cLeft = m_cIndices - m_cIndicesDone;
    if (cVertices > cLeft)
    {
        cVertices = cLeft;
        if (cLeft == 0)
        {
            *pfDraw = false;
            goto Cleanup;
        }
    }
    hr = pVertexBuffer->Lock(cVertices, sizeof(Mesh3DVertex), &pvData, puStartVertex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 884);
        goto Cleanup;
    }
    CopyIndexOrderedVerticesIntoBuffer(pvData, m_cIndicesDone, cVertices);
    m_cIndicesDone += cVertices;
    *pcTriangles = cVertices / 3;

Cleanup:
    if (pVertexBuffer->IsLocked())
        pVertexBuffer->Unlock(cVertices);
    return hr;
}

// 0x7FF4E0EAA68 CHw3DGeometryRenderer::Render
// A mesh whose vertices fit the dynamic vertex buffer and that has indices is drawn indexed; any other is expanded.
HRESULT CHw3DGeometryRenderer::Render(const CMILMesh3D *pMesh, const DWORD &dwDiffuse, CD3DDeviceLevel1 *pDevice)
{
    HRESULT hr;
    const IMILMesh3D *pIMesh = static_cast<const IMILMesh3D *>(pMesh);
    m_dwDiffuse = dwDiffuse;
    CHwD3DVertexBuffer *pVertexBuffer = pDevice->GetDynamicVertexBuffer();
    CHwD3DIndexBuffer *pIndexBuffer = pDevice->GetDynamicIndexBuffer();
    UINT cMaxVertices = pVertexBuffer->GetBufferSize() >> 5;
    bool fIndexed = pIMesh->GetNumVertices() <= cMaxVertices && pMesh->m_cIndices != 0;

    const D2DVector3 *pPositions;
    const UINT *pIndices;
    const D2DVector2 *pTextureCoordinates;
    const DWORD *pDiffuse;
    size_t cb;
    pIMesh->GetPositions(pPositions, cb);
    pIMesh->GetIndices(pIndices, cb);
    pIMesh->GetTextureCoordinates(pTextureCoordinates, cb);
    pIMesh->GetBlendColors(pDiffuse, cb);
    UINT cIndices = pMesh->m_cIndices;
    if (cIndices == 0)
        cIndices = pIMesh->GetNumVertices();
    SetArrays(pPositions, pDiffuse, pTextureCoordinates, pIMesh->GetNumVertices(), pIndices, cIndices);
    SendDeviceState(fIndexed, pDevice, pVertexBuffer, pIndexBuffer);

    CHwRenderStateManager *pManager = pDevice->GetRenderStateManager();
    UINT uFirst, uStartIndex, cTriangles;
    bool fDraw;
    if (fIndexed)
    {
        for (;;)
        {
            hr = PrepareIndexed(&uFirst, &uStartIndex, &cTriangles, &fDraw, pVertexBuffer, pIndexBuffer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1232);
                return hr;
            }
            if (!fDraw)
                return hr;
            if (!(pManager->GetStreamSource() == pVertexBuffer->GetStreamSourceState()))
                pManager->ForceSetStreamSource(&pVertexBuffer->GetStreamSourceState());
            if (!(pManager->GetIndices() == pIndexBuffer->GetIndicesState()))
                pManager->ForceSetIndices(&pIndexBuffer->GetIndicesState());
            hr = pDevice->DrawIndexedTriangleList(uFirst, uStartIndex, cTriangles);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1255);
                return hr;
            }
        }
    }
    else
    {
        for (;;)
        {
            hr = PrepareNonIndexed(&uFirst, &cTriangles, &fDraw, pVertexBuffer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1268);
                return hr;
            }
            if (!fDraw)
                return hr;
            if (!(pManager->GetStreamSource() == pVertexBuffer->GetStreamSourceState()))
                pManager->ForceSetStreamSource(&pVertexBuffer->GetStreamSourceState());
            pDevice->DrawTriangleList(uFirst, cTriangles);
        }
    }
}

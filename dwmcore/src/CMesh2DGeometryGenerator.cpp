// docs/CMesh2DGeometryGenerator.md

#include "CMesh2DGeometryGenerator.h"
#include "CD3DDeviceLevel1.h"
#include "CHwColorComponentSource.h"
#include "CHwPipelineBuilder.h"
#include "CMilGeometry2DDuce.h"
#include "Instrumentation.h"

// 0x7FF4E0D4A74 CMesh2DGeometryGenerator::CMesh2DGeometryGenerator
CMesh2DGeometryGenerator::CMesh2DGeometryGenerator(CD3DDeviceLevel1 *pDevice, CMilGeometry2DDuce *pGeometry,
                                                   const MILMatrix3x2 *pMatrix)
    : m_pDevice(pDevice), m_pGeometry(pGeometry), m_pMatrix(pMatrix)
{
}

// 0x7FF4E0D4004 CMesh2DGeometryGenerator::GetPerVertexDataType
void CMesh2DGeometryGenerator::GetPerVertexDataType(ULONG &vertexType) const
{
    vertexType = 267;
}

// 0x7FF4E0D4A94 CMesh2DGeometryGenerator::SendGeometry
HRESULT CMesh2DGeometryGenerator::SendGeometry(IGeometrySink *pSink)
{
    const MilVertexXYZDUV2 *pVertices = nullptr;
    const UINT *pIndices = nullptr;
    UINT cVertices = 0;
    UINT cIndices = 0;
    HRESULT hr = m_pGeometry->GetMeshData(&pVertices, &cVertices, &pIndices, &cIndices);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 88);
        return hr;
    }
    hr = pSink->AddIndexedVertices(cVertices, pVertices, 32, 779, cIndices, pIndices);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 102);
        return hr;
    }
    pSink->SetTransformMapping(*m_pMatrix);
    return hr;
}

// 0x7FF4E0D4BD4 CMesh2DGeometryGenerator::SendGeometryModifiers
HRESULT CMesh2DGeometryGenerator::SendGeometryModifiers(CHwPipelineBuilder *pBuilder)
{
    CHwColorComponentSource *pSource = nullptr;
    m_pDevice->GetColorComponentSource(&pSource);
    HRESULT hr = pBuilder->Mul_BlendColors(pSource);
    if (FAILED(hr))
        DoStackCapture(hr, 131);
    if (pSource)
        pSource->Release();
    return hr;
}

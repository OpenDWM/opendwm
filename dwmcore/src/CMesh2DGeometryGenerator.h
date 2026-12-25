#pragma once

// docs/CMesh2DGeometryGenerator.md: the vertices of a mesh geometry for the pipeline, multiplied by the blended colour
// (CHwSurfaceRenderTarget::DrawMesh2D, on the stack).

#include "CFillTessellator.h"
#include "WPF.h"

class CD3DDeviceLevel1;
class CMilGeometry2DDuce;
class MILMatrix3x2;

class CMesh2DGeometryGenerator : public IGeometryGenerator
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    CMesh2DGeometryGenerator(CD3DDeviceLevel1 *pDevice, CMilGeometry2DDuce *pGeometry, const MILMatrix3x2 *pMatrix);
    virtual ~CMesh2DGeometryGenerator() {}                                      // +0x18 0x7FF4E15FC4C

    void GetPerVertexDataType(ULONG &vertexType) const override;                // +0x00
    HRESULT SendGeometry(IGeometrySink *pSink) override;                        // +0x08
    HRESULT SendGeometryModifiers(CHwPipelineBuilder *pBuilder) override;       // +0x10

    CD3DDeviceLevel1 *m_pDevice;            // +0x08
    CMilGeometry2DDuce *m_pGeometry;        // +0x10
    const MILMatrix3x2 *m_pMatrix;          // +0x18
};
static_assert(sizeof(CMesh2DGeometryGenerator) == 0x20, "CMesh2DGeometryGenerator layout");

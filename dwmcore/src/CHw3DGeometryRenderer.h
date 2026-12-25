#pragma once

// docs/CHw3DGeometryRenderer.md: the geometry generator of a 3-D mesh (CHwShader::ShaderDrawMesh3D): it sends no
// geometry to a vertex builder, but copies the mesh's vertices (XYZDUV2, 32 bytes) and indices straight into the
// device's dynamic buffers and draws them in chunks. Constructed on the stack, once per pass.

#include "CFillTessellator.h"
#include "CMILRefCountBase.h"
#include "CHwSurfaceRenderTargetSharedData.h"

class CD3DDeviceLevel1;
class CHwD3DVertexBuffer;
class CHwD3DIndexBuffer;
class CMILMesh3D;
struct D2DVector2;
struct D2DVector3;

class CHw3DGeometryRenderer : public IGeometryGenerator, public CMILRefCountBase
{
public:
    CHw3DGeometryRenderer(CD3DDeviceLevel1 *const pDevice, bool fUseDiffuse);

    // IGeometryGenerator (vtable 0x7FF4E17A9A0); CMILRefCountBase (0x7FF4E175A40).
    void GetPerVertexDataType(ULONG &vertexType) const override;
    HRESULT SendGeometry(IGeometrySink *pSink) override;
    HRESULT SendGeometryModifiers(CHwPipelineBuilder *pBuilder) override;

    HRESULT Render(const CMILMesh3D *pMesh, const DWORD &dwDiffuse, CD3DDeviceLevel1 *pDevice);

    // The vertex type of the copied vertices (folded with a function returning 0, 0x7FF4E0B44A8).
    static VertexType::Enum GetVertexType() { return VertexType::XYZDUV2; }

private:
    void SetArrays(const D2DVector3 *pPositions, const DWORD *pDiffuse, const D2DVector2 *pTextureCoordinates,
                   UINT cVertices, const UINT *pIndices, UINT cIndices);
    void CopyVerticesIntoBuffer(void *const pvBuffer, UINT cVertices);
    void CopyIndexOrderedVerticesIntoBuffer(void *const pvBuffer, UINT uFirstIndex, UINT cVertices);
    void SendDeviceState(bool fIndexed, CD3DDeviceLevel1 *pDevice, const CHwD3DVertexBuffer *pVertexBuffer,
                         const CHwD3DIndexBuffer *pIndexBuffer);
    HRESULT PrepareIndexed(UINT *const puBaseVertex, UINT *const puStartIndex, UINT *const pcTriangles,
                           bool *const pfDraw, CHwD3DVertexBuffer *pVertexBuffer, CHwD3DIndexBuffer *pIndexBuffer);
    HRESULT PrepareNonIndexed(UINT *const puStartVertex, UINT *const pcTriangles, bool *const pfDraw,
                              CHwD3DVertexBuffer *pVertexBuffer);

public:
    const D2DVector3 *m_pPositions;             // +0x18
    const DWORD *m_pDiffuse;                    // +0x20 the mesh's blend colours (may be NULL)
    const D2DVector2 *m_pTextureCoordinates;    // +0x28
    const UINT *m_pIndices;                     // +0x30
    CD3DDeviceLevel1 *m_pDevice;                // +0x38
    DWORD m_dwDiffuse;                          // +0x40 the colour of the vertices without blend colours
    UINT m_cVertices;                           // +0x44
    UINT m_cIndices;                            // +0x48 (the vertex count for a mesh without indices)
    UINT m_cIndicesDone;                        // +0x4C indices (or vertices) drawn so far
    bool m_fUseDiffuse;                         // +0x50 the mesh has blend colours
};
static_assert(offsetof(CHw3DGeometryRenderer, m_pPositions) == 0x18, "CHw3DGeometryRenderer layout");
static_assert(offsetof(CHw3DGeometryRenderer, m_pDevice) == 0x38, "CHw3DGeometryRenderer layout");
static_assert(offsetof(CHw3DGeometryRenderer, m_fUseDiffuse) == 0x50, "CHw3DGeometryRenderer layout");
static_assert(sizeof(CHw3DGeometryRenderer) == 0x58, "CHw3DGeometryRenderer layout");

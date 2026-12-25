#pragma once

// docs/PrimitiveMesh.md: OpenDWM (docs/dcomp-plan.md D7c-edges; not in the original). A DirectComposition primitive's
// rectangle as 10240's compositor meshes it (CDrawListPrimitiveBuilder::AppendRect 0x180016A30, Mesh::
// CreateRectangleMesh 0x180019EC4, Mesh::GenerateGridAntialiasBorder 0x180018590): each edge antialiased, moved or left
// as its edge flag says, the texture coordinates computed and clamped per vertex. The render targets fill it through
// Windows 7's pipeline, as DrawMesh2D fills a mesh: the vertices' coverage multiplies the brush, the brush samples its
// bitmap at the vertices' coordinates (FillPrimitiveMesh).

#include "milcore.h"
#include "CFillTessellator.h"
#include "TMilRect.h"

class CBaseMatrix;
class CBrushRealizer;
struct CContextState;
class CD3DDeviceLevel1;
class MILMatrix3x2;
struct IRenderTargetInternal;

struct PrimitiveMesh
{
    static const UINT c_cMaxVertices = 8;       // the four corners, and the outer ring of the antialiased edges
    static const UINT c_cMaxIndices = 30;       // two triangles inside, two on each antialiased edge

    // The vertices in the world's space: (x, y), z 0.5, the coverage as the diffuse colour (white inside, transparent
    // on the outer ring), (u, v) the texture coordinates SetTextureCoordinates gave (0 before).
    MilVertexXYZDUV2 rgVertices[c_cMaxVertices];
    float rgLocal[c_cMaxVertices][2];           // each vertex in the primitive's space
    UINT rgIndices[c_cMaxIndices];
    UINT cVertices;
    UINT cIndices;

    // The rectangle rc of the primitive's space, which matrix {m11, m12, m21, m22, dx, dy} takes to the world's (row
    // vectors, as D2D's), with its D2D1_EDGE_FLAGS (a byte per edge: top, right, bottom, left; 0 aliased, 1 its inner
    // half, 2 its outer half, 3 both). The edges move by half a device pixel, as worldToDevice scales the rectangle's
    // axes. False: nothing to draw (an empty rectangle, a singular matrix, or an axis the device sees at no size).
    bool Build(const CMilRectF &rc, const float (&matrix)[6], UINT edgeFlags, const CBaseMatrix &worldToDevice);

    // Each vertex's (u, v): the layer's 3x2 map from the primitive's space to 0..1 (u = x m0 + y m2 + m4,
    // v = x m1 + y m3 + m5), clamped to its clamp rectangle (m6..m9: left, top, right, bottom) unless that is
    // 0, 0, 1, 1, then scaled to a bitmap of width x height: its pixels, as the pipeline samples a mesh's bitmap.
    void SetTextureCoordinates(const float (&map)[10], UINT width, UINT height);

    // Every vertex at full coverage: the mesh's area as it is, its outer ring included, its edges not ramped.
    void SetCoverageFull();

    // The vertices' bounds in the world's space, and in the bitmap's pixels.
    void GetBounds(CMilRectF *prc) const;
    void GetTextureBounds(CMilRectF *prc) const;
};

// A span of prebuilt indexed vertices (either one PrimitiveMesh or a batched run of many sharing pipeline state),
// with the bounding box of their texture coordinates in bitmap pixels.
struct PrimitiveMeshSpan
{
    const MilVertexXYZDUV2 *pVertices;
    UINT cVertices;
    const UINT *pIndices;
    UINT cIndices;
    CMilRectF rcTexture;
};

// The pipeline's geometry for a mesh or batch (CHwSurfaceRenderTarget::FillPrimitiveMeshSpan, on the stack): the
// vertices as they are, their (x, y) through the world-to-device transform, the brush times their diffuse colour
// (CMesh2DGeometryGenerator's way, with the vertices kept by the caller).
class CPrimitiveMeshGenerator : public IGeometryGenerator
{
public:
    CPrimitiveMeshGenerator(CD3DDeviceLevel1 *pDevice, const PrimitiveMesh &mesh, const MILMatrix3x2 &worldToDevice)
        : m_pDevice(pDevice), m_pVertices(mesh.rgVertices), m_cVertices(mesh.cVertices), m_pIndices(mesh.rgIndices),
          m_cIndices(mesh.cIndices), m_worldToDevice(worldToDevice)
    {
    }
    CPrimitiveMeshGenerator(CD3DDeviceLevel1 *pDevice, const PrimitiveMeshSpan &span, const MILMatrix3x2 &worldToDevice)
        : m_pDevice(pDevice), m_pVertices(span.pVertices), m_cVertices(span.cVertices), m_pIndices(span.pIndices),
          m_cIndices(span.cIndices), m_worldToDevice(worldToDevice)
    {
    }

    void GetPerVertexDataType(ULONG &vertexType) const override;
    HRESULT SendGeometry(IGeometrySink *pSink) override;
    HRESULT SendGeometryModifiers(CHwPipelineBuilder *pBuilder) override;

private:
    CD3DDeviceLevel1 *m_pDevice;
    const MilVertexXYZDUV2 *m_pVertices;
    UINT m_cVertices;
    const UINT *m_pIndices;
    UINT m_cIndices;
    const MILMatrix3x2 &m_worldToDevice;
};

// The mesh (or batched span) filled on every device target pTarget stands for: a meta target's sub-targets
// (CMetaRenderTarget), or a hardware target itself (CHwSurfaceRenderTarget). A target that draws nothing (the bounds
// pass, a dummy) ignores it.
HRESULT FillPrimitiveMesh(IRenderTargetInternal *pTarget, CContextState *pContextState, const PrimitiveMesh &mesh,
                          CBrushRealizer *pFill);
HRESULT FillPrimitiveMeshSpan(IRenderTargetInternal *pTarget, CContextState *pContextState, const PrimitiveMeshSpan &span,
                              CBrushRealizer *pFill);

// docs/PrimitiveMesh.md (OpenDWM)

#include "PrimitiveMesh.h"

#include <math.h>
#include <string.h>

#include "CBaseMatrix.h"
#include "CD3DDeviceLevel1.h"
#include "CHwColorComponentSource.h"
#include "CHwPipelineBuilder.h"
#include "CHwSurfaceRenderTarget.h"
#include "CHwVertexBuffer.h"
#include "CMetaRenderTarget.h"
#include "IGeometrySink.h"
#include "Instrumentation.h"
#include "MILMatrix3x2.h"

namespace
{
// 10240's edges in its order (Mesh +88 to +100, Mesh::GenerateGridAntialiasBorder 0x180018590): the corner each starts
// and ends at (the 2x2 grid's corners: 0 top left, 1 top right, 2 bottom left, 3 bottom right; the edges run around it
// clockwise), its axis (0 x, 1 y), the direction into the rectangle along it, and its byte of D2D1_EDGE_FLAGS (Mesh::
// ComputeAntialiasBorderFlags 0x180084668; CDrawListPrimitiveBuilder::CalcClippedRectEdgeFlags 0x1800184AC tells the
// bytes apart: top, right, bottom, left).
struct Edge
{
    UINT iStart;
    UINT iEnd;
    UINT axis;
    float inward;
    UINT shift;
};
const Edge c_rgEdges[4] = {
    {2, 0, 0, 1.0f, 24},    // left
    {0, 1, 1, 1.0f, 0},     // top
    {1, 3, 0, -1.0f, 8},    // right
    {3, 2, 1, -1.0f, 16},   // bottom
};

const UINT c_flagInner = 1;             // an edge flag's inner half of the antialiasing ramp
const UINT c_flagOuter = 2;             // its outer half
const UINT c_flagBoth = 3;
const UINT c_noVertex = 0xFFFFFFFF;
const DWORD c_coverageFull = 0xFFFFFFFF;    // the diffuse colour the brush is multiplied by: white, premultiplied
const DWORD c_coverageNone = 0;

// Grows *prc to take in (x, y); the first point sets it.
void TakeIn(CMilRectF *prc, float x, float y, bool fFirst)
{
    if (fFirst || x < prc->left)
        prc->left = x;
    if (fFirst || y < prc->top)
        prc->top = y;
    if (fFirst || x > prc->right)
        prc->right = x;
    if (fFirst || y > prc->bottom)
        prc->bottom = y;
}
}

// 10240 meshes the rectangle in a space where the primitive's matrix has lost its scale (AppendRect: the matrix
// decomposed into its rows' lengths and the rest, D2DMatrixHelper::DecomposeMatrixIntoScaleAndRemaining 0x18012546C),
// with the realization's scale applied (CDrawListPrimitive::Create 0x180045620), so that its half-pixel offsets are half
// a device pixel along the unit directions of the rectangle's axes. Ours makes the same offsets in the primitive's space:
// half a pixel over the device length of the primitive's unit x, and of its unit y. The mesh (Mesh::CreateRectangleMesh
// 0x180019EC4, a 2x2 grid for a rectangle, then GenerateGridAntialiasBorder):
// - the outer ring: an edge antialiased on both halves, or the one after it, adds a transparent copy of its first corner
//   as it was, moved out along its own axis when the edge has its outer half, and along the previous edge's axis when
//   that has a flag: out for its outer half, in for its inner half alone;
// - the corners: each edge with a flag moves its two corners along its axis, in when it has its inner half, out for the
//   outer half alone (OffsetBaseVertices 0x18001A41C);
// - the triangles: the corners' quad, and for each edge antialiased on both halves the quad from its corners out to its
//   ring vertex and the next one, unless those two are at one place.
// 10240's extra splits of a grid (a nine-grid's) never apply to a primitive's rectangle: AppendRect gives its mesh no
// texture of its own.
bool PrimitiveMesh::Build(const CMilRectF &rc, const float (&m)[6], UINT edgeFlags, const CBaseMatrix &worldToDevice)
{
    cVertices = 0;
    cIndices = 0;
    const float *w = worldToDevice.m;
    const float xx = m[0] * w[0] + m[1] * w[4];
    const float xy = m[0] * w[1] + m[1] * w[5];
    const float yx = m[2] * w[0] + m[3] * w[4];
    const float yy = m[2] * w[1] + m[3] * w[5];
    const float sx = sqrtf(xx * xx + xy * xy);
    const float sy = sqrtf(yx * yx + yy * yy);
    if (!(rc.right > rc.left) || !(rc.bottom > rc.top) || !(m[0] * m[3] - m[1] * m[2] != 0.0f) || !(sx > 0.0f) ||
        !(sy > 0.0f))
        return false;
    const float rgHalf[2] = {0.5f / sx, 0.5f / sy};

    const float rgCorners[4][2] = {{rc.left, rc.top}, {rc.right, rc.top}, {rc.left, rc.bottom}, {rc.right, rc.bottom}};
    UINT rgFlags[4];
    for (UINT e = 0; e < 4; ++e)
        rgFlags[e] = (edgeFlags >> c_rgEdges[e].shift) & c_flagBoth;
    DWORD rgCoverage[c_cMaxVertices];
    for (UINT i = 0; i < 4; ++i)
    {
        rgLocal[i][0] = rgCorners[i][0];
        rgLocal[i][1] = rgCorners[i][1];
        rgCoverage[i] = c_coverageFull;
    }
    cVertices = 4;

    UINT rgRing[4];
    for (UINT e = 0; e < 4; ++e)
    {
        const Edge &edge = c_rgEdges[e];
        const UINT ePrevious = (e + 3) & 3;
        const Edge &previous = c_rgEdges[ePrevious];
        rgRing[e] = c_noVertex;
        if (rgFlags[e] != c_flagBoth && rgFlags[ePrevious] != c_flagBoth)
            continue;
        float *p = rgLocal[cVertices];
        p[0] = rgCorners[edge.iStart][0];
        p[1] = rgCorners[edge.iStart][1];
        if (rgFlags[e] & c_flagOuter)
            p[edge.axis] -= edge.inward * rgHalf[edge.axis];
        if (rgFlags[ePrevious])
            p[previous.axis] += (rgFlags[ePrevious] & c_flagOuter ? -previous.inward : previous.inward) *
                                rgHalf[previous.axis];
        rgCoverage[cVertices] = c_coverageNone;
        rgRing[e] = cVertices++;
    }

    for (UINT e = 0; e < 4; ++e)
    {
        const Edge &edge = c_rgEdges[e];
        if (!rgFlags[e])
            continue;
        const float d = (rgFlags[e] & c_flagInner ? edge.inward : -edge.inward) * rgHalf[edge.axis];
        rgLocal[edge.iStart][edge.axis] += d;
        rgLocal[edge.iEnd][edge.axis] += d;
    }

    static const UINT c_rgInside[6] = {0, 1, 2, 2, 1, 3};
    memcpy(rgIndices, c_rgInside, sizeof(c_rgInside));
    cIndices = 6;
    for (UINT e = 0; e < 4; ++e)
    {
        if (rgFlags[e] != c_flagBoth)
            continue;
        const Edge &edge = c_rgEdges[e];
        const UINT a = rgRing[e];
        const UINT b = rgRing[(e + 1) & 3];
        if (rgLocal[a][0] == rgLocal[b][0] && rgLocal[a][1] == rgLocal[b][1])
            continue;
        const UINT rgQuad[6] = {a, b, edge.iEnd, a, edge.iEnd, edge.iStart};
        memcpy(rgIndices + cIndices, rgQuad, sizeof(rgQuad));
        cIndices += 6;
    }

    for (UINT i = 0; i < cVertices; ++i)
    {
        const float x = rgLocal[i][0];
        const float y = rgLocal[i][1];
        MilVertexXYZDUV2 &vertex = rgVertices[i];
        vertex.x = x * m[0] + y * m[2] + m[4];
        vertex.y = x * m[1] + y * m[3] + m[5];
        vertex.z = 0.5f;
        vertex.diffuse = rgCoverage[i];
        vertex.u = 0.0f;
        vertex.v = 0.0f;
        vertex.u2 = 0.0f;
        vertex.v2 = 0.0f;
    }
    return true;
}

// 10240's AppendRect (0x180016A30) computes each vertex's coordinates of the layer's surface and mask from its place in
// the primitive's space, and clamps them to the layer's clamp rectangle unless that is the whole of 0..1.
void PrimitiveMesh::SetTextureCoordinates(const float (&map)[10], UINT width, UINT height)
{
    const bool fClamp = map[6] != 0.0f || map[7] != 0.0f || map[8] != 1.0f || map[9] != 1.0f;
    for (UINT i = 0; i < cVertices; ++i)
    {
        const float x = rgLocal[i][0];
        const float y = rgLocal[i][1];
        float u = x * map[0] + y * map[2] + map[4];
        float v = x * map[1] + y * map[3] + map[5];
        if (fClamp)
        {
            if (u > map[8])
                u = map[8];
            else if (u < map[6])
                u = map[6];
            if (v > map[9])
                v = map[9];
            else if (v < map[7])
                v = map[7];
        }
        rgVertices[i].u = u * static_cast<float>(width);
        rgVertices[i].v = v * static_cast<float>(height);
    }
}

void PrimitiveMesh::SetCoverageFull()
{
    for (UINT i = 0; i < cVertices; ++i)
        rgVertices[i].diffuse = c_coverageFull;
}

void PrimitiveMesh::GetBounds(CMilRectF *prc) const
{
    *prc = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    for (UINT i = 0; i < cVertices; ++i)
        TakeIn(prc, rgVertices[i].x, rgVertices[i].y, i == 0);
}

void PrimitiveMesh::GetTextureBounds(CMilRectF *prc) const
{
    *prc = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    for (UINT i = 0; i < cVertices; ++i)
        TakeIn(prc, rgVertices[i].u, rgVertices[i].v, i == 0);
}

void CPrimitiveMeshGenerator::GetPerVertexDataType(ULONG &vertexType) const
{
    vertexType = MILVFAttrXYZ | MILVFAttrDiffuse | MILVFAttrUV1;    // DrawMesh2D's
}

HRESULT CPrimitiveMeshGenerator::SendGeometry(IGeometrySink *pSink)
{
    const DWORD c_mesh2DVertexFormat = 779;     // what CMesh2DGeometryGenerator::SendGeometry passes (not read)
    HRESULT hr = pSink->AddIndexedVertices(m_cVertices, m_pVertices, sizeof(MilVertexXYZDUV2),
                                           c_mesh2DVertexFormat, m_cIndices, m_pIndices);
    if (FAILED(hr))
        return TraceHR(hr, 42501);
    pSink->SetTransformMapping(m_worldToDevice);
    return hr;
}

HRESULT CPrimitiveMeshGenerator::SendGeometryModifiers(CHwPipelineBuilder *pBuilder)
{
    CHwColorComponentSource *pSource = nullptr;
    m_pDevice->GetColorComponentSource(&pSource);
    HRESULT hr = pBuilder->Mul_BlendColors(pSource);
    if (pSource)
        pSource->Release();
    return TraceHR(hr, 42502);
}

// Render targets are meta targets (GetMetaRenderTarget), hardware targets (CHwSurfaceRenderTarget, the only
// CBaseRenderTarget, whose GetType is 1024), or targets that draw nothing (the bounds pass's, 256; the dummy, 512), as
// DrawFilterEffectPass tells them apart.
HRESULT FillPrimitiveMeshSpan(IRenderTargetInternal *pTarget, CContextState *pContextState, const PrimitiveMeshSpan &span,
                              CBrushRealizer *pFill)
{
    const DWORD c_typeBaseRenderTarget = 1024;
    if (CMetaRenderTarget *pMeta = pTarget->GetMetaRenderTarget())
        return pMeta->FillPrimitiveMeshSpan(pContextState, span, pFill);
    if (pTarget->GetType() == c_typeBaseRenderTarget)
        return static_cast<CHwSurfaceRenderTarget *>(static_cast<CBaseRenderTarget *>(pTarget))
            ->FillPrimitiveMeshSpan(pContextState, span, pFill);
    return S_OK;
}

HRESULT FillPrimitiveMesh(IRenderTargetInternal *pTarget, CContextState *pContextState, const PrimitiveMesh &mesh,
                          CBrushRealizer *pFill)
{
    PrimitiveMeshSpan span;
    span.pVertices = mesh.rgVertices;
    span.cVertices = mesh.cVertices;
    span.pIndices = mesh.rgIndices;
    span.cIndices = mesh.cIndices;
    mesh.GetTextureBounds(&span.rcTexture);
    return FillPrimitiveMeshSpan(pTarget, pContextState, span, pFill);
}

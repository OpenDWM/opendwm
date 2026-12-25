#pragma once

// docs/CHwTVertexBuffer.md: the device's CPU-side vertex accumulators (two instances, embedded in CD3DDeviceLevel1:
// XYZDUV2 at +0x1368, XYZDUV8 at +0x1408) and their builders. A builder collects the tessellators' triangles,
// parallelograms and lines as staged vertices (x, y and a coverage in the diffuse slot), then expands them in place
// into the vertex format the shaders take, and draws them through the device's dynamic buffer.

#include "CHwVertexBuffer.h"
#include "CHwTVertexMappings.h"
#include "TriangleWaffler.h"

class CBufferDispenser;

// The lines of the waffle pipeline's last stage (the vertex buffer).
template <typename T>
class ILineSink
{
public:
    virtual HRESULT AddLine(const T &p0, const T &p1) = 0;     // +0x00
};

// The two vertex formats (the input layouts 0 and 2 of g_rgVertexTypeInputLayouts). Staged vertices use the same
// layout with the coverage (a float) in the diffuse slot.
struct CD3DVertexXYZDUV2
{
    static const UINT c_cUV = 2;
    static const int c_vertexType = 0;      // VertexType::XYZDUV2

    float X, Y, Z;              // +0x00
    DWORD Diffuse;              // +0x0C B, G, R, A (premultiplied)
    float UV[c_cUV][2];         // +0x10
};
static_assert(sizeof(CD3DVertexXYZDUV2) == 0x20, "CD3DVertexXYZDUV2 layout");

struct CD3DVertexXYZDUV8
{
    static const UINT c_cUV = 8;
    static const int c_vertexType = 2;      // VertexType::XYZDUV8

    float X, Y, Z;              // +0x00
    DWORD Diffuse;              // +0x0C
    float UV[c_cUV][2];         // +0x10
};
static_assert(sizeof(CD3DVertexXYZDUV8) == 0x50, "CD3DVertexXYZDUV8 layout");

template <class TVertex>
class CHwTVertexBuffer : public CHwVertexBuffer, public ITriangleSink<PointXYA>, public ILineSink<PointXYA>
{
public:
    class Builder;

    CHwTVertexBuffer() {}

    // CHwVertexBuffer
    void SendVertexFormat(CD3DDeviceLevel1 *pDevice) const override;
    HRESULT DrawPrimitive(CD3DDeviceLevel1 *pDevice) const override;
    BOOL IsEmpty() const override;

    // ITriangleSink<PointXYA> (the last stage of the waffle pipeline) and ILineSink<PointXYA>.
    HRESULT AddTriangle(const PointXYA &v0, const PointXYA &v1, const PointXYA &v2) override;
    HRESULT AddLine(const PointXYA &v0, const PointXYA &v1) override;

    HRESULT AddLineAsTriangleStrip(const TVertex *pBegin, const TVertex *pEnd);

private:
    friend class Builder;

    friend struct DeviceTestAccess;     // tests/DeviceDiffTests.cpp

    void Reset(Builder *pBuilder)
    {
        m_rgIndices.SetCount(0);
        m_rgVerticesTriStrip.SetCount(0);
        m_rgVerticesLineList.SetCount(0);
        m_rgVerticesTriList.SetCount(0);
        m_pBuilder = pBuilder;
    }

    // Each grows by whole primitives (inlined in the binary at every use).
    HRESULT AddVertices(DynArray<TVertex, 1> &rg, UINT cVertices, TVertex **ppVertices, UINT line);

    DynArray<TVertex, 1> m_rgVerticesTriList;       // +0x40 TRIANGLELIST
    DynArray<TVertex, 1> m_rgVerticesTriStrip;      // +0x60 TRIANGLESTRIP, drawn from the second vertex
    DynArray<TVertex, 1> m_rgVerticesLineList;      // +0x80 LINELIST
};

template <class TVertex>
class CHwTVertexBuffer<TVertex>::Builder : public CHwVertexBuffer::Builder
{
public:
    static HRESULT Create(CHwTVertexBuffer<TVertex> *pVertexBuffer, MilVertexFormat mvfIn, MilVertexFormat mvfOut,
                          MilVertexFormatAttribute mvfaAntiAliasScaleLocation, CBufferDispenser *pBufferDispenser,
                          Builder **ppBuilder);
    static MilVertexFormat GetOutVertexFormat();

    // IGeometrySink
    HRESULT AddIndexedVertices(UINT cVertices, const void *pVertexBuffer, UINT cbVertexStride, DWORD vertexFormat,
                               UINT cIndices, const UINT *puIndexBuffer) override;
    void SetTransformMapping(const MILMatrix3x2 &mat2DTransform) override;
    HRESULT AddTriangle(MilPoint2F *pPoints) override;
    HRESULT AddParallelogram(const MilPoint2F *pPoints) override;

    // CHwVertexBuffer::Builder
    BOOL IsEmpty() override;
    HRESULT DrawPrimitive(CD3DDeviceLevel1 *pDevice) override;
    HRESULT SetConstantMapping(MilVertexFormatAttribute mvfaDestination, const CHwConstantColorSource *pSource) override;
    HRESULT SetTextureMapping(DWORD dwStage, DWORD dwSourceCoordIndex,
                              const MILMatrix3x2 *pmatDevicePointToTextureUV) override;
    HRESULT SetWaffling(DWORD dwStage, const CMilPointAndSizeF *pSubrect, WaffleModeFlags mode) override;
    HRESULT FinalizeMappings() override;
    void SetOutsideBounds(const CMILSurfaceRect *prcBounds, bool fNeedInside) override;
    bool HasOutsideBounds() const override;
    HRESULT BeginBuilding() override;
    HRESULT EndBuilding(CHwVertexBuffer **ppVertexBuffer) override;
    int GetVertexType() const override { return TVertex::c_vertexType; }
    HRESULT FlushInternal(CHwVertexBuffer **ppVertexBuffer) override;

    float OutsideBottom() const { return (float)m_rcOutsideBounds.bottom; }

private:
    friend struct DeviceTestAccess;     // tests/DeviceDiffTests.cpp

    typedef void (Builder::*PFNExpandVertices)(UINT uCount, TVertex *rgVertices);

    explicit Builder(CHwTVertexBuffer<TVertex> *pVertexBuffer);

    void SetupConverter(MilVertexFormat mvfIn, MilVertexFormat mvfOut, MilVertexFormatAttribute mvfaAntiAliasScaleLocation);
    void ExpandVertices();
    template <MilVertexFormat mvfGenerate, DWORD mvfaScaleByFalloff>
    void ExpandVerticesFast(UINT uCount, TVertex *rgVertices);
    void ExpandVerticesGeneral(UINT uCount, TVertex *rgVertices);
    void TransferAndExpandVerticesGeneral(UINT uCount, const TVertex *rgInputVertices, TVertex *rgOutputVertices,
                                          bool fTransformPosition);
    HRESULT RenderPrecomputedIndexedTriangles(UINT cVertices, const TVertex *rgoVertices, UINT cIndices,
                                              const UINT *rguIndices);
    // A window's frame is 110 rectangles in one mesh: 440 vertices, 660 indices.
    static const UINT c_cMaxSmallVertices = 0x4000 / sizeof(TVertex), c_cMaxSmallIndices = 2 * c_cMaxSmallVertices;
    HRESULT RenderSmallPrecomputedTriangles(UINT cVertices, const TVertex *rgoVertices, UINT cIndices,
                                            const UINT *rguIndices);
    void ViewportToPackedCoordinates(UINT uGroupCount, TVertex *rgVertices, UINT uGroupSize);
    void ViewportToPackedCoordinates(UINT uGroupCount, TVertex *rgVertices, UINT uGroupSize, UINT uIndex);
    template <class TWaffler>
    ITriangleSink<PointXYA> *BuildWafflePipeline(TWaffler *rgWafflers, bool &fWafflersUsed) const;
    HRESULT EndBuildingOutside();
    HRESULT PrepareStratumSlow(float rStratumTop, float rStratumBottom, bool fTrapezoid, float rTrapezoidLeft,
                               float rTrapezoidRight);
    DWORD PackedStaticDiffuse() const;
    static void AssertLayout();

    static const PFNExpandVertices sc_pfnExpandVerticesTable[16];

    CHwTVertexBuffer<TVertex> *m_pVB;               // +0x28
    PFNExpandVertices m_pfnExpandVertices;          // +0x30
    const TVertex *m_rgoPrecomputedTriListVertices; // +0x38 AddIndexedVertices
    UINT m_cPrecomputedTriListVertices;             // +0x40
    const UINT *m_rguPrecomputedTriListIndices;     // +0x48
    UINT m_cPrecomputedTriListIndices;              // +0x50
    CHwTVertexMappings<TVertex> m_map;              // +0x54
    TVertex m_vStatic;                              // V2 +0xDC, V8 +0x1E4 Z (0.5) and the packed constant diffuse
    bool m_fHasFlushed;                             // V2 +0xFC, V8 +0x234
    bool m_fNeedOutsideGeometry;                    // V2 +0xFD
    bool m_fNeedInsideGeometry;                     // V2 +0xFE
    CMILSurfaceRect m_rcOutsideBounds;              // V2 +0x100, V8 +0x238
    float m_rCurStratumTop;                         // V2 +0x110 FLT_MAX: no stratum
    float m_rCurStratumBottom;                      // V2 +0x114 -FLT_MAX: none yet
    float m_rLastTrapezoidRight;                    // V2 +0x118
};

extern template class CHwTVertexBuffer<CD3DVertexXYZDUV2>;
extern template class CHwTVertexBuffer<CD3DVertexXYZDUV8>;

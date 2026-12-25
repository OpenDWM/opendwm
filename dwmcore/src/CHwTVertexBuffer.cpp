// docs/CHwTVertexBuffer.md, docs/CHwVertexBuffer.md
//
// One template for both instances; the address comments give V2 (CD3DVertexXYZDUV2) / V8 (CD3DVertexXYZDUV8).

#include "CHwTVertexBuffer.h"
#include "CD3DDeviceLevel1.h"
#include "CHwRenderStateManager.h"
#include "CHwD3DVertexBuffer.h"
#include "CHwD3DIndexBuffer.h"
#include "CHwPipeline.h"
#include "CBufferDispenser.h"
#include "MilMath.h"
#include "PixelConvert.h"
#include "Instrumentation.h"

// ---------------------------------------------------------------------------------------------------------------------
// Helpers inlined in the binary.

// The constant diffuse of the builder (m_vStatic.Diffuse, BGRA) as the vertex buffer's R8G8B8A8 (R and B swapped).
static DWORD SwapRedBlue(DWORD dw)
{
    return (dw & 0xFF00FF00) | ((dw >> 16) & 0xFF) | ((dw & 0xFF) << 16);
}

// Scales a packed premultiplied colour by a coverage, keeping the last coverage and its result (the expansions'
// inner loop). The colour is split into its alpha/green and red/blue lanes; the coverage becomes 0..256 through the
// 1.5 * 2^22 rounding trick (in double, as the binary does).
class CDiffuseScaler
{
public:
    explicit CDiffuseScaler(DWORD dwPacked, bool fConstant)
    {
        m_dwFull = dwPacked;
        if (fConstant)
        {
            m_dwAG = ((dwPacked >> 8) & 0xFF) | ((dwPacked >> 24) << 16);
            m_dwRB = (dwPacked & 0xFF) | (((dwPacked >> 16) & 0xFF) << 16);
        }
        else
        {
            m_dwAG = 0x00FF00FF;
            m_dwRB = 0x00FF00FF;
        }
        m_dwLastCoverage = 0;
        m_dwLastResult = 0;
    }

    DWORD Scale(DWORD dwCoverageBits)
    {
        if (dwCoverageBits == 0)
            return 0;
        if (dwCoverageBits == 0x3F800000)
            return m_dwFull;
        if (dwCoverageBits != m_dwLastCoverage)
        {
            float coverage;
            memcpy(&coverage, &dwCoverageBits, sizeof(coverage));
            float rounded = (float)((double)(coverage * 256.0f) + 6291456.25);
            int bits;
            memcpy(&bits, &rounded, sizeof(bits));
            UINT scale = (UINT)((bits << 10) >> 11);
            if (scale > 0xFF)
                return m_dwFull;
            UINT ag = m_dwAG * scale;
            UINT rb = m_dwRB * scale;
            m_dwLastResult = (ag + 0x800080) ^ (((ag - 0x7FFF80) ^ ((rb + 0x800080) >> 8)) & 0xFF00FF);
            m_dwLastCoverage = dwCoverageBits;
        }
        return m_dwLastResult;
    }

private:
    DWORD m_dwFull;             // the colour at coverage 1
    DWORD m_dwAG;               // 0x00AA00GG
    DWORD m_dwRB;               // 0x00RR00BB
    DWORD m_dwLastCoverage;     // the bits of the last coverage scaled
    DWORD m_dwLastResult;
};

static void TransformToUV(const MILMatrix3x2 &m, float x, float y, float *pUV)
{
    pUV[0] = (x * m.m_11 + y * m.m_21) + m.m_dx;
    pUV[1] = (x * m.m_12 + y * m.m_22) + m.m_dy;
}

template <class TVertex>
static void SetStagedVertex(TVertex &v, const PointXYA &p)
{
    v.X = p.x;
    v.Y = p.y;
    memcpy(&v.Diffuse, &p.a, sizeof(v.Diffuse));
}

// ---------------------------------------------------------------------------------------------------------------------
// CHwTVertexBuffer<TVertex>

// The growth every accumulating method inlines: room for cVertices more, then count += cVertices. A failure is
// traced with the line of the inlined copy.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::AddVertices(DynArray<TVertex, 1> &rg, UINT cVertices, TVertex **ppVertices,
                                               UINT line)
{
    HRESULT hr = S_OK;
    UINT cOld = rg.GetCount();
    if (cOld + cVertices > rg.GetCapacity())
    {
        hr = rg.Grow(sizeof(TVertex), cVertices, FALSE);
        if (FAILED(hr))
        {
            DoStackCapture(hr, line);
            return hr;
        }
    }
    rg.SetCount(cOld + cVertices);
    *ppVertices = &rg[cOld];
    return hr;
}

// 0x7FF4E0BB380 / 0x7FF4E0C9840 CHwTVertexBuffer::SendVertexFormat
template <class TVertex>
void CHwTVertexBuffer<TVertex>::SendVertexFormat(CD3DDeviceLevel1 *pDevice) const
{
    CHwRenderStateManager *pManager = pDevice->GetRenderStateManager();
    ID3D10InputLayout *pLayout = pDevice->GetInputLayout(TVertex::c_vertexType);
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);
}

// 0x7FF4E0BF334 / 0x7FF4E0C97C0 CHwTVertexBuffer::DrawPrimitive
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::DrawPrimitive(CD3DDeviceLevel1 *pDevice) const
{
    HRESULT hr = S_OK;
    if (m_rgVerticesTriList.GetCount())
    {
        hr = pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST, m_rgVerticesTriList.GetDataBuffer(),
                                      m_rgVerticesTriList.GetCount(), sizeof(TVertex));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 357);
            return hr;
        }
    }
    if (m_rgVerticesTriStrip.GetCount())
    {
        hr = pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP, m_rgVerticesTriStrip.GetDataBuffer() + 1,
                                      m_rgVerticesTriStrip.GetCount() - 2, sizeof(TVertex));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 389);
            return hr;
        }
    }
    if (m_rgVerticesLineList.GetCount())
    {
        hr = pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_LINELIST, m_rgVerticesLineList.GetDataBuffer(),
                                      m_rgVerticesLineList.GetCount(), sizeof(TVertex));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 403);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E156820 CHwTVertexBuffer::IsEmpty (V8 folded with V2)
template <class TVertex>
BOOL CHwTVertexBuffer<TVertex>::IsEmpty() const
{
    return m_rgIndices.GetCount() == 0 && m_rgVerticesLineList.GetCount() == 0 &&
           m_rgVerticesTriStrip.GetCount() == 0 && m_rgVerticesTriList.GetCount() == 0;
}

// 0x7FF4E0D1F30 / 0x7FF4E1158A0 CHwTVertexBuffer::AddTriangle
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::AddTriangle(const PointXYA &v0, const PointXYA &v1, const PointXYA &v2)
{
    TVertex *pVertices = nullptr;
    HRESULT hr = AddVertices(m_rgVerticesTriList, 3, &pVertices, 307);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 169);
        return hr;
    }
    SetStagedVertex(pVertices[0], v0);
    SetStagedVertex(pVertices[1], v1);
    SetStagedVertex(pVertices[2], v2);
    return hr;
}

// 0x7FF4E158E80 / 0x7FF4E1590E4 CHwTVertexBuffer::AddLine
// Lines below the viewport's top row are drawn as lines; on the top row as a one-pixel strip.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::AddLine(const PointXYA &v0, const PointXYA &v1)
{
    HRESULT hr = S_OK;
    TVertex rgScratch[2];
    TVertex *pVertices;
    bool fStrip = true;

    if ((float)(m_pBuilder->GetViewportTop() + 1) <= v0.y)
    {
        fStrip = false;
        hr = AddVertices(m_rgVerticesLineList, 2, &pVertices, 346);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 214);
            return hr;
        }
    }
    else
    {
        pVertices = rgScratch;
    }

    SetStagedVertex(pVertices[0], v0);
    SetStagedVertex(pVertices[1], v1);
    if (fStrip)
    {
        hr = AddLineAsTriangleStrip(&pVertices[0], &pVertices[1]);
        if (FAILED(hr))
            DoStackCapture(hr, 226);
    }
    return hr;
}

// 0x7FF4E158F90 / 0x7FF4E1591FC CHwTVertexBuffer::AddLineAsTriangleStrip
// A one-pixel-high strip at the line's first y (the callers only send horizontal runs here); x is moved to the
// pixel's edge (g_fTranslucent_Draw_Scale = 0.5).
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::AddLineAsTriangleStrip(const TVertex *pBegin, const TVertex *pEnd)
{
    DWORD dwDiffuse = pBegin->Diffuse;
    float y = pBegin->Y;
    float xBegin = pBegin->X - g_fTranslucent_Draw_Scale;
    float xEnd = pEnd->X - g_fTranslucent_Draw_Scale;

    TVertex *pVertices = nullptr;
    HRESULT hr = AddVertices(m_rgVerticesTriStrip, 6, &pVertices, 270);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1571);
        return hr;
    }

    float yBottom = y + g_fTranslucent_Draw_Scale;
    float yTop = y - g_fTranslucent_Draw_Scale;
    for (UINT i = 0; i < 6; i++)
        pVertices[i].Diffuse = dwDiffuse;
    pVertices[0].X = xBegin;
    pVertices[1].X = xBegin;
    pVertices[2].X = xBegin;
    pVertices[0].Y = yTop;
    pVertices[1].Y = yTop;
    pVertices[3].Y = yTop;
    pVertices[2].Y = yBottom;
    pVertices[3].X = xEnd;
    pVertices[4].X = xEnd;
    pVertices[4].Y = yBottom;
    pVertices[5].X = xEnd;
    pVertices[5].Y = yBottom;
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CHwVertexBuffer::Builder

// 0x7FF4E0C0018 CHwVertexBuffer::Builder::Create
// The XYZDUV2 buffer when its format covers mvfOut, else the XYZDUV8 one.
HRESULT CHwVertexBuffer::Builder::Create(MilVertexFormat mvfIn, MilVertexFormat mvfOut,
                                         MilVertexFormatAttribute mvfaAntiAliasScaleLocation, CHwPipeline *pPipeline,
                                         CD3DDeviceLevel1 *pDevice, CBufferDispenser *pBufferDispenser,
                                         Builder **ppBuilder)
{
    HRESULT hr;
    *ppBuilder = nullptr;

    if ((~CHwTVertexBuffer<CD3DVertexXYZDUV2>::Builder::GetOutVertexFormat() & mvfOut) == 0)
    {
        CHwTVertexBuffer<CD3DVertexXYZDUV2>::Builder *pBuilder = nullptr;
        hr = CHwTVertexBuffer<CD3DVertexXYZDUV2>::Builder::Create(pDevice->GetVertexBufferXYZDUV2(), mvfIn, mvfOut,
                                                                  mvfaAntiAliasScaleLocation, pBufferDispenser,
                                                                  &pBuilder);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 404);
            return hr;
        }
        *ppBuilder = pBuilder;
    }
    else if ((~CHwTVertexBuffer<CD3DVertexXYZDUV8>::Builder::GetOutVertexFormat() & mvfOut) == 0)
    {
        CHwTVertexBuffer<CD3DVertexXYZDUV8>::Builder *pBuilder = nullptr;
        hr = CHwTVertexBuffer<CD3DVertexXYZDUV8>::Builder::Create(pDevice->GetVertexBufferXYZDUV8(), mvfIn, mvfOut,
                                                                  mvfaAntiAliasScaleLocation, pBufferDispenser,
                                                                  &pBuilder);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 420);
            return hr;
        }
        *ppBuilder = pBuilder;
    }
    else
    {
        hr = E_NOTIMPL;
        DoStackCapture(hr, 431);
        return hr;
    }

    (*ppBuilder)->m_pPipelineNoRef = pPipeline;
    (*ppBuilder)->m_pDeviceNoRef = pDevice;
    return hr;
}

// 0x7FF4E0C0460 CHwVertexBuffer::Builder::`scalar deleting destructor'
void __cdecl CHwVertexBuffer::Builder::operator delete(void *pv)
{
    CBufferDispenser::FreeInternal(pv);
}

// 0x7FF4E0D4720 CHwVertexBuffer::Builder::TransferUIntIndicesAsWords
// Copies 32-bit indices to 16 bits, two per DWORD store once the output is DWORD-aligned.
void CHwVertexBuffer::Builder::TransferUIntIndicesAsWords(const UINT *rguInputIndices, WORD *rgwOutputIndices,
                                                          UINT cIndices)
{
    if ((UINT_PTR)rgwOutputIndices & 2)
    {
        *rgwOutputIndices++ = (WORD)*rguInputIndices++;
        cIndices--;
    }
    while (cIndices > 1)
    {
        *(DWORD *)rgwOutputIndices = (WORD)rguInputIndices[0] | (rguInputIndices[1] << 16);
        rgwOutputIndices += 2;
        rguInputIndices += 2;
        cIndices -= 2;
    }
    if (cIndices)
        *rgwOutputIndices = (WORD)*rguInputIndices;
}

// ---------------------------------------------------------------------------------------------------------------------
// CHwTVertexBuffer<TVertex>::Builder

// 0x7FF4E0BB5D8 / 0x7FF4E0C9990 CHwTVertexBuffer::Builder::GetOutVertexFormat
template <class TVertex>
MilVertexFormat CHwTVertexBuffer<TVertex>::Builder::GetOutVertexFormat()
{
    return MILVFAttrXYZ | MILVFAttrDiffuse | (TVertex::c_cUV == 2 ? MILVFAttrUV2 : MILVFAttrUV8);
}

// 0x7FF4E0C00BC / 0x7FF4E0CA380 CHwTVertexBuffer::Builder::Create
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::Create(CHwTVertexBuffer<TVertex> *pVertexBuffer, MilVertexFormat mvfIn,
                                                   MilVertexFormat mvfOut,
                                                   MilVertexFormatAttribute mvfaAntiAliasScaleLocation,
                                                   CBufferDispenser *pBufferDispenser, Builder **ppBuilder)
{
    *ppBuilder = nullptr;
    void *pv = pBufferDispenser->Allocate(sizeof(Builder), 8, 0);
    Builder *pBuilder = pv ? new (pv) Builder(pVertexBuffer) : nullptr;
    if (!pBuilder)
    {
        DoStackCapture(E_OUTOFMEMORY, 823);
        return E_OUTOFMEMORY;
    }
    pBuilder->SetupConverter(mvfIn, mvfOut, mvfaAntiAliasScaleLocation);
    *ppBuilder = pBuilder;
    return S_OK;
}

// 0x7FF4E0C01CC / 0x7FF4E0CA928 CHwTVertexBuffer::Builder::Builder
template <class TVertex>
CHwTVertexBuffer<TVertex>::Builder::Builder(CHwTVertexBuffer<TVertex> *pVertexBuffer)
{
    m_rgoPrecomputedTriListVertices = nullptr;
    m_cPrecomputedTriListVertices = 0;
    m_rguPrecomputedTriListIndices = nullptr;
    m_cPrecomputedTriListIndices = 0;
    m_rCurStratumBottom = -FLT_MAX;
    m_rLastTrapezoidRight = -FLT_MAX;
    m_pVB = pVertexBuffer;
    m_rCurStratumTop = FLT_MAX;
    m_fNeedOutsideGeometry = false;
    m_fNeedInsideGeometry = true;
}

// The expansion table (V2 0x7FF4E18D600, V8 0x7FF4E195280): [anti-alias scale in the diffuse][Z + 2 Diffuse + 4 UV1].
// The binary's COMDAT folding shares the bodies that do not depend on the second argument.
template <class TVertex>
const typename CHwTVertexBuffer<TVertex>::Builder::PFNExpandVertices
    CHwTVertexBuffer<TVertex>::Builder::sc_pfnExpandVerticesTable[16] = {
        &Builder::ExpandVerticesFast<0, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrZ, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrDiffuse, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrDiffuse, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrUV1, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrUV1, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrDiffuse | MILVFAttrUV1, 0>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrDiffuse | MILVFAttrUV1, 0>,
        &Builder::ExpandVerticesFast<0, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrZ, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrDiffuse, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrDiffuse, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrUV1, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrUV1, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrDiffuse | MILVFAttrUV1, MILVFAttrDiffuse>,
        &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrDiffuse | MILVFAttrUV1, MILVFAttrDiffuse>,
};

// 0x7FF4E0C0158 / 0x7FF4E0CA41C CHwTVertexBuffer::Builder::SetupConverter
// A fast expansion when only Z, the diffuse and the first stage are generated (or for XY-only geometry that needs Z
// and every stage), else the general one.
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::SetupConverter(MilVertexFormat mvfIn, MilVertexFormat mvfOut,
                                                        MilVertexFormatAttribute mvfaAntiAliasScaleLocation)
{
    m_pfnExpandVertices = nullptr;
    m_mvfIn = mvfIn;
    m_mvfaAntiAliasScaleLocation = mvfaAntiAliasScaleLocation;
    MilVertexFormat mvfGenerated = mvfOut & ~mvfIn;
    m_mvfGenerated = mvfGenerated;

    if (mvfGenerated & ~(MilVertexFormat)(MILVFAttrZ | MILVFAttrDiffuse | MILVFAttrUV1))
    {
        if (mvfGenerated == (MILVFAttrZ | MILVFAttrUV8) &&
            (mvfIn == MILVFAttrXY ||
             (mvfIn == (MILVFAttrXY | MILVFAttrDiffuse) && mvfaAntiAliasScaleLocation == MILVFAttrDiffuse)))
        {
            m_pfnExpandVertices = &Builder::ExpandVerticesFast<MILVFAttrZ | MILVFAttrUV8, 0>;
        }
    }
    else
    {
        UINT index = ((mvfGenerated >> 1) & 1) + ((mvfGenerated >> 6) & 4) + ((mvfGenerated >> 2) & 2);
        m_pfnExpandVertices = sc_pfnExpandVerticesTable[(mvfaAntiAliasScaleLocation & MILVFAttrDiffuse) + index];
    }

    if (!m_pfnExpandVertices)
        m_pfnExpandVertices = &Builder::ExpandVerticesGeneral;
}

// 0x7FF4E0BB5E4 / 0x7FF4E0C999C CHwTVertexBuffer::Builder::FinalizeMappings
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::FinalizeMappings()
{
    if ((m_mvfGenerated & MILVFAttrZ) && !(m_map.m_mvfMapped & MILVFAttrZ))
        m_vStatic.Z = 0.5f;
    if (m_mvfGenerated & MILVFAttrDiffuse)
    {
        if (m_map.m_mvfMapped & MILVFAttrDiffuse)
            m_vStatic.Diffuse = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&m_map.m_colorStatic);
        else
            m_vStatic.Diffuse = 0xFFFFFFFF;
    }
    return S_OK;
}

// The constant diffuse in the vertex buffer's channel order (white without a constant colour).
template <class TVertex>
DWORD CHwTVertexBuffer<TVertex>::Builder::PackedStaticDiffuse() const
{
    return (m_map.m_mvfMapped & MILVFAttrDiffuse) ? SwapRedBlue(m_vStatic.Diffuse) : 0xFFFFFFFF;
}

// 0x7FF4E0BB61C / 0x7FF4E0C99D4 CHwTVertexBuffer::Builder::BeginBuilding
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::BeginBuilding()
{
    m_fHasFlushed = false;
    m_pVB->Reset(this);
    m_iViewportTop = m_pDeviceNoRef->GetRenderStateManager()->GetViewport().Y;
    return S_OK;
}

// 0x7FF4E0D41E0 CHwTVertexBuffer::Builder::AddIndexedVertices (V2 folded with V8)
// Keeps the caller's vertices and indices; they are expanded and drawn at the flush.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::AddIndexedVertices(UINT cVertices, const void *pVertexBuffer,
                                                               UINT cbVertexStride, DWORD vertexFormat, UINT cIndices,
                                                               const UINT *puIndexBuffer)
{
    UNREFERENCED_PARAMETER(cbVertexStride);
    UNREFERENCED_PARAMETER(vertexFormat);

    m_rgoPrecomputedTriListVertices = (const TVertex *)pVertexBuffer;
    m_cPrecomputedTriListVertices = cVertices;
    m_rguPrecomputedTriListIndices = puIndexBuffer;
    m_cPrecomputedTriListIndices = cIndices;
    return S_OK;
}

// 0x7FF4E0D454C CHwTVertexBuffer::Builder::SetTransformMapping (V2 folded with V8)
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::SetTransformMapping(const MILMatrix3x2 &mat2DTransform)
{
    m_map.SetPositionTransform(mat2DTransform);
}

// 0x7FF4E0D1FE0 / 0x7FF4E11595C CHwTVertexBuffer::Builder::AddTriangle
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::AddTriangle(MilPoint2F *pPoints)
{
    PointXYA rgPoints[3];
    for (UINT i = 0; i < 3; i++)
    {
        rgPoints[i].x = pPoints[i].X;
        rgPoints[i].y = pPoints[i].Y;
        rgPoints[i].a = 1.0f;
    }

    HRESULT hr;
    if (!m_map.m_fAnyWaffling)
    {
        hr = static_cast<ITriangleSink<PointXYA> *>(m_pVB)->AddTriangle(rgPoints[0], rgPoints[1], rgPoints[2]);
        if (FAILED(hr))
            DoStackCapture(hr, 1523);
        return hr;
    }

    TriangleWaffler<PointXYA> rgWafflers[2 * TVertex::c_cUV];
    bool fWafflersUsed;
    ITriangleSink<PointXYA> *pSink = BuildWafflePipeline(rgWafflers, fWafflersUsed);
    hr = pSink->AddTriangle(rgPoints[0], rgPoints[1], rgPoints[2]);
    if (FAILED(hr))
        DoStackCapture(hr, 1515);
    return hr;
}

// 0x7FF4E0BB670 / 0x7FF4E0C9A28 CHwTVertexBuffer::Builder::AddParallelogram
// Unwaffled: six strip vertices [p0, p0, p1, p3, p2, p2] (the duplicates stitch the strip). Waffled: the triangles
// (p0, p1, p3) and (p3, p1, p2) through the waffle pipeline.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::AddParallelogram(const MilPoint2F *pPoints)
{
    HRESULT hr;
    if (m_map.m_fAnyWaffling)
    {
        PointXYA rgPoints[4];
        for (UINT i = 0; i < 4; i++)
        {
            rgPoints[i].x = pPoints[i].X;
            rgPoints[i].y = pPoints[i].Y;
            rgPoints[i].a = 1.0f;
        }

        TriangleWaffler<PointXYA> rgWafflers[2 * TVertex::c_cUV];
        bool fWafflersUsed;
        ITriangleSink<PointXYA> *pSink = BuildWafflePipeline(rgWafflers, fWafflersUsed);
        hr = pSink->AddTriangle(rgPoints[0], rgPoints[1], rgPoints[3]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1646);
            return hr;
        }
        hr = pSink->AddTriangle(rgPoints[3], rgPoints[1], rgPoints[2]);
        if (FAILED(hr))
            DoStackCapture(hr, 1647);
        return hr;
    }

    TVertex *pVertices = nullptr;
    hr = m_pVB->AddVertices(m_pVB->m_rgVerticesTriStrip, 6, &pVertices, 270);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1657);
        return hr;
    }
    static const UINT c_rgCorner[6] = { 0, 0, 1, 3, 2, 2 };
    for (UINT i = 0; i < 6; i++)
    {
        pVertices[i].X = pPoints[c_rgCorner[i]].X;
        pVertices[i].Y = pPoints[c_rgCorner[i]].Y;
        pVertices[i].Diffuse = 0x3F800000;      // coverage 1.0f
    }
    return hr;
}

// 0x7FF4E159AA8 CHwTVertexBuffer::Builder::IsEmpty (V2 folded with V8)
template <class TVertex>
BOOL CHwTVertexBuffer<TVertex>::Builder::IsEmpty()
{
    return m_pVB->IsEmpty();
}

// 0x7FF4E159370 / 0x7FF4E1599E0 CHwTVertexBuffer::Builder::DrawPrimitive
// The binary draws with the builder's own device (the argument is not used).
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::DrawPrimitive(CD3DDeviceLevel1 *pDevice)
{
    HRESULT hr;
    if (m_rguPrecomputedTriListIndices)
    {
        hr = RenderPrecomputedIndexedTriangles(m_cPrecomputedTriListVertices, m_rgoPrecomputedTriListVertices,
                                               m_cPrecomputedTriListIndices, m_rguPrecomputedTriListIndices);
        if (FAILED(hr))
            DoStackCapture(hr, 1068);
    }
    else
    {
        hr = m_pVB->DrawPrimitive(pDevice);
        if (FAILED(hr))
            DoStackCapture(hr, 1075);
    }
    return hr;
}

// 0x7FF4E0D8138 CHwTVertexBuffer::Builder::SetConstantMapping (V2 folded with V8)
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::SetConstantMapping(MilVertexFormatAttribute mvfaDestination,
                                                               const CHwConstantColorSource *pSource)
{
    HRESULT hr = m_map.SetConstantMapping(mvfaDestination, pSource);
    if (FAILED(hr))
        DoStackCapture(hr, 1110);
    return hr;
}

// 0x7FF4E0C03CC CHwTVertexBuffer::Builder::SetTextureMapping (V8 folded with V2)
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::SetTextureMapping(DWORD dwStage, DWORD dwSourceCoordIndex,
                                                              const MILMatrix3x2 *pmatDevicePointToTextureUV)
{
    HRESULT hr = m_map.SetTextureMapping(dwStage, dwSourceCoordIndex, pmatDevicePointToTextureUV);
    if (FAILED(hr))
        DoStackCapture(hr, 1130);
    return hr;
}

// 0x7FF4E1593CC / 0x7FF4E159A3C CHwTVertexBuffer::Builder::SetWaffling
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::SetWaffling(DWORD dwStage, const CMilPointAndSizeF *pSubrect,
                                                        WaffleModeFlags mode)
{
    HRESULT hr = m_map.SetWaffling(dwStage, pSubrect, mode);
    if (FAILED(hr))
        DoStackCapture(hr, 1158);
    return hr;
}

// 0x7FF4E159400 / 0x7FF4E159A70 CHwTVertexBuffer::Builder::SetOutsideBounds
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::SetOutsideBounds(const CMILSurfaceRect *prcBounds, bool fNeedInside)
{
    if (prcBounds)
    {
        m_fNeedOutsideGeometry = true;
        m_fNeedInsideGeometry = fNeedInside;
        m_rcOutsideBounds = *prcBounds;
    }
    else
    {
        m_fNeedOutsideGeometry = false;
        m_fNeedInsideGeometry = true;
    }
}

// 0x7FF4E15B824 / 0x7FF4E15B840 CHwTVertexBuffer::Builder::HasOutsideBounds
template <class TVertex>
bool CHwTVertexBuffer<TVertex>::Builder::HasOutsideBounds() const
{
    return m_fNeedOutsideGeometry;
}

// 0x7FF4E0C0304 / 0x7FF4E0CA9F8 CHwTVertexBuffer::Builder::EndBuilding
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::EndBuilding(CHwVertexBuffer **ppVertexBuffer)
{
    HRESULT hr = EndBuildingOutside();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2032);
        return hr;
    }
    ExpandVertices();
    if (ppVertexBuffer)
        *ppVertexBuffer = m_pVB;
    return hr;
}

// 0x7FF4E0BB7E4 / 0x7FF4E0C9B04 CHwTVertexBuffer::Builder::EndBuildingOutside
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::EndBuildingOutside()
{
    float rBottom = OutsideBottom();
    if (m_fNeedOutsideGeometry)
        return PrepareStratumSlow(rBottom, rBottom, false, 0.0f, 0.0f);
    return S_OK;
}

// 0x7FF4E159438 / 0x7FF4E159BC0 CHwTVertexBuffer::Builder::PrepareStratumSlow
// The outside geometry (coverage 0) between the strata already sent and the next one: the right part of the current
// stratum, then the rows between the current stratum's bottom and rStratumTop. The binary's only caller is
// EndBuildingOutside (no trapezoid), so the trapezoid arguments are not used.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::PrepareStratumSlow(float rStratumTop, float rStratumBottom,
                                                               bool fTrapezoid, float rTrapezoidLeft,
                                                               float rTrapezoidRight)
{
    UNREFERENCED_PARAMETER(fTrapezoid);
    UNREFERENCED_PARAMETER(rTrapezoidLeft);
    UNREFERENCED_PARAMETER(rTrapezoidRight);

    HRESULT hr = S_OK;
    float rOutsideBottom = OutsideBottom();
    bool fEndBuildingOutside = rStratumBottom == rOutsideBottom && rStratumTop == rOutsideBottom;
    if (!fEndBuildingOutside && rStratumBottom == m_rCurStratumBottom)
        goto Done;

    if (m_rCurStratumTop != FLT_MAX)
    {
        // Close the current stratum: from the last trapezoid to the right edge.
        TVertex *pVertices = nullptr;
        hr = m_pVB->AddVertices(m_pVB->m_rgVerticesTriStrip, 3, &pVertices, 270);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1867);
            return hr;
        }
        float rRight = (float)m_rcOutsideBounds.right;
        float x = rRight > m_rLastTrapezoidRight ? rRight : m_rLastTrapezoidRight;
        pVertices[0].X = x;
        pVertices[0].Diffuse = 0;
        pVertices[0].Y = m_rCurStratumTop;
        pVertices[1].X = x;
        pVertices[1].Diffuse = 0;
        pVertices[1].Y = m_rCurStratumBottom;
        pVertices[2].X = x;
        pVertices[2].Diffuse = 0;
        pVertices[2].Y = m_rCurStratumBottom;
    }

    {
        float rPreviousBottom = m_rCurStratumBottom;
        if (rStratumTop - rPreviousBottom > 0.0f)
        {
            if (rPreviousBottom == -FLT_MAX)
                rPreviousBottom = (float)m_rcOutsideBounds.top;

            TVertex *pVertices = nullptr;
            hr = m_pVB->AddVertices(m_pVB->m_rgVerticesTriStrip, 6, &pVertices, 270);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1908);
                return hr;
            }
            float rLeft = (float)m_rcOutsideBounds.left;
            float rRight = (float)m_rcOutsideBounds.right;
            pVertices[0].Diffuse = 0;
            pVertices[0].Y = rPreviousBottom;
            pVertices[0].X = rLeft;
            pVertices[1].Diffuse = 0;
            pVertices[1].Y = rPreviousBottom;
            pVertices[1].X = rLeft;
            pVertices[2].Diffuse = 0;
            pVertices[2].Y = rStratumTop;
            pVertices[2].X = rLeft;
            pVertices[3].Diffuse = 0;
            pVertices[3].Y = rPreviousBottom;
            pVertices[3].X = rRight;
            pVertices[4].Diffuse = 0;
            pVertices[4].Y = rStratumTop;
            pVertices[4].X = rRight;
            pVertices[5].Diffuse = 0;
            pVertices[5].Y = rStratumTop;
            pVertices[5].X = rRight;
        }
    }

Done:
    m_rCurStratumBottom = rStratumBottom;
    m_rCurStratumTop = FLT_MAX;
    return hr;
}

// 0x7FF4E0C0354 / 0x7FF4E0CAA48 CHwTVertexBuffer::Builder::ExpandVertices
// Precomputed (indexed) vertices are expanded when they are drawn instead.
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::ExpandVertices()
{
    if (m_cPrecomputedTriListVertices)
        return;

    UINT c = m_pVB->m_rgVerticesTriList.GetCount();
    if (c)
    {
        TVertex *p = m_pVB->m_rgVerticesTriList.GetDataBuffer();
        (this->*m_pfnExpandVertices)(c, p);
        if (m_map.m_fAnyWaffling)
            ViewportToPackedCoordinates(c / 3, p, 3);
    }
    c = m_pVB->m_rgVerticesTriStrip.GetCount();
    if (c)
    {
        TVertex *p = m_pVB->m_rgVerticesTriStrip.GetDataBuffer();
        (this->*m_pfnExpandVertices)(c, p);
        if (m_map.m_fAnyWaffling)
            ViewportToPackedCoordinates(c / 6, p, 6);
    }
    c = m_pVB->m_rgVerticesLineList.GetCount();
    if (c)
    {
        TVertex *p = m_pVB->m_rgVerticesLineList.GetDataBuffer();
        (this->*m_pfnExpandVertices)(c, p);
        if (m_map.m_fAnyWaffling)
            ViewportToPackedCoordinates(c >> 1, p, 2);
    }
}

// The fast expansions (V2: <258,8> 0x7FF4E0BD940, <65282,0> 0x7FF4E15A36C, <266,0> 0x7FF4E0D83C4, <10,0> 0x7FF4E0EC3B4,
// <2,0> 0x7FF4E15A43C, <8,0> 0x7FF4E15A45C, <256,8> 0x7FF4E15A4B0, <264,0> 0x7FF4E15A51C, <8,8> 0x7FF4E15A5CC,
// <10,8> 0x7FF4E15A6FC, <264,8> 0x7FF4E15A83C, <266,8> 0x7FF4E15A9C4; V8: <65282,0> 0x7FF4E0CA478, <8,0> 0x7FF4E15ABB8,
// <10,0> 0x7FF4E15AC04, <256,8> 0x7FF4E15AC60, <264,0> 0x7FF4E15ACCC, <266,0> 0x7FF4E15AD6C, <2,0> 0x7FF4E15AE14,
// <8,8> 0x7FF4E15AE34, <10,8> 0x7FF4E15AF64, <258,0> 0x7FF4E15B0A4, <264,8> 0x7FF4E15B11C, <266,8> 0x7FF4E15B2A4;
// <0,0> 0x7FF4E15A5BC sub_7FF4E15A5BC, shared).
// Each writes only the generated attributes. The UVs come from the staged (untransformed) position.
template <class TVertex>
template <MilVertexFormat mvfGenerate, DWORD mvfaScaleByFalloff>
void CHwTVertexBuffer<TVertex>::Builder::ExpandVerticesFast(UINT uCount, TVertex *rgVertices)
{
    DWORD dwDiffuse = PackedStaticDiffuse();
    CDiffuseScaler scaler(dwDiffuse, (m_map.m_mvfMapped & MILVFAttrDiffuse) != 0);

    for (UINT i = 0; i < uCount; i++)
    {
        TVertex &v = rgVertices[i];
        if constexpr ((mvfGenerate & MILVFAttrZ) != 0)
            v.Z = m_vStatic.Z;
        if constexpr ((mvfGenerate & MILVFAttrDiffuse) != 0)
        {
            if constexpr ((mvfaScaleByFalloff & MILVFAttrDiffuse) != 0)
                v.Diffuse = scaler.Scale(v.Diffuse);
            else
                v.Diffuse = dwDiffuse;
        }
        for (UINT k = 0; k < TVertex::c_cUV; k++)
        {
            if (mvfGenerate & (MILVFAttrUV1 << k))
                TransformToUV(m_map.m_rgmatPointToUV[k], v.X, v.Y, v.UV[k]);
        }
    }
}

// 0x7FF4E158C24 / 0x7FF4E158164 CHwTVertexBuffer::Builder::ExpandVerticesGeneral
// In place: Z, the diffuse (the constant, scaled by the staged coverage when m_mvfaAntiAliasScaleLocation says so) and
// the generated stages from the staged position.
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::ExpandVerticesGeneral(UINT uCount, TVertex *rgVertices)
{
    DWORD dwDiffuse = PackedStaticDiffuse();
    bool fScaleByFalloff = (m_mvfaAntiAliasScaleLocation & MILVFAttrDiffuse) != 0;
    CDiffuseScaler scaler(dwDiffuse, (m_map.m_mvfMapped & MILVFAttrDiffuse) != 0);

    for (UINT i = 0; i < uCount; i++)
    {
        TVertex &v = rgVertices[i];
        if (m_mvfGenerated & MILVFAttrZ)
            v.Z = m_vStatic.Z;
        if (m_mvfGenerated & MILVFAttrDiffuse)
            v.Diffuse = fScaleByFalloff ? scaler.Scale(v.Diffuse) : dwDiffuse;
        for (UINT k = 0; k < TVertex::c_cUV; k++)
        {
            if (m_mvfGenerated & (MILVFAttrUV1 << k))
                TransformToUV(m_map.m_rgmatPointToUV[k], v.X, v.Y, v.UV[k]);
        }
    }
}

// 0x7FF4E0D441C / 0x7FF4E158650 CHwTVertexBuffer::Builder::TransferAndExpandVerticesGeneral
// Copies precomputed vertices into the dynamic buffer: the position through the mapping's transform, then the
// generated attributes from the transformed position (the others are copied). The binary always transforms (its only
// caller asks for it); fTransformPosition is honored here.
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::TransferAndExpandVerticesGeneral(UINT uCount, const TVertex *rgInputVertices,
                                                                          TVertex *rgOutputVertices,
                                                                          bool fTransformPosition)
{
    DWORD dwDiffuse = PackedStaticDiffuse();
    bool fScaleByFalloff = (m_mvfaAntiAliasScaleLocation & MILVFAttrDiffuse) != 0;
    CDiffuseScaler scaler(dwDiffuse, (m_map.m_mvfMapped & MILVFAttrDiffuse) != 0);
    const MILMatrix3x2 &m = m_map.m_matPos2DTransform;

    for (UINT i = 0; i < uCount; i++)
    {
        const TVertex &src = rgInputVertices[i];
        TVertex &dst = rgOutputVertices[i];
        // OpenDWM: the output may be the mapped buffer, which is slow to read: nothing is read back from it.
        float x = src.X, y = src.Y;
        if (fTransformPosition)
        {
            x = (src.Y * m.m_21 + src.X * m.m_11) + m.m_dx;
            y = (src.X * m.m_12 + src.Y * m.m_22) + m.m_dy;
        }
        dst.X = x;
        dst.Y = y;
        dst.Z = (m_mvfGenerated & MILVFAttrZ) ? m_vStatic.Z : src.Z;
        if (!(m_mvfGenerated & MILVFAttrDiffuse))
            dst.Diffuse = src.Diffuse;
        else
            dst.Diffuse = fScaleByFalloff ? scaler.Scale(src.Diffuse) : dwDiffuse;
        for (UINT k = 0; k < TVertex::c_cUV; k++)
        {
            if (m_mvfGenerated & (MILVFAttrUV1 << k))
                TransformToUV(m_map.m_rgmatPointToUV[k], x, y, dst.UV[k]);
            else
                memcpy(dst.UV[k], src.UV[k], sizeof(dst.UV[k]));
        }
    }
}

// OpenDWM: a small mesh (up to a window's frame) goes without the index buffer: the same triangles in the same order.
// That is one buffer map less, and some drivers read the indices of each indexed draw back under a lock of the kernel's
// (VMware's: a seventh of a frame's time while a window moves).
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::RenderSmallPrecomputedTriangles(UINT cVertices, const TVertex *rgoVertices,
                                                                            UINT cIndices, const UINT *rguIndices)
{
    TVertex rgo[c_cMaxSmallVertices];
    TransferAndExpandVerticesGeneral(cVertices, rgoVertices, rgo, true);

    CHwD3DVertexBuffer *pVertexBuffer = m_pDeviceNoRef->GetDynamicVertexBuffer();
    void *pvVertices = nullptr;
    UINT uFirstVertex = 0;
    HRESULT hr = pVertexBuffer->Lock(cIndices, sizeof(TVertex), &pvVertices, &uFirstVertex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 990);
        return hr;
    }
    TVertex *pDst = static_cast<TVertex *>(pvVertices);
    for (UINT i = 0; i < cIndices; i++)
        memcpy(&pDst[i], &rgo[rguIndices[i]], sizeof(TVertex));
    pVertexBuffer->Unlock(cIndices);

    CHwRenderStateManager *pManager = m_pDeviceNoRef->GetRenderStateManager();
    if (!(pManager->GetStreamSource() == pVertexBuffer->GetStreamSourceState()))
        pManager->ForceSetStreamSource(&pVertexBuffer->GetStreamSourceState());
    m_pDeviceNoRef->DrawTriangleList(uFirstVertex, cIndices / 3);
    return hr;
}

// 0x7FF4E0D45A0 / 0x7FF4E159EB0 CHwTVertexBuffer::Builder::RenderPrecomputedIndexedTriangles
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::RenderPrecomputedIndexedTriangles(UINT cVertices,
                                                                              const TVertex *rgoVertices,
                                                                              UINT cIndices, const UINT *rguIndices)
{
    if (cVertices <= c_cMaxSmallVertices && cIndices && cIndices <= c_cMaxSmallIndices)
        return RenderSmallPrecomputedTriangles(cVertices, rgoVertices, cIndices, rguIndices);

    CHwD3DVertexBuffer *pVertexBuffer = m_pDeviceNoRef->GetDynamicVertexBuffer();
    CHwD3DIndexBuffer *pIndexBuffer = m_pDeviceNoRef->GetDynamicIndexBuffer();
    void *pvVertices = nullptr;
    WORD *pwIndices = nullptr;
    UINT uFirstVertex = 0;
    UINT uFirstIndex = 0;

    HRESULT hr = pVertexBuffer->Lock(cVertices, sizeof(TVertex), &pvVertices, &uFirstVertex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 990);
        return hr;
    }
    hr = pIndexBuffer->Lock(cIndices, &pwIndices, &uFirstIndex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 997);
        pVertexBuffer->Unlock(cVertices);
        return hr;
    }

    TransferAndExpandVerticesGeneral(cVertices, rgoVertices, (TVertex *)pvVertices, true);
    TransferUIntIndicesAsWords(rguIndices, pwIndices, cIndices);
    pVertexBuffer->Unlock(cVertices);
    pIndexBuffer->Unlock();

    CHwRenderStateManager *pManager = m_pDeviceNoRef->GetRenderStateManager();
    if (!(pManager->GetStreamSource() == pVertexBuffer->GetStreamSourceState()))
        pManager->ForceSetStreamSource(&pVertexBuffer->GetStreamSourceState());
    pManager = m_pDeviceNoRef->GetRenderStateManager();
    if (!(pManager->GetIndices() == pIndexBuffer->GetIndicesState()))
        pManager->ForceSetIndices(&pIndexBuffer->GetIndicesState());

    hr = m_pDeviceNoRef->DrawIndexedTriangleList(uFirstVertex, uFirstIndex, cIndices / 3);
    if (FAILED(hr))
        DoStackCapture(hr, 1033);
    return hr;
}

// 0x7FF4E159710 / 0x7FF4E15A060 CHwTVertexBuffer::Builder::ViewportToPackedCoordinates
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::ViewportToPackedCoordinates(UINT uGroupCount, TVertex *rgVertices,
                                                                     UINT uGroupSize)
{
    for (UINT k = 0; k < TVertex::c_cUV; k++)
    {
        if ((m_mvfGenerated & (MILVFAttrUV1 << k)) && (m_map.m_rgWaffleMode[k] & WaffleModeEnabled))
            ViewportToPackedCoordinates(uGroupCount, rgVertices, uGroupSize, k);
    }
}

// The floor of a float as an int, saturated; NaN gives INT_MIN (the binary's inline).
static int FloorSaturate(float f)
{
    if (!(f >= -2147483648.0f))
        return (int)0x80000000;
    if (!(2147483648.0f > f))
        return 0x7FFFFFFF;
    return (int)floorf(f);
}

// 0x7FF4E159790 / 0x7FF4E15A0E0 CHwTVertexBuffer::Builder::ViewportToPackedCoordinates
// Moves each primitive's UVs of stage uIndex into the tile [0, 1) its centre is in (mirrored in odd tiles when the
// mode says so), then maps the tile onto the stage's subrectangle of the packed texture.
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::ViewportToPackedCoordinates(UINT uGroupCount, TVertex *rgVertices,
                                                                     UINT uGroupSize, UINT uIndex)
{
    bool fFlipY = (m_map.m_rgWaffleMode[uIndex] & WaffleModeFlipYOnOdd) != 0;
    bool fFlipX = (m_map.m_rgWaffleMode[uIndex] & WaffleModeFlipXOnOdd) != 0;

    TVertex *pGroup = rgVertices;
    float rGroupSize = (float)(int)uGroupSize;
    for (UINT g = 0; g < uGroupCount; g++)
    {
        float rSumU = 0.0f, rSumV = 0.0f;
        for (UINT i = 0; i < uGroupSize; i++)
        {
            rSumU = rSumU + pGroup[i].UV[uIndex][0];
            rSumV = rSumV + pGroup[i].UV[uIndex][1];
        }
        float rTileU = (float)FloorSaturate(rSumU / rGroupSize);
        float rTileV = (float)FloorSaturate(rSumV / rGroupSize);
        bool fMirrorU = fFlipX && ((int)rTileU & 1);
        bool fMirrorV = fFlipY && ((int)rTileV & 1);
        for (UINT i = 0; i < uGroupSize; i++)
        {
            float u = pGroup[i].UV[uIndex][0] - rTileU;
            pGroup[i].UV[uIndex][0] = u;
            if (fMirrorU)
                pGroup[i].UV[uIndex][0] = 1.0f - u;
            float v = pGroup[i].UV[uIndex][1] - rTileV;
            pGroup[i].UV[uIndex][1] = v;
            if (fMirrorV)
                pGroup[i].UV[uIndex][1] = 1.0f - v;
        }
        pGroup += uGroupSize;
    }

    const CMilPointAndSizeF rc = m_map.m_rgSubrect[uIndex];
    UINT cVertices = uGroupSize * uGroupCount;
    for (UINT i = 0; i < cVertices; i++)
    {
        rgVertices[i].UV[uIndex][0] = rc.Width * rgVertices[i].UV[uIndex][0] + rc.X;
        rgVertices[i].UV[uIndex][1] = rc.Height * rgVertices[i].UV[uIndex][1] + rc.Y;
    }
}

// 0x7FF4E15B434 / 0x7FF4E15B62C CHwTVertexBuffer::Builder::BuildWafflePipeline<TriangleWaffler<PointXYA>>
// Up to two wafflers per waffled stage (one per texture axis whose gradient is short enough to tile), chained in
// front of the vertex buffer. Returns the first stage (the vertex buffer when there is none).
template <class TVertex>
template <class TWaffler>
ITriangleSink<PointXYA> *CHwTVertexBuffer<TVertex>::Builder::BuildWafflePipeline(TWaffler *rgWafflers,
                                                                                bool &fWafflersUsed) const
{
    UINT c = 0;
    for (UINT k = 0; k < TVertex::c_cUV; k++)
    {
        if (!m_map.m_rgWaffleMode[k])
            continue;
        const MILMatrix3x2 &m = m_map.m_rgmatPointToUV[k];
        double rIntegral;
        if (m.m_11 * m.m_11 + m.m_21 * m.m_21 < 16.0f)
        {
            rgWafflers[c].m_rB = m.m_21;
            rgWafflers[c].m_rA = m.m_11;
            rgWafflers[c].m_rC = (float)modf((double)m.m_dx, &rIntegral);
            rgWafflers[c].m_pSink = &rgWafflers[c + 1];
            c++;
        }
        if (m.m_12 * m.m_12 + m.m_22 * m.m_22 < 16.0f)
        {
            rgWafflers[c].m_rA = m.m_12;
            rgWafflers[c].m_rB = m.m_22;
            rgWafflers[c].m_rC = (float)modf((double)m.m_dy, &rIntegral);
            rgWafflers[c].m_pSink = &rgWafflers[c + 1];
            c++;
        }
    }

    ITriangleSink<PointXYA> *pVertexBufferSink = m_pVB ? static_cast<ITriangleSink<PointXYA> *>(m_pVB) : nullptr;
    if (c)
    {
        fWafflersUsed = true;
        rgWafflers[c - 1].m_pSink = pVertexBufferSink;
        return &rgWafflers[0];
    }
    fWafflersUsed = false;
    return pVertexBufferSink;
}

// 0x7FF4E0BB740 / 0x7FF4E159ABC CHwTVertexBuffer::Builder::FlushInternal
// Hands the vertices to the pipeline (once), expands and draws them. With ppVertexBuffer the buffer is returned
// unless it was flushed before; without, the builder starts over on an empty buffer.
template <class TVertex>
HRESULT CHwTVertexBuffer<TVertex>::Builder::FlushInternal(CHwVertexBuffer **ppVertexBuffer)
{
    HRESULT hr = S_OK;
    UINT line;

    if (m_pPipelineNoRef)
    {
        hr = m_pPipelineNoRef->RealizeColorSourcesAndSendState(m_pVB);
        if (FAILED(hr))
        {
            line = 2186;
            goto Error;
        }
        m_pPipelineNoRef = nullptr;
    }

    hr = EndBuilding(nullptr);
    if (FAILED(hr))
    {
        line = 2190;
        goto Error;
    }

    if (m_rgoPrecomputedTriListVertices)
    {
        hr = RenderPrecomputedIndexedTriangles(m_cPrecomputedTriListVertices, m_rgoPrecomputedTriListVertices,
                                               m_cPrecomputedTriListIndices, m_rguPrecomputedTriListIndices);
        if (FAILED(hr))
        {
            line = 2199;
            goto Error;
        }
    }
    else
    {
        hr = m_pVB->DrawPrimitive(m_pDeviceNoRef);
        if (FAILED(hr))
        {
            line = 2203;
            goto Error;
        }
    }
    goto Done;

Error:
    DoStackCapture(hr, line);
Done:
    if (ppVertexBuffer)
    {
        if (!m_fHasFlushed)
            *ppVertexBuffer = m_pVB;
    }
    else
    {
        m_fHasFlushed = true;
        m_pVB->Reset(this);
        m_rgoPrecomputedTriListVertices = nullptr;
        m_cPrecomputedTriListVertices = 0;
        m_rguPrecomputedTriListIndices = nullptr;
        m_cPrecomputedTriListIndices = 0;
    }
    return hr;
}


// The builder layouts (the allocation sizes of Create: 0x120 and 0x258).
template <class TVertex>
void CHwTVertexBuffer<TVertex>::Builder::AssertLayout()
{
    static_assert(sizeof(PFNExpandVertices) == 8, "CHwTVertexBuffer::Builder layout");
    static_assert(offsetof(Builder, m_pVB) == 0x28, "CHwTVertexBuffer::Builder layout");
    static_assert(offsetof(Builder, m_map) == 0x54, "CHwTVertexBuffer::Builder layout");
    static_assert(offsetof(Builder, m_vStatic) == (TVertex::c_cUV == 2 ? 0xDC : 0x1E4), "CHwTVertexBuffer::Builder layout");
    static_assert(offsetof(Builder, m_rcOutsideBounds) == (TVertex::c_cUV == 2 ? 0x100 : 0x238),
                  "CHwTVertexBuffer::Builder layout");
    static_assert(sizeof(Builder) == (TVertex::c_cUV == 2 ? 0x120 : 0x258), "CHwTVertexBuffer::Builder layout");
}

static_assert(sizeof(CHwTVertexBuffer<CD3DVertexXYZDUV2>) == 0xA0, "CHwTVertexBuffer layout");
static_assert(sizeof(CHwTVertexBuffer<CD3DVertexXYZDUV8>) == 0xA0, "CHwTVertexBuffer layout");

template class CHwTVertexBuffer<CD3DVertexXYZDUV2>;
template class CHwTVertexBuffer<CD3DVertexXYZDUV8>;

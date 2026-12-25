// Differential tests of the device layer against the original: the small D3D helpers, the index transfer,
// and the vertex builders. For the builders, the original's own CHwVertexBuffer::Builder::Create makes a builder (with the original's vtable) on our WARP device's vertex
// buffers, and ours makes another; both get the same random mappings and geometry, and the expanded vertices and the
// builders' fields are compared bit for bit.

#include "Diff.h"
#include "DeviceTestCommon.h"
#include "D3DHelpers.h"
#include "CHwTVertexBuffer.h"

struct DeviceDiffAccess;

namespace
{
    typedef void (*PFN_POPULATESURFACEDESC)(UINT, UINT, DXGI_FORMAT, D3D10_USAGE, UINT, UINT, D3D10_TEXTURE2D_DESC *);
    typedef BOOL (*PFN_GETMINIMALTEXTUREDESC)(ID3D10Device *, DXGI_FORMAT, const CDirect3DCaps *,
                                              D3D10_TEXTURE2D_DESC *, BOOL, DWORD);
    typedef UINT (*PFN_CALCNUMPRIMITIVES)(D3D10_PRIMITIVE_TOPOLOGY, UINT);
    typedef int (*PFN_GETSAMPLERMODETYPE)(D3D10_FILTER, D3D10_TEXTURE_ADDRESS_MODE, D3D10_TEXTURE_ADDRESS_MODE);
    typedef void (*PFN_TRANSFERINDICES)(const UINT *, WORD *, UINT);
    typedef HRESULT (*PFN_BUILDER_CREATE)(DWORD, DWORD, MilVertexFormatAttribute, CHwPipeline *, CD3DDeviceLevel1 *,
                                          CBufferDispenser *, CHwVertexBuffer::Builder **);
    typedef HRESULT (*PFN_VB_ADDTRIANGLE)(ITriangleSink<PointXYA> *, const PointXYA *, const PointXYA *,
                                          const PointXYA *);
    typedef HRESULT (*PFN_VB_ADDLINE)(ILineSink<PointXYA> *, const PointXYA *, const PointXYA *);
}

TEST(Diff_D3DHelpers)
{
    auto pfnPopulate = Orig<PFN_POPULATESURFACEDESC>(0x7FF4E0DE418);
    auto pfnMinimal = Orig<PFN_GETMINIMALTEXTUREDESC>(0x7FF4E0EDA2C);
    auto pfnCalc = Orig<PFN_CALCNUMPRIMITIVES>(0x7FF4E0BB208);
    auto pfnSampler = Orig<PFN_GETSAMPLERMODETYPE>(0x7FF4E0BD598);
    if (!pfnPopulate)
        return;

    TestRandom r;
    for (UINT i = 0; i < 2000; i++)
    {
        UINT w = r.NextUInt(5000), h = r.NextUInt(5000);
        DXGI_FORMAT format = (DXGI_FORMAT)r.NextUInt(100);
        // The binary ignores the usage and CPU flags (every caller passes DEFAULT and 0); ours honors them.
        D3D10_USAGE usage = D3D10_USAGE_DEFAULT;
        UINT bind = (UINT)r.Next(), cpu = 0;
        D3D10_TEXTURE2D_DESC a, b;
        memset(&a, 0xCD, sizeof(a));
        memset(&b, 0xCD, sizeof(b));
        PopulateSurfaceDesc(w, h, format, usage, bind, cpu, &a);
        pfnPopulate(w, h, format, usage, bind, cpu, &b);
        CHECK_SAME(a, b);

        CDirect3DCaps caps = {};
        caps.m_uMaxTextureWidth = 1 + r.NextUInt(8192);
        caps.m_uMaxTextureHeight = 1 + r.NextUInt(8192);
        D3D10_TEXTURE2D_DESC c = a, d = a;
        BOOL f1 = GetMinimalTextureDesc(nullptr, format, &caps, &c, FALSE, 0);
        BOOL f2 = pfnMinimal(nullptr, format, &caps, &d, FALSE, 0);
        CHECK_EQ(f1, f2);
        CHECK_SAME(c, d);

        D3D10_PRIMITIVE_TOPOLOGY topology = (D3D10_PRIMITIVE_TOPOLOGY)r.NextUInt(8);
        UINT cVertices = r.NextUInt(4) ? r.NextUInt(10) : (UINT)r.Next();
        CHECK_EQ(CalcNumPrimitives(topology, cVertices), pfnCalc(topology, cVertices));

        // The original's samplers serve every address but a mirrored one, which OpenDWM's serve (D7c): the index of the
        // original where it has one, OpenDWM's otherwise.
        D3D10_FILTER filter = r.NextUInt(2) ? D3D10_FILTER_MIN_MAG_MIP_LINEAR : (D3D10_FILTER)r.NextUInt(0x40);
        D3D10_TEXTURE_ADDRESS_MODE u = (D3D10_TEXTURE_ADDRESS_MODE)r.NextUInt(6);
        D3D10_TEXTURE_ADDRESS_MODE v = (D3D10_TEXTURE_ADDRESS_MODE)r.NextUInt(6);
        auto isOpenDwm = [](D3D10_TEXTURE_ADDRESS_MODE a) { return a == D3D10_TEXTURE_ADDRESS_MIRROR; };
        if (!isOpenDwm(u) && !isOpenDwm(v))
            CHECK_EQ((int)GetSamplerModeType(filter, u, v), pfnSampler(filter, u, v));
        else
            CHECK((int)GetSamplerModeType(filter, u, v) >= SamplerModeType::OpenDwmFirst);
    }
}

// PORT10: OpenDWM's samplers of a mirrored axis (DirectComposition's extend modes, docs/dcomp-plan.md D7c): their index,
// filter by filter and address by address; a bordered axis keeps the original's (clamp).
TEST(Device_OpenDwmSamplerModes)
{
    const D3D10_TEXTURE_ADDRESS_MODE c = D3D10_TEXTURE_ADDRESS_CLAMP, w = D3D10_TEXTURE_ADDRESS_WRAP,
                                     m = D3D10_TEXTURE_ADDRESS_MIRROR, b = D3D10_TEXTURE_ADDRESS_BORDER;
    const D3D10_FILTER point = D3D10_FILTER_MIN_MAG_MIP_POINT, linear = D3D10_FILTER_MIN_MAG_MIP_LINEAR;
    CHECK_EQ((int)GetSamplerModeType(point, m, c), SamplerModeType::OpenDwmFirst + 3 * SamplerAddress::Mirror);
    CHECK_EQ((int)GetSamplerModeType(point, c, m), SamplerModeType::OpenDwmFirst + SamplerAddress::Mirror);
    CHECK_EQ((int)GetSamplerModeType(linear, m, w),
             SamplerModeType::OpenDwmFirst + 9 + 3 * SamplerAddress::Mirror + SamplerAddress::Wrap);
    CHECK_EQ((int)GetSamplerModeType(linear, b, b), SamplerModeType::LinearClampClamp);
    CHECK_EQ((int)GetSamplerModeType(linear, w, c), SamplerModeType::LinearWrapClamp);     // the original's
    CHECK((int)GetSamplerModeType(linear, m, m) < (int)(SamplerModeType::OpenDwmFirst + c_cOpenDwmSamplerModes));
}

TEST(Diff_TransferUIntIndicesAsWords)
{
    auto pfn = Orig<PFN_TRANSFERINDICES>(0x7FF4E0D4720);
    if (!pfn)
        return;

    TestRandom r;
    UINT rgIn[64];
    WORD rgOut1[72], rgOut2[72];
    for (UINT i = 0; i < 500; i++)
    {
        for (UINT k = 0; k < ARRAYSIZE(rgIn); k++)
            rgIn[k] = (UINT)r.Next();
        UINT offset = r.NextUInt(4);        // odd WORD offsets: the unaligned head
        UINT c = 1 + r.NextUInt(64);
        memset(rgOut1, 0xAB, sizeof(rgOut1));
        memset(rgOut2, 0xAB, sizeof(rgOut2));
        DeviceTestAccess::TransferUIntIndicesAsWords(rgIn, rgOut1 + offset, c);
        pfn(rgIn, rgOut2 + offset, c);
        CHECK_SAME(rgOut1, rgOut2);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// The vertex builders

struct DeviceDiffAccess
{
    template <class TVertex>
    static CHwTVertexMappings<TVertex> &Map(CHwVertexBuffer::Builder *p)
    {
        return DeviceTestAccess::Map<TVertex>(static_cast<typename CHwTVertexBuffer<TVertex>::Builder *>(p));
    }
};

namespace
{
    template <class TVertex>
    struct BuilderTraits;

    template <>
    struct BuilderTraits<CD3DVertexXYZDUV2>
    {
        static const ULONGLONG c_eaAddTriangle = 0x7FF4E0D1F30;
        static const ULONGLONG c_eaAddLine = 0x7FF4E158E80;
        static CHwTVertexBuffer<CD3DVertexXYZDUV2> *VB(CD3DDeviceLevel1 *p) { return p->GetVertexBufferXYZDUV2(); }
    };

    template <>
    struct BuilderTraits<CD3DVertexXYZDUV8>
    {
        static const ULONGLONG c_eaAddTriangle = 0x7FF4E1158A0;
        static const ULONGLONG c_eaAddLine = 0x7FF4E1590E4;
        static CHwTVertexBuffer<CD3DVertexXYZDUV8> *VB(CD3DDeviceLevel1 *p) { return p->GetVertexBufferXYZDUV8(); }
    };

    // One random scenario: the formats, the mappings, and a list of geometry calls.
    struct Op
    {
        int kind;               // 0 builder triangle, 1 builder parallelogram, 2 VB triangle, 3 VB line
        MilPoint2F rgpt[4];
        float rga[3];
    };

    struct Scenario
    {
        DWORD mvfIn, mvfOut;
        MilVertexFormatAttribute mvfaAA;
        bool fConstantColor;
        D3DCOLORVALUE color;
        UINT cStages;
        bool rgfMapped[8];
        MILMatrix3x2 rgmat[8];
        int iWaffleStage;       // -1: none
        CMilPointAndSizeF rcWaffle;
        DWORD dwWaffleMode;
        bool fOutside, fNeedInside;
        CMILSurfaceRect rcOutside;
        UINT cOps;
        Op rgOps[8];
    };

    float Coordinate(TestRandom &r)
    {
        switch (r.NextUInt(4))
        {
        case 0:
            return (float)((int)r.NextUInt(140) - 20);
        case 1:
            return (float)((int)r.NextUInt(140) - 20) + 0.5f;
        default:
            return (float)(r.Next() & 0xFFFF) / 65536.0f * 140.0f - 20.0f;
        }
    }

    float Coverage(TestRandom &r)
    {
        switch (r.NextUInt(5))
        {
        case 0:
            return 0.0f;
        case 1:
            return 1.0f;
        default:
            return (float)(r.Next() & 0xFFFFFF) / 16777216.0f;
        }
    }

    template <class TVertex>
    void RandomScenario(TestRandom &r, Scenario &s)
    {
        memset(&s, 0, sizeof(s));
        constexpr bool c_fV2 = TVertex::c_cUV == 2;
        s.cStages = c_fV2 ? 1 + r.NextUInt(2) : 3 + r.NextUInt(6);
        if constexpr (c_fV2)
        {
            if (r.NextUInt(3) == 0)
                s.cStages = 0;
        }
        DWORD mvfUV = s.cStages ? (DWORD)(((1u << s.cStages) - 1) << 8) : 0;
        s.mvfOut = MILVFAttrXYZ | mvfUV | (r.NextUInt(4) ? MILVFAttrDiffuse : 0);
        s.mvfIn = MILVFAttrXY | (r.NextUInt(3) == 0 ? MILVFAttrDiffuse : 0);
        s.mvfaAA = r.NextUInt(2) ? MILVFAttrDiffuse : MILVFAttrNone;
        if constexpr (!c_fV2)
        {
            if (r.NextUInt(4) == 0)
                s.mvfOut = MILVFAttrXYZ | MILVFAttrUV8 | (s.mvfIn & MILVFAttrDiffuse);   // the fast <Z|UV8> expansion
        }
        s.fConstantColor = r.NextUInt(2) != 0;
        s.color = { Coverage(r), Coverage(r), Coverage(r), Coverage(r) };
        UINT cStagesOut = 0;
        for (DWORD m = s.mvfOut >> 8; m; m >>= 1)
            cStagesOut++;
        s.cStages = cStagesOut;
        for (UINT k = 0; k < s.cStages; k++)
        {
            s.rgfMapped[k] = r.NextUInt(4) != 0;
            MILMatrix3x2 &m = s.rgmat[k];
            m.m_11 = (float)((int)r.NextUInt(200) - 100) / 64.0f;
            m.m_12 = r.NextUInt(2) ? 0.0f : (float)((int)r.NextUInt(200) - 100) / 128.0f;
            m.m_21 = r.NextUInt(2) ? 0.0f : (float)((int)r.NextUInt(200) - 100) / 128.0f;
            m.m_22 = (float)((int)r.NextUInt(200) - 100) / 64.0f;
            m.m_dx = Coordinate(r) / 16.0f;
            m.m_dy = Coordinate(r) / 16.0f;
        }
        s.iWaffleStage = -1;
        if (s.cStages && r.NextUInt(4) == 0)
        {
            s.iWaffleStage = (int)r.NextUInt(s.cStages);
            s.rgfMapped[s.iWaffleStage] = true;
            s.rcWaffle.X = (float)r.NextUInt(4) / 8.0f;
            s.rcWaffle.Y = (float)r.NextUInt(4) / 8.0f;
            s.rcWaffle.Width = 0.25f + (float)r.NextUInt(4) / 4.0f;
            s.rcWaffle.Height = 0.25f + (float)r.NextUInt(4) / 4.0f;
            s.dwWaffleMode = WaffleModeEnabled | (r.NextUInt(2) ? WaffleModeFlipXOnOdd : 0) |
                             (r.NextUInt(2) ? WaffleModeFlipYOnOdd : 0);
            // Keep the tile count small: the texture scale is at most a few tiles over the geometry.
            s.rgmat[s.iWaffleStage].m_11 = 1.0f / 32.0f;
            s.rgmat[s.iWaffleStage].m_22 = 1.0f / 32.0f;
            s.rgmat[s.iWaffleStage].m_12 = 0.0f;
            s.rgmat[s.iWaffleStage].m_21 = 0.0f;
        }
        s.fOutside = r.NextUInt(4) == 0;
        s.fNeedInside = r.NextUInt(2) != 0;
        int l = (int)r.NextUInt(40) - 10, t = (int)r.NextUInt(40) - 10;
        s.rcOutside = CMILSurfaceRect(l, t, l + 1 + (int)r.NextUInt(120), t + 1 + (int)r.NextUInt(120));
        s.cOps = 1 + r.NextUInt(ARRAYSIZE(s.rgOps));
        for (UINT i = 0; i < s.cOps; i++)
        {
            Op &op = s.rgOps[i];
            op.kind = (int)r.NextUInt(4);
            for (UINT k = 0; k < 4; k++)
            {
                op.rgpt[k].X = Coordinate(r);
                op.rgpt[k].Y = Coordinate(r);
            }
            if (op.kind == 1)       // a parallelogram: p2 = p1 + p3 - p0
            {
                op.rgpt[2].X = op.rgpt[1].X + op.rgpt[3].X - op.rgpt[0].X;
                op.rgpt[2].Y = op.rgpt[1].Y + op.rgpt[3].Y - op.rgpt[0].Y;
            }
            for (UINT k = 0; k < 3; k++)
                op.rga[k] = Coverage(r);
        }
    }

    // The built vertex lists of one run.
    template <class TVertex>
    struct Snapshot
    {
        HRESULT hrEnd;
        UINT rgc[3];
        TVertex rgv[3][1024];
        BYTE rgbBuilder[sizeof(typename CHwTVertexBuffer<TVertex>::Builder)];
    };

    template <class TVertex>
    HRESULT RunScenario(CD3DDeviceLevel1 *pDevice, const Scenario &s, bool fOriginal, Snapshot<TVertex> &snap)
    {
        typedef BuilderTraits<TVertex> Traits;
        CHwTVertexBuffer<TVertex> *pVB = Traits::VB(pDevice);
        CHwVertexBuffer::Builder *pBuilder = nullptr;
        HRESULT hr;
        if (fOriginal)
            hr = Orig<PFN_BUILDER_CREATE>(0x7FF4E0C0018)(s.mvfIn, s.mvfOut, s.mvfaAA, nullptr, pDevice, nullptr,
                                                         &pBuilder);
        else
            hr = CHwVertexBuffer::Builder::Create(s.mvfIn, s.mvfOut, s.mvfaAA, nullptr, pDevice, nullptr, &pBuilder);
        if (FAILED(hr))
            return hr;
        CHECK_EQ(pBuilder->GetVertexType(), TVertex::c_vertexType);

        DeviceTestAccess::ClearUninitialized<TVertex>(static_cast<typename CHwTVertexBuffer<TVertex>::Builder *>(pBuilder));
        CHwTVertexMappings<TVertex> &map = DeviceDiffAccess::Map<TVertex>(pBuilder);
        if (s.fConstantColor)
        {
            map.m_colorStatic = s.color;        // what SetConstantMapping stores (its colour sources are layer 7b)
            map.m_mvfMapped |= MILVFAttrDiffuse;
        }
        for (UINT k = 0; k < s.cStages; k++)
        {
            if (s.rgfMapped[k])
                CHECK_EQ(pBuilder->SetTextureMapping(k, 0xFFFFFFFF, &s.rgmat[k]), S_OK);
        }
        if (s.iWaffleStage >= 0)
            CHECK_EQ(pBuilder->SetWaffling(s.iWaffleStage, &s.rcWaffle, (WaffleModeFlags)s.dwWaffleMode), S_OK);
        pBuilder->SetOutsideBounds(s.fOutside ? &s.rcOutside : nullptr, s.fNeedInside);
        CHECK_EQ(pBuilder->FinalizeMappings(), S_OK);
        CHECK_EQ(pBuilder->BeginBuilding(), S_OK);

        auto pfnAddTriangle = Orig<PFN_VB_ADDTRIANGLE>(Traits::c_eaAddTriangle);
        auto pfnAddLine = Orig<PFN_VB_ADDLINE>(Traits::c_eaAddLine);
        for (UINT i = 0; i < s.cOps; i++)
        {
            const Op &op = s.rgOps[i];
            MilPoint2F rgpt[4];
            memcpy(rgpt, op.rgpt, sizeof(rgpt));
            PointXYA rgxya[3];
            for (UINT k = 0; k < 3; k++)
                rgxya[k] = { op.rgpt[k].X, op.rgpt[k].Y, op.rga[k] };
            switch (op.kind)
            {
            case 0:
                hr = pBuilder->AddTriangle(rgpt);
                break;
            case 1:
                hr = pBuilder->AddParallelogram(rgpt);
                break;
            case 2:
                if (fOriginal)
                    hr = pfnAddTriangle(pVB, &rgxya[0], &rgxya[1], &rgxya[2]);
                else
                    hr = static_cast<ITriangleSink<PointXYA> *>(pVB)->AddTriangle(rgxya[0], rgxya[1], rgxya[2]);
                break;
            default:
                if (fOriginal)
                    hr = pfnAddLine(pVB, &rgxya[0], &rgxya[1]);
                else
                    hr = static_cast<ILineSink<PointXYA> *>(pVB)->AddLine(rgxya[0], rgxya[1]);
                break;
            }
            CHECK_EQ(hr, S_OK);
        }

        CHwVertexBuffer *pOut = nullptr;
        snap.hrEnd = pBuilder->EndBuilding(&pOut);
        DynArray<TVertex, 1> *rgLists[3] = { &DeviceTestAccess::TriList<TVertex>(pVB),
                                             &DeviceTestAccess::TriStrip<TVertex>(pVB),
                                             &DeviceTestAccess::LineList<TVertex>(pVB) };
        for (UINT k = 0; k < 3; k++)
        {
            snap.rgc[k] = rgLists[k]->GetCount();
            UINT c = snap.rgc[k] < ARRAYSIZE(snap.rgv[k]) ? snap.rgc[k] : ARRAYSIZE(snap.rgv[k]);
            memcpy(snap.rgv[k], rgLists[k]->GetDataBuffer(), c * sizeof(TVertex));
        }
        memcpy(snap.rgbBuilder, pBuilder, sizeof(snap.rgbBuilder));
        DeviceTestAccess::ClearPadding<TVertex>(snap.rgbBuilder);
        delete pBuilder;
        return S_OK;
    }

    template <class TVertex>
    void BuilderDiff(UINT cScenarios, unsigned long long seed)
    {
        if (!Orig<PFN_BUILDER_CREATE>(0x7FF4E0C0018))
            return;
        WarpTestDevice warp;
        if (!warp.Create())
            return;

        TestRandom r;
        r.state ^= seed;
        Snapshot<TVertex> *pOurs = static_cast<Snapshot<TVertex> *>(WPF::g_pProcessHeap->AllocClear(sizeof(Snapshot<TVertex>)));
        Snapshot<TVertex> *pOrig = static_cast<Snapshot<TVertex> *>(WPF::g_pProcessHeap->AllocClear(sizeof(Snapshot<TVertex>)));
        int cFailuresMax = 8;
        UINT cVertices = 0;
        for (UINT i = 0; i < cScenarios; i++)
        {
            Scenario s;
            RandomScenario<TVertex>(r, s);
            memset(pOurs, 0, sizeof(*pOurs));
            memset(pOrig, 0, sizeof(*pOrig));
            HRESULT hr1 = RunScenario<TVertex>(warp.pDevice, s, false, *pOurs);
            HRESULT hr2 = RunScenario<TVertex>(warp.pDevice, s, true, *pOrig);
            CHECK_EQ(hr1, hr2);
            if (FAILED(hr1))
                continue;
            CHECK_EQ(pOurs->hrEnd, pOrig->hrEnd);
            bool fSame = true;
            for (UINT k = 0; k < 3; k++)
            {
                cVertices += pOurs->rgc[k];
                if (pOurs->rgc[k] != pOrig->rgc[k])
                {
                    printf("  scenario %u list %u: %u vs %u vertices\n", i, k, pOurs->rgc[k], pOrig->rgc[k]);
                    fSame = false;
                    continue;
                }
                UINT c = pOurs->rgc[k] < ARRAYSIZE(pOurs->rgv[k]) ? pOurs->rgc[k] : ARRAYSIZE(pOurs->rgv[k]);
                for (UINT v = 0; v < c; v++)
                {
                    if (!SameBits(&pOurs->rgv[k][v], &pOrig->rgv[k][v], sizeof(TVertex)))
                    {
                        printf("  scenario %u list %u vertex %u differs (mvfIn 0x%X out 0x%X aa %d, waffle %d):\n", i, k,
                               v, s.mvfIn, s.mvfOut, s.mvfaAA, s.iWaffleStage);
                        PrintDiff(&pOurs->rgv[k][v], &pOrig->rgv[k][v], sizeof(TVertex));
                        fSame = false;
                        break;
                    }
                }
            }
            // The builders' fields, past the vtable, the expansion pointer (+0x30) excepted.
            BYTE *a = pOurs->rgbBuilder, *b = pOrig->rgbBuilder;
            memset(a + 0x30, 0, 8);
            memset(b + 0x30, 0, 8);
            if (!SameBits(a + 8, b + 8, sizeof(pOurs->rgbBuilder) - 8))
            {
                printf("  scenario %u: builder fields differ\n", i);
                PrintDiff(a, b, sizeof(pOurs->rgbBuilder));
                fSame = false;
            }
            if (!fSame)
            {
                ++g_cFailures;
                if (--cFailuresMax <= 0)
                    break;
            }
        }
        printf("    %u scenarios, %u vertices\n", cScenarios, cVertices);
        GpFree(pOurs);
        GpFree(pOrig);
    }
}

TEST(Diff_VertexBuilderV2)
{
    BuilderDiff<CD3DVertexXYZDUV2>(3000, 0x1234);
}

TEST(Diff_VertexBuilderV8)
{
    BuilderDiff<CD3DVertexXYZDUV8>(2000, 0x5678);
}

// ---------------------------------------------------------------------------------------------------------------------
// The original's device methods on our CD3DDeviceLevel1 (same layout)

TEST(Diff_DeviceMethods)
{
    typedef HRESULT (*PFN_GETSUPPORTEDTEXTUREFORMAT)(const CD3DDeviceLevel1 *, DXGI_FORMAT, DXGI_FORMAT, bool, bool,
                                                     DXGI_FORMAT *);
    typedef void (*PFN_SETSURFACETOCLIPPINGMATRIX)(CD3DDeviceLevel1 *, const MilPointAndSizeL *);
    auto pfnFormat = Orig<PFN_GETSUPPORTEDTEXTUREFORMAT>(0x7FF4E0C4664);
    auto pfnClip = Orig<PFN_SETSURFACETOCLIPPINGMATRIX>(0x7FF4E0CA038);
    if (!pfnFormat)
        return;
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;

    // The formats Windows 7's dwmcore draws.
    static const DXGI_FORMAT s_rgBitmaps[] = { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                               DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM,
                                               DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8_UNORM,
                                               DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM };
    for (DXGI_FORMAT fmtBitmap : s_rgBitmaps)
    {
        static const DXGI_FORMAT s_rgTargets[] = { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM,
                                                   DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT,
                                                   DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_UNKNOWN };
        for (DXGI_FORMAT fmtTarget : s_rgTargets)
        {
            for (UINT flags = 0; flags < 4; flags++)
            {
                DXGI_FORMAT f1 = (DXGI_FORMAT)0xDEAD, f2 = (DXGI_FORMAT)0xDEAD;
                HRESULT hr1 = pDevice->GetSupportedTextureFormat(fmtBitmap, fmtTarget, (flags & 1) != 0,
                                                                 (flags & 2) != 0, &f1);
                HRESULT hr2 = pfnFormat(pDevice, fmtBitmap, fmtTarget, (flags & 1) != 0,
                                        (flags & 2) != 0, &f2);
                CHECK_EQ(hr1, hr2);
                CHECK_EQ(f1, f2);
            }
        }
    }

    // The surface-to-clip matrix.
    TestRandom r;
    for (UINT i = 0; i < 500; i++)
    {
        MilPointAndSizeL rc;
        rc.X = (int)r.NextUInt(4000) - 2000;
        rc.Y = (int)r.NextUInt(4000) - 2000;
        rc.Width = 1 + (int)r.NextUInt(r.NextUInt(2) ? 8192 : 64);
        rc.Height = 1 + (int)r.NextUInt(r.NextUInt(2) ? 8192 : 64);
        DeviceTestAccess::SetSurfaceToClippingMatrix(pDevice, &rc);
        D2DMatrix matOurs = pDevice->GetSurfaceToClippingMatrix();
        pfnClip(pDevice, &rc);
        D2DMatrix matOrig = pDevice->GetSurfaceToClippingMatrix();
        CHECK_SAME(matOurs, matOrig);
    }
}

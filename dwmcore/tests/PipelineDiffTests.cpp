// Differential tests of the pipeline and glyph code against the original: the
// pipeline tables and hashes, DerivePipelineShader (the same shader pair and constant types for the same item lists),
// the destination texture's rectangle helpers, the Gaussian sample calculator, the glyph tank allocator, the glyph
// painter's transforms and the sub-glyph tiling.

#include "Diff.h"
#include "DeviceTestCommon.h"
#include "CBaseGlyphRunPainter.h"
#include "CD3DGlyphBank.h"
#include "CD3DGlyphRun.h"
#include "CD3DGlyphRunPainter.h"
#include "CD3DGlyphTank.h"
#include "CGlyphPainterMemory.h"
#include "CGlyphRunResource.h"
#include "CHw1DConvolutionFilterSampleCalculator.h"
#include "CHwDestinationTexture.h"
#include "CHwPipeline.h"
#include "CHwPipelineShader.h"
#include "ShaderFunctions.h"

namespace
{
    // The fragment counts of the eight stages (the radices of CalcShaderDefinitionHash).
    const UINT c_rgStageSizes[8] = { 4, 3, 2, 4, 6, 3, 3, 6 };

    ShaderFunctionDefinition DecodeHash(DWORD hash)
    {
        ShaderFunctionDefinition d = {};
        for (UINT i = 0; i < 7; i++)
        {
            d.rgFunctions[i] = hash % c_rgStageSizes[i];
            hash /= c_rgStageSizes[i];
        }
        d.rgFunctions[7] = hash;
        return d;
    }

    ShaderFunctionDefinition RandomDefinition(TestRandom &r)
    {
        ShaderFunctionDefinition d = {};
        for (UINT i = 0; i < 8; i++)
            d.rgFunctions[i] = r.NextUInt(c_rgStageSizes[i]);
        return d;
    }

    bool SameUInts(const DynArray<UINT> &a, const DynArray<UINT> &b)
    {
        return a.GetCount() == b.GetCount() && SameBits(a.GetDataBuffer(), b.GetDataBuffer(), 4 * a.GetCount());
    }
}

TEST(Diff_PipelineTables)
{
    typedef DWORD (*PFN_HASH)(const ShaderPipelineItem &);
    typedef TransparencyEffect::Enum (*PFN_TRANSPARENCY)(const ShaderFunctionDefinition &);
    auto pfnHash = Orig<PFN_HASH>(0x7FF4E0FAD7C);
    auto pfnTransparency = Orig<PFN_TRANSPARENCY>(0x7FF4E0BBF40);
    if (!pfnHash)
        return;

    CHECK(SameBits(g_oPipelineEntryTable_2_Elements, OrigDwmcore::Address(0x7FF4E18D800),
                   sizeof(g_oPipelineEntryTable_2_Elements)));
    CHECK(SameBits(g_oPipelineEntryTable_3_Elements, OrigDwmcore::Address(0x7FF4E18DAA0),
                   sizeof(g_oPipelineEntryTable_3_Elements)));
    CHECK(SameBits(g_oPipelineEntryTable_4_Elements, OrigDwmcore::Address(0x7FF4E1923E0),
                   sizeof(g_oPipelineEntryTable_4_Elements)));

    TestRandom r;
    for (UINT i = 0; i < 5000; i++)
    {
        ShaderPipelineItem item;
        item.definition = RandomDefinition(r);
        item.mvfaSourceLocation = r.NextUInt(0x10000);
        CHECK_EQ(GetTransparencyEffect(item.definition), pfnTransparency(item.definition));
        // (the hash takes any index)
        if (r.NextUInt(8) == 0)
            item.definition.rgFunctions[r.NextUInt(8)] = r.NextUInt(20);
        CHECK_EQ(CalcShaderDefinitionHash(item), pfnHash(item));
    }
}

TEST(Diff_DerivePipelineShader)
{
    typedef HRESULT (*PFN_DERIVE)(CHwSurfaceRenderTargetSharedData *, const HwPipelineItem *, UINT, VertexType::Enum,
                                  CHwPipelineShader **);
    auto pfnDerive = Orig<PFN_DERIVE>(0x7FF4E0FADE8);
    if (!pfnDerive)
        return;
    WarpTestDevice warp;
    if (!warp.Create())
        return;
    CD3DDeviceLevel1 *pDevice = warp.pDevice;
    CHwSurfaceRenderTargetSharedData *pShared = pDevice;

    // Load every shader with our code, so the original's loader finds them cached (its own tables are not set up).
    bool rgVertexLoaded[c_cVertexShaders] = {}, rgPixelLoaded[c_cPixelShaders] = {};
    for (UINT i = 0; i < c_cVertexShaders; i++)
    {
        ID3D10VertexShader *p = nullptr;
        rgVertexLoaded[i] = SUCCEEDED(pDevice->LoadVertexShaderFromPrecompiledEntry(i, &p));
        if (p)
            p->Release();
    }
    for (UINT i = 0; i < c_cPixelShaders; i++)
    {
        ID3D10PixelShader *p = nullptr;
        rgPixelLoaded[i] = SUCCEEDED(pDevice->LoadPixelShaderFromPrecompiledEntry(i, &p));
        if (p)
            p->Release();
    }

    auto check = [&](const HwPipelineItem *rgItems, UINT cItems, UINT &cMade) {
        CHwPipelineShader *pOurs = nullptr, *pOrig = nullptr;
        HRESULT hr1 = pShared->DerivePipelineShader(rgItems, cItems, VertexType::XYZDUV2, &pOurs);
        HRESULT hr2 = pfnDerive(pShared, rgItems, cItems, VertexType::XYZDUV2, &pOrig);
        CHECK_EQ(hr1, hr2);
        if (pOurs && pOrig)
        {
            cMade++;
            CHECK(pOurs->m_pDevice == pOrig->m_pDevice);
            CHECK(pOurs->m_pVertexShader == pOrig->m_pVertexShader);
            CHECK(pOurs->m_pPixelShader == pOrig->m_pPixelShader);
            CHECK(SameUInts(pOurs->m_rgVertexConstantTypes, pOrig->m_rgVertexConstantTypes));
            CHECK(SameUInts(pOurs->m_rgPixelConstantTypes, pOrig->m_rgPixelConstantTypes));
        }
        if (pOurs)
            pOurs->Release();
        if (pOrig)
            reinterpret_cast<CMILRefCountBase *>(pOrig)->Release();
    };

    // Every row of the three tables, as item lists whose hashes are the row's.
    UINT cMade = 0, cSkipped = 0;
    const UINT *rgTables[3] = { reinterpret_cast<const UINT *>(g_oPipelineEntryTable_2_Elements),
                                reinterpret_cast<const UINT *>(g_oPipelineEntryTable_3_Elements),
                                reinterpret_cast<const UINT *>(g_oPipelineEntryTable_4_Elements) };
    const UINT rgRows[3] = { ARRAYSIZE(g_oPipelineEntryTable_2_Elements), ARRAYSIZE(g_oPipelineEntryTable_3_Elements),
                             ARRAYSIZE(g_oPipelineEntryTable_4_Elements) };
    TestRandom r;
    for (UINT t = 0; t < 3; t++)
    {
        UINT cItems = t + 2;
        const UINT *pRow = rgTables[t];
        for (UINT row = 0; row < rgRows[t]; row++, pRow += 2 + cItems)
        {
            if (!rgVertexLoaded[pRow[0]] || !rgPixelLoaded[pRow[1]])
            {
                cSkipped++;
                continue;
            }
            HwPipelineItem rgItems[4] = {};
            for (UINT i = 0; i < cItems; i++)
            {
                rgItems[i].dwStage = i;
                rgItems[i].dwSampler = r.NextUInt(4);
                rgItems[i].oShaderDef = DecodeHash(pRow[2 + i]);
                rgItems[i].mvfaSourceLocation = (MilVertexFormatAttribute)r.NextUInt(0x10000);
            }
            check(rgItems, cItems, cMade);
        }
    }

    // Random lists of 1 to 5 items (mostly without a matching row).
    for (UINT i = 0; i < 3000; i++)
    {
        UINT cItems = 1 + r.NextUInt(5);
        HwPipelineItem rgItems[5] = {};
        for (UINT k = 0; k < cItems; k++)
            rgItems[k].oShaderDef = RandomDefinition(r);
        if (cItems <= 4)
            check(rgItems, cItems, cMade);
    }
    CHECK(cMade > 800);
    printf("    %u shaders compared, %u rows skipped (shader not available on WARP)\n", cMade, cSkipped);
}

TEST(Diff_DestinationTextureRects)
{
    typedef void (*PFN_INFLATE)(UINT, UINT, UINT, UINT, UINT, const CMILSurfaceRect &, CMILSurfaceRect *);
    typedef void (*PFN_TEXTURESPACE)(const D2DVector2 &, const CMILSurfaceRect &, CMILSurfaceRect *);
    typedef void (*PFN_COORDINATES)(const D2DVector2 &, const D2DVector2 &, const CMilRectL &, CMilRectF *);
    auto pfnInflate = Orig<PFN_INFLATE>(0x7FF4E0C8D24);
    auto pfnTextureSpace = Orig<PFN_TEXTURESPACE>(0x7FF4E0C8D64);
    auto pfnCoordinates = Orig<PFN_COORDINATES>(0x7FF4E0C9B40);
    if (!pfnInflate)
        return;

    TestRandom r;
    for (UINT i = 0; i < 20000; i++)
    {
        auto coordinate = [&]() { return (int)r.NextUInt(3000) - 1000; };
        CMILSurfaceRect rc(coordinate(), coordinate(), coordinate(), coordinate());
        UINT alignment = r.NextUInt(3) ? 1 + r.NextUInt(8) : 1u << r.NextUInt(6);
        UINT inflate = r.NextUInt(20);
        UINT width = r.NextUInt(2000), height = r.NextUInt(2000);
        CMILSurfaceRect a, b;
        memset(&a, 0xCD, sizeof(a));
        memset(&b, 0xCD, sizeof(b));
        CHwDestinationTexture::TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(alignment, 1, inflate, width,
                                                                                     height, rc, &a);
        pfnInflate(alignment, 1, inflate, width, height, rc, &b);
        CHECK_SAME(a, b);

        D2DVector2 origin = { (float)coordinate() * 0.5f, (float)coordinate() * 0.25f };
        D2DVector2 texel = { 1.0f / (1 + r.NextUInt(2000)), 1.0f / (1 + r.NextUInt(2000)) };
        CMILSurfaceRect c, d;
        CHwDestinationTexture::TransformDeviceSpaceBoundsToTextureSpaceBounds(origin, rc, &c);
        pfnTextureSpace(origin, rc, &d);
        CHECK_SAME(c, d);
        CMilRectL rcL(rc.left, rc.top, rc.right, rc.bottom);
        CMilRectF e, f;
        CHwDestinationTexture::TransformDeviceSpaceToTextureCoordinates(origin, texel, rcL, &e);
        pfnCoordinates(origin, texel, rcL, &f);
        CHECK_SAME(e, f);
    }
}

TEST(Diff_ConvolutionSamples)
{
    typedef void (*PFN_RESET)(void *, UINT);
    typedef bool (*PFN_NEXT)(void *, float *);
    typedef void (*PFN_SET)(void *, float);
    auto pfnReset = Orig<PFN_RESET>(0x7FF4E1050B0);
    auto pfnNext = Orig<PFN_NEXT>(0x7FF4E105490);
    auto pfnSet = Orig<PFN_SET>(0x7FF4E1052E0);
    if (!pfnReset)
        return;

    TestRandom r;
    for (UINT i = 0; i < 2000; i++)
    {
        CHw1DConvolutionFilterSampleCalculator ours;
        alignas(16) BYTE orig[sizeof(CHw1DConvolutionFilterSampleCalculator)];
        memcpy(orig, &ours, sizeof(orig));
        UINT radius = r.NextUInt(50);
        ours.ResetSamples(radius);
        pfnReset(orig, radius);
        for (;;)
        {
            float p1 = -1.0f, p2 = -1.0f;
            bool f1 = ours.GetNextSamplePositionForWeightSetting(&p1);
            bool f2 = pfnNext(orig, &p2);
            CHECK_EQ(f1, f2);
            CHECK_SAME(p1, p2);
            if (!f1 || !f2)
                break;
            float weight = (float)r.NextUInt(1000) / 997.0f + (r.NextUInt(10) == 0 ? 0.0f : 0.001f);
            ours.SetInputSampleWeight(weight);
            pfnSet(orig, weight);
        }
        CHECK(SameBits(&ours, orig, sizeof(orig)));
    }
}

TEST(Diff_GlyphTank)
{
    typedef HRESULT (*PFN_ALLOC)(void *, UINT, UINT, POINT *);
    typedef void (*PFN_FREE)(void *, UINT, UINT, POINT);
    auto pfnAlloc = Orig<PFN_ALLOC>(0x7FF4E0F295C);
    auto pfnFree = Orig<PFN_FREE>(0x7FF4E0F15C4);
    if (!pfnAlloc)
        return;

    TestRandom r;
    for (UINT round = 0; round < 200; round++)
    {
        // Tanks without a texture: only the allocator's fields are used.
        alignas(16) BYTE oursBytes[sizeof(CD3DGlyphTank)] = {}, origBytes[sizeof(CD3DGlyphTank)] = {};
        CD3DGlyphTank *pOurs = reinterpret_cast<CD3DGlyphTank *>(oursBytes);
        pOurs->m_uWidth = 64 + r.NextUInt(2048);
        pOurs->m_uHeight = 16 + r.NextUInt(256);
        memcpy(origBytes, oursBytes, sizeof(origBytes));

        struct Allocation
        {
            UINT w, h;
            POINT pt;
        } rgAllocations[64];
        UINT cAllocations = 0;
        for (UINT i = 0; i < 400; i++)
        {
            if (cAllocations && r.NextUInt(3) == 0)
            {
                UINT k = r.NextUInt(2) ? cAllocations - 1 : r.NextUInt(cAllocations);
                Allocation a = rgAllocations[k];
                rgAllocations[k] = rgAllocations[--cAllocations];
                pOurs->FreeRect(a.w, a.h, a.pt);
                pfnFree(origBytes, a.w, a.h, a.pt);
            }
            else
            {
                UINT w = 1 + r.NextUInt(r.NextUInt(8) ? 60 : 600), h = 1 + r.NextUInt(r.NextUInt(8) ? 30 : 300);
                POINT pt1 = {}, pt2 = {};
                HRESULT hr1 = pOurs->AllocRect(w, h, &pt1);
                HRESULT hr2 = pfnAlloc(origBytes, w, h, &pt2);
                CHECK_EQ(hr1, hr2);
                CHECK_SAME(pt1, pt2);
                if (SUCCEEDED(hr1) && cAllocations < ARRAYSIZE(rgAllocations))
                    rgAllocations[cAllocations++] = { w, h, pt1 };
            }
            if (!SameBits(oursBytes, origBytes, sizeof(oursBytes)))
            {
                CHECK(false);
                break;
            }
        }
    }
}

namespace
{
    // The objects a glyph painter reads, as in the layer-3 glyph tests: a zeroed run (no glyphs), no context.
    struct PainterSetup
    {
        alignas(16) BYTE painter[sizeof(CD3DGlyphRunPainter)];
        alignas(16) BYTE run[(sizeof(CGlyphRunResource) + 15) & ~15];
        CGlyphPainterMemory memory;

        void Init()
        {
            memset(painter, 0, sizeof(painter));
            memset(run, 0, sizeof(run));
        }
        CD3DGlyphRunPainter *Painter() { return reinterpret_cast<CD3DGlyphRunPainter *>(painter); }
        CGlyphRunResource *Run() { return reinterpret_cast<CGlyphRunResource *>(run); }
    };

    float RandomScale(TestRandom &r)
    {
        float f = (float)(1 + r.NextUInt(4000)) / 1000.0f;
        return r.NextUInt(8) == 0 ? -f : f;
    }
}

TEST(Diff_GlyphPainterTransforms)
{
    typedef const MILMatrix3x2 &(*PFN_PRECOMP)(void *, CGlyphPainterMemory *, CGlyphRunResource *, float, float, UINT);
    typedef HRESULT (*PFN_PREPARE)(void *, CBaseGlyphRun *);
    auto pfnPrecomp = Orig<PFN_PRECOMP>(0x7FF4E0F3218);
    auto pfnPrepare = Orig<PFN_PREPARE>(0x7FF4E0D5F4C);
    if (!pfnPrecomp)
        return;

    static PainterSetup ours, orig;
    TestRandom r;
    for (UINT i = 0; i < 5000; i++)
    {
        ours.Init();
        orig.Init();
        float scaleX = RandomScale(r), scaleY = RandomScale(r);
        UINT face = r.NextUInt(10);
        const MILMatrix3x2 &m1 = ours.Painter()->InitForPrecomp(&ours.memory, ours.Run(), scaleX, scaleY, face);
        const MILMatrix3x2 &m2 = pfnPrecomp(orig.painter, &orig.memory, orig.Run(), scaleX, scaleY, face);
        CHECK((const BYTE *)&m1 - ours.painter == (const BYTE *)&m2 - orig.painter);

        // A random world transform as Init would leave it, then PrepareTransforms.
        MILMatrix3x2 world = { RandomScale(r), r.NextUInt(2) ? 0.0f : RandomScale(r), r.NextUInt(2) ? 0.0f : RandomScale(r),
                               RandomScale(r), (float)r.NextUInt(1000) - 500.0f, (float)r.NextUInt(1000) - 500.0f };
        CD3DGlyphRunPainter *pOurs = ours.Painter();
        CD3DGlyphRunPainter *pOrig = orig.Painter();
        pOurs->m_matWorldToDevice = world;
        pOrig->m_matWorldToDevice = world;
        pOurs->m_glyphScaleX = pOrig->m_glyphScaleX = RandomScale(r);
        pOurs->m_glyphScaleY = pOrig->m_glyphScaleY = RandomScale(r);
        CHECK_EQ(pOurs->PrepareTransforms(nullptr), pfnPrepare(orig.painter, nullptr));
        // From the world transform to the realization (the run and memory pointers differ: each setup has its own).
        CHECK(SameBits(ours.painter + 0x78, orig.painter + 0x78, 0x118 - 0x78));
        CHECK_EQ(pOurs->m_fSmallScale, pOrig->m_fSmallScale);
    }
}

TEST(Diff_GlyphGeometry)
{
    typedef HRESULT (*PFN_VALIDATE)(CD3DGlyphRun *, CD3DGlyphRunPainter *);
    auto pfnValidate = Orig<PFN_VALIDATE>(0x7FF4E0D5EFC);
    if (!pfnValidate)
        return;
    WarpTestDevice warp;
    if (!warp.Create())
        return;

    static PainterSetup ours, orig;
    static BYTE alphaMap[16];
    TestRandom r;
    for (UINT i = 0; i < 2000; i++)
    {
        ours.Init();
        orig.Init();
        PainterSetup *rgSetups[2] = { &ours, &orig };
        for (PainterSetup *p : rgSetups)
        {
            p->Painter()->m_pRun = p->Run();
            p->Painter()->m_pMemory = &p->memory;
            p->Painter()->m_pDevice = warp.pDevice;
            p->Painter()->m_pAlphaMap = alphaMap;      // EnsureAlphaMap has nothing to do
            p->Painter()->m_glyphScaleX = p->Painter()->m_glyphScaleY = 1.0f;
            p->Painter()->m_matWorldToDevice = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
        }
        CD3DGlyphRun runOurs = {}, runOrig = {};
        int left = (int)r.NextUInt(20000) - 10000, top = (int)r.NextUInt(2000) - 1000;
        runOurs.m_rcAlpha = { left, top, left + 1 + (int)r.NextUInt(r.NextUInt(4) ? 300 : 9000),
                              top + 1 + (int)r.NextUInt(r.NextUInt(4) ? 60 : 1500) };
        runOurs.m_flags = r.NextUInt(2) ? CBaseGlyphRun::c_fEmpty : 0;
        runOrig.m_rcAlpha = runOurs.m_rcAlpha;
        runOrig.m_flags = runOurs.m_flags;

        CHECK_EQ(runOurs.ValidateGeometry(ours.Painter()), pfnValidate(&runOrig, orig.Painter()));
        CHECK_EQ(runOurs.m_flags, runOrig.m_flags);
        CD3DSubGlyph *a = runOurs.m_pSubGlyphs, *b = runOrig.m_pSubGlyphs;
        UINT cSubGlyphs = 0;
        for (; a && b; a = a->m_pNext, b = b->m_pNext, cSubGlyphs++)
        {
            if (!SameBits(&a->m_rc, &b->m_rc, sizeof(RECT) + sizeof(POINT)) || a->m_pTank || b->m_pTank)
            {
                CHECK(false);
                break;
            }
        }
        CHECK(a == nullptr && b == nullptr);
        runOurs.FreeSubGlyphs();
        runOrig.FreeSubGlyphs();
    }
}

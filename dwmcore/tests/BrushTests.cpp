// The MIL brushes, the mesh and the ambient light, differential. The original's
// objects are called through our interface declarations where they have vtables, which also checks the slot order.

#include "Diff.h"
#include "CMILBrushSolid.h"
#include "CMILBrushLinearGradient.h"
#include "CMILBrushBitmap.h"
#include "CMILMesh3D.h"
#include "CMILLight.h"

namespace
{
    D3DCOLORVALUE RandomColor(TestRandom &rnd)
    {
        D3DCOLORVALUE c = { rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat() };
        if (rnd.NextUInt(3) == 0)
            c.a = (float)((int)rnd.NextUInt(5) - 2) * 1.0e-7f;
        return c;
    }

    MilPoint2F RandomPoint(TestRandom &rnd)
    {
        MilPoint2F p = { rnd.NextFloat(), rnd.NextFloat() };
        return p;
    }

    bool SameColorData(const CGradientColorData &a, const CGradientColorData &b)
    {
        return a.m_colors.GetCount() == b.m_colors.GetCount() &&
               a.m_positions.GetCount() == b.m_positions.GetCount() &&
               SameBits(a.m_colors.GetDataBuffer(), b.m_colors.GetDataBuffer(),
                        sizeof(D3DCOLORVALUE) * a.m_colors.GetCount()) &&
               SameBits(a.m_positions.GetDataBuffer(), b.m_positions.GetDataBuffer(),
                        sizeof(float) * a.m_positions.GetCount());
    }
}

TEST(Diff_CMILBrushSolid)
{
    typedef void (*PFNCTOR)(void *, void *);
    typedef BOOL (*PFNHASZERO)(const void *);
    typedef HRESULT (*PFNFIND)(void *, REFIID, void **);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E0B5E1C);
    PFNHASZERO pfnHasZero = Orig<PFNHASZERO>(0x7FF4E0D5880);
    PFNFIND pfnFind = Orig<PFNFIND>(0x7FF4E1717DC);
    if (!pfnCtor)
        return;

    alignas(16) BYTE origStorage[sizeof(CMILBrushSolid)] = {};
    pfnCtor(origStorage, nullptr);
    CMILBrushSolid ours(nullptr);
    IMILBrushSolid *pOrig = reinterpret_cast<IMILBrushSolid *>(origStorage + 0x20);
    CMILBrush *pOrigBrush = reinterpret_cast<CMILBrush *>(origStorage + 0x18);

    CHECK(pOrigBrush->GetType() == BrushSolid && ours.GetType() == BrushSolid);
    CHECK(pOrig->GetClass() == pOrigBrush);
    CHECK(ours.GetClass() == static_cast<CMILBrush *>(&ours));

    TestRandom rnd;
    for (int i = 0; i < 2000; ++i)
    {
        D3DCOLORVALUE c = RandomColor(rnd);
        pOrig->SetColor(&c);
        static_cast<IMILBrushSolid &>(ours).SetColor(&c);
        D3DCOLORVALUE cOurs = {}, cOrig = {};
        CHECK_EQ(static_cast<IMILBrushSolid &>(ours).GetColor(&cOurs), pOrig->GetColor(&cOrig));
        CHECK_SAME(cOurs, cOrig);
        CHECK_EQ(ours.HasZeroAlpha(), pfnHasZero(origStorage));
        CHECK_EQ(ours.ObviouslyHasZeroAlpha(), pOrigBrush->ObviouslyHasZeroAlpha());
    }
    CHECK_EQ(static_cast<IMILBrushSolid &>(ours).GetColor(nullptr), pOrig->GetColor(nullptr));

    const IID *iids[] = { &IID_IMILBrush, &IID_IMILBrushSolid, &IID_IMILBrushLinearGradient, &IID_IMILMesh3D };
    for (const IID *piid : iids)
    {
        void *pvOurs = nullptr, *pvOrig = nullptr;
        CHECK_EQ(ours.HrFindInterface(*piid, &pvOurs), pfnFind(origStorage, *piid, &pvOrig));
        CHECK_EQ(pvOurs ? (BYTE *)pvOurs - (BYTE *)&ours : -1, pvOrig ? (BYTE *)pvOrig - origStorage : -1);
    }
}

TEST(Diff_CMILBrushLinearGradient)
{
    typedef void (*PFNCTOR)(void *, void *);
    typedef void (*PFNDTOR)(void *);
    typedef HRESULT (*PFNFIND)(void *, REFIID, void **);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E171880);
    PFNDTOR pfnDtor = Orig<PFNDTOR>(0x7FF4E171918);
    PFNFIND pfnFind = Orig<PFNFIND>(0x7FF4E1719A8);
    if (!pfnCtor)
        return;

    TestRandom rnd;
    for (int round = 0; round < 50; ++round)
    {
        alignas(16) BYTE origStorage[sizeof(CMILBrushLinearGradient)] = {};
        pfnCtor(origStorage, nullptr);
        CMILBrushGradient *pOrigObject = reinterpret_cast<CMILBrushGradient *>(origStorage);
        IMILBrushGradient *pOrig = reinterpret_cast<IMILBrushGradient *>(origStorage + 0x60);
        IMILBrushLinearGradient *pOrigLinear = reinterpret_cast<IMILBrushLinearGradient *>(origStorage + 0xD0);
        CMILBrushLinearGradient *pOurObject = HeapNew<CMILBrushLinearGradient>((CMILFactory *)nullptr);
        CMILBrushLinearGradient &ours = *pOurObject;
        IMILBrushGradient *pOurs = static_cast<IMILBrushGradient *>(static_cast<CMILBrushGradient *>(&ours));
        IMILBrushLinearGradient *pOursLinear = &ours;

        CHECK(reinterpret_cast<CMILBrush *>(origStorage + 0x18)->GetType() == ours.GetType());
        CHECK(pOrig->GetClass() == reinterpret_cast<CMILBrush *>(origStorage + 0x18));
        CHECK(pOrigLinear->GetClass() == reinterpret_cast<CMILBrush *>(origStorage + 0x18));

        for (int i = 0; i < 40; ++i)
        {
            HRESULT hrOurs = S_OK, hrOrig = S_OK;
            switch (rnd.NextUInt(8))
            {
            case 0:
            {
                D3DCOLORVALUE colors[8];
                UINT n = rnd.NextUInt(9);
                for (UINT k = 0; k < n; ++k)
                    colors[k] = RandomColor(rnd);
                if (rnd.NextUInt(2))
                {
                    hrOurs = pOurs->SetColors(colors, n);
                    hrOrig = pOrig->SetColors(colors, n);
                }
                else
                {
                    const D3DCOLORVALUE *pc = colors;
                    hrOurs = static_cast<CMILBrushGradient &>(ours).SetColors(pc, n);
                    hrOrig = pOrigObject->SetColors(pc, n);    // the CMILObject-vtable slot
                }
                break;
            }
            case 1:
            {
                D3DCOLORVALUE c = RandomColor(rnd);
                float position = rnd.NextFloat();
                const D3DCOLORVALUE *pc = rnd.NextUInt(8) ? &c : nullptr;
                hrOurs = (rnd.NextUInt(2) ? pOurs : pOursLinear)->AddColorWithPosition(pc, position);
                hrOrig = (i & 1 ? pOrig : pOrigLinear)->AddColorWithPosition(pc, position);
                break;
            }
            case 2:
            {
                MilGradientWrapMode::Enum mode = (MilGradientWrapMode::Enum)rnd.NextUInt(4);
                hrOurs = pOurs->SetWrapMode(mode);
                hrOrig = pOrigLinear->SetWrapMode(mode);
                break;
            }
            case 3:
            {
                MilColorInterpolationMode::Enum mode = (MilColorInterpolationMode::Enum)rnd.NextUInt(3);
                hrOurs = pOursLinear->SetColorInterpolationMode(mode);
                hrOrig = pOrig->SetColorInterpolationMode(mode);
                CHECK_EQ(pOurs->GetColorInterpolationMode(), pOrigLinear->GetColorInterpolationMode());
                break;
            }
            case 4:
            {
                MilPoint2F a = RandomPoint(rnd), b = RandomPoint(rnd), c = RandomPoint(rnd);
                pOurs->SetEndPoints(&a, &b, &c);
                pOrigLinear->SetEndPoints(&a, &b, &c);
                break;
            }
            case 5:
            {
                MilPoint2F a = RandomPoint(rnd), b = RandomPoint(rnd);
                pOursLinear->SetLinePoints(&a, &b);
                pOrigLinear->SetLinePoints(&a, &b);
                break;
            }
            case 6:
            {
                UINT tOurs = 0, tOrig = 0;
                hrOurs = ours.GetUniquenessToken(&tOurs);
                hrOrig = pOrigObject->GetUniquenessToken(&tOrig);
                CHECK_EQ(tOurs, tOrig);
                break;
            }
            default:
            {
                MilPoint2F p[3], q[3];
                ours.GetEndPoints(&p[0], &p[1], &p[2]);
                memcpy(q, origStorage + 0x6C, sizeof(q));
                CHECK_SAME(p, q);
                break;
            }
            }
            CHECK_EQ(hrOurs, hrOrig);
        }
        const CMILBrushGradient &orig = *pOrigObject;
        CHECK_EQ(ours.m_uniqueness, orig.m_uniqueness);
        CHECK(SameBits(&ours.m_ptStart, &orig.m_ptStart, 3 * sizeof(MilPoint2F)));
        CHECK(SameColorData(ours.m_colorData, orig.m_colorData));
        CHECK_EQ((int)ours.m_wrapMode, (int)orig.m_wrapMode);
        CHECK_EQ((int)ours.m_interpolationMode, (int)orig.m_interpolationMode);

        const IID *iids[] = { &IID_IMILBrush, &IID_IMILBrushSolid, &IID_IMILBrushLinearGradient, &IID_IMILMesh3D };
        for (const IID *piid : iids)
        {
            void *pvOurs = nullptr, *pvOrig = nullptr;
            CHECK_EQ(ours.HrFindInterface(*piid, &pvOurs), pfnFind(origStorage, *piid, &pvOrig));
            CHECK_EQ(pvOurs ? (BYTE *)pvOurs - (BYTE *)&ours : -1, pvOrig ? (BYTE *)pvOrig - origStorage : -1);
        }
        pfnDtor(origStorage);
        delete pOurObject;
    }
}

TEST(Diff_CMILBrushBitmap)
{
    typedef void (*PFNCTOR)(void *, void *);
    typedef void (*PFNDTOR)(void *);
    typedef void (*PFNSETXFORM)(void *, const CBaseMatrix *, int);
    typedef HRESULT (*PFNSETWRAP)(void *, int, D3DCOLORVALUE *);
    typedef HRESULT (*PFNSETMODS)(void *, UINT, const D3DCOLORVALUE *, const D3DCOLORVALUE *);
    typedef void (*PFNGETSAMPLE)(void *, const CBaseMatrix *, CBaseMatrix *);
    typedef void (*PFNWRAPINIT)(void *, void *, IMILBitmapSource *, UINT, const CColorKey *, int, const CBaseMatrix *,
                                int);
    typedef void (*PFNWRAPDTOR)(void *);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E0E4850);
    PFNDTOR pfnDtor = Orig<PFNDTOR>(0x7FF4E0E48FC);
    PFNSETXFORM pfnSetXform = Orig<PFNSETXFORM>(0x7FF4E0EE620);
    PFNSETWRAP pfnSetWrap = Orig<PFNSETWRAP>(0x7FF4E0EE674);
    PFNSETMODS pfnSetMods = Orig<PFNSETMODS>(0x7FF4E0EF2C0);
    PFNGETSAMPLE pfnGetSample = Orig<PFNGETSAMPLE>(0x7FF4E0BFBAC);
    PFNWRAPINIT pfnWrapInit = Orig<PFNWRAPINIT>(0x7FF4E0BBE60);
    PFNWRAPDTOR pfnWrapDtor = Orig<PFNWRAPDTOR>(0x7FF4E0BE620);
    if (!pfnCtor)
        return;

    alignas(16) BYTE origStorage[sizeof(CMILBrushBitmap)] = {};
    pfnCtor(origStorage, nullptr);
    CMILBrushBitmap &orig = *reinterpret_cast<CMILBrushBitmap *>(origStorage);
    CMILBrushBitmap ours(nullptr);
    CMILBrush *pOrigBrush = reinterpret_cast<CMILBrush *>(origStorage + 0x18);
    CHECK(pOrigBrush->GetType() == BrushBitmap && ours.GetType() == BrushBitmap);
    CHECK(SameBits(&ours.m_uniqueness, &orig.m_uniqueness, 0xEC - 0x60));

    TestRandom rnd;
    for (int i = 0; i < 3000; ++i)
    {
        switch (rnd.NextUInt(5))
        {
        case 0:
        {
            CBaseMatrix m;
            for (float &f : m.m)
                f = rnd.NextFloat();
            int xSpace = (int)rnd.NextUInt(2);
            ours.SetBitmapToXSpaceTransform(&m, (XSpaceDefinition)xSpace);
            pfnSetXform(origStorage, &m, xSpace);
            break;
        }
        case 1:
        {
            int mode = rnd.NextUInt(3) ? 0 : (int)rnd.NextUInt(6);
            CHECK_EQ(ours.SetWrapMode((MilBitmapWrapMode::Enum)mode, nullptr), pfnSetWrap(origStorage, mode, nullptr));
            break;
        }
        case 2:
        {
            D3DCOLORVALUE lo = RandomColor(rnd), hi = RandomColor(rnd);
            if (rnd.NextUInt(2))
            {
                lo = { 0.2f, 0.2f, 0.2f, 0.0f };
                hi = { 0.4f, 0.5f, 0.6f, 1.0f };
            }
            UINT flags = rnd.NextUInt(8);
            const D3DCOLORVALUE *plo = rnd.NextUInt(6) ? &lo : nullptr;
            CHECK_EQ(ours.SetSourceModifications(flags, plo, &hi), pfnSetMods(origStorage, flags, plo, &hi));
            break;
        }
        case 3:
        {
            CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> world;
            for (float &f : world.m)
                f = (float)((int)rnd.NextUInt(9) - 4) / 2.0f;
            CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::DeviceHPC> mOurs, mOrig;
            ours.GetBitmapToSampleSpaceTransform(world, mOurs);
            pfnGetSample(origStorage, &world, &mOrig);
            CHECK_SAME(mOurs, mOrig);
            break;
        }
        default:
        {
            CBaseMatrix m;
            for (float &f : m.m)
                f = rnd.NextFloat();
            CColorKey key;
            key.m_min = RandomColor(rnd);
            const CColorKey *pKey = rnd.NextUInt(2) ? &key : nullptr;
            UINT flags = rnd.NextUInt(8);
            int xSpace = (int)rnd.NextUInt(2);
            IMILBitmapSource *pBitmap = reinterpret_cast<IMILBitmapSource *>((UINT_PTR)0x1000 * (1 + rnd.NextUInt(8)));
            {
                CMILBrushBitmapLocalSetterWrapper wrapper(&ours, pBitmap, flags, pKey, MilBitmapWrapMode::Extend, &m,
                                                          (XSpaceDefinition)xSpace);
                void *pWrapperOrig = nullptr;
                pfnWrapInit(&pWrapperOrig, origStorage, pBitmap, flags, pKey, 0, &m, xSpace);
                CHECK(SameBits(&ours.m_uniqueness, &orig.m_uniqueness, 0xEC - 0x60));
                pfnWrapDtor(&pWrapperOrig);
            }
            break;
        }
        }
        if (!SameBits(&ours.m_uniqueness, &orig.m_uniqueness, 0xEC - 0x60))
        {
            printf("  FAILED Diff_CMILBrushBitmap step %d\n", i);
            PrintDiff(&ours, &orig, sizeof(CMILBrushBitmap));
            ++g_cFailures;
            break;
        }
        CHECK_EQ(ours.ObviouslyHasZeroAlpha(), pOrigBrush->ObviouslyHasZeroAlpha());
    }
    float opacities[] = { 0.0f, -0.0f, 1.0f, 0.5f };
    for (float opacity : opacities)
    {
        ours.m_opacity = opacity;
        orig.m_opacity = opacity;
        CHECK_EQ(ours.ObviouslyHasZeroAlpha(), pOrigBrush->ObviouslyHasZeroAlpha());
    }
    unsigned int nanBits = 0x7FC00000;
    memcpy(&ours.m_opacity, &nanBits, 4);
    memcpy(&orig.m_opacity, &nanBits, 4);
    CHECK_EQ(ours.ObviouslyHasZeroAlpha(), pOrigBrush->ObviouslyHasZeroAlpha());
    pfnDtor(origStorage);
}

TEST(Diff_CMILMesh3D)
{
    typedef HRESULT (*PFNCREATE)(void *, UINT, UINT, IMILMesh3D **);
    typedef HRESULT (*PFNTEXBOUNDS)(void *, CRectF<CoordinateSpace::BaseSampling> *);
    PFNCREATE pfnCreate = Orig<PFNCREATE>(0x7FF4E0ED02C);
    PFNTEXBOUNDS pfnTexBounds = Orig<PFNTEXBOUNDS>(0x7FF4E0EA2C8);
    if (!pfnCreate)
        return;

    TestRandom rnd;
    for (int round = 0; round < 300; ++round)
    {
        UINT cVertices = rnd.NextUInt(6) == 0 ? 0 : 1 + rnd.NextUInt(40);
        UINT cIndices = rnd.NextUInt(6) == 0 ? 0 : 1 + rnd.NextUInt(60);
        IMILMesh3D *pOurs = nullptr, *pOrig = nullptr;
        CHECK_EQ(CMILMesh3D::Create(nullptr, cVertices, cIndices, &pOurs), pfnCreate(nullptr, cVertices, cIndices, &pOrig));
        if (!pOurs || !pOrig)
            return;
        CMILMesh3D *pOursObject = static_cast<CMILMesh3D *>(pOurs);
        CMILMesh3D *pOrigObject = reinterpret_cast<CMILMesh3D *>(reinterpret_cast<BYTE *>(pOrig) - 0x18);
        CHECK_EQ(pOurs->GetNumVertices(), pOrig->GetNumVertices());
        // The arrays start uninitialized: give both the same contents.
        {
            static D2DVector3 zeroPositions[41];
            static D2DVector2 zeroCoordinates[41];
            static UINT zeroIndices[61];
            IMILMesh3D *meshes[2] = { pOurs, pOrig };
            for (IMILMesh3D *p : meshes)
            {
                p->CopyPositionsFrom(zeroPositions, sizeof(D2DVector3) * cVertices);
                p->CopyTextureCoordinatesFrom(zeroCoordinates, sizeof(D2DVector2) * cVertices);
                p->CopyIndicesFrom(zeroIndices, sizeof(UINT) * cIndices);
            }
        }

        for (int step = 0; step < 12; ++step)
        {
            D2DVector3 positions[41];
            D2DVector2 coordinates[41];
            MilPoint2D doubles[41];
            UINT indices[61];
            DWORD colors[41];
            for (UINT k = 0; k < 41; ++k)
            {
                positions[k] = D2DVector3(rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat());
                coordinates[k].x = rnd.NextUInt(10) ? (float)rnd.NextUInt(100) / 64.0f : rnd.NextFloat();
                coordinates[k].y = rnd.NextUInt(10) ? (float)rnd.NextUInt(100) / 64.0f : rnd.NextFloat();
                doubles[k].X = (double)rnd.NextFloat() * 1.000001;
                doubles[k].Y = (double)rnd.NextFloat();
                colors[k] = (DWORD)rnd.Next();
            }
            for (UINT k = 0; k < 61; ++k)
                indices[k] = (UINT)rnd.Next();
            HRESULT hrOurs = S_OK, hrOrig = S_OK;
            size_t cbWrong = rnd.NextUInt(4) == 0 ? 4 : 0;
            switch (rnd.NextUInt(8))
            {
            case 0:
            {
                size_t cb = sizeof(D2DVector3) * cVertices - cbWrong;
                hrOurs = pOurs->CopyPositionsFrom(positions, cb);
                hrOrig = pOrig->CopyPositionsFrom(positions, cb);
                break;
            }
            case 1:
            {
                size_t cb = sizeof(D2DVector2) * cVertices - cbWrong;
                const D2DVector2 *p = rnd.NextUInt(6) ? coordinates : nullptr;
                hrOurs = pOurs->CopyTextureCoordinatesFrom(p, cb);
                hrOrig = pOrig->CopyTextureCoordinatesFrom(p, cb);
                break;
            }
            case 2:
            {
                size_t cb = sizeof(UINT) * cIndices - cbWrong;
                hrOurs = pOurs->CopyIndicesFrom(indices, cb);
                hrOrig = pOrig->CopyIndicesFrom(indices, cb);
                break;
            }
            case 3:
            {
                size_t cb = rnd.NextUInt(4) == 0 ? 0 : sizeof(DWORD) * cVertices - (rnd.NextUInt(6) == 0 ? 2 : 0);
                hrOurs = pOurs->CopyBlendColorsFrom(colors, cb);
                hrOrig = pOrig->CopyBlendColorsFrom(colors, cb);
                CHECK_EQ(pOursObject->HasBlendColors(), pOrigObject->HasBlendColors());
                break;
            }
            case 4:
            {
                size_t cb = sizeof(MilPoint2D) * rnd.NextUInt(cVertices + 2);
                const MilPoint2D *p = rnd.NextUInt(6) ? doubles : nullptr;
                hrOurs = pOursObject->CopyTextureCoordinatesFromDoubles(p, cb);
                hrOrig = pOrigObject->CopyTextureCoordinatesFromDoubles(p, cb);
                break;
            }
            case 5:
            {
                UINT index = rnd.NextUInt(cVertices + 2);
                hrOurs = pOurs->SetPosition(index, positions[0]);
                hrOrig = pOrig->SetPosition(index, positions[0]);
                if (rnd.NextUInt(2))
                {
                    pOurs->NotifyPositionChange();
                    pOrig->NotifyPositionChange();
                }
                break;
            }
            case 6:
            {
                CMilPointAndSize3F bOurs = {}, bOrig = {};
                hrOurs = pOurs->GetBounds(&bOurs);
                hrOrig = pOrig->GetBounds(&bOrig);
                CHECK_SAME(bOurs, bOrig);
                CRectF<CoordinateSpace::BaseSampling> rOurs, rOrig;
                memset(&rOurs, 0, sizeof(rOurs));
                memset(&rOrig, 0, sizeof(rOrig));
                CHECK_EQ(pOursObject->GetTextureCoordinateBounds(&rOurs), pfnTexBounds(pOrigObject, &rOrig));
                CHECK_SAME(rOurs, rOrig);
                break;
            }
            default:
            {
                IMILMesh3D *pCloneOurs = nullptr, *pCloneOrig = nullptr;
                hrOurs = pOurs->CloneMesh(&pCloneOurs);
                hrOrig = pOrig->CloneMesh(&pCloneOrig);
                if (pCloneOurs && pCloneOrig)
                {
                    pOurs->Release();
                    pOrig->Release();
                    pOurs = pCloneOurs;
                    pOrig = pCloneOrig;
                    pOursObject = static_cast<CMILMesh3D *>(pOurs);
                    pOrigObject = reinterpret_cast<CMILMesh3D *>(reinterpret_cast<BYTE *>(pOrig) - 0x18);
                }
                break;
            }
            }
            CHECK_EQ(hrOurs, hrOrig);

            const D2DVector3 *ppOurs, *ppOrig;
            size_t cbOurs, cbOrig;
            pOurs->GetPositions(ppOurs, cbOurs);
            pOrig->GetPositions(ppOrig, cbOrig);
            CHECK(cbOurs == cbOrig && SameBits(ppOurs, ppOrig, cbOurs));
            const D2DVector2 *ptOurs, *ptOrig;
            pOurs->GetTextureCoordinates(ptOurs, cbOurs);
            pOrig->GetTextureCoordinates(ptOrig, cbOrig);
            CHECK(cbOurs == cbOrig && SameBits(ptOurs, ptOrig, cbOurs));
            const UINT *piOurs, *piOrig;
            pOurs->GetIndices(piOurs, cbOurs);
            pOrig->GetIndices(piOrig, cbOrig);
            CHECK(cbOurs == cbOrig && SameBits(piOurs, piOrig, cbOurs));
            const DWORD *pcOurs, *pcOrig;
            pOurs->GetBlendColors(pcOurs, cbOurs);
            pOrig->GetBlendColors(pcOrig, cbOrig);
            CHECK(cbOurs == cbOrig && (cbOurs == 0 || SameBits(pcOurs, pcOrig, cbOurs)));
            pOursObject->GetDiffuseColors(pcOurs, cbOurs);
            pOrigObject->GetDiffuseColors(pcOrig, cbOrig);
            CHECK(cbOurs == cbOrig && pcOurs == nullptr && pcOrig == nullptr);
            CHECK_EQ(pOursObject->m_fBoundsValid, pOrigObject->m_fBoundsValid);
        }

        void *pv = nullptr;
        CHECK_EQ(pOursObject->HrFindInterface(IID_IMILMesh3D, &pv), pOrigObject->HrFindInterface(IID_IMILMesh3D, &pv));
        CHECK_EQ(pOursObject->HrFindInterface(IID_IMILBrush, &pv), pOrigObject->HrFindInterface(IID_IMILBrush, &pv));
        CHECK_EQ(pOurs->Release(), pOrig->Release());
    }
}

TEST(Diff_CMILLight)
{
    typedef void (*PFNSET)(void *, const D3DCOLORVALUE *);
    typedef void (*PFNRESET)(void *, bool);
    typedef void (*PFNADD)(void *, const void *);
    PFNSET pfnSet = Orig<PFNSET>(0x7FF4E0E9034);
    PFNRESET pfnReset = Orig<PFNRESET>(0x7FF4E0C8DA8);
    PFNADD pfnAdd = Orig<PFNADD>(0x7FF4E0E8FB0);
    if (!pfnSet)
        return;

    TestRandom rnd;
    alignas(16) BYTE dataOurs[0xC0], dataOrig[0xC0];
    memset(dataOurs, 0xA5, sizeof(dataOurs));
    memset(dataOrig, 0xA5, sizeof(dataOrig));
    CMILLightData &ours = *reinterpret_cast<CMILLightData *>(dataOurs);
    ours.Reset(false);
    pfnReset(dataOrig, false);
    CHECK(SameBits(dataOurs, dataOrig, sizeof(dataOurs)));
    for (int i = 0; i < 1000; ++i)
    {
        CMILLightAmbient lightOurs;
        alignas(16) BYTE lightOrig[sizeof(CMILLightAmbient)] = {};
        D3DCOLORVALUE c = RandomColor(rnd);
        lightOurs.Set(&c);
        pfnSet(lightOrig, &c);
        CHECK(SameBits(&lightOurs.m_color, lightOrig + 8, sizeof(D3DCOLORVALUE)));
        ours.AddAmbientLight(&lightOurs);
        pfnAdd(dataOrig, lightOrig);
        CHECK(SameBits(dataOurs, dataOrig, sizeof(dataOurs)));
    }
}

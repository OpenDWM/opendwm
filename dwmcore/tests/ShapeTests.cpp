// Shapes and their operations (CShape, CShapeBase::Combine with COutline/CBoolean, ClipWithRect with the
// strip clippers, Populate, bounds). The original's CShape is built by its own constructor and driven through its
// virtual methods (the vtables have the same slots as ours); the results are compared field by field.

#include "Diff.h"
#include "CShape.h"
#include "CBufferDispenser.h"
#include "CFillTessellator.h"
#include "CArrayBasedCoverageSet.h"
#include "CRectangle.h"
#include "CDirtyRegion2.h"
#include "COcclusionContext.h"
#include <stdlib.h>
#include <math.h>

namespace
{
    // The original's CShape, constructed and destroyed by the original.
    struct OrigShape
    {
        BYTE *pMemory;

        OrigShape()
        {
            typedef void (*PFNCTOR)(void *);
            pMemory = (BYTE *)_aligned_malloc(0x128, 16);
            memset(pMemory, 0, 0x128);
            Orig<PFNCTOR>(0x7FF4E0BA9E0)(pMemory);                     // CShape::CShape
        }
        ~OrigShape()
        {
            typedef void (*PFNDTOR)(void *);
            Orig<PFNDTOR>(0x7FF4E0BA534)(pMemory);                     // CShape::~CShape
            _aligned_free(pMemory);
        }
        CShape *Get() { return (CShape *)pMemory; }
    };

    struct PolyFigure
    {
        MilPoint2F rgPoints[24];
        UINT cPoints;
        bool fClosed;
        bool fGap;      // the second segment is not stroked
    };

    struct ShapeDesc
    {
        PolyFigure rgFigures[4];
        UINT cFigures;
        MilFillMode::Enum fillMode;
    };

    void RandomShape(TestRandom &random, ShapeDesc &desc)
    {
        desc.cFigures = 1 + random.NextUInt(3);
        desc.fillMode = random.NextUInt(2) ? MilFillMode::Winding : MilFillMode::Alternate;
        int style = (int)random.NextUInt(4);
        float scale = random.NextUInt(4) == 0 ? 0.01f : (random.NextUInt(2) ? 1.0f : 100.0f);
        for (UINT i = 0; i < desc.cFigures; i++)
        {
            PolyFigure &f = desc.rgFigures[i];
            f.fClosed = random.NextUInt(4) != 0;
            f.fGap = random.NextUInt(5) == 0;
            switch (style)
            {
            case 0:     // small grid
                f.cPoints = 3 + random.NextUInt(8);
                for (UINT j = 0; j < f.cPoints; j++)
                {
                    f.rgPoints[j].X = (float)random.NextUInt(6) * scale;
                    f.rgPoints[j].Y = (float)random.NextUInt(6) * scale;
                }
                break;
            case 1:     // star
            {
                f.cPoints = 5 + 2 * random.NextUInt(5);
                double cx = random.NextUInt(50), cy = random.NextUInt(50), rad = 5 + random.NextUInt(40);
                UINT step = 2 + random.NextUInt(2);
                for (UINT j = 0; j < f.cPoints; j++)
                {
                    double a = 6.283185307179586 * (double)((j * step) % f.cPoints) / f.cPoints;
                    f.rgPoints[j].X = (float)((cx + rad * cos(a)) * scale);
                    f.rgPoints[j].Y = (float)((cy + rad * sin(a)) * scale);
                }
                break;
            }
            case 2:     // axis-aligned rectangles
            {
                f.cPoints = 4;
                f.fClosed = true;
                float x0 = (float)random.NextUInt(8), y0 = (float)random.NextUInt(8);
                float x1 = x0 + 1 + random.NextUInt(5), y1 = y0 + 1 + random.NextUInt(5);
                f.rgPoints[0] = {x0 * scale, y0 * scale};
                f.rgPoints[1] = {x1 * scale, y0 * scale};
                f.rgPoints[2] = {x1 * scale, y1 * scale};
                f.rgPoints[3] = {x0 * scale, y1 * scale};
                break;
            }
            default:    // random floats
                f.cPoints = 3 + random.NextUInt(12);
                for (UINT j = 0; j < f.cPoints; j++)
                {
                    f.rgPoints[j].X = (float)((random.Next() & 0xFFFF) / 65536.0 - 0.5) * 100 * scale;
                    f.rgPoints[j].Y = (float)((random.Next() & 0xFFFF) / 65536.0 - 0.5) * 100 * scale;
                }
                break;
            }
        }
    }

    // Builds the shape through its virtual methods (the original's or ours).
    HRESULT BuildShape(CShape *pShape, const ShapeDesc &desc)
    {
        pShape->m_fillMode = desc.fillMode;
        for (UINT i = 0; i < desc.cFigures; i++)
        {
            const PolyFigure &f = desc.rgFigures[i];
            IFigureBuilder *pFigure = nullptr;
            HRESULT hr = pShape->AddNewFigure(pFigure);
            if (FAILED(hr))
                return hr;
            hr = pFigure->StartAt(f.rgPoints[0].X, f.rgPoints[0].Y);
            for (UINT j = 1; j < f.cPoints && SUCCEEDED(hr); j++)
            {
                if (f.fGap)
                    pFigure->SetStrokeState(j != 2);
                hr = pFigure->LineTo(f.rgPoints[j].X, f.rgPoints[j].Y, (j & 3) == 1);
            }
            if (SUCCEEDED(hr) && f.fClosed)
                hr = pFigure->Close();
            if (FAILED(hr))
                return hr;
        }
        return S_OK;
    }

    // Compares two shapes' figures (the layouts are the same, so the fields are read directly).
    bool SameShapes(const CShape *pA, const CShape *pB, bool fPrint)
    {
        if (pA->m_figures.GetCount() != pB->m_figures.GetCount() || pA->m_fillMode != pB->m_fillMode)
        {
            if (fPrint)
                printf("    figures %u / %u, fill %d / %d\n", pA->m_figures.GetCount(), pB->m_figures.GetCount(),
                       pA->m_fillMode, pB->m_fillMode);
            return false;
        }
        for (UINT i = 0; i < pA->m_figures.GetCount(); i++)
        {
            const CFigureData *a = pA->m_figures[i], *b = pB->m_figures[i];
            if (a->m_points.GetCount() != b->m_points.GetCount() || a->m_types.GetCount() != b->m_types.GetCount() ||
                a->m_wFlags != b->m_wFlags ||
                !SameBits(a->m_points.GetDataBuffer(), b->m_points.GetDataBuffer(),
                          a->m_points.GetCount() * sizeof(MilPoint2F)) ||
                !SameBits(a->m_types.GetDataBuffer(), b->m_types.GetDataBuffer(), a->m_types.GetCount()))
            {
                if (fPrint)
                {
                    printf("    figure %u: %u / %u points, %u / %u types, flags %04x / %04x\n", i,
                           a->m_points.GetCount(), b->m_points.GetCount(), a->m_types.GetCount(),
                           b->m_types.GetCount(), a->m_wFlags, b->m_wFlags);
                    for (UINT j = 0; j < a->m_points.GetCount() && j < b->m_points.GetCount(); j++)
                        printf("      %.9g %.9g / %.9g %.9g\n", a->m_points[j].X, a->m_points[j].Y,
                               b->m_points[j].X, b->m_points[j].Y);
                }
                return false;
            }
        }
        return true;
    }

    void RandomMatrix(TestRandom &random, CMILMatrix &m)
    {
        m.SetToIdentity();
        float *p = (float *)&m;
        switch (random.NextUInt(3))
        {
        case 0:
            p[12] = (float)random.NextUInt(20) - 10;
            p[13] = (float)random.NextUInt(20) - 10;
            break;
        case 1:
            p[0] = 0.5f + random.NextUInt(4);
            p[5] = 0.5f + random.NextUInt(4);
            p[12] = (float)random.NextUInt(20);
            break;
        default:
        {
            double a = random.NextUInt(360) * 3.14159265358979 / 180;
            p[0] = (float)cos(a);
            p[1] = (float)sin(a);
            p[4] = (float)-sin(a);
            p[5] = (float)cos(a);
            p[13] = (float)random.NextUInt(20);
            break;
        }
        }
    }

    HRESULT CatchCrashes(HRESULT (*pfn)(void *), void *pv)
    {
        __try
        {
            return pfn(pv);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return (HRESULT)GetExceptionCode();
        }
    }

    struct CombineCall
    {
        const CShapeBase *pA, *pB;
        MilCombineMode::Enum mode;
        CShape *pResult;
        const CMILMatrix *pMatrixB;
        double rTolerance;
        bool fOriginal;
    };

    HRESULT RunCombine(void *pv)
    {
        CombineCall &c = *(CombineCall *)pv;
        if (c.fOriginal)
        {
            typedef HRESULT (*PFN)(const void *, const void *, int, void *, const void *, const void *, double, bool);
            return Orig<PFN>(0x7FF4E0D2A18)(c.pA, c.pB, c.mode, c.pResult, nullptr, c.pMatrixB, c.rTolerance, false);
        }
        return CShapeBase::Combine(c.pA, c.pB, c.mode, c.pResult, nullptr, c.pMatrixB, c.rTolerance, false);
    }

    struct ClipCall
    {
        const CShapeBase *pShape;
        const CRectF<CoordinateSpace::DeviceHPC> *prcClip;
        CShape *pResult;
        const CMILMatrix *pMatrix;
        double rTolerance;
        bool fOriginal;
    };

    HRESULT RunClip(void *pv)
    {
        ClipCall &c = *(ClipCall *)pv;
        if (c.fOriginal)
        {
            typedef HRESULT (*PFN)(const void *, const void *, void *, const void *, double, bool);
            return Orig<PFN>(0x7FF4E16C5F0)(c.pShape, c.prcClip, c.pResult, c.pMatrix, c.rTolerance, false);
        }
        return CShapeBase::ClipWithRect(
            c.pShape, c.prcClip, c.pResult,
            (const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::DeviceHPC> *)c.pMatrix, c.rTolerance,
            false);
    }

    // Records what a shape sends to a population sink.
    struct RecordingPopulationSink : IPopulationSink
    {
        double rgLog[4096];
        UINT cLog = 0;

        void Log(double a, double b = 0, double c = 0)
        {
            if (cLog + 3 <= 4096)
            {
                rgLog[cLog++] = a;
                rgLog[cLog++] = b;
                rgLog[cLog++] = c;
            }
        }
        HRESULT StartFigure(const GpPointR &pt) override
        {
            Log(1, pt.X, pt.Y);
            return S_OK;
        }
        HRESULT AddLine(const GpPointR &pt) override
        {
            Log(2, pt.X, pt.Y);
            return S_OK;
        }
        void SetCurrentVertexSmooth(bool fSmooth) override { Log(3, fSmooth); }
        void SetStrokeState(bool fStroked) override { Log(4, fStroked); }
        HRESULT EndFigure(bool fClosed) override
        {
            Log(5, fClosed);
            return S_OK;
        }
        void SetFillMode(MilFillMode::Enum fillMode) override { Log(6, fillMode); }
    };
}

TEST(Diff_CShape_Build)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0;
    for (int i = 0; i < 2000; i++)
    {
        ShapeDesc desc;
        RandomShape(random, desc);
        CShape ours;
        OrigShape orig;
        HRESULT hrOurs = BuildShape(&ours, desc), hrOrig = BuildShape(orig.Get(), desc);
        CHECK_EQ(hrOurs, hrOrig);
        if (!SameShapes(&ours, orig.Get(), cFailed < 3))
            cFailed++;

        // Bounds through the virtual GetTightBounds, with and without a matrix.
        CMilRectF rcOurs, rcOrig;
        hrOurs = ours.GetTightBounds(rcOurs);
        hrOrig = ((const CShapeBase *)orig.Get())->GetTightBounds(rcOrig);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK(SameBits(&rcOurs, &rcOrig, sizeof(rcOurs)));
        CMILMatrix m;
        RandomMatrix(random, m);
        bool fFillable = random.NextUInt(2) != 0;
        hrOurs = ours.GetTightBounds(rcOurs, &m, 0.0, false, fFillable);
        hrOrig = ((const CShapeBase *)orig.Get())->GetTightBounds(rcOrig, &m, 0.0, false, fFillable);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK(SameBits(&rcOurs, &rcOrig, sizeof(rcOurs)));

        // Populate.
        typedef HRESULT (*PFNPOPULATE)(const void *, IPopulationSink *, const void *);
        RecordingPopulationSink sinkOurs, sinkOrig;
        const CMILMatrix *pMatrix = random.NextUInt(2) ? &m : nullptr;
        hrOurs = ours.Populate(&sinkOurs, pMatrix);
        hrOrig = Orig<PFNPOPULATE>(0x7FF4E0D08F0)(orig.Get(), &sinkOrig, pMatrix);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK_EQ(sinkOurs.cLog, sinkOrig.cLog);
        CHECK(SameBits(sinkOurs.rgLog, sinkOrig.rgLog, sinkOurs.cLog * sizeof(double)));
        CHECK_EQ(ours.IsAxisAlignedRectangle(), ((const CShapeBase *)orig.Get())->IsAxisAlignedRectangle());
        CHECK_EQ(ours.IsARegion(), ((const CShapeBase *)orig.Get())->IsARegion());
        CHECK_EQ(ours.HasGaps(), ((const CShapeBase *)orig.Get())->HasGaps());
        CHECK_EQ(ours.HasHollows(), ((const CShapeBase *)orig.Get())->HasHollows());
        CHECK_EQ(ours.IsEmpty(), ((const CShapeBase *)orig.Get())->IsEmpty());
    }
    CHECK_EQ(cFailed, 0u);
}

TEST(Diff_CShapeBase_Combine)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0, cScanFailed = 0, cCrashed = 0, cFigures = 0;
    for (int i = 0; i < 6000; i++)
    {
        ShapeDesc descA, descB;
        RandomShape(random, descA);
        RandomShape(random, descB);
        CShape oursA, oursB, oursR;
        OrigShape origA, origB, origR;
        BuildShape(&oursA, descA);
        BuildShape(&oursB, descB);
        BuildShape(origA.Get(), descA);
        BuildShape(origB.Get(), descB);
        CMILMatrix m;
        RandomMatrix(random, m);
        CombineCall call = {};
        call.mode = (MilCombineMode::Enum)random.NextUInt(4);
        call.pMatrixB = random.NextUInt(2) ? &m : nullptr;
        call.rTolerance = random.NextUInt(2) ? 0.25 : 1e-3;

        call.pA = &oursA, call.pB = &oursB, call.pResult = &oursR, call.fOriginal = false;
        HRESULT hrOurs = CatchCrashes(&RunCombine, &call);
        call.pA = origA.Get(), call.pB = origB.Get(), call.pResult = origR.Get(), call.fOriginal = true;
        HRESULT hrOrig = CatchCrashes(&RunCombine, &call);
        if (hrOurs != hrOrig)
        {
            printf("    case %d: hr %08x / %08x\n", i, hrOurs, hrOrig);
            cFailed++;
            continue;
        }
        if (hrOurs == (HRESULT)EXCEPTION_ACCESS_VIOLATION)
        {
            cCrashed++;
            continue;
        }
        if (FAILED(hrOurs))
            cScanFailed++;
        cFigures += oursR.m_figures.GetCount();
        if (!SameShapes(&oursR, origR.Get(), cFailed < 3))
        {
            if (cFailed < 3)
                printf("    case %d, mode %d\n", i, call.mode);
            cFailed++;
        }
    }
    printf("    %u result figures, %u failed scans, %u crashes (in both)\n", cFigures, cScanFailed, cCrashed);
    CHECK_EQ(cFailed, 0u);
}

TEST(Diff_CShapeBase_ClipWithRect)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0, cFigures = 0;
    for (int i = 0; i < 4000; i++)
    {
        ShapeDesc desc;
        RandomShape(random, desc);
        CShape ours, oursR;
        OrigShape orig, origR;
        BuildShape(&ours, desc);
        BuildShape(orig.Get(), desc);
        CMILMatrix m;
        RandomMatrix(random, m);
        float x = (float)random.NextUInt(40) - 10, y = (float)random.NextUInt(40) - 10;
        CRectF<CoordinateSpace::DeviceHPC> rcClip(x, y, x + random.NextUInt(40), y + random.NextUInt(40));
        ClipCall call = {};
        call.prcClip = &rcClip;
        call.pMatrix = random.NextUInt(2) ? &m : nullptr;
        call.rTolerance = 0.25;

        call.pShape = &ours, call.pResult = &oursR, call.fOriginal = false;
        HRESULT hrOurs = CatchCrashes(&RunClip, &call);
        call.pShape = orig.Get(), call.pResult = origR.Get(), call.fOriginal = true;
        HRESULT hrOrig = CatchCrashes(&RunClip, &call);
        if (hrOurs != hrOrig)
        {
            printf("    case %d: hr %08x / %08x\n", i, hrOurs, hrOrig);
            cFailed++;
            continue;
        }
        cFigures += oursR.m_figures.GetCount();
        if (!SameShapes(&oursR, origR.Get(), cFailed < 3))
        {
            if (cFailed < 3)
                printf("    case %d\n", i);
            cFailed++;
        }
    }
    printf("    %u result figures\n", cFigures);
    CHECK_EQ(cFailed, 0u);
}

namespace
{
    // Records triangles and parallelograms.
    struct RecordingFillSink : IGeometrySink
    {
        float rgLog[8192];
        UINT cLog = 0;

        void Log(float kind, const MilPoint2F *pPoints, UINT c)
        {
            if (cLog + 1 + 2 * c > 8192)
                return;
            rgLog[cLog++] = kind;
            memcpy(rgLog + cLog, pPoints, c * sizeof(MilPoint2F));
            cLog += 2 * c;
        }
        HRESULT AddIndexedVertices(UINT, const void *, UINT, DWORD, UINT, const UINT *) override { return E_NOTIMPL; }
        void SetTransformMapping(const MILMatrix3x2 &) override {}
        HRESULT AddTriangle(MilPoint2F *pPoints) override
        {
            Log(3, pPoints, 3);
            return S_OK;
        }
        HRESULT AddParallelogram(const MilPoint2F *pPoints) override
        {
            Log(4, pPoints, 4);
            return S_OK;
        }
    };

    // A shape of axis-aligned rectangles added with AddRect (a region, or a single rectangle), or a random shape.
    HRESULT BuildFillShape(CShape *pShape, TestRandom &random, const ShapeDesc &desc, int kind, const CMILMatrix *pM)
    {
        if (kind == 0)
            return BuildShape(pShape, desc);
        UINT c = kind == 1 ? 1 : 1 + random.NextUInt(4);
        for (UINT i = 0; i < c; i++)
        {
            float x = (float)random.NextUInt(30), y = (float)random.NextUInt(30);
            CMilRectF rc(x, y, x + 1 + random.NextUInt(20), y + 1 + random.NextUInt(20));
            HRESULT hr = pShape->AddRect(rc, random.NextUInt(3) ? nullptr : pM);
            if (FAILED(hr))
                return hr;
        }
        return S_OK;
    }
}

TEST(Diff_CShapeBase_FillTessellator)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0, cRecords = 0;
    for (int i = 0; i < 3000; i++)
    {
        ShapeDesc desc;
        RandomShape(random, desc);
        int kind = (int)random.NextUInt(3);
        CMILMatrix m;
        RandomMatrix(random, m);
        CShape ours;
        OrigShape orig;
        TestRandom shapeRandom = random;
        BuildFillShape(&ours, shapeRandom, desc, kind, &m);
        BuildFillShape(orig.Get(), random, desc, kind, &m);
        CHECK(SameShapes(&ours, orig.Get(), false));
        const CMILMatrix *pMatrix = random.NextUInt(2) ? &m : nullptr;

        alignas(16) BYTE rgBufferOurs[256], rgBufferOrig[256];
        CBufferDispenser dispenserOurs(rgBufferOurs, sizeof(rgBufferOurs));
        CBufferDispenser dispenserOrig(rgBufferOrig, sizeof(rgBufferOrig));
        CFillTessellator *pOurs = nullptr, *pOrig = nullptr;
        typedef HRESULT (*PFNSETUP)(const void *, const void *, CBufferDispenser *, CFillTessellator **);
        HRESULT hrOurs = ours.SetupFillTessellator(pMatrix, &dispenserOurs, &pOurs);
        HRESULT hrOrig = Orig<PFNSETUP>(0x7FF4E0C0BE8)(orig.Get(), pMatrix, &dispenserOrig, &pOrig);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK_EQ(pOurs == nullptr, pOrig == nullptr);
        if (!pOurs || !pOrig)
            continue;
        RecordingFillSink sinkOurs, sinkOrig;
        hrOurs = pOurs->SendGeometry(&sinkOurs);
        hrOrig = pOrig->SendGeometry(&sinkOrig);
        CHECK_EQ(hrOurs, hrOrig);
        cRecords += sinkOurs.cLog;
        if (sinkOurs.cLog != sinkOrig.cLog || !SameBits(sinkOurs.rgLog, sinkOrig.rgLog, sinkOurs.cLog * sizeof(float)))
        {
            if (cFailed < 3)
                printf("    case %d (kind %d): %u / %u floats\n", i, kind, sinkOurs.cLog, sinkOrig.cLog);
            cFailed++;
        }
    }
    printf("    %u floats sent\n", cRecords);
    CHECK_EQ(cFailed, 0u);
}

namespace
{
    // The original's coverage set, created by its own Create and driven through the interface.
    ICoverageSet *CreateOriginalCoverageSet()
    {
        typedef HRESULT (*PFNCREATE)(ICoverageSet **);
        ICoverageSet *pSet = nullptr;
        Orig<PFNCREATE>(0x7FF4E0F6D18)(&pSet);
        return pSet;
    }

    CMilRectF RandomGridRect(TestRandom &random, bool fAllowEmpty)
    {
        float x = (float)random.NextUInt(40) - 5 + (random.NextUInt(3) == 0 ? 0.25f * random.NextUInt(4) : 0.0f);
        float y = (float)random.NextUInt(40) - 5 + (random.NextUInt(3) == 0 ? 0.5f : 0.0f);
        float w = (float)random.NextUInt(30) + (fAllowEmpty ? 0.0f : 1.0f) + 0.125f * random.NextUInt(3);
        float h = (float)random.NextUInt(30) + (fAllowEmpty ? 0.0f : 1.0f);
        if (fAllowEmpty && random.NextUInt(20) == 0)
            w = -w;
        return CMilRectF(x, y, x + w, y + h);
    }

    bool SamePieces(CParallelogram *rgA, CParallelogram *rgB, UINT c)
    {
        for (UINT i = 0; i < c; i++)
        {
            if (!SameBits(rgA[i].m_figure.m_rgPoints, rgB[i].m_figure.m_rgPoints, sizeof(rgA[i].m_figure.m_rgPoints)))
                return false;
        }
        return true;
    }
}

TEST(Diff_CArrayBasedCoverageSet)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0, cReduced = 0, cPieces = 0, cGlassPieces = 0;
    for (int i = 0; i < 20000; i++)
    {
        ICoverageSet *pOurs = nullptr;
        CHECK_EQ(CArrayBasedCoverageSet::Create(&pOurs), S_OK);
        ICoverageSet *pOrig = CreateOriginalCoverageSet();
        CHECK(pOrig != nullptr);
        if (!pOurs || !pOrig)
            return;
        UINT cEntries = random.NextUInt(14);
        for (UINT j = 0; j < cEntries; j++)
        {
            CMilRectF rc = RandomGridRect(random, true);
            int order = (int)random.NextUInt(12);
            CHECK_EQ(pOurs->Add(&rc, order), pOrig->Add(&rc, order));
        }
        bool fFailed = false;
        for (int k = 0; k < 8; k++)
        {
            CMilRectF q = RandomGridRect(random, true);
            int order = (int)random.NextUInt(14);
            float rInset = random.NextUInt(2) ? 0.0f : 0.5f * random.NextUInt(4);
            fFailed |= pOurs->IsFullyCovered(&q, order) != pOrig->IsFullyCovered(&q, order);
            fFailed |= pOurs->IsPartiallyCovered(&q, order) != pOrig->IsPartiallyCovered(&q, order);
            fFailed |= pOurs->IsIntersectionOccluded(&q, pOurs, rInset) !=
                       pOrig->IsIntersectionOccluded(&q, pOrig, rInset);

            CParallelogram rgOurs[4], rgOrig[4];
            CParallelogram *rgpOurs[4], *rgpOrig[4];
            for (int n = 0; n < 4; n++)
                rgpOurs[n] = &rgOurs[n], rgpOrig[n] = &rgOrig[n];
            bool fReducedOurs = false, fReducedOrig = false;
            UINT cOurs = 99, cOrig = 99;
            HRESULT hrOurs = pOurs->ComputeVisibleRegion(&q, order, rInset, &fReducedOurs, rgpOurs, &cOurs);
            HRESULT hrOrig = pOrig->ComputeVisibleRegion(&q, order, rInset, &fReducedOrig, rgpOrig, &cOrig);
            fFailed |= hrOurs != hrOrig || fReducedOurs != fReducedOrig || cOurs != cOrig ||
                       !SamePieces(rgOurs, rgOrig, cOurs < 4 ? cOurs : 4);
            cReduced += fReducedOurs;
            cPieces += cOurs;
        }

        // The glass variant: a shape of rectangles (sometimes one rotated), under an axis-preserving matrix.
        {
            CShape ours;
            OrigShape orig;
            UINT cRects = 1 + random.NextUInt(4);
            bool fRotated = random.NextUInt(10) == 0;
            CMILMatrix rotation;
            rotation.SetToIdentity();
            ((float *)&rotation)[1] = 0.5f;
            for (UINT j = 0; j < cRects; j++)
            {
                CMilRectF rc = RandomGridRect(random, false);
                const CMILMatrix *pM = fRotated && j == cRects - 1 ? &rotation : nullptr;
                ours.AddRect(rc, pM);
                orig.Get()->AddRect(rc, pM);
            }
            CMILMatrix m;
            m.SetToIdentity();
            ((float *)&m)[0] = random.NextUInt(2) ? 1.0f : 1.5f;
            ((float *)&m)[12] = (float)random.NextUInt(10);
            int order = (int)random.NextUInt(14);
            float rInset = random.NextUInt(2) ? 0.0f : 0.5f;
            UINT cMax = 1 + random.NextUInt(6);
            CParallelogram rgOurs[12], rgOrig[12];
            CParallelogram *rgpOurs[12], *rgpOrig[12];
            for (int n = 0; n < 12; n++)
                rgpOurs[n] = &rgOurs[n], rgpOrig[n] = &rgOrig[n];
            bool fReducedOurs = false, fReducedOrig = false;
            UINT cOurs = 99, cOrig = 99;
            HRESULT hrOurs = pOurs->ComputeVisibleGlassRegion(&ours, cMax, &m, order, rInset, rgpOurs, &cOurs,
                                                              &fReducedOurs);
            HRESULT hrOrig = pOrig->ComputeVisibleGlassRegion((const CShapeBase *)orig.Get(), cMax, &m, order, rInset,
                                                              rgpOrig, &cOrig, &fReducedOrig);
            bool fGlassFailed = hrOurs != hrOrig || fReducedOurs != fReducedOrig || cOurs != cOrig ||
                                !SamePieces(rgOurs, rgOrig, cOurs < 12 ? cOurs : 12);
            if (fGlassFailed && cFailed < 3)
                printf("    case %d glass: hr %08x / %08x, reduced %d / %d, %u / %u pieces\n", i, hrOurs, hrOrig,
                       fReducedOurs, fReducedOrig, cOurs, cOrig);
            fFailed |= fGlassFailed;
            cGlassPieces += cOurs;
        }

        pOurs->Clear();
        pOrig->Clear();
        CMilRectF rc(0, 0, 10, 10);
        fFailed |= pOurs->IsPartiallyCovered(&rc, 100) != pOrig->IsPartiallyCovered(&rc, 100);
        if (fFailed && cFailed++ < 3)
            printf("    case %d failed\n", i);
        CHECK_EQ(pOurs->Release(), 0u);
        CHECK_EQ(pOrig->Release(), 0u);
    }
    printf("    %u reduced, %u pieces, %u glass pieces\n", cReduced, cPieces, cGlassPieces);
    CHECK_EQ(cFailed, 0u);
}

namespace
{
    // A stand-in for CMilVisual: reference counted through IUnknown, occlusion id at +0x98.
    struct FakeVisual : IUnknown
    {
        BYTE rgPad[0x90];
        int id;
        LONG cRef;

        FakeVisual() : id(0), cRef(1) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **) override { return E_NOINTERFACE; }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++cRef; }
        ULONG STDMETHODCALLTYPE Release() override { return --cRef; }
    };
    static_assert(offsetof(FakeVisual, id) == 0x98, "FakeVisual layout");

    struct OrigDirtyRegion
    {
        alignas(16) BYTE rgMemory[0x348];

        OrigDirtyRegion()
        {
            memset(rgMemory, 0, sizeof(rgMemory));
            Orig<void (*)(void *)>(0x7FF4E0E4A78)(rgMemory);
        }
        ~OrigDirtyRegion() { Orig<void (*)(void *)>(0x7FF4E0E5484)(rgMemory); }
        CDirtyRegion2 *Get() { return (CDirtyRegion2 *)rgMemory; }
        void Initialize(const CMilRectF *prc, float r)
        {
            Orig<void (*)(void *, const CMilRectF *, float)>(0x7FF4E0B6040)(rgMemory, prc, r);
        }
        HRESULT Add(FakeVisual *pVisual, const CMilRectF *prc)
        {
            return Orig<HRESULT (*)(void *, void *, const CMilRectF *)>(0x7FF4E0B8BDC)(rgMemory, pVisual, prc);
        }
        const MilRectF *GetDirtyRegion() { return Orig<const MilRectF *(*)(void *)>(0x7FF4E0C201C)(rgMemory); }
        CMilRectF GetOccludedDirtyRegion(COcclusionContext *pOcclusion, UINT i, float rInflate, bool *pf)
        {
            CMilRectF rc;
            Orig<void *(*)(void *, CMilRectF *, void *, UINT, float, bool *)>(0x7FF4E0C2130)(rgMemory, &rc, pOcclusion,
                                                                                         i, rInflate, pf);
            return rc;
        }
    };

    bool SameDirtyRegions(CDirtyRegion2 *pA, CDirtyRegion2 *pB)
    {
        // Everything but the list heads, then the lists.
        if (!SameBits(pA, pB, 0x180) || !SameBits((BYTE *)pA + 0x200, (BYTE *)pB + 0x200, 0x348 - 0x200))
            return false;
        for (UINT i = 0; i < 8; i++)
        {
            LIST_ENTRY *pHeadA = &pA->m_rgAnnotations[i], *pHeadB = &pB->m_rgAnnotations[i];
            LIST_ENTRY *a = pHeadA->Flink, *b = pHeadB->Flink;
            for (; a != pHeadA && b != pHeadB; a = a->Flink, b = b->Flink)
            {
                CDirtyRegionAnnotation *pa = CONTAINING_RECORD(a, CDirtyRegionAnnotation, m_link);
                CDirtyRegionAnnotation *pb = CONTAINING_RECORD(b, CDirtyRegionAnnotation, m_link);
                if (((FakeVisual *)pa->m_pVisual)->id != ((FakeVisual *)pb->m_pVisual)->id ||
                    !SameBits(&pa->m_rc, &pb->m_rc, sizeof(pa->m_rc)) || a->Flink->Blink != a || b->Flink->Blink != b)
                    return false;
            }
            if (a != pHeadA || b != pHeadB)
                return false;
        }
        return true;
    }
}

TEST(Diff_CDirtyRegion2)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cFailed = 0, cClusters = 0, cVisible = 0;
    FakeVisual rgVisuals[16];
    for (int v = 0; v < 16; v++)
        rgVisuals[v].id = 2 * v;
    for (int i = 0; i < 20000; i++)
    {
        bool fFailed = false;
        {
            alignas(16) BYTE rgOurs[sizeof(CDirtyRegion2)] = {};
            CDirtyRegion2 &ours = *new (rgOurs) CDirtyRegion2();
            OrigDirtyRegion orig;
            CMilRectF rcBounds(0, 0, 200.0f + random.NextUInt(400), 200.0f + random.NextUInt(400));
            float rThreshold = random.NextUInt(2) ? 0.0f : (float)random.NextUInt(5000);
            ours.Initialize(&rcBounds, rThreshold);
            orig.Initialize(&rcBounds, rThreshold);
            UINT cAdds = random.NextUInt(40);
            for (UINT k = 0; k < cAdds; k++)
            {
                float x = (float)random.NextUInt(600) - 50 + 0.37f * random.NextUInt(3);
                float y = (float)random.NextUInt(600) - 50 + 0.61f * random.NextUInt(2);
                CMilRectF rc(x, y, x + random.NextUInt(120) + 0.5f * random.NextUInt(2), y + random.NextUInt(120));
                if (random.NextUInt(200) == 0)
                    rc.right = rc.left - 1;     // inverted: full mode
                FakeVisual *pVisual = random.NextUInt(3) ? &rgVisuals[random.NextUInt(16)] : nullptr;
                if (random.NextUInt(30) == 0)
                    ours.Disable(), ((CDirtyRegion2 *)orig.Get())->m_cDisable++;
                if (random.NextUInt(30) == 0 && ours.m_cDisable)
                    ours.Enable(), ((CDirtyRegion2 *)orig.Get())->m_cDisable--;
                fFailed |= ours.Add((CMilVisual *)pVisual, &rc) != orig.Add(pVisual, &rc);
            }
            if (!SameDirtyRegions(&ours, orig.Get()) && cFailed < 3)
            {
                printf("    case %d after Add:\n", i);
                PrintDiff(&ours, orig.Get(), 0x348);
            }
            fFailed |= !SameDirtyRegions(&ours, orig.Get());
            const MilRectF *pOurs = ours.GetDirtyRegion(), *pOrig = orig.GetDirtyRegion();
            fFailed |= (pOurs == (const MilRectF *)&ours.m_rcBounds) !=
                       (pOrig == (const MilRectF *)&orig.Get()->m_rcBounds);
            fFailed |= !SameDirtyRegions(&ours, orig.Get());
            cClusters += ours.m_cOut;

            // The occluded regions, against coverage sets filled the same way.
            ICoverageSet *pOccludersOurs, *pGlassOurs;
            CArrayBasedCoverageSet::Create(&pOccludersOurs);
            CArrayBasedCoverageSet::Create(&pGlassOurs);
            ICoverageSet *pOccludersOrig = CreateOriginalCoverageSet(), *pGlassOrig = CreateOriginalCoverageSet();
            for (UINT k = random.NextUInt(6); k != 0; k--)
            {
                CMilRectF rc = RandomGridRect(random, false);
                rc.left *= 10, rc.top *= 10, rc.right *= 12, rc.bottom *= 12;
                int order = 2 * (int)random.NextUInt(16);
                bool fGlass = random.NextUInt(3) == 0;
                (fGlass ? pGlassOurs : pOccludersOurs)->Add(&rc, order);
                (fGlass ? pGlassOrig : pOccludersOrig)->Add(&rc, order);
            }
            COcclusionContext occlusionOurs = {}, occlusionOrig = {};
            occlusionOurs.m_pOccluders = pOccludersOurs, occlusionOurs.m_pGlass = pGlassOurs;
            occlusionOrig.m_pOccluders = pOccludersOrig, occlusionOrig.m_pGlass = pGlassOrig;
            occlusionOurs.m_rGlassInflate = occlusionOrig.m_rGlassInflate = 1.0f;
            for (UINT c = 0; c <= ours.m_cOut; c++)
            {
                bool fOurs = true, fOrig = true;
                float rInflate = (float)random.NextUInt(3);
                CMilRectF rcOurs = ours.GetOccludedDirtyRegion(&occlusionOurs, c, rInflate, &fOurs);
                CMilRectF rcOrig = orig.GetOccludedDirtyRegion(&occlusionOrig, c, rInflate, &fOrig);
                fFailed |= fOurs != fOrig || !SameBits(&rcOurs, &rcOrig, sizeof(rcOurs));
                cVisible += fOurs;
            }
            pOccludersOurs->Release(), pGlassOurs->Release(), pOccludersOrig->Release(), pGlassOrig->Release();
            ours.~CDirtyRegion2();
        }
        for (int v = 0; v < 16; v++)
            fFailed |= rgVisuals[v].cRef != 1;
        if (fFailed && cFailed++ < 3)
            printf("    case %d failed\n", i);
    }
    printf("    %u clusters, %u visible\n", cClusters, cVisible);
    CHECK_EQ(cFailed, 0u);
}

TEST(Diff_CFigureData_RoundedRectangle)
{
    if (!OrigDwmcore::Load())
        return;
    typedef void (*PFN)(MilPoint2F *, const CMilRectF *, float, float);
    TestRandom random;
    UINT cFailed = 0;
    for (int i = 0; i < 100000; i++)
    {
        float x = random.NextUInt(4) ? (float)random.NextUInt(200) - 50 : random.NextFloat();
        float y = random.NextUInt(4) ? (float)random.NextUInt(200) - 50 : random.NextFloat();
        CMilRectF rc(x, y, x + (float)random.NextUInt(300) * 0.5f, y + (float)random.NextUInt(300) * 0.25f);
        if (random.NextUInt(10) == 0)
            rc.right = rc.left - 3;
        float rx = random.NextUInt(5) ? (float)random.NextUInt(80) * 0.75f : random.NextFloat();
        float ry = random.NextUInt(5) ? (float)random.NextUInt(80) * 0.5f : random.NextFloat();
        MilPoint2F rgOurs[17] = {}, rgOrig[17] = {};
        CFigureData::InitBufferWithRoundedRectanglePoints(rgOurs, rc, rx, ry);
        Orig<PFN>(0x7FF4E16D180)(rgOrig, &rc, rx, ry);
        if (!SameBits(rgOurs, rgOrig, sizeof(rgOurs)) && cFailed++ < 3)
        {
            printf("    case %d: rect %g %g %g %g, radii %g %g\n", i, rc.left, rc.top, rc.right, rc.bottom, rx, ry);
            PrintDiff(rgOurs, rgOrig, sizeof(rgOurs));
        }
    }
    CHECK_EQ(cFailed, 0u);
}

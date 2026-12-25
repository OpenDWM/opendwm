// The scan converter (CScanner and its subclasses). The original's objects are assembled by hand the way
// their owners build them (CGeneralFillTessellator::SendGeometry for CTessellator) and fed the same figures as ours;
// the outputs must be identical.

#include "Diff.h"
#include "CTessellator.h"
#include <stdlib.h>
#include <stdarg.h>

namespace
{
    // Records the triangles.
    struct RecordingGeometrySink : IGeometrySink
    {
        MilPoint2F *pTriangles = nullptr;
        UINT cTriangles = 0, cCapacity = 0;

        ~RecordingGeometrySink() { free(pTriangles); }

        HRESULT AddIndexedVertices(UINT, const void *, UINT, DWORD, UINT, const UINT *) override { return E_NOTIMPL; }
        void SetTransformMapping(const MILMatrix3x2 &) override {}
        HRESULT AddTriangle(MilPoint2F *pPoints) override
        {
            if (cTriangles >= 100000)
                return E_ABORT;     // a runaway triangulation
            if (cTriangles == cCapacity)
            {
                cCapacity = cCapacity ? 2 * cCapacity : 64;
                pTriangles = (MilPoint2F *)realloc(pTriangles, cCapacity * 3 * sizeof(MilPoint2F));
            }
            memcpy(pTriangles + 3 * cTriangles++, pPoints, 3 * sizeof(MilPoint2F));
            return S_OK;
        }
        HRESULT AddParallelogram(const MilPoint2F *) override { return E_NOTIMPL; }
    };

    struct Figure
    {
        GpPointR rgPoints[64];
        UINT cPoints;
        bool fClosed;
    };

    struct FigureSet
    {
        Figure rgFigures[6];
        UINT cFigures;
        MilFillMode::Enum fillMode;
        CMilRectF rcBounds;
    };

    void ComputeBounds(FigureSet &set)
    {
        float l = FLT_MAX, t = FLT_MAX, r = -FLT_MAX, b = -FLT_MAX;
        for (UINT i = 0; i < set.cFigures; i++)
        {
            for (UINT j = 0; j < set.rgFigures[i].cPoints; j++)
            {
                float x = (float)set.rgFigures[i].rgPoints[j].X, y = (float)set.rgFigures[i].rgPoints[j].Y;
                l = x < l ? x : l;
                r = x > r ? x : r;
                t = y < t ? y : t;
                b = y > b ? y : b;
            }
        }
        set.rcBounds.left = l;
        set.rcBounds.top = t;
        set.rcBounds.right = r;
        set.rcBounds.bottom = b;
    }

    // Polygons that stress the sweep: random points on a small grid (many coincident and collinear vertices and
    // overlapping edges), stars (self-intersections), rectangles sharing edges, and random float points.
    void RandomFigureSet(TestRandom &random, FigureSet &set)
    {
        set.cFigures = 1 + random.NextUInt(4);
        set.fillMode = random.NextUInt(2) ? MilFillMode::Winding : MilFillMode::Alternate;
        int style = (int)random.NextUInt(5);
        double scale = random.NextUInt(3) == 0 ? 1e-3 : (random.NextUInt(2) ? 1.0 : 1e4);
        for (UINT i = 0; i < set.cFigures; i++)
        {
            Figure &f = set.rgFigures[i];
            f.fClosed = random.NextUInt(3) != 0;
            switch (style)
            {
            case 0:     // small grid
                f.cPoints = 3 + random.NextUInt(8);
                for (UINT j = 0; j < f.cPoints; j++)
                    f.rgPoints[j] = GpPointR((double)random.NextUInt(5) * scale, (double)random.NextUInt(5) * scale);
                break;
            case 1:     // star
            {
                f.cPoints = 5 + 2 * random.NextUInt(6);
                double cx = random.NextUInt(100), cy = random.NextUInt(100), rad = 10 + random.NextUInt(90);
                UINT step = 2 + random.NextUInt(2);
                for (UINT j = 0; j < f.cPoints; j++)
                {
                    double a = 6.283185307179586 * (double)((j * step) % f.cPoints) / f.cPoints;
                    f.rgPoints[j] = GpPointR((cx + rad * cos(a)) * scale, (cy + rad * sin(a)) * scale);
                }
                break;
            }
            case 2:     // axis-aligned rectangles on a grid (shared and overlapping edges)
            {
                f.cPoints = 4;
                double x0 = random.NextUInt(6), y0 = random.NextUInt(6);
                double x1 = x0 + 1 + random.NextUInt(4), y1 = y0 + 1 + random.NextUInt(4);
                if (random.NextUInt(2))
                {
                    double t = x0;
                    x0 = x1;
                    x1 = t;
                }
                f.rgPoints[0] = GpPointR(x0 * scale, y0 * scale);
                f.rgPoints[1] = GpPointR(x1 * scale, y0 * scale);
                f.rgPoints[2] = GpPointR(x1 * scale, y1 * scale);
                f.rgPoints[3] = GpPointR(x0 * scale, y1 * scale);
                break;
            }
            default:    // random floats
                f.cPoints = 3 + random.NextUInt(20);
                for (UINT j = 0; j < f.cPoints; j++)
                    f.rgPoints[j] = GpPointR((double)random.NextFiniteFloat() * scale * 1e-3,
                                             (double)random.NextFiniteFloat() * scale * 1e-3);
                break;
            }
        }
        ComputeBounds(set);
    }

    template <typename TSink>
    HRESULT FeedOurs(CScanner &scanner, const FigureSet &set)
    {
        bool fEmpty;
        HRESULT hr = scanner.SetWorkspaceTransform(set.rcBounds, fEmpty);
        if (FAILED(hr) || fEmpty)
            return hr;
        scanner.SetFillMode(set.fillMode);
        for (UINT i = 0; i < set.cFigures && SUCCEEDED(hr); i++)
        {
            const Figure &f = set.rgFigures[i];
            hr = scanner.StartFigure(f.rgPoints[0]);
            for (UINT j = 1; j < f.cPoints && SUCCEEDED(hr); j++)
                hr = scanner.AddLine(f.rgPoints[j]);
            // A closed figure ends with an explicit line back to its start (CFigureData::Close).
            if (SUCCEEDED(hr) && f.fClosed)
                hr = scanner.AddLine(f.rgPoints[0]);
            if (SUCCEEDED(hr))
                hr = scanner.EndFigure(f.fClosed);
        }
        if (SUCCEEDED(hr))
            hr = scanner.Scan();
        return hr;
    }

    // The original's scanner methods, on an object whose subclass part the caller has set up.
    HRESULT FeedOriginal(BYTE *pObject, const FigureSet &set)
    {
        typedef HRESULT (*PFNWORKSPACE)(void *, const CMilRectF *, bool *);
        typedef HRESULT (*PFNPOINT)(void *, const GpPointR *);
        typedef HRESULT (*PFNEND)(void *, bool);
        typedef void (*PFNFILL)(void *, int);
        typedef HRESULT (*PFNSCAN)(void *);
        bool fEmpty;
        HRESULT hr = Orig<PFNWORKSPACE>(0x7FF4E0CEA48)(pObject, &set.rcBounds, &fEmpty);
        if (FAILED(hr) || fEmpty)
            return hr;
        Orig<PFNFILL>(0x7FF4E0CE8B0)(pObject, set.fillMode);
        for (UINT i = 0; i < set.cFigures && SUCCEEDED(hr); i++)
        {
            const Figure &f = set.rgFigures[i];
            hr = Orig<PFNPOINT>(0x7FF4E0D0D04)(pObject, &f.rgPoints[0]);
            for (UINT j = 1; j < f.cPoints && SUCCEEDED(hr); j++)
                hr = Orig<PFNPOINT>(0x7FF4E0CFE58)(pObject, &f.rgPoints[j]);
            if (SUCCEEDED(hr) && f.fClosed)
                hr = Orig<PFNPOINT>(0x7FF4E0CFE58)(pObject, &f.rgPoints[0]);
            if (SUCCEEDED(hr))
                hr = Orig<PFNEND>(0x7FF4E0D0590)(pObject, f.fClosed);
        }
        if (SUCCEEDED(hr))
            hr = Orig<PFNSCAN>(0x7FF4E0CEB5C)(pObject);
        return hr;
    }

    // The original CTessellator, assembled as CGeneralFillTessellator::SendGeometry (0x7FF4E0D13D0) does on its stack.
    HRESULT TessellateOriginal(const FigureSet &set, RecordingGeometrySink &sink)
    {
        typedef void (*PFNCTOR)(void *, double);
        typedef void *(*PFNDTOR)(void *, unsigned);
        alignas(16) BYTE rgObject[0x228] = {};
        Orig<PFNCTOR>(0x7FF4E0D10E4)(rgObject, 0.25);                               // CScanner::CScanner
        *(void **)rgObject = OrigDwmcore::Address(0x7FF4E179CD0);                  // CTessellator vtable
        *(void **)(rgObject + 0x200) = &sink;
        *(void **)(rgObject + 0x208) = OrigDwmcore::Address(0x7FF4E17E300);        // the pool's vtable
        HRESULT hr = FeedOriginal(rgObject, set);
        Orig<PFNDTOR>(0x7FF4E16D2F0)(rgObject, 0);                                  // ~CTessellator
        return hr;
    }

    // A process heap whose new blocks are filled with a byte pattern: running the same scan with two patterns exposes
    // reads of uninitialised memory.
    struct PatternHeap : WPF::HeapBase
    {
        WPF::HeapBase *pInner;
        int pattern;

        void *Alloc(SIZE_T cb) override
        {
            void *pv = pInner->Alloc(cb);
            if (pv)
                memset(pv, pattern, cb);
            return pv;
        }
        void *AllocClear(SIZE_T cb) override { return pInner->AllocClear(cb); }
        HRESULT Realloc(void **ppv, SIZE_T cb) override { return pInner->Realloc(ppv, cb); }
        void Free(void *pv) override { pInner->Free(pv); }
    };

    // A crash in either scanner becomes its exception code (the original crashes on some degenerate inputs, and so
    // must ours).
    struct ScanContext
    {
        const FigureSet *pSet;
        RecordingGeometrySink *pSink;
        int pattern;            // -1: the normal heap
        bool fOriginal;
    };

    HRESULT RunScan(void *pv)
    {
        ScanContext &c = *(ScanContext *)pv;
        if (c.fOriginal)
            return TessellateOriginal(*c.pSet, *c.pSink);
        CTessellator tessellator(c.pSink, 0.25);
        return FeedOurs<RecordingGeometrySink>(tessellator, *c.pSet);
    }

    HRESULT CallCatchingCrashes(HRESULT (*pfn)(void *), void *pv)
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

    HRESULT Tessellate(const FigureSet &set, RecordingGeometrySink &sink, bool fOriginal, int pattern = -1)
    {
        ScanContext context = {&set, &sink, pattern, fOriginal};
        PatternHeap heap;
        heap.pInner = WPF::g_pProcessHeap;
        heap.pattern = pattern;
        if (pattern >= 0)
            WPF::g_pProcessHeap = &heap;
        HRESULT hr = CallCatchingCrashes(&RunScan, &context);
        WPF::g_pProcessHeap = heap.pInner;
        return hr;
    }

    void PrintFigureSet(const FigureSet &set)
    {
        printf("    fill %d, %u figures\n", set.fillMode, set.cFigures);
        for (UINT i = 0; i < set.cFigures; i++)
        {
            printf("    figure %u (%s):", i, set.rgFigures[i].fClosed ? "closed" : "open");
            for (UINT j = 0; j < set.rgFigures[i].cPoints; j++)
                printf(" (%.17g, %.17g)", set.rgFigures[i].rgPoints[j].X, set.rgFigures[i].rgPoints[j].Y);
            printf("\n");
        }
    }
}

TEST(Diff_CTessellator)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    int cFailuresLeft = 5;
    UINT cTriangles = 0, cErrors = 0, cCrashes = 0;
    bool fTrace = GetEnvironmentVariableA("DIFF_TRACE", nullptr, 0) != 0;
    char szCase[16] = {};
    int iOnly = GetEnvironmentVariableA("DIFF_CASE", szCase, sizeof(szCase)) ? atoi(szCase) : -1;
    for (int i = 0; i < 20000 && cFailuresLeft > 0; i++)
    {
        FigureSet set;
        RandomFigureSet(random, set);
        if (iOnly >= 0 && i != iOnly)
            continue;
        RecordingGeometrySink ours, orig;
        HRESULT hrOurs;
        if (fTrace)
        {
            printf("case %d\n", i);
            PrintFigureSet(set);
            fflush(stdout);
        }
        hrOurs = Tessellate(set, ours, false);
        if (fTrace)
        {
            printf("  ours done\n");
            fflush(stdout);
        }
        HRESULT hrOrig = Tessellate(set, orig, true);
        cTriangles += orig.cTriangles;
        cErrors += FAILED(hrOrig);
        cCrashes += hrOrig == (HRESULT)EXCEPTION_ACCESS_VIOLATION;
        if (hrOurs != hrOrig || ours.cTriangles != orig.cTriangles
            || (ours.cTriangles && memcmp(ours.pTriangles, orig.pTriangles, ours.cTriangles * 3 * sizeof(MilPoint2F))))
        {
            printf("  FAILED case %d: hr 0x%08lX/0x%08lX, %u/%u triangles\n", i, hrOurs, hrOrig, ours.cTriangles,
                   orig.cTriangles);
            PrintFigureSet(set);
            for (UINT t = 0; t < ours.cTriangles || t < orig.cTriangles; t++)
            {
                const MilPoint2F *a = t < ours.cTriangles ? ours.pTriangles + 3 * t : nullptr;
                const MilPoint2F *b = t < orig.cTriangles ? orig.pTriangles + 3 * t : nullptr;
                if (a && b && !memcmp(a, b, 3 * sizeof(MilPoint2F)))
                    continue;
                printf("    triangle %u: ", t);
                if (a)
                    printf("ours (%.9g %.9g) (%.9g %.9g) (%.9g %.9g) ", a[0].X, a[0].Y, a[1].X, a[1].Y, a[2].X, a[2].Y);
                if (b)
                    printf("orig (%.9g %.9g) (%.9g %.9g) (%.9g %.9g)", b[0].X, b[0].Y, b[1].X, b[1].Y, b[2].X, b[2].Y);
                printf("\n");
            }
            ++g_cFailures;
            --cFailuresLeft;
        }
    }
    printf("    %u triangles, %u failed scans\n", cTriangles, cErrors);
}

// Our scan must not depend on the contents of fresh pool memory.
TEST(CTessellator_Deterministic)
{
    TestRandom random;
    int cFailuresLeft = 5;
    for (int i = 0; i < 20000 && cFailuresLeft > 0; i++)
    {
        FigureSet set;
        RandomFigureSet(random, set);
        RecordingGeometrySink a, b;
        HRESULT hrA = Tessellate(set, a, false, 0x00);
        HRESULT hrB = Tessellate(set, b, false, 0xFF);
        if (hrA != hrB || a.cTriangles != b.cTriangles
            || (a.cTriangles && memcmp(a.pTriangles, b.pTriangles, a.cTriangles * 3 * sizeof(MilPoint2F))))
        {
            printf("  FAILED case %d: hr 0x%08lX/0x%08lX, %u/%u triangles\n", i, hrA, hrB, a.cTriangles, b.cTriangles);
            PrintFigureSet(set);
            ++g_cFailures;
            --cFailuresLeft;
        }
    }
}

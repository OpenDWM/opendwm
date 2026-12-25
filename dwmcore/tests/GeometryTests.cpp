// Geometry. Differential tests: the original's predicates, figures, shapes and the
// scan converter on the same inputs must give the same bits.

#include "Diff.h"
#include "TriangleWaffler.h"
#include "RobustIntersections.h"

using namespace RobustIntersections;

namespace RobustIntersections
{
    // Reaches the private predicates of CLineSegmentIntersection.
    struct RobustIntersectionsTestAccess
    {
        typedef CLineSegmentIntersection L;

        static int YXPairInterval(const L &a, const L &b) { return L::YXSortTransverseIntersectionPairUsingIntervalArithmetic(a, b); }
        static int YXPairExact(const L &a, const L &b) { return L::YXSortTransverseIntersectionPairUsingExactArithmetic(a, b); }
        static int YXPointInterval(const L &a, const double *p, bool f) { return L::YXSortTransverseIntersectionAndPointUsingIntervalArithmetic(a, p, f); }
        static int YXPointExact(const L &a, const double *p, bool f) { return L::YXSortTransverseIntersectionAndPointUsingExactArithmetic(a, p, f); }
        static int LambdaABInterval(const L &a, const L &b) { return L::LambdaABSortTransverseIntersectionPairUsingIntervalArithmetic(a, b); }
        static int LambdaABExact(const L &a, const L &b) { return L::LambdaABSortTransverseIntersectionPairUsingExactArithmetic(a, b); }
        static int LambdaCDInterval(const L &a, const L &b) { return L::LambdaCDSortTransverseIntersectionPairUsingIntervalArithmetic(a, b); }
        static int LambdaCDExact(const L &a, const L &b) { return L::LambdaCDSortTransverseIntersectionPairUsingExactArithmetic(a, b); }
        static void YInterval(const L &a, double &lo, double &hi) { a.ComputeIntersectionPointYCoordinateInterval(lo, hi); }
        static int Region(double a, double b, double c, double d) { return L::ComputeRegionWhenPointPIsOnAB(a, b, c, d); }
        static int SpecificPosition(const L &a, const L &b) { return L::YXSortSpecificPosition(a, b); }
    };
}

namespace
{
    typedef RobustIntersectionsTestAccess Access;

    // Integer coordinates at the scales the scanner produces (its workspace is +-2^26), with lines through a common
    // point and collinear points at large magnitudes so the interval and exact paths run.
    struct SegmentSource
    {
        TestRandom random;
        double baseX, baseY, dirX, dirY;

        double Coordinate(int scale)
        {
            switch (scale)
            {
            case 0:
                return (double)((int)random.NextUInt(17) - 8);
            case 1:
                return (double)((int)random.NextUInt(2001) - 1000);
            case 2:
                return (double)((long long)(random.Next() % 134217729ull) - 67108864);
            default:
                return (double)((long long)(random.Next() % 2049ull) - 1024) + (scale == 3 ? 33554432.0 : -50331648.0);
            }
        }

        void NewLine()
        {
            baseX = Coordinate(2) / 2;
            baseY = Coordinate(2) / 2;
            dirX = (double)((int)random.NextUInt(41) - 20);
            dirY = (double)((int)random.NextUInt(41) - 20);
        }

        void Point(int scale, double *p)
        {
            if (scale == 5)
            {
                // On the common line, at a large parameter.
                double t = (double)((int)random.NextUInt(2000001) - 1000000);
                p[0] = baseX + dirX * t;
                p[1] = baseY + dirY * t;
                return;
            }
            p[0] = Coordinate(scale);
            p[1] = Coordinate(scale);
        }

        void Segment(double *rg)
        {
            int scale = (int)random.NextUInt(6);
            Point(scale, rg);
            if (random.NextUInt(4) == 0)
                scale = (int)random.NextUInt(6);
            Point(scale, rg + 2);
        }
    };

    typedef CLineSegmentIntersection::KIND (*PFNPAIRWISE)(CLineSegmentIntersection *, const double *, const double *,
                                                         CLineSegmentIntersection::LOCATION *,
                                                         CLineSegmentIntersection::LOCATION *);

    // Our PairwiseIntersect and the original's on zeroed objects; false (with a failure) when they differ.
    bool Intersect(PFNPAIRWISE pfn, const double *ab, const double *cd, CLineSegmentIntersection &ours)
    {
        CLineSegmentIntersection orig;
        memset(&ours, 0, sizeof(ours));
        memset(&orig, 0, sizeof(orig));
        CLineSegmentIntersection::LOCATION locABOurs, locCDOurs, locABOrig, locCDOrig;
        int kindOurs = ours.PairwiseIntersect(ab, cd, locABOurs, locCDOurs);
        int kindOrig = pfn(&orig, ab, cd, &locABOrig, &locCDOrig);
        if (kindOurs != kindOrig || locABOurs != locABOrig || locCDOurs != locCDOrig
            || !SameBits(&ours, &orig, sizeof(ours)))
        {
            printf("  FAILED PairwiseIntersect {%.17g %.17g %.17g %.17g} {%.17g %.17g %.17g %.17g}: kind %d/%d\n",
                   ab[0], ab[1], ab[2], ab[3], cd[0], cd[1], cd[2], cd[3], kindOurs, kindOrig);
            PrintDiff(&ours, &orig, sizeof(ours));
            ++g_cFailures;
            return false;
        }
        return true;
    }
}

TEST(Diff_ComputeDeterminantExactSign)
{
    typedef int (*PFN5)(double, double, double, double, double *);
    typedef int (*PFN4)(double, double, double, double);
    PFN5 pfn5 = Orig<PFN5>(0x7FF4E16DC30);
    PFN4 pfn4 = Orig<PFN4>(0x7FF4E16DD4C);
    if (!pfn5)
        return;

    SegmentSource source;
    int cFailures = 5;
    for (int i = 0; i < 100000; i++)
    {
        double rg[4];
        int scale = (int)source.random.NextUInt(5);
        for (double &v : rg)
            v = source.Coordinate(scale);
        if (i % 3 == 0)
        {
            // Equal products beyond 2^53: a*d == b*c with a = k*b, c = k*d... from a common factorisation.
            double k = source.Coordinate(2);
            double m = source.Coordinate(1);
            rg[0] = k;
            rg[3] = m * 2;
            rg[1] = m;
            rg[2] = k * 2 + (source.random.NextUInt(2) ? 0 : 1);
        }
        double detOurs = 0, detOrig = 0;
        int ours = ComputeDeterminantExactSign(rg[0], rg[1], rg[2], rg[3], &detOurs);
        int orig = pfn5(rg[0], rg[1], rg[2], rg[3], &detOrig);
        CHECK_EQ(ours, orig);
        CHECK_SAME_LIMITED(detOurs, detOrig, cFailures);
        CHECK_EQ(ComputeDeterminantExactSign(rg[0], rg[1], rg[2], rg[3]), pfn4(rg[0], rg[1], rg[2], rg[3]));
    }
}

TEST(Diff_CZ192)
{
    typedef void *(*PFNCTOR)(void *, double);
    typedef void *(*PFNOP)(void *, const void *);
    typedef int (*PFNCMP)(const void *, const void *);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E170FFC);
    PFNOP pfnMultiply = Orig<PFNOP>(0x7FF4E171374);
    PFNOP pfnAdd = Orig<PFNOP>(0x7FF4E171058);
    PFNOP pfnSubtract = Orig<PFNOP>(0x7FF4E171318);
    PFNCMP pfnCompare = Orig<PFNCMP>(0x7FF4E170EFC);
    if (!pfnCtor)
        return;

    SegmentSource source;
    int cFailures = 5;
    for (int i = 0; i < 50000; i++)
    {
        // a*b op c*d, from values below 2^27 (as the predicates use them).
        double rg[4];
        for (double &v : rg)
            v = source.Coordinate((int)source.random.NextUInt(5));
        if (source.random.NextUInt(4) == 0)
            rg[2] = rg[0], rg[3] = rg[1] + (double)source.random.NextUInt(2);

        CZ192 a(rg[0]), b(rg[1]), c(rg[2]), d(rg[3]);
        alignas(8) BYTE oa[0x30] = {}, ob[0x30] = {}, oc[0x30] = {}, od[0x30] = {};
        pfnCtor(oa, rg[0]);
        pfnCtor(ob, rg[1]);
        pfnCtor(oc, rg[2]);
        pfnCtor(od, rg[3]);
        a.Multiply(b);
        pfnMultiply(oa, ob);
        c.Multiply(d);
        pfnMultiply(oc, od);
        CHECK_EQ(a.Compare(c), pfnCompare(oa, oc));
        int op = (int)source.random.NextUInt(3);
        if (op == 0)
        {
            a.Add(c);
            pfnAdd(oa, oc);
        }
        else if (op == 1)
        {
            a.Subtract(c);
            pfnSubtract(oa, oc);
        }
        else
        {
            a.Multiply(c);
            pfnMultiply(oa, oc);
        }
        // Sign and digits (the digit pointer differs).
        CHECK_EQ(a.m_sign, *(int *)(oa + 4));
        if (!SameBits(a.m_pDigits, oa + 0x10, 7 * 4))
        {
            printf("  FAILED CZ192 op %d on %.17g %.17g %.17g %.17g\n", op, rg[0], rg[1], rg[2], rg[3]);
            ++g_cFailures;
            if (--cFailures <= 0)
                return;
        }
    }
}

TEST(Diff_LineSegmentIntersection)
{
    PFNPAIRWISE pfnPairwise = Orig<PFNPAIRWISE>(0x7FF4E0CF930);
    if (!pfnPairwise)
        return;
    typedef CLineSegmentIntersection L;
    typedef double (*PFNPARAM)(const L *);
    typedef int (*PFNLOCATE)(const L *, const double *);
    typedef int (*PFNPOINT)(const double *, const double *);
    typedef int (*PFNPAIR)(const L *, const L *);
    typedef int (*PFNPAIRP)(const L *, const L *, int);
    typedef int (*PFNXP)(const L *, const double *);
    typedef int (*PFNXPB)(const L *, const double *, bool);
    typedef void (*PFNYINT)(const L *, double *, double *);
    typedef int (*PFNREGION)(double, double, double, double);
    PFNPARAM pfnAlongAB = Orig<PFNPARAM>(0x7FF4E16DEA4);
    PFNPARAM pfnAlongCD = Orig<PFNPARAM>(0x7FF4E16DF00);
    PFNLOCATE pfnLocateCrossing = Orig<PFNLOCATE>(0x7FF4E16DF58);
    PFNPOINT pfnLocatePoint = Orig<PFNPOINT>(0x7FF4E0CF2C4);
    PFNPAIR pfnYXPair = Orig<PFNPAIR>(0x7FF4E16E4CC);
    PFNPAIR pfnYXPairInterval = Orig<PFNPAIR>(0x7FF4E16EA40);
    PFNPAIR pfnYXPairExact = Orig<PFNPAIR>(0x7FF4E16EEDC);
    PFNPAIR pfnSpecific = Orig<PFNPAIR>(0x7FF4E16F4A0);
    PFNXP pfnYXPoint = Orig<PFNXP>(0x7FF4E16E600);
    PFNXPB pfnYXPointInterval = Orig<PFNXPB>(0x7FF4E16F534);
    PFNXPB pfnYXPointExact = Orig<PFNXPB>(0x7FF4E16F7B4);
    PFNPAIRP pfnCommon = Orig<PFNPAIRP>(0x7FF4E16F9C8);
    PFNPAIR pfnLambdaABInterval = Orig<PFNPAIR>(0x7FF4E16FDB4);
    PFNPAIR pfnLambdaABExact = Orig<PFNPAIR>(0x7FF4E16FF6C);
    PFNPAIR pfnLambdaCDInterval = Orig<PFNPAIR>(0x7FF4E170230);
    PFNPAIR pfnLambdaCDExact = Orig<PFNPAIR>(0x7FF4E1703F0);
    PFNYINT pfnYInterval = Orig<PFNYINT>(0x7FF4E16E778);
    PFNREGION pfnRegion = Orig<PFNREGION>(0x7FF4E16E9A8);

    SegmentSource source;
    int cKinds[4] = {};
    int cFailuresLeft = 20;
    const int c_cIterations = 60000;
    for (int i = 0; i < c_cIterations && cFailuresLeft > 0; i++)
    {
        if (i % 16 == 0)
            source.NewLine();

        // Two crossings: a with AB, and b sharing either a's AB or a's CD (the sorts along a common segment).
        double ab[4], cd[4], ef[4];
        source.Segment(ab);
        source.Segment(cd);
        source.Segment(ef);
        if (source.random.NextUInt(2))
        {
            // Through a point of AB (its rounded middle, or an end), so most pairs cross.
            double *pOther = source.random.NextUInt(2) ? cd : ef;
            double mx = floor((ab[0] + ab[2]) / 2), my = floor((ab[1] + ab[3]) / 2);
            if (source.random.NextUInt(4) == 0)
                mx = ab[2], my = ab[3];
            double vx = pOther[2] - pOther[0], vy = pOther[3] - pOther[1];
            pOther[0] = mx - vx / 2;
            pOther[1] = my - vy / 2;
            pOther[2] = pOther[0] + vx;
            pOther[3] = pOther[1] + vy;
            pOther[0] = floor(pOther[0]);
            pOther[1] = floor(pOther[1]);
        }
        L a, b;
        if (!Intersect(pfnPairwise, ab, cd, a))
        {
            --cFailuresLeft;
            continue;
        }
        cKinds[a.GetKind()]++;
        int pairing = (int)source.random.NextUInt(4);
        bool fShareAB = pairing == 0 || pairing == 2;
        if (fShareAB ? !Intersect(pfnPairwise, ab, ef, b) : !Intersect(pfnPairwise, ef, cd, b))
        {
            --cFailuresLeft;
            continue;
        }

        double alongOurs = a.ParameterAlongAB(), alongOrig = pfnAlongAB(&a);
        CHECK_SAME(alongOurs, alongOrig);
        alongOurs = a.ParameterAlongCD();
        alongOrig = pfnAlongCD(&a);
        CHECK_SAME(alongOurs, alongOrig);

        double line[4], point[2];
        source.Segment(line);
        if (source.random.NextUInt(3) == 0)
        {
            // A point on or near the crossing's segments.
            point[0] = ab[0] + (source.random.NextUInt(2) ? ab[2] - ab[0] : 0);
            point[1] = ab[1] + (source.random.NextUInt(2) ? ab[3] - ab[1] : 0);
        }
        else
        {
            source.Point((int)source.random.NextUInt(6), point);
        }
        CHECK_EQ(L::LocatePointRelativeToLine(point, line), pfnLocatePoint(point, line));
        CHECK_EQ(Access::Region(ab[2] - ab[0], ab[3] - ab[1], point[0] - ab[0], point[1] - ab[1]),
                 pfnRegion(ab[2] - ab[0], ab[3] - ab[1], point[0] - ab[0], point[1] - ab[1]));

        if (a.GetKind() == L::KIND_TRANSVERSE)
        {
            CHECK_EQ(a.LocateTransverseIntersectionRelativeToLine(line), pfnLocateCrossing(&a, line));
            CHECK_EQ(L::YXSortTransverseIntersectionAndPoint(a, point), pfnYXPoint(&a, point));
            bool fX = source.random.NextUInt(2) != 0;
            CHECK_EQ(Access::YXPointExact(a, point, fX), pfnYXPointExact(&a, point, fX));
            CHECK_EQ(Access::YXPointInterval(a, point, fX), pfnYXPointInterval(&a, point, fX));
            if (a.m_det1 != 0.0)
            {
                double loOurs, hiOurs, loOrig, hiOrig;
                Access::YInterval(a, loOurs, hiOurs);
                pfnYInterval(&a, &loOrig, &hiOrig);
                CHECK_SAME(loOurs, loOrig);
                CHECK_SAME(hiOurs, hiOrig);
            }
        }

        if (a.GetKind() == L::KIND_TRANSVERSE && b.GetKind() == L::KIND_TRANSVERSE)
        {
            CHECK_EQ(L::YXSortTransverseIntersectionPair(a, b), pfnYXPair(&a, &b));
            CHECK_EQ(Access::SpecificPosition(a, b), pfnSpecific(&a, &b));
            CHECK_EQ(Access::YXPairExact(a, b), pfnYXPairExact(&a, &b));
            CHECK_EQ(Access::YXPairInterval(a, b), pfnYXPairInterval(&a, &b));
            CHECK_EQ(L::SortTransverseIntersectionsAlongCommonLineSegment(a, b, (L::PAIRING)pairing),
                     pfnCommon(&a, &b, pairing));
            CHECK_EQ(Access::LambdaABInterval(a, b), pfnLambdaABInterval(&a, &b));
            CHECK_EQ(Access::LambdaABExact(a, b), pfnLambdaABExact(&a, &b));
            CHECK_EQ(Access::LambdaCDInterval(a, b), pfnLambdaCDInterval(&a, &b));
            CHECK_EQ(Access::LambdaCDExact(a, b), pfnLambdaCDExact(&a, &b));
        }
    }
    printf("    kinds: none %d, collinear %d, transverse %d\n", cKinds[0], cKinds[1], cKinds[2]);
    CHECK(cKinds[1] > 0 && cKinds[2] > 0);
}

namespace
{
    struct RecordingTriangleSink : ITriangleSink<PointXYA>
    {
        PointXYA rgLog[3 * 4096];
        UINT cLog = 0;
        UINT cFailAfter = UINT_MAX;

        HRESULT AddTriangle(const PointXYA &p0, const PointXYA &p1, const PointXYA &p2) override
        {
            if (cLog / 3 >= cFailAfter)
                return E_FAIL;
            if (cLog + 3 <= ARRAYSIZE(rgLog))
            {
                rgLog[cLog++] = p0;
                rgLog[cLog++] = p1;
                rgLog[cLog++] = p2;
            }
            return S_OK;
        }
    };
}

TEST(Diff_TriangleWaffler)
{
    if (!OrigDwmcore::Load())
        return;
    TestRandom random;
    UINT cTriangles = 0, cFailed = 0;
    for (int i = 0; i < 100000; i++)
    {
        TriangleWaffler<PointXYA> ours;
        alignas(16) BYTE rgOrig[0x20] = {};
        *(void **)rgOrig = OrigDwmcore::Address(0x7FF4E1834B0);
        float scale = (float)(1 << random.NextUInt(4)) / 4.0f;
        ours.m_rA = random.NextUInt(3) ? (float)((int)random.NextUInt(9) - 4) * scale * 0.37f : random.NextFloat();
        ours.m_rB = random.NextUInt(3) ? (float)((int)random.NextUInt(9) - 4) * scale * 0.23f : 0.0f;
        ours.m_rC = random.NextUInt(2) ? 0.5f : random.NextFiniteFloat() * 1e-3f;
        memcpy(rgOrig + 8, &ours.m_rA, 12);
        RecordingTriangleSink sinkOurs, sinkOrig;
        if (random.NextUInt(20) == 0)
            sinkOurs.cFailAfter = sinkOrig.cFailAfter = random.NextUInt(4);
        ours.m_pSink = &sinkOurs;
        *(void **)(rgOrig + 0x18) = &sinkOrig;
        PointXYA p[3];
        for (int j = 0; j < 3; j++)
        {
            bool fWild = random.NextUInt(50) == 0;
            p[j].x = fWild ? random.NextFloat() : (float)(random.Next() & 0xFFFF) / 1024.0f;
            p[j].y = fWild ? random.NextFloat() : (float)(random.Next() & 0xFFFF) / 1024.0f;
            p[j].a = (float)(random.Next() & 0xFF) / 255.0f;
        }
        // Skip triangles spanning more levels than the sink records (both would loop over every level).
        double sMin = INFINITY, sMax = -INFINITY;
        for (int j = 0; j < 3; j++)
        {
            double s = (double)((ours.m_rB * p[j].y + ours.m_rA * p[j].x) + ours.m_rC);
            sMin = s < sMin ? s : sMin;
            sMax = s > sMax ? s : sMax;
        }
        if (sMax < 2147483648.0 && sMax - sMin > 2000.0)
            continue;
        HRESULT hrOurs = ours.AddTriangle(p[0], p[1], p[2]);
        HRESULT hrOrig = ((ITriangleSink<PointXYA> *)rgOrig)->AddTriangle(p[0], p[1], p[2]);
        cTriangles += sinkOurs.cLog / 3;
        if (hrOurs != hrOrig || sinkOurs.cLog != sinkOrig.cLog ||
            !SameBits(sinkOurs.rgLog, sinkOrig.rgLog, sinkOurs.cLog * sizeof(PointXYA)))
        {
            if (cFailed++ < 3)
                printf("    case %d: hr %08x / %08x, %u / %u points\n", i, hrOurs, hrOrig, sinkOurs.cLog,
                       sinkOrig.cLog);
        }
    }
    printf("    %u triangles\n", cTriangles);
    CHECK_EQ(cFailed, 0u);
}

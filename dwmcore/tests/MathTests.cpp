// Math. Most checks are differential: the original's functions on the same random
// inputs must give the same bits.

#include "Diff.h"
#include "MilMath.h"
#include "CMILMatrix.h"
#include "MILMatrix3x2.h"
#include "CBounds.h"
#include "GpPointR.h"
#include "CFloatFPU.h"
#include "CFloat16.h"
#include "CMilPointAndSize3F.h"
#include "milcore.h"

namespace
{
    const int c_cIterations = 20000;

    void RandomMatrix(TestRandom &random, D2DMatrix &m, bool fFinite)
    {
        for (float &f : m.m)
            f = fFinite ? random.NextFiniteFloat() : random.NextFloat();
        // Affine matrices are the common case.
        if (random.NextUInt(2))
        {
            m.m[2] = m.m[3] = m.m[6] = m.m[7] = m.m[8] = m.m[9] = m.m[11] = 0.0f;
            m.m[10] = m.m[15] = 1.0f;
        }
    }

    void RandomRect(TestRandom &random, MilRectF &rc, bool fFinite = false)
    {
        rc.left = fFinite ? random.NextFiniteFloat() : random.NextFloat();
        rc.top = fFinite ? random.NextFiniteFloat() : random.NextFloat();
        rc.right = random.NextUInt(4) ? rc.left + fabsf(random.NextFiniteFloat()) : random.NextFloat();
        rc.bottom = random.NextUInt(4) ? rc.top + fabsf(random.NextFiniteFloat()) : random.NextFloat();
    }

    struct InferProbe : CBaseMatrix
    {
        using CBaseMatrix::InferAffineMatrix;
    };
}

// ---------------------------------------------------------------------------------------------------------------------
// D2DMatrix

TEST(Diff_D2DMatrix)
{
    typedef D2DMatrix *(*PFNMUL)(D2DMatrix *, const D2DMatrix *, const D2DMatrix *);
    typedef D2DMatrix *(*PFNTRANSPOSE)(D2DMatrix *, const D2DMatrix *);
    typedef float (*PFNDET)(const D2DMatrix *);
    typedef D2DMatrix *(*PFNINV)(D2DMatrix *, float *, const D2DMatrix *);
    typedef bool (*PFNISID)(const D2DMatrix *);
    PFNMUL pfnMultiply = Orig<PFNMUL>(0x7FF4E0BA5D0);
    PFNMUL pfnMultiplyTranspose = Orig<PFNMUL>(0x7FF4E0EB89C);
    PFNTRANSPOSE pfnTranspose = Orig<PFNTRANSPOSE>(0x7FF4E0CA8A0);
    PFNDET pfnDeterminant = Orig<PFNDET>(0x7FF4E0E7DF0);
    PFNINV pfnInverse = Orig<PFNINV>(0x7FF4E11C6A4);
    PFNISID pfnIsIdentity = Orig<PFNISID>(0x7FF4E0BD87C);
    if (!pfnMultiply)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        D2DMatrix a, b, ours, orig;
        RandomMatrix(random, a, i % 4 != 0);
        RandomMatrix(random, b, i % 4 != 0);

        D2DMatrixMultiply(&ours, &a, &b);
        pfnMultiply(&orig, &a, &b);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        // In place.
        D2DMatrix a1 = a, a2 = a;
        D2DMatrixMultiply(&a1, &a1, &b);
        pfnMultiply(&a2, &a2, &b);
        CHECK_SAME_LIMITED(a1, a2, cFailures);

        D2DMatrixMultiplyTranspose(&ours, &a, &b);
        pfnMultiplyTranspose(&orig, &a, &b);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        D2DMatrixTranspose(&ours, &a);
        pfnTranspose(&orig, &a);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        float detOurs = D2DMatrixDeterminant(&a), detOrig = pfnDeterminant(&a);
        CHECK_SAME_LIMITED(detOurs, detOrig, cFailures);

        memset(&ours, 0x11, sizeof(ours));
        memset(&orig, 0x11, sizeof(orig));
        float invDetOurs = 0, invDetOrig = 0;
        bool fOurs = D2DMatrixInverse(&ours, &invDetOurs, &a) != nullptr;
        bool fOrig = pfnInverse(&orig, &invDetOrig, &a) != nullptr;
        CHECK_EQ(fOurs, fOrig);
        CHECK_SAME_LIMITED(invDetOurs, invDetOrig, cFailures);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        CHECK_EQ(D2DMatrixIsIdentity(&a), pfnIsIdentity(&a));
    }

    D2DMatrix identity;
    D2DMatrixIdentity(&identity);
    CHECK(D2DMatrixIsIdentity(&identity));
    CHECK(pfnIsIdentity(&identity));
}

TEST(D2DMatrix_Inverse)
{
    D2DMatrix m(2, 0, 0, 0, 0, 4, 0, 0, 0, 0, 1, 0, 10, 20, 0, 1);
    D2DMatrix inv, product;
    float det = 0;
    CHECK(D2DMatrixInverse(&inv, &det, &m) == &inv);
    CHECK_EQ(det, 8);
    D2DMatrixMultiply(&product, &m, &inv);
    CHECK(D2DMatrixIsIdentity(&product));

    D2DMatrix singular(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    CHECK(D2DMatrixInverse(&inv, &det, &singular) == nullptr);
}

TEST(Diff_Vec4TransformAndProjection)
{
    typedef D2DVector4 *(*PFNTRANSFORM)(D2DVector4 *, UINT, const D2DVector4 *, UINT, const D2DMatrix *, UINT);
    typedef void (*PFNPROJECT)(const CBaseMatrix *, const CMilPointAndSize3F *, CMilRectF *, D2DVector2 *);
    typedef void (*PFNSAMPLING)(const CBaseMatrix *, const CMilPointAndSize3F *, const CMilRectF *, D2DMatrix *,
                                CMilRectF *, D2DVector2 *);
    typedef bool (*PFNCLIP)(DWORD, D2DVector4 *, const double *, DWORD, D2DVector4 *, const double *, DWORD);
    PFNTRANSFORM pfnTransform = Orig<PFNTRANSFORM>(0x7FF4E0E7CD0);
    PFNPROJECT pfnProject = Orig<PFNPROJECT>(0x7FF4E0E80FC);
    PFNSAMPLING pfnSampling = Orig<PFNSAMPLING>(0x7FF4E0EB35C);
    PFNCLIP pfnClip = Orig<PFNCLIP>(0x7FF4E0E83CC);
    if (!pfnTransform)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        CBaseMatrix m;
        RandomMatrix(random, m, i % 8 != 0);
        if (random.NextUInt(2))
        {
            // A perspective projection.
            m.m[3] = random.NextFiniteFloat() * 0.001f;
            m.m[7] = random.NextFiniteFloat() * 0.001f;
            m.m[11] = random.NextFiniteFloat() * 0.01f;
        }

        D2DVector4 rgIn[8], rgOurs[8], rgOrig[8];
        for (D2DVector4 &v : rgIn)
        {
            v.x = random.NextFloat();
            v.y = random.NextFloat();
            v.z = random.NextFloat();
            v.w = random.NextUInt(2) ? 1.0f : random.NextFloat();
        }
        D3DXVec4TransformArray(rgOurs, 16, rgIn, 16, &m, 8);
        pfnTransform(rgOrig, 16, rgIn, 16, &m, 8);
        CHECK_SAME_LIMITED(rgOurs, rgOrig, cFailures);

        CMilPointAndSize3F box;
        box.X = random.NextFiniteFloat();
        box.Y = random.NextFiniteFloat();
        box.Z = random.NextFiniteFloat() * 0.01f;
        box.LengthX = fabsf(random.NextFiniteFloat());
        box.LengthY = fabsf(random.NextFiniteFloat());
        box.LengthZ = fabsf(random.NextFiniteFloat()) * 0.01f;

        CMilRectF rcOurs, rcOrig;
        D2DVector2 ddOurs = {}, ddOrig = {};
        CalcProjectedBounds(m, &box, &rcOurs, &ddOurs);
        pfnProject(&m, &box, &rcOrig, &ddOrig);
        CHECK_SAME_LIMITED(rcOurs, rcOrig, cFailures);
        CHECK_SAME_LIMITED(ddOurs, ddOrig, cFailures);

        CMilRectF rcSample;
        RandomRect(random, rcSample, true);
        if (random.NextUInt(4) == 0)
            rcSample.right = rcSample.left;
        CMultiOutSpaceMatrix<CoordinateSpace::Local3D> m3d(m);
        CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> outOurs, outOrig;
        CMultiSpaceRectF<CoordinateSpace::PageInPixels, CoordinateSpace::DeviceHPC> boundsOurs = {}, boundsOrig = {};
        bool fBounds = random.NextUInt(2) != 0;
        Calc2DBoundsAndIdealSamplingEstimates(m3d, &box, (const CRectF<CoordinateSpace::BaseSampling> *)&rcSample, &outOurs,
                                              fBounds ? &boundsOurs : nullptr, nullptr);
        pfnSampling(&m, &box, &rcSample, &outOrig, fBounds ? &boundsOrig : nullptr, nullptr);
        CHECK_SAME_LIMITED(outOurs, outOrig, cFailures);
        CHECK_SAME_LIMITED(boundsOurs, boundsOrig, cFailures);

        D2DVector4 v0 = rgIn[0], v1 = rgIn[1], w0 = v0, w1 = v1;
        double rgD0[2] = { random.NextFiniteFloat(), random.NextFiniteFloat() };
        double rgD1[2] = { random.NextFiniteFloat(), random.NextFiniteFloat() };
        DWORD code0 = (rgD0[0] < 0 ? 1 : 0) | (rgD0[1] < 0 ? 2 : 0);
        DWORD code1 = (rgD1[0] < 0 ? 1 : 0) | (rgD1[1] < 0 ? 2 : 0);
        CHECK_EQ(ClipLine4D(2, &v0, rgD0, code0, &v1, rgD1, code1), pfnClip(2, &w0, rgD0, code0, &w1, rgD1, code1));
        CHECK_SAME_LIMITED(v0, w0, cFailures);
        CHECK_SAME_LIMITED(v1, w1, cFailures);
    }
}

TEST(Diff_MIL3DExports)
{
    typedef HRESULT (*PFNPROJ)(const void *, const void *, void *);
    typedef HRESULT (*PFNIDEAL)(const void *, const void *, const void *, void *);
    PFNPROJ pfnProj = (PFNPROJ)(OrigDwmcore::Load() ? OrigDwmcore::Export("MIL3DCalcProjected2DBounds") : nullptr);
    PFNIDEAL pfnIdeal = (PFNIDEAL)(OrigDwmcore::Load() ? OrigDwmcore::Export("MIL3DCalcBrushToIdealSampleSpace") : nullptr);
    if (!pfnProj || !pfnIdeal)
        return;

    CMatrix<CoordinateSpace::Local3D, CoordinateSpace::PageInPixels> m(
        D2DMatrix(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0.001f, 100, 50, 10, 1));
    CMilPointAndSize3F box = { 0, 0, 0, 200, 100, 50 };
    CRectF<CoordinateSpace::PageInPixels> rcOurs, rcOrig;
    CHECK_EQ(MIL3DCalcProjected2DBounds(&m, &box, &rcOurs), pfnProj(&m, &box, &rcOrig));
    CHECK_SAME(rcOurs, rcOrig);
    CHECK_EQ(MIL3DCalcProjected2DBounds(&m, nullptr, &rcOurs), E_INVALIDARG);

    CRectF<CoordinateSpace::BaseSampling> rcSample(0, 0, 64, 32);
    CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> outOurs, outOrig;
    CHECK_EQ(MIL3DCalcBrushToIdealSampleSpace(&m, &box, &rcSample, &outOurs), pfnIdeal(&m, &box, &rcSample, &outOrig));
    CHECK_SAME(outOurs, outOrig);
    CHECK_EQ(MIL3DCalcBrushToIdealSampleSpace(&m, &box, nullptr, &outOurs), E_INVALIDARG);
}

// ---------------------------------------------------------------------------------------------------------------------
// CBaseMatrix, MILMatrix3x2

TEST(Diff_CBaseMatrix)
{
    typedef void (*PFNBOUNDS)(const CBaseMatrix *, const MilRectF *, MilRectF *);
    typedef void (*PFNPARALLELOGRAM)(const CBaseMatrix *, const MilRectF *, MilPoint2F *);
    typedef void (*PFNTRANSFORM)(const CBaseMatrix *, const MilPoint2F *, MilPoint2F *, UINT);
    typedef void (*PFNINFER)(CBaseMatrix *, const CMilRectF *, const CMilRectF *);
    typedef void (*PFNINVTS)(CBaseMatrix *, const CBaseMatrix *);
    typedef void (*PFNPREFILTER)(const CBaseMatrix *, UINT, UINT, float, UINT *, UINT *);
    typedef void (*PFNTRANSFORMPOINT)(const CBaseMatrix *, MilPoint2F *);
    typedef void (*PFNTRANSFORMPOINTR)(const CBaseMatrix *, const MilPoint2F *, GpPointR *);
    PFNBOUNDS pfnBounds = Orig<PFNBOUNDS>(0x7FF4E0B7CD0);
    PFNBOUNDS pfnConservative = Orig<PFNBOUNDS>(0x7FF4E0BBFD4);
    PFNPARALLELOGRAM pfnParallelogram = Orig<PFNPARALLELOGRAM>(0x7FF4E0B7B20);
    PFNTRANSFORM pfnTransform = Orig<PFNTRANSFORM>(0x7FF4E0C1250);
    PFNINFER pfnInfer = Orig<PFNINFER>(0x7FF4E0C45A0);
    PFNINVTS pfnInverseTS = Orig<PFNINVTS>(0x7FF4E1543F4);
    PFNPREFILTER pfnPrefilter = Orig<PFNPREFILTER>(0x7FF4E0EC958);
    PFNTRANSFORMPOINT pfnTransformPoint = Orig<PFNTRANSFORMPOINT>(0x7FF4E0C7FF0);
    PFNTRANSFORMPOINTR pfnTransformPointR = Orig<PFNTRANSFORMPOINTR>(0x7FF4E11D93C);
    if (!pfnBounds)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        InferProbe m;
        RandomMatrix(random, m, i % 8 != 0);
        CMilRectF rc;
        RandomRect(random, rc);

        CMilRectF ours, orig;
        m.Transform2DBounds(rc, ours);
        pfnBounds(&m, &rc, &orig);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        m.Transform2DBoundsConservative(rc, ours);
        pfnConservative(&m, &rc, &orig);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        MilPoint2F rgOurs[4], rgOrig[4];
        m.Transform2DRectToParallelogram(rc, rgOurs);
        pfnParallelogram(&m, &rc, rgOrig);
        CHECK_SAME_LIMITED(rgOurs, rgOrig, cFailures);

        CHECK_EQ(RectF_RBFromParallelogramPointsF(rgOurs, &ours), (Orig<BOOL (*)(const MilPoint2F *, MilRectF *)>(
                                                                    0x7FF4E0B941C))(rgOrig, &orig));

        MilPoint2F rgPoints[3] = { { random.NextFloat(), random.NextFloat() },
                                   { random.NextFloat(), random.NextFloat() },
                                   { random.NextFloat(), random.NextFloat() } };
        m.Transform(rgPoints, rgOurs, 3);
        pfnTransform(&m, rgPoints, rgOrig, 3);
        CHECK(memcmp(rgOurs, rgOrig, 3 * sizeof(MilPoint2F)) == 0);

        MilPoint2F ptOurs = rgPoints[0], ptOrig = rgPoints[0];
        TransformPoint(m, ptOurs);
        pfnTransformPoint(&m, &ptOrig);
        CHECK_SAME_LIMITED(ptOurs, ptOrig, cFailures);
        GpPointR prOurs, prOrig;
        TransformPoint(static_cast<const CMILMatrix &>(static_cast<const CBaseMatrix &>(m)), rgPoints[1], prOurs);
        pfnTransformPointR(&m, &rgPoints[1], &prOrig);
        CHECK_SAME_LIMITED(prOurs, prOrig, cFailures);

        CMilRectF rc2;
        RandomRect(random, rc2);
        InferProbe inferOurs, inferOrig;
        memset(&inferOurs, 0, sizeof(inferOurs));
        memset(&inferOrig, 0, sizeof(inferOrig));
        inferOurs.InferAffineMatrix(rc, rc2);
        pfnInfer(&inferOrig, &rc, &rc2);
        CHECK_SAME_LIMITED(inferOurs, inferOrig, cFailures);

        CBaseMatrix invOurs, invOrig;
        invOurs.SetToInverseOfTranslateOrScale(m);
        pfnInverseTS(&invOrig, &m);
        CHECK_SAME_LIMITED(invOurs, invOrig, cFailures);

        UINT w = random.NextUInt(5000), h = random.NextUInt(5000);
        float scale = random.NextUInt(4) ? fabsf(random.NextFiniteFloat()) * 0.01f : random.NextFloat();
        UINT wOurs = 0, hOurs = 0, wOrig = 0, hOrig = 0;
        m.ComputePrefilteringDimensions(w, h, scale, wOurs, hOurs);
        pfnPrefilter(&m, w, h, scale, &wOrig, &hOrig);
        CHECK_EQ(wOurs, wOrig);
        CHECK_EQ(hOurs, hOrig);
        if (hOurs != hOrig)
        {
            float sx, sy, sxOrig = 0, syOrig = 0;
            m.GetScaleDimensions(&sx, &sy);
            (Orig<void (*)(const CBaseMatrix *, float *, float *)>(0x7FF4E0EC9D0))(&m, &sxOrig, &syOrig);
            printf("    w %u h %u scale %.9g sx %.9g sy %.9g orig %.9g %.9g m4 %.9g m5 %.9g\n", w, h, scale, sx, sy,
                   sxOrig, syOrig, m.m[4], m.m[5]);
        }
    }
}

TEST(CBaseMatrix_Basics)
{
    CMILMatrix m;
    m.SetToIdentity();
    CHECK(m.IsIdentity());
    CHECK(m.IsTranslateOrScale());
    m.Translate(5, 6);
    m.Scale(2, 2);
    CHECK(m.m[12] == 10 && m.m[13] == 12);
    m.Rotate(0.5f);
    CHECK(!m.IsTranslateOrScale());
    CHECK(!m.Is2DAxisAlignedPreserving());

    CMILMatrix copy = m;
    CHECK(copy.Invert());
    copy.Multiply(m);
    for (int i = 0; i < 16; ++i)
        CHECK_NEAR(copy.m[i], IdentityMatrix.m[i], 1e-5);

    CMILMatrix scale, rest;
    int fOK = 0;
    m.DecomposeMatrixIntoScaleAndRest(&scale, &rest, &fOK);
    CHECK(fOK);
    CHECK_NEAR(scale.m[0], 2.0, 1e-5);

    m.SetToZeroMatrix();
    CHECK(m.m[0] == 0 && m.m[15] == 1);
}

TEST(Diff_MILMatrix3x2)
{
    typedef void (*PFNPRODUCT)(MILMatrix3x2 *, const MILMatrix3x2 *, const MILMatrix3x2 *);
    typedef bool (*PFNINVERSE)(MILMatrix3x2 *, float, float, float, float, float, float);
    typedef void (*PFNBOUNDS)(const MILMatrix3x2 *, const MilRectF *, MilRectF *);
    PFNPRODUCT pfnProduct = Orig<PFNPRODUCT>(0x7FF4E0B5D54);
    PFNINVERSE pfnInverse = Orig<PFNINVERSE>(0x7FF4E0BFDA0);
    PFNBOUNDS pfnBounds = Orig<PFNBOUNDS>(0x7FF4E0F4A60);
    if (!pfnProduct)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        MILMatrix3x2 a, b, ours, orig;
        float *pa = &a.m_11, *pb = &b.m_11;
        for (int k = 0; k < 6; ++k)
        {
            pa[k] = random.NextFloat();
            pb[k] = random.NextFloat();
        }
        ours.SetProduct(a, b);
        pfnProduct(&orig, &a, &b);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        memset(&ours, 0x22, sizeof(ours));
        memset(&orig, 0x22, sizeof(orig));
        CHECK_EQ(ours.SetInverse(a.m_11, a.m_12, a.m_21, a.m_22, a.m_dx, a.m_dy),
                 pfnInverse(&orig, a.m_11, a.m_12, a.m_21, a.m_22, a.m_dx, a.m_dy));
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        MilRectF rc, rcOurs, rcOrig;
        RandomRect(random, rc);
        a.Transform2DBounds(rc, rcOurs);
        pfnBounds(&a, &rc, &rcOrig);
        CHECK_SAME_LIMITED(rcOurs, rcOrig, cFailures);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Rectangles

TEST(Diff_TMilRect)
{
    typedef bool (*PFNRECT)(CMilRectF *, const CMilRectF *);
    typedef bool (*PFNRECTCONST)(const CMilRectF *, const CMilRectF *);
    typedef UINT (*PFNSUBTRACT)(const CMilRectF *, const CMilRectF *, CMilRectF *, UINT);
    typedef bool (*PFNURECT)(CMilRectU *, const CMilRectU *);
    typedef UINT (*PFNUSUBTRACT)(const CMilRectU *, const CMilRectU *, CMilRectU *, UINT);
    typedef bool (*PFNIRECT)(CMILSurfaceRect *, const CMILSurfaceRect *);
    typedef bool (*PFNIRECTCONST)(const CMILSurfaceRect *, const CMILSurfaceRect *);
    PFNRECT pfnUnion = Orig<PFNRECT>(0x7FF4E0B4148);
    PFNRECT pfnIntersect = Orig<PFNRECT>(0x7FF4E0B7C40);
    PFNRECTCONST pfnEquivalent = Orig<PFNRECTCONST>(0x7FF4E0D7604);
    PFNSUBTRACT pfnSubtract = Orig<PFNSUBTRACT>(0x7FF4E0C7BE0);
    PFNURECT pfnUnionU = Orig<PFNURECT>(0x7FF4E10BC94);
    PFNUSUBTRACT pfnSubtractU = Orig<PFNUSUBTRACT>(0x7FF4E0C663C);
    PFNIRECT pfnUnionI = Orig<PFNIRECT>(0x7FF4E0C7A9C);
    PFNIRECTCONST pfnEquivalentI = Orig<PFNIRECTCONST>(0x7FF4E0E33B8);
    if (!pfnUnion)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        CMilRectF a, b;
        RandomRect(random, a);
        RandomRect(random, b);
        if (random.NextUInt(8) == 0)
            b = CMilRectF::sc_rcInfinite;

        CMilRectF ours = a, orig = a;
        CHECK_EQ(ours.Union(b), pfnUnion(&orig, &b));
        CHECK_SAME_LIMITED(ours, orig, cFailures);
        ours = a;
        orig = a;
        CHECK_EQ(ours.Intersect(b), pfnIntersect(&orig, &b));
        CHECK_SAME_LIMITED(ours, orig, cFailures);
        CHECK_EQ(a.IsEquivalentTo(b), pfnEquivalent(&a, &b));
        CHECK_EQ(a.IsEquivalentTo(a), pfnEquivalent(&a, &a));

        // Subtraction expects b inside a.
        CMilRectF inner = a;
        inner.Intersect(b);
        CMilRectF rgOurs[4], rgOrig[4];
        memset(rgOurs, 0, sizeof(rgOurs));
        memset(rgOrig, 0, sizeof(rgOrig));
        CHECK_EQ(a.CalculateSubtractionRectangles(inner, rgOurs, 4), pfnSubtract(&a, &inner, rgOrig, 4));
        if (!SameBits(rgOurs, rgOrig, sizeof(rgOurs)))
            printf("    a %g %g %g %g inner %g %g %g %g\n", a.left, a.top, a.right, a.bottom, inner.left, inner.top,
                   inner.right, inner.bottom);
        CHECK_SAME_LIMITED(rgOurs, rgOrig, cFailures);

        CMilRectU au(random.NextUInt(100), random.NextUInt(100), random.NextUInt(200), random.NextUInt(200));
        CMilRectU bu(random.NextUInt(100), random.NextUInt(100), random.NextUInt(200), random.NextUInt(200));
        CMilRectU uOurs = au, uOrig = au;
        CHECK_EQ(uOurs.Union(bu), pfnUnionU(&uOrig, &bu));
        CHECK_SAME_LIMITED(uOurs, uOrig, cFailures);
        CMilRectU rguOurs[4], rguOrig[4];
        memset(rguOurs, 0, sizeof(rguOurs));
        memset(rguOrig, 0, sizeof(rguOrig));
        UINT cMax = random.NextUInt(5);
        CHECK_EQ(au.CalculateSubtractionRectangles(bu, rguOurs, cMax), pfnSubtractU(&au, &bu, rguOrig, cMax));
        if (!SameBits(rguOurs, rguOrig, sizeof(rguOurs)))
            printf("    au %u %u %u %u bu %u %u %u %u max %u\n", au.left, au.top, au.right, au.bottom, bu.left, bu.top,
                   bu.right, bu.bottom, cMax);
        CHECK_SAME_LIMITED(rguOurs, rguOrig, cFailures);

        CMILSurfaceRect ai((int)random.NextUInt(100) - 50, (int)random.NextUInt(100) - 50, (int)random.NextUInt(200) - 50,
                           (int)random.NextUInt(200) - 50);
        CMILSurfaceRect bi((int)random.NextUInt(100) - 50, (int)random.NextUInt(100) - 50, (int)random.NextUInt(200) - 50,
                           (int)random.NextUInt(200) - 50);
        if (random.NextUInt(8) == 0)
            bi = CMILSurfaceRect::sc_rcInfinite;
        CMILSurfaceRect iOurs = ai, iOrig = ai;
        CHECK_EQ(iOurs.Union(bi), pfnUnionI(&iOrig, &bi));
        CHECK_SAME_LIMITED(iOurs, iOrig, cFailures);
        CHECK_EQ(ai.IsEquivalentTo(bi), pfnEquivalentI(&ai, &bi));
    }
}

TEST(Diff_RectHelpers)
{
    typedef void (*PFNINFLATE)(CMilRectF *, float);
    typedef HRESULT (*PFNTOL)(const CMilRectF *, MilPointAndSizeL *);
    typedef bool (*PFNALIASED)(const MilRectF *, const CMILSurfaceRect *, CMILSurfaceRect *);
    typedef BOOL (*PFNCLOSE)(const CMilRectF *, const CMilRectF *, const CMILMatrix *, float);
    typedef void (*PFNRELRECT)(const MilPointAndSizeD *, MilPointAndSizeD *);
    typedef void (*PFNRELPOINT)(const MilPointAndSizeD *, MilPoint2F *);
    typedef BOOL (*PFNINTERSECTL)(MilPointAndSizeL *, const MilPointAndSizeL *, const MilPointAndSizeL *);
    typedef void (*PFNEXTEND)(const CMILSurfaceRect *, const CMILSurfaceRect *, CMILSurfaceRect *);
    typedef void (*PFNEXTENDU)(const CMilRectU *, const CMilRectU *, CMilRectU *);
    typedef float (*PFNAREA)(const MilRectF *);
    PFNINFLATE pfnInflate = Orig<PFNINFLATE>(0x7FF4E148D60);
    PFNTOL pfnToL = Orig<PFNTOL>(0x7FF4E11D058);
    PFNALIASED pfnAliased = Orig<PFNALIASED>(0x7FF4E0BAAF0);
    PFNCLOSE pfnClose = Orig<PFNCLOSE>(0x7FF4E1548D0);
    PFNRELRECT pfnRelRect = Orig<PFNRELRECT>(0x7FF4E0EFC30);
    PFNRELPOINT pfnRelPoint = Orig<PFNRELPOINT>(0x7FF4E152848);
    PFNINTERSECTL pfnIntersectL = Orig<PFNINTERSECTL>(0x7FF4E0BF2A0);
    PFNEXTEND pfnExtend = Orig<PFNEXTEND>(0x7FF4E161814);
    PFNEXTENDU pfnExtendU = Orig<PFNEXTENDU>(0x7FF4E157764);
    PFNAREA pfnArea = Orig<PFNAREA>(0x7FF4E0B90C0);
    if (!pfnInflate)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        CMilRectF rc;
        RandomRect(random, rc);
        float delta = random.NextFloat();

        CMilRectF ours = rc, orig = rc;
        InflateRectF_InPlace(&ours, delta);
        pfnInflate(&orig, delta);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        MilPointAndSizeL lOurs = {}, lOrig = {};
        CHECK_EQ(InflateRectFToPointAndSizeL(rc, lOurs), pfnToL(&rc, &lOrig));
        CHECK_SAME_LIMITED(lOurs, lOrig, cFailures);

        CMILSurfaceRect surface((int)random.NextUInt(2000) - 1000, (int)random.NextUInt(2000) - 1000,
                                (int)random.NextUInt(2000), (int)random.NextUInt(2000));
        CMILSurfaceRect sOurs, sOrig;
        CHECK_EQ(IntersectAliasedBoundsRectFWithSurfaceRect(rc, surface, &sOurs), pfnAliased(&rc, &surface, &sOrig));
        CHECK_SAME_LIMITED(sOurs, sOrig, cFailures);

        CMilRectF rc2 = rc;
        rc2.left += random.NextFloat() * 0.001f;
        float tolerance = fabsf(random.NextFloat()) * 0.01f;
        CHECK_EQ(AreTransformedRectanglesClose(&rc, &rc2, nullptr, tolerance), pfnClose(&rc, &rc2, nullptr, tolerance));

        float areaOurs = RectArea(&rc), areaOrig = pfnArea(&rc);
        CHECK_SAME_LIMITED(areaOurs, areaOrig, cFailures);

        MilPointAndSizeD bounds = { random.NextFloat(), random.NextFloat(), random.NextFloat(), random.NextFloat() };
        MilPointAndSizeD rel = { random.NextFloat(), random.NextFloat(), random.NextFloat(), random.NextFloat() };
        MilPointAndSizeD relOurs = rel, relOrig = rel;
        AdjustRelativeRectangle(&bounds, &relOurs);
        pfnRelRect(&bounds, &relOrig);
        CHECK_SAME_LIMITED(relOurs, relOrig, cFailures);
        MilPoint2F pt = { random.NextFloat(), random.NextFloat() }, ptOurs = pt, ptOrig = pt;
        AdjustRelativePoint(&bounds, &ptOurs);
        pfnRelPoint(&bounds, &ptOrig);
        CHECK_SAME_LIMITED(ptOurs, ptOrig, cFailures);

        MilPointAndSizeL a = { (int)random.NextUInt(200) - 100, (int)random.NextUInt(200) - 100,
                               (int)random.NextUInt(200) - 50, (int)random.NextUInt(200) - 50 };
        MilPointAndSizeL b = { (int)random.NextUInt(200) - 100, (int)random.NextUInt(200) - 100,
                               (int)random.NextUInt(200) - 50, (int)random.NextUInt(200) - 50 };
        MilPointAndSizeL iOurs, iOrig;
        CHECK_EQ(IntersectRectT(&iOurs, &a, &b), pfnIntersectL(&iOrig, &a, &b));
        CHECK_SAME_LIMITED(iOurs, iOrig, cFailures);

        CMILSurfaceRect base(a.X, a.Y, a.X + a.Width, a.Y + a.Height), adjacent(b.X, b.Y, b.X + b.Width, b.Y + b.Height);
        CMILSurfaceRect eOurs, eOrig;
        ExtendBaseByAdjacentSectionsOfRect(base, adjacent, eOurs);
        pfnExtend(&base, &adjacent, &eOrig);
        CHECK_SAME_LIMITED(eOurs, eOrig, cFailures);
        CMilRectU baseU(random.NextUInt(50), random.NextUInt(50), 50 + random.NextUInt(50), 50 + random.NextUInt(50));
        CMilRectU adjU(random.NextUInt(60), random.NextUInt(60), 40 + random.NextUInt(60), 40 + random.NextUInt(60));
        CMilRectU euOurs, euOrig;
        ExtendBaseByAdjacentSectionsOfRect(baseU, adjU, euOurs);
        pfnExtendU(&baseU, &adjU, &euOrig);
        CHECK_SAME_LIMITED(euOurs, euOrig, cFailures);
    }
}

TEST(Diff_ScalarHelpers)
{
    typedef int (*PFNYX)(double, double, double, double);
    typedef UINT (*PFNPOW2)(UINT);
    typedef unsigned __int64 (*PFNTIME)(unsigned __int64, unsigned __int64, unsigned __int64);
    typedef int (*PFNROUND)(float);
    typedef float (*PFNDIST)(MilPoint2F, MilPoint2F);
    typedef double (*PFNCLAMP)(double);
    PFNYX pfnYX = Orig<PFNYX>(0x7FF4E16DE78);
    PFNPOW2 pfnPow2 = Orig<PFNPOW2>(0x7FF4E0FD840);
    PFNTIME pfnTime = Orig<PFNTIME>(0x7FF4E0B2924);
    PFNROUND pfnLargeRound = Orig<PFNROUND>(0x7FF4E16B75C);
    PFNDIST pfnDistance = Orig<PFNDIST>(0x7FF4E1549F8);
    PFNCLAMP pfnClamp = Orig<PFNCLAMP>(0x7FF4E16DE4C);
    if (!pfnYX)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < c_cIterations; ++i)
    {
        double x1 = random.NextUInt(3), y1 = random.NextUInt(3), x2 = random.NextUInt(3), y2 = random.NextUInt(3);
        CHECK_EQ(YXComparePoints(x1, y1, x2, y2), pfnYX(x1, y1, x2, y2));

        UINT n = random.NextUInt(4) ? random.NextUInt(5000) + 1 : (UINT)random.Next() >> 1;
        CHECK_EQ(RoundToPow2(n), pfnPow2(n));

        unsigned __int64 t = random.Next() >> 8, from = (random.Next() >> 40) + 1, to = random.Next() >> 40;
        CHECK_EQ(ConvertTime(t, from, to), pfnTime(t, from, to));

        float f = random.NextUInt(2) ? (float)((int)random.NextUInt(20000) - 10000) * 0.25f : random.NextFiniteFloat();
        if (fabsf(f) < 1e9f)
            CHECK_EQ(CFloatFPU::LargeRound(f), pfnLargeRound(f));

        MilPoint2F a = { random.NextFloat(), random.NextFloat() }, b = { random.NextFloat(), random.NextFloat() };
        float dOurs = Distance(a, b), dOrig = pfnDistance(a, b);
        CHECK_SAME_LIMITED(dOurs, dOrig, cFailures);

        double v = random.NextFloat();
        double cOurs = ClampToZeroOne(v), cOrig = pfnClamp(v);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
    }

    CHECK_EQ(CFloatFPU::Floor(-0.5f), -1);
    CHECK_EQ(CFloatFPU::Ceiling(-0.5f), 0);
    CHECK_EQ(CFloatFPU::Floor(2.0f), 2);
    CHECK_EQ(CFloatFPU::Ceiling(2.25f), 3);
    CHECK_EQ(CFloatFPU::LargeRound(2.5f), 3);
    CHECK_EQ(CFloatFPU::LargeRound(-2.5f), -2);
}

TEST(Diff_CBounds)
{
    typedef void (*PFNUPDATE)(CBounds *, const GpPointR *);
    typedef HRESULT (*PFNSET)(const CBounds *, CMilRectF *);
    PFNUPDATE pfnUpdate = Orig<PFNUPDATE>(0x7FF4E0CD2CC);
    PFNSET pfnSet = Orig<PFNSET>(0x7FF4E0CD140);
    if (!pfnUpdate)
        return;

    TestRandom random;
    int cFailures = 10;
    for (int i = 0; i < 2000; ++i)
    {
        CBounds ours, orig;
        int cPoints = (int)random.NextUInt(6);
        for (int k = 0; k < cPoints; ++k)
        {
            GpPointR pt(random.NextFloat(), random.NextFloat());
            if (random.NextUInt(30) == 0)
                pt.X = sqrt(-1.0 + 0.0 * k);     // NaN
            ours.UpdateWithPoint(pt);
            pfnUpdate(&orig, &pt);
        }
        CHECK(memcmp(&ours, &orig, offsetof(CBounds, m_fNaN) + 1) == 0);    // without the padding
        CMilRectF rcOurs, rcOrig;
        CHECK_EQ(ours.SetRect(rcOurs), pfnSet(&orig, &rcOrig));
        CHECK_SAME_LIMITED(rcOurs, rcOrig, cFailures);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// CFloat16

// Every half value converts to the same float, and back.
TEST(Diff_CFloat16_ToFloat)
{
    typedef float (*PFN)(const CFloat16 *);
    PFN pfnOrig = Orig<PFN>(0x7FF4E15C8D8);
    if (!pfnOrig)
        return;

    int cFailures = 10;
    for (UINT bits = 0; bits <= 0xFFFF; ++bits)
    {
        CFloat16 h;
        h.m_bits = (WORD)bits;
        float ours = h, orig = pfnOrig(&h);
        CHECK_SAME_LIMITED(ours, orig, cFailures);
    }
}

// The original constructor takes the float's bits in edx and their magnitude in r8d (its callers saturate magnitudes
// above 0x47FFEFFF first; so does ours).
TEST(Diff_CFloat16_FromFloat)
{
    typedef void (*PFN)(CFloat16 *, UINT32 bits, UINT32 magnitude);
    PFN pfnOrig = Orig<PFN>(0x7FF4E15C968);
    if (!pfnOrig)
        return;

    int cFailures = 10;
    for (UINT64 n = 0; n <= 0xFFFFFFFFull; n += 997)
    {
        UINT32 bits = (UINT32)n;
        float f;
        memcpy(&f, &bits, sizeof(f));
        UINT32 magnitude = bits & 0x7FFFFFFF;
        CFloat16 ours(f), orig;
        if (magnitude > 0x47FFEFFF)
            orig.m_bits = (WORD)(((bits >> 16) & 0x8000) | 0x7FFF);
        else
            pfnOrig(&orig, bits, magnitude);
        CHECK_SAME_LIMITED(ours.m_bits, orig.m_bits, cFailures);
    }

    CFloat16 one(1.0f);
    CHECK_EQ(one.m_bits, 0x3C00);
    CHECK_EQ((float)one, 1.0f);
    CFloat16 huge(1e10f);
    CHECK_EQ(huge.m_bits, 0x7FFF);
}

TEST(Diff_CMilPointAndSize3F)
{
    typedef void (*PFN)(const CMilPointAndSize3F *, D2DVector4 *);
    PFN pfnOrig = Orig<PFN>(0x7FF4E0E7C10);
    if (!pfnOrig)
        return;

    TestRandom random;
    for (int i = 0; i < 1000; ++i)
    {
        CMilPointAndSize3F box = { random.NextFloat(), random.NextFloat(), random.NextFloat(),
                                   random.NextFloat(), random.NextFloat(), random.NextFloat() };
        D2DVector4 rgOurs[8], rgOrig[8];
        box.ToD2DVector4Array(rgOurs);
        pfnOrig(&box, rgOrig);
        CHECK(memcmp(rgOurs, rgOrig, sizeof(rgOurs)) == 0);
    }
}

TEST(Diff_MatrixBuilders)
{
    typedef D2DMatrix *(*PFN3)(D2DMatrix *, float, float, float);
    typedef D2DMatrix *(*PFN1)(D2DMatrix *, float);
    typedef D2DMatrix *(*PFN2)(D2DMatrix *, float, float);
    typedef HRESULT (*PFNBOX)(const D2DVector3 *, DWORD, DWORD, D2DVector3 *, D2DVector3 *);
    PFN3 pfnScaling = Orig<PFN3>(0x7FF4E0DE54C);
    PFN3 pfnTranslation = Orig<PFN3>(0x7FF4E10FCB8);
    PFN1 pfnRotation = Orig<PFN1>(0x7FF4E16C2E4);
    PFN2 pfnAppendScale = Orig<PFN2>(0x7FF4E0DE5A8);
    PFN2 pfnAppendTranslate = Orig<PFN2>(0x7FF4E11028C);
    PFN2 pfnPrependTranslate = Orig<PFN2>(0x7FF4E1544B8);
    PFNBOX pfnBox = Orig<PFNBOX>(0x7FF4E0ECC44);
    if (!pfnScaling)
        return;

    TestRandom random;
    int cFailures = 10;
    int cRotationDifferences = 0;
    for (int i = 0; i < c_cIterations; ++i)
    {
        float a = random.NextFloat(), b = random.NextFloat(), c = random.NextFloat();
        D2DMatrix ours, orig;
        memset(&ours, 0x33, sizeof(ours));
        memset(&orig, 0x33, sizeof(orig));
        D2DMatrixScaling(&ours, a, b, c);
        pfnScaling(&orig, a, b, c);
        CHECK_SAME_LIMITED(ours, orig, cFailures);
        D2DMatrixTranslation(&ours, a, b, c);
        pfnTranslation(&orig, a, b, c);
        CHECK_SAME_LIMITED(ours, orig, cFailures);

        // sinf/cosf come from the UCRT here and from this machine's msvcrt.dll for the original (the DLL uses msvcrt).
        D2DMatrixRotationZ(&ours, a);
        pfnRotation(&orig, a);
        if (!SameBits(&ours, &orig, sizeof(ours)))
            ++cRotationDifferences;

        D2DMatrix m;
        RandomMatrix(random, m, true);
        D2DMatrix m1 = m, m2 = m;
        MatrixAppendScale2D(&m1, a, b);
        pfnAppendScale(&m2, a, b);
        CHECK_SAME_LIMITED(m1, m2, cFailures);
        m1 = m2 = m;
        MatrixAppendTranslate2D(&m1, a, b);
        pfnAppendTranslate(&m2, a, b);
        CHECK_SAME_LIMITED(m1, m2, cFailures);
        m1 = m2 = m;
        MatrixPrependTranslate2D(&m1, a, b);
        pfnPrependTranslate(&m2, a, b);
        CHECK_SAME_LIMITED(m1, m2, cFailures);

        D2DVector3 rgPoints[5];
        for (D2DVector3 &p : rgPoints)
            p = D2DVector3(random.NextFloat(), random.NextFloat(), random.NextFloat());
        DWORD count = random.NextUInt(6);
        D2DVector3 minOurs, maxOurs, minOrig, maxOrig;
        CHECK_EQ(D3DXComputeBoundingBox(rgPoints, count, sizeof(D2DVector3), &minOurs, &maxOurs),
                 pfnBox(rgPoints, count, sizeof(D2DVector3), &minOrig, &maxOrig));
        CHECK_SAME_LIMITED(minOurs, minOrig, cFailures);
        CHECK_SAME_LIMITED(maxOurs, maxOrig, cFailures);
    }
    if (cRotationDifferences)
        printf("  D2DMatrixRotationZ: %d of %d differ (CRT sinf/cosf)\n", cRotationDifferences, c_cIterations);
}

// Gradient textures, gradient colour lists and the gamma ramps, differential.

#include "Diff.h"
#include "CGradientTextureGenerator.h"
#include "CGradientColorData.h"
#include "CGammaHandler.h"
#include "CMILMatrix.h"

namespace
{
    typedef HRESULT (*PFNSIZEANDMAPPING)(const MilPoint2F *, const MilPoint2F *, const MilPoint2F *,
                                         const CBaseMatrix *, int, int, CGradientSpanInfo *, CMILMatrix *);
    typedef HRESULT (*PFNGENERATE)(const D3DCOLORVALUE *, const float *, UINT, int, int, const CGradientSpanInfo *,
                                   UINT, UINT *);

    // A device-space coordinate: mostly a few hundred pixels, sometimes sub-pixel offsets or huge values.
    float RandomCoordinate(TestRandom &rnd)
    {
        switch (rnd.NextUInt(8))
        {
        case 0:
            return (float)rnd.NextUInt(4);
        case 1:
            return rnd.NextFloat();
        default:
            return ((float)(rnd.Next() & 0xFFFFF) / 1048576.0f) * (float)(1 << rnd.NextUInt(12));
        }
    }

    // The gradient's three points: a start, an end close to it (sub-pixel, degenerate) or far away, and a direction.
    void RandomPoints(TestRandom &rnd, MilPoint2F pts[3])
    {
        pts[0].X = RandomCoordinate(rnd);
        pts[0].Y = RandomCoordinate(rnd);
        float scale = (float)(1 << rnd.NextUInt(12)) / 64.0f;
        for (int i = 1; i < 3; ++i)
        {
            switch (rnd.NextUInt(6))
            {
            case 0:
                pts[i] = pts[0];
                break;
            case 1:
                pts[i].X = RandomCoordinate(rnd);
                pts[i].Y = RandomCoordinate(rnd);
                break;
            default:
                pts[i].X = pts[0].X + ((float)(rnd.Next() & 0xFFFF) / 32768.0f - 1.0f) * scale;
                pts[i].Y = pts[0].Y + ((float)(rnd.Next() & 0xFFFF) / 32768.0f - 1.0f) * scale;
                break;
            }
        }
    }

    void RandomMatrix(TestRandom &rnd, CBaseMatrix &m)
    {
        m.SetToIdentity();
        if (rnd.NextUInt(2))
        {
            m.m[0] = (float)(rnd.NextUInt(8) + 1) / 4.0f;
            m.m[5] = (float)(rnd.NextUInt(8) + 1) / 4.0f;
            if (rnd.NextUInt(3) == 0)
            {
                m.m[1] = (float)((int)rnd.NextUInt(9) - 4) / 8.0f;
                m.m[4] = (float)((int)rnd.NextUInt(9) - 4) / 8.0f;
            }
            m.m[12] = (float)((int)rnd.NextUInt(200) - 100);
            m.m[13] = (float)((int)rnd.NextUInt(200) - 100);
        }
    }

    // A stop position: inside [0, 1], at or near 0 and 1 (the well-forming's epsilon tests), outside, or NaN.
    float RandomPosition(TestRandom &rnd)
    {
        static const float c_special[] = { 0.0f, 1.0f, -0.0f, 1.0e-6f, -1.0e-6f, 1.0f + 1.0e-6f, 1.0f - 1.0e-6f,
                                           0.5f, 0.25f, 0.75f, -0.5f, 1.5f, 2.0f, -3.0f };
        switch (rnd.NextUInt(10))
        {
        case 0:
        case 1:
            return c_special[rnd.NextUInt(sizeof(c_special) / sizeof(c_special[0]))];
        case 2:
        {
            unsigned int bits = 0x7FC00000u | (unsigned int)rnd.NextUInt(0x400000);
            float f;
            memcpy(&f, &bits, sizeof(f));
            return rnd.NextUInt(8) == 0 ? f : (float)(rnd.Next() & 0xFFFF) / 65536.0f;
        }
        case 3:
            return (float)(rnd.Next() & 0xFFFF) / 16384.0f - 1.5f;
        default:
            return (float)(rnd.Next() & 0xFFFF) / 65536.0f;
        }
    }

    float RandomChannel(TestRandom &rnd)
    {
        switch (rnd.NextUInt(12))
        {
        case 0:
            return 0.0f;
        case 1:
            return 1.0f;
        case 2:
            return (float)(rnd.Next() & 0xFFFF) / 16384.0f - 1.5f;
        case 3:
            return rnd.NextUInt(16) == 0 ? rnd.NextFloat() : 0.5f;
        default:
            return (float)(rnd.Next() & 0xFFFF) / 65536.0f;
        }
    }
}

TEST(Diff_GradientTextureSizeAndMapping)
{
    PFNSIZEANDMAPPING pfnOrig = Orig<PFNSIZEANDMAPPING>(0x7FF4E1725EC);
    if (!pfnOrig)
        return;

    TestRandom rnd;
    int cFailures = 8;
    for (int i = 0; i < 20000; ++i)
    {
        MilPoint2F pts[3];
        RandomPoints(rnd, pts);
        CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> matrix;
        RandomMatrix(rnd, matrix);
        int wrap = (int)rnd.NextUInt(3);

        CGradientSpanInfo infoOurs, infoOrig;
        memset(&infoOurs, 0xCD, sizeof(infoOurs));
        memset(&infoOrig, 0xCD, sizeof(infoOrig));
        CMILMatrix mapOurs, mapOrig;
        memset(&mapOurs, 0xCD, sizeof(mapOurs));
        memset(&mapOrig, 0xCD, sizeof(mapOrig));

        HRESULT hrOurs = CGradientTextureGenerator::CalculateTextureSizeAndMapping(
            &pts[0], &pts[1], &pts[2], &matrix, (MilGradientWrapMode::Enum)wrap, FALSE, &infoOurs, &mapOurs);
        HRESULT hrOrig = pfnOrig(&pts[0], &pts[1], &pts[2], &matrix, wrap, 0, &infoOrig, &mapOrig);
        CHECK_SAME_LIMITED(hrOurs, hrOrig, cFailures);
        CHECK_SAME_LIMITED(infoOurs, infoOrig, cFailures);
        CHECK_SAME_LIMITED(mapOurs, mapOrig, cFailures);
    }
}

TEST(Diff_GradientTexture)
{
    PFNSIZEANDMAPPING pfnSize = Orig<PFNSIZEANDMAPPING>(0x7FF4E1725EC);
    PFNGENERATE pfnOrig = Orig<PFNGENERATE>(0x7FF4E173B50);
    if (!pfnOrig)
        return;

    static UINT texelsOurs[1024 + 16], texelsOrig[1024 + 16];
    TestRandom rnd;
    int cFailures = 8;
    int cGenerated = 0;
    for (int i = 0; i < 30000; ++i)
    {
        int wrap = i % 3;
        int interpolation = (i / 3) % 3;    // 2 is not a mode: the original leaves the texels alone

        MilPoint2F pts[3];
        RandomPoints(rnd, pts);
        CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> matrix;
        matrix.SetToIdentity();
        CGradientSpanInfo info;
        CMILMatrix map;
        pfnSize(&pts[0], &pts[1], &pts[2], &matrix, wrap, 0, &info, &map);

        UINT cStops = 1 + rnd.NextUInt(rnd.NextUInt(4) == 0 ? 24 : 6);
        D3DCOLORVALUE colors[24];
        float positions[24];
        bool fSorted = rnd.NextUInt(2) != 0;
        for (UINT s = 0; s < cStops; ++s)
        {
            if (rnd.NextUInt(4) == 0 && s > 0)
                colors[s] = colors[s - 1];
            else
                colors[s] = { RandomChannel(rnd), RandomChannel(rnd), RandomChannel(rnd), RandomChannel(rnd) };
            positions[s] = (rnd.NextUInt(5) == 0 && s > 0) ? positions[s - 1] : RandomPosition(rnd);
        }
        if (fSorted)
        {
            // Mostly ascending, as brushes pass them.
            for (UINT s = 1; s < cStops; ++s)
            {
                for (UINT t = s; t > 0 && positions[t - 1] > positions[t]; --t)
                {
                    float f = positions[t];
                    positions[t] = positions[t - 1];
                    positions[t - 1] = f;
                }
            }
        }

        UINT cTexels = info.m_texelCount + (rnd.NextUInt(8) == 0 ? (UINT)-1 : rnd.NextUInt(3));
        if (cTexels > 1024)
            cTexels = info.m_texelCount;
        memset(texelsOurs, 0xA5, sizeof(texelsOurs));
        memset(texelsOrig, 0xA5, sizeof(texelsOrig));
        HRESULT hrOurs = CGradientTextureGenerator::GenerateGradientTexture<UINT>(
            colors, positions, cStops, (MilGradientWrapMode::Enum)wrap,
            (MilColorInterpolationMode::Enum)interpolation, &info, cTexels, texelsOurs);
        HRESULT hrOrig = pfnOrig(colors, positions, cStops, wrap, interpolation, &info, cTexels, texelsOrig);
        CHECK_SAME_LIMITED(hrOurs, hrOrig, cFailures);
        if (!SameBits(texelsOurs, texelsOrig, sizeof(texelsOurs)))
        {
            printf("  FAILED Diff_GradientTexture case %d: wrap %d, interpolation %d, %u stops, %u texels "
                   "(span %g..%g, length %g)\n",
                   i, wrap, interpolation, cStops, info.m_texelCount, info.m_spanStart, info.m_spanEnd,
                   info.m_gradientLength);
            for (UINT t = 0; t < info.m_texelCount + 1 && t < 1024; ++t)
            {
                if (texelsOurs[t] != texelsOrig[t])
                {
                    printf("    texel %u: 0x%08X vs 0x%08X\n", t, texelsOurs[t], texelsOrig[t]);
                    break;
                }
            }
            ++g_cFailures;
            if (--cFailures <= 0)
                return;
        }
        if (SUCCEEDED(hrOurs))
            ++cGenerated;
    }
    CHECK(cGenerated > 20000);
}

TEST(Diff_CGradientColorData)
{
    typedef HRESULT (*PFNSETCOLORS)(void *, const D3DCOLORVALUE *, UINT);
    typedef HRESULT (*PFNADD)(void *, const D3DCOLORVALUE *, float);
    typedef HRESULT (*PFNCOPY)(void *, const void *);
    typedef HRESULT (*PFNOPACITY)(void *, float);
    PFNSETCOLORS pfnSetColors = Orig<PFNSETCOLORS>(0x7FF4E171B08);
    PFNADD pfnAdd = Orig<PFNADD>(0x7FF4E171E50);
    PFNCOPY pfnCopy = Orig<PFNCOPY>(0x7FF4E171F5C);
    PFNOPACITY pfnOpacity = Orig<PFNOPACITY>(0x7FF4E171FE0);
    if (!pfnSetColors)
        return;

    TestRandom rnd;
    for (UINT n = 0; n < 40; ++n)
    {
        D3DCOLORVALUE colors[40];
        for (UINT i = 0; i < n; ++i)
            colors[i] = { rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat() };

        // The original's arrays grow on the same process heap; they are compared, then leaked.
        CGradientColorData ours, origStorage, copyOurs, copyOrigStorage;
        void *pOrig = &origStorage;
        HRESULT hrOurs = ours.SetColors(colors, n), hrOrig = pfnSetColors(pOrig, colors, n);
        CHECK_SAME(hrOurs, hrOrig);
        float opacity = rnd.NextFloat();
        if (n % 3 == 0)
        {
            D3DCOLORVALUE c = { rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat(), rnd.NextFloat() };
            float position = rnd.NextFloat();
            hrOurs = ours.AddColorWithPosition(&c, position);
            hrOrig = pfnAdd(pOrig, &c, position);
            CHECK_SAME(hrOurs, hrOrig);
        }
        hrOurs = ours.ApplyOpacity(opacity);
        hrOrig = pfnOpacity(pOrig, opacity);
        CHECK_SAME(hrOurs, hrOrig);
        hrOurs = copyOurs.CopyFrom(&ours);
        hrOrig = pfnCopy(&copyOrigStorage, pOrig);
        CHECK_SAME(hrOurs, hrOrig);

        const CGradientColorData *pairs[2][2] = { { &ours, &origStorage }, { &copyOurs, &copyOrigStorage } };
        for (auto &pair : pairs)
        {
            CHECK(pair[0]->m_colors.GetCount() == pair[1]->m_colors.GetCount());
            CHECK(pair[0]->m_positions.GetCount() == pair[1]->m_positions.GetCount());
            if (pair[0]->m_colors.GetCount() == pair[1]->m_colors.GetCount())
                CHECK(SameBits(pair[0]->m_colors.GetDataBuffer(), pair[1]->m_colors.GetDataBuffer(),
                               sizeof(D3DCOLORVALUE) * pair[0]->m_colors.GetCount()));
            if (pair[0]->m_positions.GetCount() == pair[1]->m_positions.GetCount())
                CHECK(SameBits(pair[0]->m_positions.GetDataBuffer(), pair[1]->m_positions.GetDataBuffer(),
                               sizeof(float) * pair[0]->m_positions.GetCount()));
        }
        // Detach the original's blocks so that our destructors do not free them.
        origStorage.m_colors.m_pData = nullptr;
        origStorage.m_positions.m_pData = nullptr;
        copyOrigStorage.m_colors.m_pData = nullptr;
        copyOrigStorage.m_positions.m_pData = nullptr;
    }
}

TEST(Diff_CGammaHandler)
{
    typedef void (*PFNCALC)(GammaTable *, UINT);
    PFNCALC pfnOrig = Orig<PFNCALC>(0x7FF4E0F7450);
    if (!pfnOrig)
        return;

    for (UINT level = 0; level < 13; ++level)
    {
        GammaTable ours, orig;
        memset(&ours, 0xCD, sizeof(ours));
        memset(&orig, 0xCD, sizeof(orig));
        CGammaHandler::CalculateGammaTable(&ours, level);
        pfnOrig(&orig, level);
        CHECK_SAME(ours, orig);
    }
    GammaTable level9;
    pfnOrig(&level9, 9);
    CHECK_SAME(g_GammaHandler.m_table, level9);
}

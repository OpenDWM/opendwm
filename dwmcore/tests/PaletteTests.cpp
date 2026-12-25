// Palettes, the halftoner, median cut and the scan pipelines, differential.

#include "Diff.h"
#include "CHalftone.h"
#include "CPalette.h"
#include "CColorReduceMC.h"
#include "CScanPipeline.h"

namespace
{
    struct Palette256
    {
        UINT Flags, Count, Entries[256];
    };

    void RandomPalette(TestRandom &rnd, Palette256 &palette, UINT count)
    {
        palette.Flags = 0;
        palette.Count = count;
        for (UINT i = 0; i < 256; ++i)
            palette.Entries[i] = i < count ? (UINT)rnd.Next() | (rnd.NextUInt(4) ? 0xFF000000 : 0) : 0;
    }

    // Random BGRA pixels, often opaque, with runs of the same colour.
    void RandomPixels(TestRandom &rnd, BYTE *p, UINT cb)
    {
        UINT color = (UINT)rnd.Next();
        for (UINT i = 0; i + 4 <= cb; i += 4)
        {
            if (rnd.NextUInt(4) == 0)
                color = (UINT)rnd.Next();
            UINT c = color;
            if (rnd.NextUInt(3))
                c |= 0xFF000000;
            memcpy(p + i, &c, 4);
        }
    }

    typedef void (*PFNHTCTOR)(void *);
    typedef HRESULT (*PFNHTINIT)(void *, int, int, BYTE, const void *);
    typedef HRESULT (*PFNHTERR)(void *, int);
    typedef void (*PFNHTDTOR)(void *);
}

TEST(Diff_CHalftone)
{
    PFNHTCTOR pfnCtor = Orig<PFNHTCTOR>(0x7FF4E166974);
    PFNHTINIT pfnInit = Orig<PFNHTINIT>(0x7FF4E1670C8);
    PFNHTERR pfnInitErr = Orig<PFNHTERR>(0x7FF4E167F70);
    PFNHTDTOR pfnDtor = Orig<PFNHTDTOR>(0x7FF4E1669D8);
    if (!pfnCtor)
        return;

    struct
    {
        ScanOpFunc pfnOurs;
        ULONGLONG ea;
    } const ops[] = {
        { Ordered16Dither, 0x7FF4E1678AC },
        { StandardDither, 0x7FF4E1679A8 },
        { StandardDither8x8, 0x7FF4E167A8C },
        { NearestColor, 0x7FF4E167B5C },
        { ErrorDiffusion, 0x7FF4E167C00 },
    };

    TestRandom rnd;
    int cFailures = 8;
    for (int paletteType = 0; paletteType <= 12; ++paletteType)
    {
        for (int dither = 0; dither <= 8; ++dither)
        {
            Palette256 palette;
            RandomPalette(rnd, palette, 2 + rnd.NextUInt(255));
            BYTE threshold = (BYTE)rnd.Next();

            // The constructor leaves the permutation table and the padding alone: start both from zeros.
            alignas(16) BYTE oursStorage[sizeof(CHalftone)] = {};
            CHalftone &ours = *new (oursStorage) CHalftone();
            alignas(16) BYTE orig[sizeof(CHalftone)] = {};
            pfnCtor(orig);
            HRESULT hrOurs = ours.Initialize((MilBitmapPaletteType::Enum)paletteType,
                                             (MilBitmapDitherType::Enum)dither, threshold,
                                             reinterpret_cast<ColorPalette *>(&palette));
            HRESULT hrOrig = pfnInit(orig, paletteType, dither, threshold, &palette);
            CHECK_EQ(hrOurs, hrOrig);
            const CHalftone &o = *reinterpret_cast<const CHalftone *>(orig);
            if (SUCCEEDED(hrOurs))
            {
                // Everything up to the pointers, then the tables they own.
                if (!SameBits(&ours, orig, 8) ||
                    !SameBits(&ours.m_pPalette, &o.m_pPalette, offsetof(CHalftone, m_pDitherTable) - 0x10))
                {
                    printf("  FAILED CHalftone::Initialize(%d, %d): fields differ\n", paletteType, dither);
                    PrintDiff(&ours, orig, offsetof(CHalftone, m_pDitherTable));
                    ++g_cFailures;
                    if (--cFailures <= 0)
                        return;
                }
                CHECK_EQ(ours.m_pFixedPalette != nullptr, o.m_pFixedPalette != nullptr);
                if (ours.m_pFixedPalette && o.m_pFixedPalette)
                    CHECK(SameBits(ours.m_pFixedPalette, o.m_pFixedPalette, 8 + 4 * 256));
                CHECK_EQ(ours.m_pDitherTable != nullptr, o.m_pDitherTable != nullptr);
                if (ours.m_pDitherTable && o.m_pDitherTable)
                {
                    UINT cCells = ours.m_matrixWidth * ours.m_matrixHeight;
                    SIZE_T cb = cCells > 64 ? 0x600 : 0x300 * (SIZE_T)cCells;
                    if (!SameBits(ours.m_pDitherTable, o.m_pDitherTable, cb))
                    {
                        printf("  FAILED CHalftone::Initialize(%d, %d): dither tables differ\n", paletteType, dither);
                        for (SIZE_T i = 0; i < cb; ++i)
                        {
                            if (ours.m_pDitherTable[i] != o.m_pDitherTable[i])
                            {
                                printf("    first at %zu: %u vs %u\n", i, ours.m_pDitherTable[i], o.m_pDitherTable[i]);
                                break;
                            }
                        }
                        ++g_cFailures;
                        if (--cFailures <= 0)
                            return;
                    }
                }

                // Every operator on a few rows (the error-diffusion state carries from row to row).
                UINT width = 1 + rnd.NextUInt(40);
                CHECK_EQ(ours.InitErrorDiffusionBuffers(width), pfnInitErr(orig, width));
                for (const auto &op : ops)
                {
                    if ((op.pfnOurs == StandardDither || op.pfnOurs == StandardDither8x8 ||
                         op.pfnOurs == Ordered16Dither) && !ours.m_pDitherTable)
                        continue;
                    if (op.pfnOurs == StandardDither && ours.m_matrixWidth == 16)
                        continue;
                    if (op.pfnOurs == StandardDither8x8 && ours.m_matrixWidth != 8)
                        continue;
                    if (op.pfnOurs == Ordered16Dither && ours.m_matrixWidth != 16)
                        continue;
                    ScanOpFunc pfnOrig = Orig<ScanOpFunc>(op.ea);
                    for (int row = 0; row < 4; ++row)
                    {
                        BYTE src[4 * 40], dstOurs[40], dstOrig[40];
                        RandomPixels(rnd, src, sizeof(src));
                        memset(dstOurs, 0xCD, sizeof(dstOurs));
                        memset(dstOrig, 0xCD, sizeof(dstOrig));
                        PipelineParams pp = { rnd.NextUInt(64), (UINT)row + rnd.NextUInt(2) * 2, width, 0 };
                        ScanOpParams sopOurs = { dstOurs, src, nullptr, reinterpret_cast<OpSpecificData *>(&ours) };
                        ScanOpParams sopOrig = { dstOrig, src, nullptr, reinterpret_cast<OpSpecificData *>(orig) };
                        op.pfnOurs(&pp, &sopOurs);
                        pfnOrig(&pp, &sopOrig);
                        if (!SameBits(dstOurs, dstOrig, sizeof(dstOurs)))
                        {
                            printf("  FAILED operator 0x%llX (palette %d, dither %d, width %u, row %d)\n", op.ea,
                                   paletteType, dither, width, row);
                            ++g_cFailures;
                            if (--cFailures <= 0)
                                return;
                        }
                    }
                }
            }
            pfnDtor(orig);
            ours.~CHalftone();
        }
    }
}

TEST(Diff_CHalftone_Statics)
{
    typedef BYTE (*PFNFIND)(const void *, UINT);
    typedef void (*PFNFIXED)(void *, int);
    typedef void (*PFNINSERT)(void *, const UINT *, UINT, UINT);
    PFNFIND pfnFind = Orig<PFNFIND>(0x7FF4E166AA4);
    PFNFIXED pfnFixed = Orig<PFNFIXED>(0x7FF4E166E2C);
    PFNINSERT pfnInsert = Orig<PFNINSERT>(0x7FF4E166918);
    if (!pfnFind)
        return;

    TestRandom rnd;
    for (int type = 0; type <= 12; ++type)
    {
        Palette256 ours, orig;
        memset(&ours, 0x5A, sizeof(ours));
        memset(&orig, 0x5A, sizeof(orig));
        CHalftone::GetFixedPalette(reinterpret_cast<ColorPalette *>(&ours), (MilBitmapPaletteType::Enum)type);
        pfnFixed(&orig, type);
        CHECK_SAME(ours, orig);
    }
    for (int iter = 0; iter < 2000; ++iter)
    {
        Palette256 palette;
        RandomPalette(rnd, palette, rnd.NextUInt(257));
        UINT color = (UINT)rnd.Next();
        if (palette.Count && rnd.NextUInt(4) == 0)
            color = palette.Entries[rnd.NextUInt(palette.Count)];
        CHECK_EQ(CHalftone::FindNearestColor(reinterpret_cast<ColorPalette *>(&palette), color),
                 pfnFind(&palette, color));
        Palette256 copy = palette;
        PaletteInsertUniqueColors(reinterpret_cast<ColorPalette *>(&palette));
        pfnInsert(&copy, nullptr, 16, 256);
        CHECK_SAME(palette, copy);
    }
}

TEST(Diff_CPalette_Predefined)
{
    typedef void (*PFNCTOR)(void *);
    typedef HRESULT (*PFNPREDEF)(void *, int, BOOL);
    typedef void (*PFNDTOR)(void *);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E163060);
    PFNPREDEF pfnPredef = Orig<PFNPREDEF>(0x7FF4E163524);
    PFNDTOR pfnDtor = Orig<PFNDTOR>(0x7FF4E163108);
    if (!pfnCtor)
        return;

    for (int type = -1; type <= 13; ++type)
    {
        for (BOOL fTransparent = 0; fTransparent <= 1; ++fTransparent)
        {
            CPalette ours;
            alignas(16) BYTE orig[sizeof(CPalette)] = {};
            pfnCtor(orig);
            HRESULT hrOurs = static_cast<IMILPalette *>(&ours)->InitializePredefined((MilBitmapPaletteType::Enum)type,
                                                                                   fTransparent);
            HRESULT hrOrig = pfnPredef(orig + 0x48, type, fTransparent);
            CHECK_EQ(hrOurs, hrOrig);
            const CPalette &o = *reinterpret_cast<const CPalette *>(orig);
            CHECK_EQ(ours.m_cColors, o.m_cColors);
            CHECK_EQ(ours.m_type, o.m_type);
            for (UINT i = 0; SUCCEEDED(hrOurs) && i < 256; ++i)
            {
                if (ours.m_rgColors[i] != o.m_rgColors[i])
                {
                    printf("  FAILED InitializePredefined(%d, %d): entry %u 0x%08X vs 0x%08X\n", type, fTransparent, i,
                           ours.m_rgColors[i], o.m_rgColors[i]);
                    ++g_cFailures;
                    break;
                }
            }
            pfnDtor(orig);
        }
    }
}

TEST(Diff_CColorReduceMC)
{
    typedef IColorReduce *(*PFNCREATE)(UINT, UINT, UINT, UINT);
    PFNCREATE pfnCreate = Orig<PFNCREATE>(0x7FF4E169228);
    if (!pfnCreate)
        return;

    TestRandom rnd;
    for (int iter = 0; iter < 200; ++iter)
    {
        UINT maxColors = 1 + rnd.NextUInt(256);
        IColorReduce *pOurs = ColorReduce_CreateMedianCut(maxColors);
        IColorReduce *pOrig = pfnCreate(maxColors, 5, 5, 5);
        if (!pOurs || !pOrig)
        {
            CHECK(pOurs && pOrig);
            return;
        }
        UINT cDistinct = 1 + rnd.NextUInt(iter % 3 ? 600 : 40);
        BYTE colors[600][3];
        for (UINT i = 0; i < cDistinct; ++i)
        {
            for (int c = 0; c < 3; ++c)
                colors[i][c] = (BYTE)rnd.Next();
        }
        for (int row = 0; row < 8; ++row)
        {
            BYTE pixels[3 * 300];
            WORD counts[300];
            UINT n = 1 + rnd.NextUInt(300);
            for (UINT i = 0; i < n; ++i)
            {
                memcpy(&pixels[3 * i], colors[rnd.NextUInt(cDistinct)], 3);
                counts[i] = (WORD)rnd.NextUInt(100);
            }
            if (row & 1)
            {
                pOurs->AddPixelCounts(pixels, counts, n);
                pOrig->AddPixelCounts(pixels, counts, n);
            }
            else
            {
                pOurs->AddPixels(pixels, n);
                pOrig->AddPixels(pixels, n);
            }
        }
        LOGPALETTE *pPalOurs = pOurs->GenerateLOGPALETTE();
        LOGPALETTE *pPalOrig = pOrig->GenerateLOGPALETTE();
        CHECK_EQ(pPalOurs != nullptr, pPalOrig != nullptr);
        if (pPalOurs && pPalOrig)
        {
            CHECK_EQ(pPalOurs->palNumEntries, pPalOrig->palNumEntries);
            if (!SameBits(pPalOurs, pPalOrig, 4 + 4 * (SIZE_T)pPalOurs->palNumEntries))
            {
                printf("  FAILED GenerateLOGPALETTE (max %u, distinct %u)\n", maxColors, cDistinct);
                ++g_cFailures;
            }
        }
        GpFree(pPalOurs);
        GpFree(pPalOrig);
        pOurs->Release();
        pOrig->Release();
    }
}

TEST(Diff_CScanPipeline)
{
    typedef void (*PFNCTOR)(void *);
    typedef void (*PFNDTOR)(void *);
    typedef HRESULT (*PFNINITMIL)(void *, int, int, const void *, int, int, void *, UINT, BYTE);
    typedef HRESULT (*PFNINITDXGI)(void *, DXGI_FORMAT, DXGI_FORMAT, UINT, BYTE);
    typedef void (*PFNRUN)(void *, void *, const void *, UINT, int, int);
    PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E10E0F8);
    PFNDTOR pfnDtor = Orig<PFNDTOR>(0x7FF4E10D5F8);
    PFNINITMIL pfnInitMil = Orig<PFNINITMIL>(0x7FF4E1693B8);
    PFNINITDXGI pfnInitDxgi = Orig<PFNINITDXGI>(0x7FF4E10E18C);
    PFNRUN pfnRun = Orig<PFNRUN>(0x7FF4E10D2E4);
    if (!pfnCtor)
        return;

    static const int formats[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22,
                                   23, 24, 25, 26, 27, 28 };
    TestRandom rnd;
    int cFailures = 10, cPipelines = 0;
    alignas(16) BYTE src[16 * 64 + 64], dstOurs[16 * 64 + 64], dstOrig[16 * 64 + 64];
    for (int dst : formats)
    {
        for (int srcFormat : formats)
        {
            for (int dither = 0; dither <= 8; dither += (dst >= 1 && dst <= 7) ? 1 : 9)
            {
                Palette256 srcPalette, dstPalette;
                RandomPalette(rnd, srcPalette, 1 + rnd.NextUInt(256));
                RandomPalette(rnd, dstPalette, 2 + rnd.NextUInt(1 << (dst == 4 ? 8 : 1)));
                int paletteType = dither ? 3 + rnd.NextUInt(7) : rnd.NextUInt(13);
                UINT width = 1 + rnd.NextUInt(64);
                BYTE threshold = (BYTE)rnd.Next();

                CScanPipeline ours;
                CScanPipeline *pOurs = &ours;
                alignas(16) BYTE orig[sizeof(CScanPipeline)];
                pfnCtor(orig);
                HRESULT hrOurs = pOurs->InitializeForFormatConversion(
                    (MilPixelFormat::Enum)dst, (MilPixelFormat::Enum)srcFormat,
                    reinterpret_cast<const ColorPalette *>(&srcPalette), (MilBitmapPaletteType::Enum)paletteType,
                    (MilBitmapDitherType::Enum)dither, reinterpret_cast<ColorPalette *>(&dstPalette), width, threshold);
                HRESULT hrOrig = pfnInitMil(orig, dst, srcFormat, &srcPalette, paletteType, dither, &dstPalette, width,
                                            threshold);
                if (hrOurs != hrOrig)
                {
                    printf("  FAILED InitializeForFormatConversion(%d <- %d, dither %d): 0x%08X vs 0x%08X\n", dst,
                           srcFormat, dither, hrOurs, hrOrig);
                    ++g_cFailures;
                    if (--cFailures <= 0)
                        return;
                }
                else if (SUCCEEDED(hrOurs))
                {
                    ++cPipelines;
                    CHECK_EQ(pOurs->m_items.m_cCount, reinterpret_cast<CScanPipeline *>(orig)->m_items.m_cCount);
                    for (int row = 0; row < 3; ++row)
                    {
                        RandomPixels(rnd, src, sizeof(src));
                        if (srcFormat >= 24 && srcFormat <= 27 || srcFormat == 17)
                        {
                            float *pf = reinterpret_cast<float *>(src);
                            for (UINT i = 0; i < sizeof(src) / 4; ++i)
                                pf[i] = (float)rnd.NextUInt(1100) / 1000.0f;
                        }
                        memset(dstOurs, 0xA5, sizeof(dstOurs));
                        memset(dstOrig, 0xA5, sizeof(dstOrig));
                        int x = rnd.NextUInt(16), y = rnd.NextUInt(16);
                        // Some pipelines read past what the previous operator wrote (e.g. 64bpp data as 128bpp):
                        // give both the same intermediate contents.
                        memset(pOurs->m_rgpBuffers[0], 0, 48 * (SIZE_T)width);
                        memset(reinterpret_cast<CScanPipeline *>(orig)->m_rgpBuffers[0], 0, 48 * (SIZE_T)width);
                        pOurs->Run(dstOurs, src, width, x, y);
                        pfnRun(orig, dstOrig, src, width, x, y);
                        if (!SameBits(dstOurs, dstOrig, sizeof(dstOurs)))
                        {
                            printf("  FAILED Run(%d <- %d, dither %d, palette %d, width %u)\n", dst, srcFormat, dither,
                                   paletteType, width);
                            ++g_cFailures;
                            if (--cFailures <= 0)
                                return;
                            break;
                        }
                    }
                }
                pfnDtor(orig);
            }
        }
    }
    printf("    %d pipelines\n", cPipelines);

    // The DXGI form.
    static const DXGI_FORMAT dxgi[] = { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                        DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM,
                                        DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM,
                                        DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_R8_UNORM };
    for (DXGI_FORMAT dst : dxgi)
    {
        for (DXGI_FORMAT srcFormat : dxgi)
        {
            UINT width = 1 + rnd.NextUInt(64);
            CScanPipeline ours;
            alignas(16) BYTE orig[sizeof(CScanPipeline)];
            pfnCtor(orig);
            HRESULT hrOurs = ours.InitializeForFormatConversion(dst, srcFormat, width);
            HRESULT hrOrig = pfnInitDxgi(orig, dst, srcFormat, width, 0);
            CHECK_EQ(hrOurs, hrOrig);
            if (SUCCEEDED(hrOurs) && hrOurs == hrOrig)
            {
                RandomPixels(rnd, src, sizeof(src));
                memset(dstOurs, 0xA5, sizeof(dstOurs));
                memset(dstOrig, 0xA5, sizeof(dstOrig));
                ours.Run(dstOurs, src, width, 0, 0);
                pfnRun(orig, dstOrig, src, width, 0, 0);
                if (!SameBits(dstOurs, dstOrig, sizeof(dstOurs)))
                {
                    printf("  FAILED Run(DXGI %d <- %d)\n", dst, srcFormat);
                    ++g_cFailures;
                }
            }
            pfnDtor(orig);
        }
    }
}

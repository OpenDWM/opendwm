// Glyph run storage and the glyph coverage bitmaps, differential.

#include "Diff.h"
#include "CGlyphRunStorage.h"
#include "CGlyphRunMaker.h"
#include "CGlyphPainterMemory.h"
#include "CBaseGlyphRunPainter.h"
#include "CGlyphRunResource.h"

namespace
{
    typedef HRESULT (*PFNINITSTORAGE)(void *, const void *, UINT);
    typedef void (*PFNMAKER)(void *);
    typedef void (*PFNMAKERINIT)(void *, void *);
    typedef HRESULT (*PFNMAKERHR)(void *);
    typedef bool (*PFNMAKERBOOL)(void *);
    typedef void (*PFNFILTERBOX)(void *, BYTE *, int);

    // The objects a glyph run maker reads, laid out as the binary has them.
    struct GlyphSetup
    {
        alignas(16) BYTE painter[0x130];
        alignas(16) BYTE runStorage[(sizeof(CGlyphRunResource) + 15) & ~15];  // memset, never constructed
        alignas(16) BYTE context[0x1B8];
        int displaySettings[12];
        CGlyphPainterMemory memory;

        CBaseGlyphRunPainter *Painter() { return reinterpret_cast<CBaseGlyphRunPainter *>(painter); }
        CGlyphRunResource &Run() { return *reinterpret_cast<CGlyphRunResource *>(runStorage); }
    };

    void InitSetup(GlyphSetup &s, float *pPositions, WORD *pIndices, WORD cGlyphs, int contrast, int bold,
                   bool fContext, float scaleX, float scaleY)
    {
        memset(s.painter, 0, sizeof(s.painter));
        memset(s.runStorage, 0, sizeof(s.runStorage));
        memset(s.context, 0, sizeof(s.context));
        memset(s.displaySettings, 0, sizeof(s.displaySettings));
        memset(&s.memory, 0, sizeof(s.memory));
        s.Run().m_storage.m_glyphCount = cGlyphs;
        s.Run().m_storage.m_boldStrength = bold;
        s.Run().m_storage.m_pGlyphPositions = pPositions;
        s.Run().m_storage.m_pGlyphIndices = pIndices;
        s.displaySettings[3] = contrast;
        const void *pDisplaySettings = s.displaySettings;
        memcpy(s.context + 0x1B0, &pDisplaySettings, sizeof(pDisplaySettings));
        CBaseGlyphRunPainter *p = s.Painter();
        p->m_pRun = &s.Run();
        p->m_pContextState = fContext ? reinterpret_cast<CContextState *>(s.context) : nullptr;
        p->m_glyphScaleX = scaleX;
        p->m_glyphScaleY = scaleY;
        p->m_faceIndex = 7;
        p->m_pMemory = &s.memory;
    }

    // A random 1bpp glyph bitmap record (with slack after the bits for the whole-DWORD reads).
    MILGLYPHBITMAP *RandomGlyphBitmap(TestRandom &rnd)
    {
        UINT width = 1 + rnd.NextUInt(rnd.NextUInt(4) == 0 ? 200 : 60);
        UINT height = rnd.NextUInt(6) == 0 ? 0 : 1 + rnd.NextUInt(24);
        UINT stride = ((width + 31) / 32) * 4 + 4 * rnd.NextUInt(2);
        size_t cb = offsetof(MILGLYPHBITMAP, bits) + (size_t)stride * (height + 1) + 16;
        MILGLYPHBITMAP *p = (MILGLYPHBITMAP *)malloc(cb);
        memset(p, 0, cb);
        p->originX = (int)rnd.NextUInt(13) - 6;
        p->originY = (int)rnd.NextUInt(30) - 5;
        p->blackBoxX = (int)rnd.NextUInt(9) - 4;
        p->width = width;
        p->height = height;
        p->stride = stride;
        int density = (int)rnd.NextUInt(4);
        for (UINT y = 0; y < height; ++y)
        {
            for (UINT x = 0; x < width; ++x)
            {
                bool fSet = density == 0 ? rnd.NextUInt(2) != 0 : rnd.NextUInt(4) < (UINT)density;
                if (fSet)
                    p->bits[y * stride + x / 8] |= (BYTE)(1 << (x % 8));
            }
        }
        return p;
    }
}

TEST(Diff_CGlyphRunStorage)
{
    PFNINITSTORAGE pfnOrig = Orig<PFNINITSTORAGE>(0x7FF4E0F33C0);
    if (!pfnOrig)
        return;

    TestRandom rnd;
    for (int i = 0; i < 3000; ++i)
    {
        BYTE cmd[0x14 + 64 * 6 + 16] = {};
        UINT cGlyphs = rnd.NextUInt(8) == 0 ? (rnd.NextUInt(2) ? 0 : 0x10000 + rnd.NextUInt(4)) : 1 + rnd.NextUInt(64);
        memcpy(cmd + 0x0C, &cGlyphs, 4);
        int bold = (int)rnd.NextUInt(7) - 3;
        memcpy(cmd + 0x10, &bold, 4);
        float x = 0.0f;
        UINT cPositions = cGlyphs >= 1 && cGlyphs <= 64 ? cGlyphs - 1 : 0;
        for (UINT g = 0; g < cPositions; ++g)
        {
            switch (rnd.NextUInt(12))
            {
            case 0:
                x = rnd.NextFloat();
                break;
            case 1:
                x = -x;
                break;
            default:
                x += (float)rnd.NextUInt(400) / 16.0f;
                break;
            }
            memcpy(cmd + 0x14 + 4 * g, &x, 4);
        }
        for (UINT g = 0; g < 64; ++g)
        {
            WORD index = (WORD)rnd.Next();
            memcpy(cmd + 0x14 + 4 * cPositions + 2 * g, &index, 2);
        }
        UINT cbFull = 0x14 + 4 * cPositions + 2 * (cGlyphs <= 64 ? cGlyphs : 0);
        UINT cbCmd = rnd.NextUInt(6) == 0 ? rnd.NextUInt(cbFull + 1) : cbFull + rnd.NextUInt(8);

        alignas(8) BYTE oursStorage[sizeof(CGlyphRunStorage)] = {};
        alignas(8) BYTE origStorage[sizeof(CGlyphRunStorage)] = {};
        CGlyphRunStorage &ours = *reinterpret_cast<CGlyphRunStorage *>(oursStorage);
        CGlyphRunStorage &orig = *reinterpret_cast<CGlyphRunStorage *>(origStorage);
        HRESULT hrOurs = ours.InitStorage(reinterpret_cast<const MILCMD_GLYPHRUN_CREATE *>(cmd), cbCmd);
        HRESULT hrOrig = pfnOrig(&orig, cmd, cbCmd);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK_EQ(ours.m_glyphCount, orig.m_glyphCount);
        CHECK_EQ(ours.m_boldStrength, orig.m_boldStrength);
        CHECK((ours.m_pGlyphPositions == nullptr) == (orig.m_pGlyphPositions == nullptr));
        if (ours.m_pGlyphPositions && orig.m_pGlyphPositions)
        {
            UINT n = ours.m_glyphCount ? ours.m_glyphCount : (UINT)cGlyphs;
            CHECK(SameBits(ours.m_pGlyphPositions, orig.m_pGlyphPositions, 6 * n - 4));
            CHECK((BYTE *)ours.m_pGlyphIndices - (BYTE *)ours.m_pGlyphPositions ==
                  (BYTE *)orig.m_pGlyphIndices - (BYTE *)orig.m_pGlyphPositions);
        }
        // Both blocks are on the process heap.
        ours.~CGlyphRunStorage();
        if (orig.m_pGlyphPositions)
            HeapFree(GetProcessHeap(), 0, orig.m_pGlyphPositions);
    }
}

TEST(Diff_CGlyphRunMaker)
{
    PFNMAKER pfnCtor = Orig<PFNMAKER>(0x7FF4E0D3B24);
    PFNMAKERINIT pfnInit = Orig<PFNMAKERINIT>(0x7FF4E0D3B50);
    PFNMAKERHR pfnRequest = Orig<PFNMAKERHR>(0x7FF4E0F1F0C);
    PFNMAKER pfnPositions = Orig<PFNMAKER>(0x7FF4E0F1FB0);
    PFNMAKERBOOL pfnBox = Orig<PFNMAKERBOOL>(0x7FF4E0F212C);
    PFNMAKERHR pfnCompose = Orig<PFNMAKERHR>(0x7FF4E0F2378);
    PFNMAKER pfnThicken = Orig<PFNMAKER>(0x7FF4E0F2DA8);
    PFNMAKER pfnAlphaBox = Orig<PFNMAKER>(0x7FF4E0F2214);
    PFNFILTERBOX pfnFilter = Orig<PFNFILTERBOX>(0x7FF4E0F2ABC);
    if (!pfnCtor)
        return;

    static GlyphSetup ours, orig;
    TestRandom rnd;
    int cFailures = 8;
    int cComposed = 0, cThickened = 0, cFiveRows = 0;
    for (int i = 0; i < 4000; ++i)
    {
        WORD cGlyphs = (WORD)(1 + rnd.NextUInt(rnd.NextUInt(4) == 0 ? 40 : 8));
        float positions[40];
        WORD indices[40];
        float x = 0.0f;
        for (UINT g = 0; g + 1 < cGlyphs; ++g)
        {
            x += (float)rnd.NextUInt(200) / 8.0f - (rnd.NextUInt(8) == 0 ? 10.0f : 0.0f);
            positions[g] = x;
            indices[g] = (WORD)g;
        }
        MILGLYPHBITMAP *bitmaps[40];
        for (UINT g = 0; g < cGlyphs; ++g)
            bitmaps[g] = RandomGlyphBitmap(rnd);
        int contrast = (int)rnd.NextUInt(8);
        int bold = (int)rnd.NextUInt(9) - 4;
        bool fContext = rnd.NextUInt(6) != 0;
        float scaleX = (float)(1 + rnd.NextUInt(8)) / 4.0f;
        float scaleY = (float)(1 + rnd.NextUInt(8)) / 4.0f;
        int overscaleY = rnd.NextUInt(4) == 0 ? 5 : 1;
        InitSetup(ours, positions, indices, cGlyphs, contrast, bold, fContext, scaleX, scaleY);
        InitSetup(orig, positions, indices, cGlyphs, contrast, bold, fContext, scaleX, scaleY);

        CGlyphRunMaker *pOurs = new (ours.painter) CGlyphRunMaker();
        CGlyphRunMaker *pOrig = reinterpret_cast<CGlyphRunMaker *>(orig.painter);
        pfnCtor(pOrig);
        pOurs->Init(ours.Painter());
        pfnInit(pOrig, orig.Painter());
        CHECK_EQ(pOurs->m_thickening, pOrig->m_thickening);
        CHECK(pOurs->m_pMemory == &ours.memory && pOrig->m_pMemory == &orig.memory);

        HRESULT hrOurs = pOurs->ComposeBitmapRequest();
        HRESULT hrOrig = pfnRequest(pOrig);
        CHECK_EQ(hrOurs, hrOrig);
        CHECK_EQ(pOurs->faceIndex, pOrig->faceIndex);
        CHECK_EQ(pOurs->glyphCount, pOrig->glyphCount);
        CHECK(pOurs->pGlyphIndices == indices && pOrig->pGlyphIndices == indices);
        if (FAILED(hrOurs))
            continue;

        // What CMilSlaveGlyphCache::GetBitmaps (layer 5) would do.
        CGlyphRunMaker *makers[2] = { pOurs, pOrig };
        for (CGlyphRunMaker *p : makers)
        {
            for (UINT g = 0; g < cGlyphs; ++g)
                p->ppBitmaps[g] = bitmaps[g];
            p->m_overscaleX = 6;
            p->m_overscaleY = overscaleY;
        }

        pOurs->CalculateGlyphPositions();
        pfnPositions(pOrig);
        if (!SameBits(pOurs->m_pPositions, pOrig->m_pPositions, sizeof(GlyphPosition) * cGlyphs))
        {
            printf("  FAILED Diff_CGlyphRunMaker case %d: CalculateGlyphPositions\n", i);
            ++g_cFailures;
            if (--cFailures <= 0)
                return;
        }

        bool fOurs = pOurs->CalculateBitmapBox();
        bool fOrig = pfnBox(pOrig);
        CHECK_EQ(fOurs, fOrig);
        CHECK_SAME_LIMITED(pOurs->m_rcBitmap, pOrig->m_rcBitmap, cFailures);
        if (fOurs && fOrig)
        {
            hrOurs = pOurs->ComposeGlyphs();
            hrOrig = pfnCompose(pOrig);
            CHECK_EQ(hrOurs, hrOrig);
            CHECK_EQ(pOurs->m_coverageStride, pOrig->m_coverageStride);
            if (SUCCEEDED(hrOurs) && SUCCEEDED(hrOrig))
            {
                ++cComposed;
                UINT cb = pOurs->m_coverageStride * (UINT)(pOurs->m_rcBitmap.bottom - pOurs->m_rcBitmap.top) + 4;
                if (!SameBits(pOurs->m_pCoverage, pOrig->m_pCoverage, cb))
                {
                    printf("  FAILED Diff_CGlyphRunMaker case %d: ComposeGlyphs\n", i);
                    ++g_cFailures;
                    if (--cFailures <= 0)
                        return;
                }
                if (pOurs->m_thickening)
                {
                    ++cThickened;
                    pOurs->ThickenBitmap();
                    pfnThicken(pOrig);
                    if (!SameBits(pOurs->m_pCoverage, pOrig->m_pCoverage, cb))
                    {
                        printf("  FAILED Diff_CGlyphRunMaker case %d: ThickenBitmap (%u)\n", i, pOurs->m_thickening);
                        ++g_cFailures;
                        if (--cFailures <= 0)
                            return;
                    }
                }
                pOurs->CalculateAlphaBox();
                pfnAlphaBox(pOrig);
                CHECK_SAME_LIMITED(pOurs->m_rcAlpha, pOrig->m_rcAlpha, cFailures);

                int subpixels = (pOurs->m_rcBitmap.right - pOurs->m_rcBitmap.left) / 2;
                int alphaStride = subpixels + 2 + (int)rnd.NextUInt(8);
                int rows = overscaleY == 1 ? pOurs->m_rcBitmap.bottom - pOurs->m_rcBitmap.top
                                           : pOurs->m_rcAlpha.bottom - pOurs->m_rcAlpha.top;
                size_t cbAlpha = (size_t)alphaStride * rows + 16;
                BYTE *pAlphaOurs = (BYTE *)malloc(cbAlpha);
                BYTE *pAlphaOrig = (BYTE *)malloc(cbAlpha);
                memset(pAlphaOurs, 0xA5, cbAlpha);
                memset(pAlphaOrig, 0xA5, cbAlpha);
                pOurs->FilterBox(pAlphaOurs, alphaStride);
                pfnFilter(pOrig, pAlphaOrig, alphaStride);
                if (overscaleY == 5)
                    ++cFiveRows;
                if (!SameBits(pAlphaOurs, pAlphaOrig, cbAlpha))
                {
                    printf("  FAILED Diff_CGlyphRunMaker case %d: FilterBox (overscale %d)\n", i, overscaleY);
                    ++g_cFailures;
                    if (--cFailures <= 0)
                        return;
                }
                free(pAlphaOurs);
                free(pAlphaOrig);
            }
        }
        CHECK_SAME_LIMITED(pOurs->m_coverageStride, pOrig->m_coverageStride, cFailures);
        CHECK_EQ(pOurs->m_overscaleY, pOrig->m_overscaleY);
        for (UINT g = 0; g < cGlyphs; ++g)
            free(bitmaps[g]);
    }
    CHECK(cComposed > 2000);
    CHECK(cThickened > 1000);
    CHECK(cFiveRows > 300);
}

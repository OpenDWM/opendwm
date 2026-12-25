// The bitmap classes, locks and the format converter, differential and host tests.

#include "Diff.h"
#include "CBitmapColorKey.h"
#include "CBitmapLock.h"
#include "CDemandBitmap.h"
#include "CFormatConverter.h"
#include "CMILBitmapSourceFromWic.h"
#include "CPalette.h"
#include "CSourceBitmap.h"

namespace
{
    typedef HRESULT (*PFNCREATEFROMMEMORY)(UINT, UINT, DXGI_FORMAT, bool, ColorSpace, UINT, UINT, BYTE *, IMILBitmap **);
    typedef HRESULT (*PFNCREATEFROMSOURCE)(IMILBitmapSource *, int, CBitmap **);

    // A plain IMILBitmapSource over memory in any MIL format (not an IMILBitmap, so consumers copy rows from it).
    class CTestSource : public IMILBitmapSource
    {
    public:
        CTestSource(UINT width, UINT height, MilPixelFormat::Enum format, const BYTE *pb, UINT stride,
                    const UINT *pPalette = nullptr, UINT cPalette = 0)
            : m_width(width), m_height(height), m_format(format), m_pb(pb), m_stride(stride), m_pPalette(pPalette),
              m_cPalette(cPalette)
        {
        }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override
        {
            if (riid == IID_IUnknown || riid == IID_IMILBitmapSource)
            {
                *ppv = this;
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
        ULONG STDMETHODCALLTYPE Release() override { return 1; }
        HRESULT STDMETHODCALLTYPE GetSize(UINT *pw, UINT *ph) override
        {
            *pw = m_width;
            *ph = m_height;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override
        {
            *pFormat = m_format;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetResolution(double *px, double *py) override
        {
            *px = 96.0;
            *py = 120.0;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) override
        {
            if (!m_pPalette)
                return WINCODEC_ERR_PALETTEUNAVAILABLE;
            return pPalette->InitializeCustom(const_cast<UINT *>(m_pPalette), m_cPalette);
        }
        HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBuffer, BYTE *pb) override
        {
            WICRect rc = prc ? *prc : WICRect{ 0, 0, (INT)m_width, (INT)m_height };
            UINT bpp = GetPixelFormatSize(m_format);
            if (rc.X < 0 || rc.Y < 0 || (UINT)(rc.X + rc.Width) > m_width || (UINT)(rc.Y + rc.Height) > m_height)
                return E_INVALIDARG;
            if ((rc.X * bpp) & 7)
                return E_INVALIDARG;
            UINT cbRow = (rc.Width * bpp + 7) / 8;
            if (rc.Height && cbStride * (rc.Height - 1) + cbRow > cbBuffer)
                return WINCODEC_ERR_INSUFFICIENTBUFFER;
            for (int y = 0; y < rc.Height; ++y)
                memcpy(pb + y * cbStride, m_pb + (rc.Y + y) * m_stride + rc.X * bpp / 8, cbRow);
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **) override { return E_NOINTERFACE; }

        UINT m_width, m_height;
        MilPixelFormat::Enum m_format;
        const BYTE *m_pb;
        UINT m_stride;
        const UINT *m_pPalette;
        UINT m_cPalette;
    };

    void FillRandom(TestRandom &rnd, BYTE *p, size_t cb)
    {
        for (size_t i = 0; i < cb; ++i)
            p[i] = (BYTE)rnd.Next();
    }

    // Floats in 0..1.1 for the float formats.
    void FillFloats01(TestRandom &rnd, BYTE *p, size_t cb)
    {
        float *pf = reinterpret_cast<float *>(p);
        for (size_t i = 0; i < cb / 4; ++i)
            pf[i] = (float)rnd.NextUInt(1100) / 1000.0f;
    }

    // The original's CFormatConverter, allocated and constructed by its own code.
    IMILFormatConverter *CreateOrigConverter()
    {
        typedef void (*PFNCTOR)(void *);
        PFNCTOR pfnCtor = Orig<PFNCTOR>(0x7FF4E10E044);
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CFormatConverter));
        pfnCtor(pv);
        IMILFormatConverter *p = reinterpret_cast<IMILFormatConverter *>(static_cast<BYTE *>(pv) + 0x48);
        p->AddRef();
        return p;
    }
}

TEST(Diff_CFormatConverter)
{
    if (!OrigDwmcore::Load())
        return;

    static const int formats[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 20, 21, 22, 23, 25, 26,
                                   27 };
    TestRandom rnd;
    int cFailures = 10, cConverters = 0;
    UINT palette[256];
    for (UINT &c : palette)
        c = (UINT)rnd.Next() | 0xFF000000;

    for (int src : formats)
    {
        for (int dst : formats)
        {
            UINT width = 1 + rnd.NextUInt(24), height = 1 + rnd.NextUInt(6);
            UINT bpp = GetPixelFormatSize((MilPixelFormat::Enum)src);
            UINT stride = ((width * bpp + 7) / 8 + 3) & ~3u;
            BYTE pixels[16 * 24 * 6 + 64];
            if (src == 17 || src >= 25)
                FillFloats01(rnd, pixels, sizeof(pixels));
            else
                FillRandom(rnd, pixels, sizeof(pixels));
            CTestSource source(width, height, (MilPixelFormat::Enum)src, pixels, stride, palette, 1u << (bpp < 8 ? bpp : 8));

            // The original reads 64bpp rows as 128bpp floats for 32bppBGR101010 destinations, past the end of its
            // row buffer: nothing to compare.
            if (dst == 20 && src >= 21 && src <= 23)
                continue;
            int dither = (dst >= 1 && dst <= 7) ? rnd.NextUInt(9) : 0;
            int paletteType = (dst >= 1 && dst <= 4) ? 3 + rnd.NextUInt(7) : 0;
            double alpha = (double)rnd.NextUInt(101);

            CFormatConverter ours;
            ours.AddRef();
            IMILFormatConverter *pOrig = CreateOrigConverter();
            HRESULT hrOurs = static_cast<IMILFormatConverter *>(&ours)->Initialize(
                &source, (MilPixelFormat::Enum)dst, (MilBitmapDitherType::Enum)dither, nullptr, alpha,
                (MilBitmapPaletteType::Enum)paletteType);
            HRESULT hrOrig = pOrig->Initialize(&source, (MilPixelFormat::Enum)dst, (MilBitmapDitherType::Enum)dither,
                                               nullptr, alpha, (MilBitmapPaletteType::Enum)paletteType);
            if (hrOurs != hrOrig)
            {
                printf("  FAILED Initialize(%d -> %d, dither %d): 0x%08X vs 0x%08X\n", src, dst, dither, hrOurs, hrOrig);
                ++g_cFailures;
                if (--cFailures <= 0)
                    return;
            }
            else if (SUCCEEDED(hrOurs))
            {
                ++cConverters;
                UINT dstBpp = GetPixelFormatSize((MilPixelFormat::Enum)dst);
                UINT dstStride = ((width * dstBpp + 7) / 8 + 3) & ~3u;
                BYTE outOurs[16 * 24 * 6 + 64], outOrig[16 * 24 * 6 + 64];
                memset(outOurs, 0x3C, sizeof(outOurs));
                memset(outOrig, 0x3C, sizeof(outOrig));
                // Intermediate rows can be read past what was written (e.g. 64bpp read as 128bpp).
                memset(ours.m_pipeline.m_rgpBuffers[0], 0, 48 * (SIZE_T)width);
                CFormatConverter *pOrigObj = reinterpret_cast<CFormatConverter *>(reinterpret_cast<BYTE *>(pOrig) - 0x48);
                memset(pOrigObj->m_pipeline.m_rgpBuffers[0], 0, 48 * (SIZE_T)width);
                HRESULT hrCopyOurs = static_cast<IMILFormatConverter *>(&ours)->CopyPixels(nullptr, dstStride,
                                                                                          sizeof(outOurs), outOurs);
                HRESULT hrCopyOrig = pOrig->CopyPixels(nullptr, dstStride, sizeof(outOrig), outOrig);
                CHECK_EQ(hrCopyOurs, hrCopyOrig);
                if (!SameBits(outOurs, outOrig, sizeof(outOurs)))
                {
                    printf("  FAILED CopyPixels(%d -> %d, dither %d, palette %d, %ux%u)\n", src, dst, dither,
                           paletteType, width, height);
                    ++g_cFailures;
                    if (--cFailures <= 0)
                        return;
                }
                DXGI_FORMAT dxgiOurs, dxgiOrig;
                IDWMPixelFormat *pPfOrig = nullptr;
                pOrig->QueryInterface(IID_IDWMPixelFormat, (void **)&pPfOrig);
                if (pPfOrig)
                {
                    CHECK_EQ(static_cast<IDWMPixelFormat *>(&ours)->GetPixelFormat(&dxgiOurs),
                             pPfOrig->GetPixelFormat(&dxgiOrig));
                    CHECK_EQ(static_cast<IDWMPixelFormat *>(&ours)->GetColorSpace(), pPfOrig->GetColorSpace());
                    CHECK_EQ(static_cast<IDWMPixelFormat *>(&ours)->HasPremultipliedAlpha(),
                             pPfOrig->HasPremultipliedAlpha());
                    pPfOrig->Release();
                }
            }
            pOrig->Release();
        }
    }
    printf("    %d converters\n", cConverters);
}

TEST(Diff_Bitmaps)
{
    PFNCREATEFROMMEMORY pfnCreateFromMemory = Orig<PFNCREATEFROMMEMORY>(0x7FF4E0DD138);
    PFNCREATEFROMSOURCE pfnCreateFromSource = Orig<PFNCREATEFROMSOURCE>(0x7FF4E0F4360);
    if (!pfnCreateFromMemory)
        return;

    static const DXGI_FORMAT formats[] = { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R8_UNORM,
                                           DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R32G32B32A32_FLOAT };
    TestRandom rnd;
    int cFailures = 10;
    for (int iter = 0; iter < 300; ++iter)
    {
        DXGI_FORMAT format = formats[rnd.NextUInt(4)];
        UINT width = 1 + rnd.NextUInt(40), height = 1 + rnd.NextUInt(30);
        UINT bpp = GetDXGIFormatBitsPerPixel(format);
        UINT stride = ((width * bpp / 8) + 3) & ~3u;
        static BYTE pixels[16 * 40 * 30];
        FillRandom(rnd, pixels, sizeof(pixels));

        IMILBitmap *pOurs = nullptr, *pOrig = nullptr;
        HRESULT hrOurs = MILHrCreateBitmapFromMemory(width, height, format, true, ColorSpace_sRGB, stride,
                                                     stride * height, pixels, &pOurs);
        HRESULT hrOrig = pfnCreateFromMemory(width, height, format, true, ColorSpace_sRGB, stride, stride * height,
                                             pixels, &pOrig);
        CHECK_EQ(hrOurs, hrOrig);
        if (FAILED(hrOurs) || FAILED(hrOrig))
            continue;

        // Wrap both in each cache option and compare reads of random rectangles.
        for (int option = 0; option < 3; ++option)
        {
            CBitmap *pBitmapOurs = nullptr, *pBitmapOrig = nullptr;
            CTestSource source(width, height, DXGIFormatToPixelFormat(format, true), pixels, stride);
            CHECK_EQ(HrCreateBitmapFromSource(&source, (MilBitmapCreateCacheOption::Enum)option, &pBitmapOurs),
                     pfnCreateFromSource(&source, option, &pBitmapOrig));
            IMILBitmap *rgOurs[2] = { pOurs, pBitmapOurs ? pBitmapOurs->GetIMILBitmap() : nullptr };
            IMILBitmap *rgOrig[2] = { pOrig, pBitmapOrig
                                                 ? reinterpret_cast<IMILBitmap *>(reinterpret_cast<BYTE *>(pBitmapOrig) + 0x10)
                                                 : nullptr };
            for (int which = 0; which < 2; ++which)
            {
                if (!rgOurs[which] || !rgOrig[which])
                    continue;
                for (int r = 0; r < 6; ++r)
                {
                    WICRect rc;
                    rc.X = rnd.NextUInt(width);
                    rc.Y = rnd.NextUInt(height);
                    rc.Width = 1 + rnd.NextUInt(width - rc.X);
                    rc.Height = 1 + rnd.NextUInt(height - rc.Y);
                    if (rnd.NextUInt(8) == 0)
                        rc.Width += 1;      // out of bounds
                    static BYTE outOurs[16 * 41 * 31], outOrig[16 * 41 * 31];
                    memset(outOurs, 0x77, sizeof(outOurs));
                    memset(outOrig, 0x77, sizeof(outOrig));
                    UINT outStride = 16 * 41;
                    HRESULT hrA = rgOurs[which]->CopyPixels(&rc, outStride, sizeof(outOurs), outOurs);
                    HRESULT hrB = rgOrig[which]->CopyPixels(&rc, outStride, sizeof(outOrig), outOrig);
                    CHECK_EQ(hrA, hrB);
                    if (!SameBits(outOurs, outOrig, sizeof(outOurs)))
                    {
                        printf("  FAILED CopyPixels (option %d, which %d)\n", option, which);
                        ++g_cFailures;
                        if (--cFailures <= 0)
                            return;
                    }

                    // A lock of the same rectangle: geometry, stride, size and contents.
                    IMILBitmapLock *pLockOurs = nullptr, *pLockOrig = nullptr;
                    DWORD flags = rnd.NextUInt(3);
                    hrA = rgOurs[which]->Lock(&rc, flags, &pLockOurs);
                    hrB = rgOrig[which]->Lock(&rc, flags, &pLockOrig);
                    CHECK_EQ(hrA, hrB);
                    if (pLockOurs && pLockOrig)
                    {
                        UINT wA, hA, wB, hB, sA, sB, cbA, cbB;
                        BYTE *pbA, *pbB;
                        pLockOurs->GetSize(&wA, &hA);
                        pLockOrig->GetSize(&wB, &hB);
                        pLockOurs->GetStride(&sA);
                        pLockOrig->GetStride(&sB);
                        pLockOurs->GetDataPointer(&cbA, &pbA);
                        pLockOrig->GetDataPointer(&cbB, &pbB);
                        CHECK(wA == wB && hA == hB && sA == sB && cbA == cbB);
                        // The rows only: the stride padding of a temporary buffer is uninitialized.
                        bool fSame = true;
                        UINT cbRow = wA * bpp / 8;
                        for (UINT y = 0; cbA == cbB && sA == sB && y < hA; ++y)
                            fSame = fSame && SameBits(pbA + y * sA, pbB + y * sB, cbRow);
                        if (cbA == cbB && (flags & MilBitmapLock_Read) && !fSame)
                        {
                            UINT k = 0;
                            while (pbA[k] == pbB[k])
                                ++k;
                            printf("  FAILED lock contents (option %d, which %d, flags %u, rect %d,%d %dx%d, byte %u of %u, "
                                   "stride %u)\n",
                                   option, which, flags, rc.X, rc.Y, rc.Width, rc.Height, k, cbA, sA);
                            ++g_cFailures;
                        }
                        // A second lock while this one is held.
                        IMILBitmapLock *p2A = nullptr, *p2B = nullptr;
                        CHECK_EQ(rgOurs[which]->Lock(&rc, MilBitmapLock_Write, &p2A),
                                 rgOrig[which]->Lock(&rc, MilBitmapLock_Write, &p2B));
                        if (p2A)
                            p2A->Release();
                        if (p2B)
                            p2B->Release();
                    }
                    if (pLockOurs)
                        pLockOurs->Release();
                    if (pLockOrig)
                        pLockOrig->Release();
                }
            }
            if (pBitmapOurs)
                pBitmapOurs->Release();
            if (pBitmapOrig)
                pBitmapOrig->Release();
        }
        pOurs->Release();
        pOrig->Release();
    }
}

TEST(CBitmap_DirtyRects)
{
    static BYTE pixels[4 * 64 * 64];
    IMILBitmap *pBitmap = nullptr;
    CHECK_EQ(MILHrCreateBitmapFromMemory(64, 64, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, 256, sizeof(pixels),
                                         pixels, &pBitmap),
             S_OK);
    CBitmap *p = nullptr;
    IDWMCBitmapThis *pThis = nullptr;
    pBitmap->QueryInterface(IID_IDWMCBitmapThis, (void **)&pThis);
    pThis->GetDWMCBitmapNoRef(&p);
    pThis->Release();

    // Not tracked until a device caches the bitmap (the cache count).
    UINT serial = p->m_serial;
    RECT rc = { 1, 2, 3, 4 };
    CHECK_EQ(pBitmap->AddDirtyRect(&rc), S_OK);
    CHECK_EQ(p->m_serial, serial + 1);
    CHECK_EQ(p->m_cDirtyRects, 0u);
    RECT bad = { 0, 0, 65, 1 };
    CHECK_EQ(pBitmap->AddDirtyRect(&bad), E_INVALIDARG);

    p->m_slots.m_cCount = 1;
    UINT seen = p->m_serial;
    const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> *pRects;
    UINT cRects;
    CHECK(p->GetDirtyRects(&pRects, &cRects, &seen));     // nothing changed
    for (int i = 0; i < 7; ++i)
    {
        RECT r = { i, i, i + 2, i + 3 };
        CHECK_EQ(pBitmap->AddDirtyRect(&r), S_OK);
    }
    // The sixth collapses the five into their union with it; the seventh starts a second rectangle.
    CHECK_EQ(p->m_cDirtyRects, 2u);
    CHECK(p->GetDirtyRects(&pRects, &cRects, &seen));
    CHECK_EQ(cRects, 2u);
    CHECK_EQ(pRects[0].left, 0u);
    CHECK_EQ(pRects[0].bottom, 8u);
    CHECK_EQ(pRects[1].left, 6u);
    p->m_slots.m_cCount = 0;
    pBitmap->Release();
}

TEST(Diff_CBitmapColorKey)
{
    typedef HRESULT (*PFNCREATE)(IMILBitmapSource *, const CColorKey *, IUnknown **);
    typedef bool (*PFNKEYPRED)(const CColorKey *);
    typedef bool (*PFNKEYEQ)(const CColorKey *, const CColorKey *);
    PFNCREATE pfnCreate = Orig<PFNCREATE>(0x7FF4E15BC6C);
    PFNKEYPRED pfnNonEmpty = Orig<PFNKEYPRED>(0x7FF4E0D9D10);
    PFNKEYPRED pfnNormalized = Orig<PFNKEYPRED>(0x7FF4E0EF320);
    PFNKEYEQ pfnEqual = Orig<PFNKEYEQ>(0x7FF4E0E0A18);
    if (!pfnCreate)
        return;

    static const int formats[] = { 8, 12, 14, 15, 16, 21, 22, 23, 25, 26, 68, 69 };
    TestRandom rnd;
    int cFailures = 8;
    for (int iter = 0; iter < 600; ++iter)
    {
        CColorKey key, other;
        float *pk = &key.m_min.r, *po = &other.m_min.r;
        for (int i = 0; i < 8; ++i)
        {
            pk[i] = rnd.NextUInt(8) == 0 ? rnd.NextFloat() : (float)rnd.NextUInt(300) / 255.0f - 0.1f;
            po[i] = rnd.NextUInt(2) ? pk[i] : (float)rnd.NextUInt(300) / 255.0f;
        }
        if (rnd.NextUInt(2))
        {
            // A wide-open key so that pixels match.
            key.m_min = { 0.0f, 0.0f, 0.0f, 0.0f };
            key.m_max.r = key.m_max.g = key.m_max.b = key.m_max.a = 1.0f;
            key.m_max.r = (float)rnd.NextUInt(256) / 255.0f;
        }
        CHECK_EQ(key.IsNonEmpty(), pfnNonEmpty(&key));
        CHECK_EQ(key.IsNonEmptyOverNormalizedRange(), pfnNormalized(&key));
        CHECK_EQ(key == other, pfnEqual(&key, &other));

        int format = formats[rnd.NextUInt(sizeof(formats) / sizeof(formats[0]))];
        UINT width = 1 + rnd.NextUInt(16), height = 1 + rnd.NextUInt(4);
        UINT bpp = GetPixelFormatSize((MilPixelFormat::Enum)format);
        UINT stride = ((width * bpp + 7) / 8 + 3) & ~3u;
        BYTE pixels[16 * 16 * 4 + 64];
        if (format == 25 || format == 26)
            FillFloats01(rnd, pixels, sizeof(pixels));
        else
            FillRandom(rnd, pixels, sizeof(pixels));
        CTestSource source(width, height, (MilPixelFormat::Enum)format, pixels, stride);

        CBitmapColorKey *pOurs = nullptr;
        IUnknown *pOrigUnk = nullptr;
        HRESULT hrOurs = CBitmapColorKey::Create(&source, &key, &pOurs);
        HRESULT hrOrig = pfnCreate(&source, &key, &pOrigUnk);
        CHECK_EQ(hrOurs, hrOrig);
        if (SUCCEEDED(hrOurs) && SUCCEEDED(hrOrig))
        {
            IMILBitmapSource *pOrig = reinterpret_cast<IMILBitmapSource *>(reinterpret_cast<BYTE *>(pOrigUnk) + 0x10);
            // (The key fields of the other formats stay uninitialized: compare the outputs only.)
            UINT outBpp = GetDXGIFormatBitsPerPixel(pOurs->m_format);
            UINT outStride = ((width * outBpp / 8) + 3) & ~3u;
            BYTE outOurs[16 * 16 * 4 + 64], outOrig[16 * 16 * 4 + 64];
            memset(outOurs, 0x11, sizeof(outOurs));
            memset(outOrig, 0x11, sizeof(outOrig));
            CHECK_EQ(static_cast<IMILBitmapSource *>(pOurs)->CopyPixels(nullptr, outStride, sizeof(outOurs), outOurs),
                     pOrig->CopyPixels(nullptr, outStride, sizeof(outOrig), outOrig));
            if (!SameBits(outOurs, outOrig, sizeof(outOurs)))
            {
                printf("  FAILED CBitmapColorKey::CopyPixels (format %d)\n", format);
                ++g_cFailures;
                if (--cFailures <= 0)
                    return;
            }
            MilPixelFormat::Enum fOurs, fOrig;
            pOurs->GetPixelFormat(&fOurs);
            pOrig->GetPixelFormat(&fOrig);
            CHECK_EQ(fOurs, fOrig);
        }
        if (pOurs)
            pOurs->Release();
        if (pOrigUnk)
            pOrigUnk->Release();
    }
}

// dwmcore.md §16.4: a lock must stay valid when a later, overlapping lock merges its band into a bigger one (the
// original frees the covered band at once).
TEST(CDemandBitmap_OverlappingLocks)
{
    const UINT width = 16, height = 200, stride = width * 4;
    static BYTE pixels[stride * height];
    for (UINT i = 0; i < sizeof(pixels); ++i)
        pixels[i] = (BYTE)(i * 7 + 3);
    CTestSource source(width, height, DXGIFormatToPixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, true), pixels, stride);

    CDemandBitmap *pBitmap = HeapNew<CDemandBitmap>();
    CHECK(pBitmap && SUCCEEDED(pBitmap->HrInit(&source)));
    if (!pBitmap)
        return;
    pBitmap->AddRef();    // HeapNew leaves the count at 0; the locks hold references too

    WICRect rcA = { 0, 10, (INT)width, 4 };
    IMILBitmapLock *pLockA = nullptr;
    CHECK(SUCCEEDED(pBitmap->Lock(&rcA, MilBitmapLock_Read, &pLockA)));
    UINT cbA = 0;
    BYTE *pbA = nullptr;
    pLockA->GetDataPointer(&cbA, &pbA);

    // Covers band A: the original frees it here.
    WICRect rcB = { 0, 0, (INT)width, (INT)height };
    IMILBitmapLock *pLockB = nullptr;
    CHECK(SUCCEEDED(pBitmap->Lock(&rcB, MilBitmapLock_Read, &pLockB)));
    CHECK(pBitmap->m_pRetired != nullptr);

    // Lock A's rows are still the source's.
    CHECK(SameBits(pbA, pixels + 10 * stride, 4 * stride));

    pLockA->Release();
    pLockB->Release();
    WICRect rcC = { 0, 0, (INT)width, 1 };
    IMILBitmapLock *pLockC = nullptr;
    CHECK(SUCCEEDED(pBitmap->Lock(&rcC, MilBitmapLock_Read, &pLockC)));
    CHECK(pBitmap->m_pRetired == nullptr);
    pLockC->Release();
    pBitmap->Release();
}

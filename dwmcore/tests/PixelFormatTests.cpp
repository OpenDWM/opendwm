// Pixel formats, buffer sizes and the prefiltered sizes, differential.

#include "Diff.h"
#include "PixelFormat.h"
#include <wincodec.h>

TEST(Diff_PixelFormatTables)
{
    typedef BYTE (*PFNSIZE)(int);
    typedef DXGI_FORMAT (*PFNTODXGI)(int);
    typedef int (*PFNFROMDXGI)(DXGI_FORMAT, bool);
    typedef bool (*PFNALPHAD)(DXGI_FORMAT);
    typedef bool (*PFNALPHAM)(int);
    typedef DXGI_FORMAT (*PFNNEARESTD)(DXGI_FORMAT);
    typedef int (*PFNNEARESTM)(int);
    typedef bool (*PFNFORMOF)(int, int);
    typedef bool (*PFNFORMOFD)(DXGI_FORMAT, DXGI_FORMAT);
    typedef HRESULT (*PFNTOWIC)(int, GUID *);
    typedef HRESULT (*PFNFROMWIC)(const GUID &, int *);
    typedef void (*PFNRTFORMAT)(DXGI_FORMAT, UINT, DXGI_FORMAT *);
    PFNSIZE pfnSize = Orig<PFNSIZE>(0x7FF4E0F42E8);
    PFNTODXGI pfnToDXGI = Orig<PFNTODXGI>(0x7FF4E0E3240);
    PFNFROMDXGI pfnFromDXGI = Orig<PFNFROMDXGI>(0x7FF4E0E55A0);
    PFNALPHAD pfnAlphaD = Orig<PFNALPHAD>(0x7FF4E0B57C0);
    PFNALPHAM pfnAlphaM = Orig<PFNALPHAM>(0x7FF4E16B858);
    PFNNEARESTD pfnNearestD = Orig<PFNNEARESTD>(0x7FF4E10DFD4);
    PFNNEARESTM pfnNearestM = Orig<PFNNEARESTM>(0x7FF4E169B4C);
    PFNFORMOF pfnPremultipliedOf = Orig<PFNFORMOF>(0x7FF4E16B8CC);
    PFNFORMOF pfnNoAlphaOf = Orig<PFNFORMOF>(0x7FF4E16B8F4);
    PFNFORMOFD pfnNoAlphaOfD = Orig<PFNFORMOFD>(0x7FF4E10DA3C);
    PFNTOWIC pfnToWic = Orig<PFNTOWIC>(0x7FF4E162F88);
    PFNFROMWIC pfnFromWic = Orig<PFNFROMWIC>(0x7FF4E164FD8);
    PFNRTFORMAT pfnRTFormat = Orig<PFNRTFORMAT>(0x7FF4E153FAC);
    if (!pfnSize)
        return;

    for (int f = -2; f < 120; ++f)
    {
        MilPixelFormat::Enum format = (MilPixelFormat::Enum)f;
        CHECK_EQ(GetPixelFormatSize(format), pfnSize(f));
        CHECK_EQ(PixelFormatToDXGIFormat(format), pfnToDXGI(f));
        CHECK_EQ(HasAlphaChannel(format), pfnAlphaM(f));
        CHECK_EQ(GetNearestInterchangeFormat(format), pfnNearestM(f));
        for (int g = 0; g < 80; ++g)
        {
            CHECK_EQ(IsPremultipliedFormOf(format, (MilPixelFormat::Enum)g), pfnPremultipliedOf(f, g));
            CHECK_EQ(IsNoAlphaFormOf(format, (MilPixelFormat::Enum)g), pfnNoAlphaOf(f, g));
        }

        GUID gOurs = {}, gOrig = {};
        HRESULT hrOurs = MilPfToWic(format, &gOurs), hrOrig = pfnToWic(f, &gOrig);
        CHECK_EQ(hrOurs, hrOrig);
        if (SUCCEEDED(hrOurs))
        {
            CHECK(gOurs == gOrig);
            int backOurs = -1, backOrig = -1;
            CHECK_EQ(HrWicPfToMil(gOurs, (MilPixelFormat::Enum *)&backOurs), pfnFromWic(gOurs, &backOrig));
            CHECK_EQ(backOurs, backOrig);
        }
    }

    // Names: the enum value is the one MilPfToWic maps to the GUID of the same name.
    GUID guid;
    MilPfToWic(MilPixelFormat::PBGRA32bpp, &guid);
    CHECK(guid == GUID_WICPixelFormat32bppPBGRA);
    MilPfToWic(MilPixelFormat::BGR32bpp101010, &guid);
    CHECK(guid == GUID_WICPixelFormat32bppBGR101010);
    MilPfToWic(MilPixelFormat::PRGBA32bpp, &guid);
    CHECK(guid == GUID_WICPixelFormat32bppPRGBA);
    MilPfToWic(MilPixelFormat::BGRA64bppFixedPoint, &guid);
    CHECK(guid == GUID_WICPixelFormat64bppBGRAFixedPoint);
    MilPixelFormat::Enum unknown = MilPixelFormat::BGR24bpp;
    CHECK_EQ(HrWicPfToMil(GUID_WICPixelFormat32bppRGBE, &unknown), WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT);
    CHECK_EQ(unknown, MilPixelFormat::DontCare);

    for (int d = 0; d < 120; ++d)
    {
        DXGI_FORMAT format = (DXGI_FORMAT)d;
        CHECK_EQ(DXGIFormatToPixelFormat(format, false), pfnFromDXGI(format, false));
        CHECK_EQ(DXGIFormatToPixelFormat(format, true), pfnFromDXGI(format, true));
        CHECK_EQ(GetNearestInterchangeFormat(format), pfnNearestD(format));
        CHECK_EQ(IsNoAlphaFormOf(format, DXGI_FORMAT_B8G8R8A8_UNORM), pfnNoAlphaOfD(format, DXGI_FORMAT_B8G8R8A8_UNORM));
        for (UINT flags = 0; flags < 0x100; flags += 0x10)
        {
            DXGI_FORMAT ours = DXGI_FORMAT_UNKNOWN, orig = DXGI_FORMAT_UNKNOWN;
            CalcRenderTargetFormat(format, flags, &ours);
            pfnRTFormat(format, flags, &orig);
            CHECK_EQ(ours, orig);
        }
    }

    // The formats Windows 7's dwmcore draws.
    static const DXGI_FORMAT s_rgFormats[] = { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                               DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM,
                                               DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8_UNORM,
                                               DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM };
    for (DXGI_FORMAT format : s_rgFormats)
        CHECK_EQ(HasAlphaChannel(format), pfnAlphaD(format));
}

TEST(Diff_BufferSizes)
{
    typedef HRESULT (*PFNWORKER)(UINT, UINT, UINT, UINT, UINT *);
    typedef HRESULT (*PFNCHECKD)(DXGI_FORMAT, UINT, UINT, UINT, UINT);
    typedef HRESULT (*PFNCHECKM)(int, UINT, UINT, UINT, UINT);
    typedef HRESULT (*PFNCHECKDR)(DXGI_FORMAT, UINT, const WICRect *, UINT);
    typedef HRESULT (*PFNCHECKMR)(int, UINT, const WICRect *, UINT);
    typedef HRESULT (*PFNREQUIRED)(DXGI_FORMAT, UINT, UINT, UINT, UINT *);
    typedef HRESULT (*PFNSTRIDE)(UINT, DXGI_FORMAT, UINT *);
    PFNWORKER pfnWorker = Orig<PFNWORKER>(0x7FF4E0B5F8C);
    PFNCHECKD pfnCheckD = Orig<PFNCHECKD>(0x7FF4E0B5F04);
    PFNCHECKM pfnCheckM = Orig<PFNCHECKM>(0x7FF4E16BE2C);
    PFNCHECKDR pfnCheckDR = Orig<PFNCHECKDR>(0x7FF4E10DA60);
    PFNCHECKMR pfnCheckMR = Orig<PFNCHECKMR>(0x7FF4E16BEAC);
    PFNREQUIRED pfnRequired = Orig<PFNREQUIRED>(0x7FF4E16BF4C);
    PFNSTRIDE pfnStride = Orig<PFNSTRIDE>(0x7FF4E0E49F0);
    if (!pfnWorker)
        return;

    const DXGI_FORMAT rgDXGI[] = { DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                   DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8_UNORM,
                                   DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_BC1_UNORM };
    TestRandom random;
    for (int i = 0; i < 20000; ++i)
    {
        UINT bpp = random.NextUInt(4) ? 8 * random.NextUInt(17) : random.NextUInt(256);
        UINT width = random.NextUInt(4) ? random.NextUInt(5000) : (UINT)random.Next();
        UINT height = random.NextUInt(4) ? random.NextUInt(5000) : (UINT)random.Next();
        UINT stride = random.NextUInt(3) ? (width * bpp + 7) / 8 + random.NextUInt(8) : (UINT)random.Next();
        UINT cb = (UINT)random.Next();

        UINT cbOurs = 0x1234, cbOrig = 0x1234;
        CHECK_EQ(HrCalcRequiredBufferSizeWorker(bpp, stride, width, height, &cbOurs),
                 pfnWorker(bpp, stride, width, height, &cbOrig));
        CHECK_EQ(cbOurs, cbOrig);

        DXGI_FORMAT dxgi = rgDXGI[random.NextUInt(ARRAYSIZE(rgDXGI))];
        int mil = (int)random.NextUInt(80);
        CHECK_EQ(HrCheckBufferSize(dxgi, stride, width, height, cb), pfnCheckD(dxgi, stride, width, height, cb));
        CHECK_EQ(HrCheckBufferSize((MilPixelFormat::Enum)mil, stride, width, height, cb),
                 pfnCheckM(mil, stride, width, height, cb));
        WICRect rect = { 0, 0, (INT)width, (INT)height };
        CHECK_EQ(HrCheckBufferSize(dxgi, stride, &rect, cb), pfnCheckDR(dxgi, stride, &rect, cb));
        CHECK_EQ(HrCheckBufferSize((MilPixelFormat::Enum)mil, stride, &rect, cb), pfnCheckMR(mil, stride, &rect, cb));
        cbOurs = cbOrig = 0x1234;
        CHECK_EQ(HrGetRequiredBufferSize(dxgi, stride, width, height, &cbOurs),
                 pfnRequired(dxgi, stride, width, height, &cbOrig));
        CHECK_EQ(cbOurs, cbOrig);
        UINT strideOurs = 0x1234, strideOrig = 0x1234;
        CHECK_EQ(HrCalcDWordAlignedScanlineStride(width, dxgi, &strideOurs), pfnStride(width, dxgi, &strideOrig));
        CHECK_EQ(strideOurs, strideOrig);
    }
    CHECK_EQ(HrCheckBufferSize(DXGI_FORMAT_B8G8R8A8_UNORM, 16, (const WICRect *)nullptr, 100), E_INVALIDARG);
}

TEST(Diff_PrefilteredSize)
{
    typedef void (*PFNSIZE)(UINT, float, float, UINT *);
    typedef void (*PFNINTERVAL)(UINT *, UINT *, UINT, UINT);
    PFNSIZE pfnSize = Orig<PFNSIZE>(0x7FF4E0F9990);
    PFNINTERVAL pfnInterval = Orig<PFNINTERVAL>(0x7FF4E1572A8);
    if (!pfnSize)
        return;

    TestRandom random;
    int cDifferences = 0;
    for (int i = 0; i < 50000; ++i)
    {
        UINT size = random.NextUInt(10000);
        float factor = random.NextUInt(4) ? 0.5f : random.NextFloat();
        float scale = random.NextUInt(4) ? (float)(random.NextUInt(100000) + 1) / 100000.0f : random.NextFloat();
        UINT ours = 0, orig = 0;
        ComputePrefilteredSize(size, factor, scale, ours);
        pfnSize(size, factor, scale, &orig);
        if (ours != orig)
        {
            if (++cDifferences <= 5)
                printf("  ComputePrefilteredSize(%u, %.9g, %.9g): ours %u, original %u\n", size, factor, scale, ours, orig);
        }

        UINT a = random.NextUInt(1000), b = a + random.NextUInt(1000), from = random.NextUInt(2000) + 1,
             to = random.NextUInt(2000);
        UINT aOurs = a, bOurs = b, aOrig = a, bOrig = b;
        ScaleIntervalToPrefiltered(aOurs, bOurs, from, to);
        pfnInterval(&aOrig, &bOrig, from, to);
        CHECK_EQ(aOurs, aOrig);
        CHECK_EQ(bOurs, bOrig);
    }
    // logf comes from different CRTs here (the UCRT for ours, this machine's msvcrt.dll for the original), so rare
    // boundary cases may round differently; the DLL uses msvcrt's.
    if (cDifferences)
        printf("  %d differences out of 50000\n", cDifferences);
    CHECK(cDifferences <= 5);
}

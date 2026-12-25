// The scan-line operators, their selectors and the scalar colour conversions,
// differential.

#include "Diff.h"
#include "PixelConvert.h"
#include "WPF.h"

namespace
{
    // The kind of source data an operator gets: random bytes, or floats (128bppABGR sources) mixing ordinary values in
    // 0..1.2 with negatives, NaNs and infinities.
    enum SourceKind
    {
        SourceBytes,
        SourceFloats,
    };

    struct ScanOpEntry
    {
        const char *name;
        ScanOpFunc pfnOurs;
        ULONGLONG ea;
        UINT bppSrc;
        UINT bppDst;
        SourceKind kind;
    };

#define OP(name, ea, src, dst, kind) { #name, name, ea, src, dst, kind }
    const ScanOpEntry c_rgOps[] = {
        OP(Copy_1, 0x7FF4E16B620, 1, 1, SourceBytes),
        OP(Copy_4, 0x7FF4E16B644, 4, 4, SourceBytes),
        OP(Copy_8, 0x7FF4E16B668, 8, 8, SourceBytes),
        OP(Copy_16, 0x7FF4E16B684, 16, 16, SourceBytes),
        OP(Copy_24, 0x7FF4E16B6A0, 24, 24, SourceBytes),
        OP(Copy_32, 0x7FF4E10CF90, 32, 32, SourceBytes),
        OP(Copy_48, 0x7FF4E16B6BC, 48, 48, SourceBytes),
        OP(Copy_64, 0x7FF4E16B6DC, 64, 64, SourceBytes),
        OP(Copy_128, 0x7FF4E16B708, 128, 128, SourceBytes),
        OP(Quantize_8_4, 0x7FF4E16828C, 8, 4, SourceBytes),
        OP(Quantize_8_2, 0x7FF4E1682E0, 8, 2, SourceBytes),
        OP(Quantize_8_1, 0x7FF4E168330, 8, 1, SourceBytes),
        OP(Convert_32bppARGB_8Gray, 0x7FF4E168370, 32, 8, SourceBytes),
        OP(Convert_32bppARGB_Grayscale, 0x7FF4E16840C, 32, 32, SourceBytes),
        OP(Convert_4Gray_32bppARGB, 0x7FF4E1684B8, 4, 32, SourceBytes),
        OP(Convert_2Gray_32bppARGB, 0x7FF4E16851C, 2, 32, SourceBytes),
        OP(Convert_8Gray_32bppARGB, 0x7FF4E168584, 8, 32, SourceBytes),
        OP(GammaConvert_128bppABGR_32bppARGB, 0x7FF4E1685BC, 128, 32, SourceFloats),
        OP(GammaConvert_32bppARGB_128bppABGR, 0x7FF4E168734, 32, 128, SourceBytes),
        OP(Convert_1_32bppARGB, 0x7FF4E16A028, 1, 32, SourceBytes),
        OP(Convert_1BW_32bppARGB, 0x7FF4E16A09C, 1, 32, SourceBytes),
        OP(Convert_4_32bppARGB, 0x7FF4E16A104, 4, 32, SourceBytes),
        OP(Convert_2_32bppARGB, 0x7FF4E16A164, 2, 32, SourceBytes),
        OP(Convert_8_32bppARGB, 0x7FF4E16A1D0, 8, 32, SourceBytes),
        OP(Convert_555_32bppARGB, 0x7FF4E16A208, 16, 32, SourceBytes),
        OP(Convert_565_32bppARGB, 0x7FF4E16A278, 16, 32, SourceBytes),
        OP(Convert_24_32bppARGB, 0x7FF4E16A2E4, 24, 32, SourceBytes),
        OP(Convert_24BGR_32bppARGB, 0x7FF4E16A328, 24, 32, SourceBytes),
        OP(Convert_48_64bppARGB, 0x7FF4E16A36C, 48, 64, SourceBytes),
        OP(Convert_16bppGray_64bppARGB, 0x7FF4E16A3C0, 16, 64, SourceBytes),
        OP(Convert_32bppRGB101010_64bppARGB, 0x7FF4E16A408, 32, 64, SourceBytes),
        OP(Convert_64bppARGB_48bppRGB, 0x7FF4E16A488, 64, 48, SourceBytes),
        OP(Convert_48bppRGB_64bppARGB, 0x7FF4E16A4C8, 48, 64, SourceBytes),
        OP(Convert_32bppARGB_64bppARGB, 0x7FF4E16A514, 32, 64, SourceBytes),
        OP(Convert_64bppARGB_32bppARGB, 0x7FF4E16A574, 64, 32, SourceBytes),
        OP(Convert_32bppCMYK_64bppARGB, 0x7FF4E16A5B8, 32, 64, SourceBytes),
        OP(Convert_32bppABGR_32bppARGB, 0x7FF4E16A654, 32, 32, SourceBytes),
        OP(Convert_32bppABGR2101010_64bppABGR, 0x7FF4E16A69C, 32, 64, SourceBytes),
        OP(Convert_64bppABGR_32bppABGR2101010, 0x7FF4E16A728, 64, 32, SourceBytes),
        OP(Convert_32bppARGB_64bppABGR, 0x7FF4E16A784, 32, 64, SourceBytes),
        OP(Convert_64bppABGRFloat_128bppABGR, 0x7FF4E16A7EC, 64, 128, SourceBytes),
        OP(Convert_128bppABGR_64bppABGRFloat, 0x7FF4E16A864, 128, 64, SourceFloats),
        OP(Convert_64bppABGR_32bppARGB, 0x7FF4E16A9AC, 64, 32, SourceBytes),
        OP(GammaConvert_16bppGrayInt_128bppABGR, 0x7FF4E16AA00, 16, 128, SourceBytes),
        OP(GammaConvert_32bppGrayFloat_128bppABGR, 0x7FF4E16AA50, 32, 128, SourceFloats),
        OP(GammaConvert_128bppABGR_16bppGrayInt, 0x7FF4E16AA90, 128, 16, SourceFloats),
        OP(GammaConvert_128bppABGR_32bppGrayFloat, 0x7FF4E16AB08, 128, 32, SourceFloats),
        OP(GammaConvert_64bppARGB_128bppABGR, 0x7FF4E16AB7C, 64, 128, SourceBytes),
        OP(GammaConvert_128bppABGR_64bppARGB, 0x7FF4E16AC00, 128, 64, SourceFloats),
        OP(Dither_32bppARGB_565, 0x7FF4E16ACBC, 32, 16, SourceBytes),
        OP(Dither_32bppARGB_555, 0x7FF4E16AD88, 32, 16, SourceBytes),
        OP(Quantize_32bppARGB_555, 0x7FF4E16AE54, 32, 16, SourceBytes),
        OP(Quantize_32bppARGB_565, 0x7FF4E16AEA8, 32, 16, SourceBytes),
        OP(Quantize_32bppARGB_24, 0x7FF4E16AEF8, 32, 24, SourceBytes),
        OP(Quantize_32bppARGB_24BGR, 0x7FF4E16AF34, 32, 24, SourceBytes),
        OP(Quantize_32bppARGB_32RGB, 0x7FF4E16AF70, 32, 32, SourceBytes),
        OP(Quantize_64bppARGB_48, 0x7FF4E16AFA0, 64, 48, SourceBytes),
        OP(Quantize_64bppARGB_16bppGray, 0x7FF4E16AFE0, 64, 16, SourceBytes),
        OP(Quantize_128bppABGR_128RGB, 0x7FF4E16B058, 128, 128, SourceFloats),
        OP(Quantize_128bppABGR_32bppRGB101010, 0x7FF4E16B0A4, 128, 32, SourceFloats),
        OP(Quantize_64bppARGB_32bppCMYK, 0x7FF4E16B1C0, 64, 32, SourceBytes),
        OP(AlphaDivide_32bppPARGB, 0x7FF4E16B2A4, 32, 32, SourceBytes),
        OP(AlphaMultiply_32bppARGB, 0x7FF4E16B300, 32, 32, SourceBytes),
        OP(AlphaDivide_64bppPARGB, 0x7FF4E16B398, 64, 64, SourceBytes),
        OP(AlphaMultiply_64bppARGB, 0x7FF4E16B44C, 64, 64, SourceBytes),
        OP(AlphaDivide_128bppPABGR, 0x7FF4E16B4D8, 128, 128, SourceFloats),
        OP(AlphaMultiply_128bppABGR, 0x7FF4E16B584, 128, 128, SourceFloats),
    };
#undef OP

    // Random source bytes with the special cases the operators branch on (alpha 0 and 255, saturated channels).
    void FillBytes(TestRandom &rnd, BYTE *p, size_t cb)
    {
        UINT mode = rnd.NextUInt(4);
        for (size_t i = 0; i < cb; ++i)
        {
            BYTE b = (BYTE)rnd.Next();
            if (mode == 1 && rnd.NextUInt(3) == 0)
                b = rnd.NextUInt(2) ? 0xFF : 0;
            p[i] = b;
        }
    }

    void FillFloats(TestRandom &rnd, float *p, size_t count)
    {
        for (size_t i = 0; i < count; ++i)
        {
            switch (rnd.NextUInt(8))
            {
            case 0:
                p[i] = rnd.NextFloat();
                break;
            case 1:
                p[i] = rnd.NextUInt(2) ? 1.0f : 0.0f;
                break;
            default:
                p[i] = (float)(rnd.Next() & 0xFFFFFF) / 16777216.0f * 1.2f;
                break;
            }
        }
    }

    // The original's address of one of its functions (0 when it is not in the image).
    ULONGLONG OrigEa(const void *pfn)
    {
        if (!pfn)
            return 0;
        return (ULONGLONG)pfn - (ULONGLONG)OrigDwmcore::Address(OrigDwmcore::c_ImageBase) + OrigDwmcore::c_ImageBase;
    }

    // Whether our selector's result is the operator of the original's (our linker may fold identical operators, so
    // compare the functions, not the names).
    bool SameOperator(ScanOpFunc pfnOurs, ULONGLONG eaOrig)
    {
        if (!eaOrig)
            return pfnOurs == nullptr;
        for (const ScanOpEntry &op : c_rgOps)
        {
            if (op.ea == eaOrig)
                return op.pfnOurs == pfnOurs;
        }
        return false;
    }
}

TEST(Diff_ScanOperators)
{
    if (!OrigDwmcore::Load())
        return;

    TestRandom rnd;
    const UINT c_cbBuffer = 64 * 16 + 64;
    BYTE src[c_cbBuffer], dstOurs[c_cbBuffer], dstOrig[c_cbBuffer];

    // The palette operators read *(ColorPalette **)pData.
    struct
    {
        UINT Flags, Count, Entries[256];
    } palette;
    palette.Flags = 0;
    palette.Count = 256;
    for (UINT i = 0; i < 256; ++i)
        palette.Entries[i] = (UINT)rnd.Next();
    void *pPalette = &palette;

    for (const ScanOpEntry &op : c_rgOps)
    {
        ScanOpFunc pfnOrig = Orig<ScanOpFunc>(op.ea);
        int cFailures = 4;
        for (int iter = 0; iter < 3000; ++iter)
        {
            PipelineParams pp;
            pp.x = rnd.NextUInt(64);
            pp.y = rnd.NextUInt(64);
            pp.width = 1 + rnd.NextUInt(64);
            pp.fDither = rnd.NextUInt(2);

            if (op.kind == SourceFloats)
                FillFloats(rnd, reinterpret_cast<float *>(src), sizeof(src) / sizeof(float));
            else
                FillBytes(rnd, src, sizeof(src));
            FillBytes(rnd, dstOurs, sizeof(dstOurs));
            memcpy(dstOrig, dstOurs, sizeof(dstOrig));

            ScanOpParams sopOurs = { dstOurs, src, nullptr, reinterpret_cast<OpSpecificData *>(&pPalette) };
            ScanOpParams sopOrig = { dstOrig, src, nullptr, reinterpret_cast<OpSpecificData *>(&pPalette) };
            op.pfnOurs(&pp, &sopOurs);
            pfnOrig(&pp, &sopOrig);
            if (!SameBits(dstOurs, dstOrig, sizeof(dstOurs)))
            {
                printf("  FAILED %s (width %u, x %u, y %u, dither %u)\n", op.name, pp.width, pp.x, pp.y, pp.fDither);
                for (UINT i = 0; i < sizeof(dstOurs); ++i)
                {
                    if (dstOurs[i] != dstOrig[i])
                    {
                        printf("    first difference at byte %u: 0x%02X vs 0x%02X\n", i, dstOurs[i], dstOrig[i]);
                        break;
                    }
                }
                ++g_cFailures;
                if (--cFailures <= 0)
                    break;
            }
        }
    }
}

TEST(Diff_ScanOperatorSelectors)
{
    typedef ScanOpFunc (*PFNSELECTM)(int);
    typedef ScanOpFunc (*PFNSELECTD)(DXGI_FORMAT);
    PFNSELECTM pfnCopyM = Orig<PFNSELECTM>(0x7FF4E169E7C);
    PFNSELECTD pfnCopyD = Orig<PFNSELECTD>(0x7FF4E10D9F4);
    PFNSELECTM pfnToM = Orig<PFNSELECTM>(0x7FF4E169D24);
    PFNSELECTD pfnToD = Orig<PFNSELECTD>(0x7FF4E169CE4);
    PFNSELECTM pfnFromM = Orig<PFNSELECTM>(0x7FF4E169BD4);
    PFNSELECTD pfnFromD = Orig<PFNSELECTD>(0x7FF4E169B94);
    if (!pfnCopyM)
        return;

    for (int f = -2; f < 120; ++f)
    {
        MilPixelFormat::Enum format = (MilPixelFormat::Enum)f;
        CHECK(SameOperator(GetOp_Copy(format), OrigEa(pfnCopyM(f))));
        CHECK(SameOperator(GetOp_ConvertFormat_ToInterchange(format), OrigEa(pfnToM(f))));
        CHECK(SameOperator(GetOp_ConvertFormat_InterchangeToNonHalftoned(format), OrigEa(pfnFromM(f))));
        DXGI_FORMAT dxgi = (DXGI_FORMAT)f;
        CHECK(SameOperator(GetOp_Copy(dxgi), OrigEa(pfnCopyD(dxgi))));
        CHECK(SameOperator(GetOp_ConvertFormat_ToInterchange(dxgi), OrigEa(pfnToD(dxgi))));
        CHECK(SameOperator(GetOp_ConvertFormat_InterchangeToNonHalftoned(dxgi), OrigEa(pfnFromD(dxgi))));
    }
}

TEST(Diff_UnalignedScanlines)
{
    typedef void (*PFNSCAN)(BYTE *, const BYTE *, UINT, UINT);
    PFNSCAN pfnRead = Orig<PFNSCAN>(0x7FF4E168110);
    PFNSCAN pfnWrite = Orig<PFNSCAN>(0x7FF4E1681A8);
    if (!pfnRead)
        return;

    TestRandom rnd;
    BYTE src[80], dstOurs[80], dstOrig[80];
    for (int iter = 0; iter < 20000; ++iter)
    {
        UINT cBits = rnd.NextUInt(8 * 64);
        UINT offset = 1 + rnd.NextUInt(7);
        for (BYTE &b : src)
            b = (BYTE)rnd.Next();
        for (BYTE &b : dstOurs)
            b = (BYTE)rnd.Next();
        memcpy(dstOrig, dstOurs, sizeof(dstOrig));
        ReadUnalignedScanline(dstOurs, src, cBits, offset);
        pfnRead(dstOrig, src, cBits, offset);
        CHECK_SAME(dstOurs, dstOrig);

        memcpy(dstOrig, dstOurs, sizeof(dstOrig));
        WriteUnalignedScanline(dstOurs, src, cBits, offset);
        pfnWrite(dstOrig, src, cBits, offset);
        CHECK_SAME(dstOurs, dstOrig);
    }
}

TEST(Diff_ColorConversions)
{
    typedef UINT (*PFNUINT)(UINT);
    typedef void (*PFNCOLOR)(D3DCOLORVALUE *);
    typedef void (*PFNCLAMP)(const D3DCOLORVALUE *, D3DCOLORVALUE &);
    typedef float (*PFNTOFLOAT)(WORD);
    typedef WORD (*PFNTOWORD)(float);
    typedef UINT (*PFNCOLORTOB)(const D3DCOLORVALUE *);
    typedef D3DCOLORVALUE (*PFNCOLORTOF)(const D3DCOLORVALUE *);
    typedef void (*PFNBTOCOLOR)(UINT, D3DCOLORVALUE &);
    PFNUINT pfnPremultiply = Orig<PFNUINT>(0x7FF4E16B9A0);
    PFNUINT pfnUnpremultiply = Orig<PFNUINT>(0x7FF4E16B914);
    PFNCOLOR pfnPremultiplyF = Orig<PFNCOLOR>(0x7FF4E0EBE9C);
    PFNCOLOR pfnUnpremultiplyF = Orig<PFNCOLOR>(0x7FF4E16BA0C);
    PFNCLAMP pfnClamp = Orig<PFNCLAMP>(0x7FF4E17378C);
    PFNTOFLOAT pfnToFloat = Orig<PFNTOFLOAT>(0x7FF4E16BBCC);
    PFNTOWORD pfnToWord = Orig<PFNTOWORD>(0x7FF4E16BC30);
    PFNCOLORTOB pfnToB = Orig<PFNCOLORTOB>(0x7FF4E16BA4C);
    PFNCOLORTOF pfnToF = Orig<PFNCOLORTOF>(0x7FF4E0B9F6C);
    PFNCOLORTOB pfnToPB = Orig<PFNCOLORTOB>(0x7FF4E0D81B0);
    PFNCOLORTOF pfnToPF = Orig<PFNCOLORTOF>(0x7FF4E0EC258);
    PFNBTOCOLOR pfnBToScRGB = Orig<PFNBTOCOLOR>(0x7FF4E0E7524);
    PFNBTOCOLOR pfnBToSRGB = Orig<PFNBTOCOLOR>(0x7FF4E16BDA0);
    if (!pfnPremultiply)
        return;

    for (UINT v = 0; v < 0x10000; ++v)
    {
        float fOurs = Convert_sRGB_UINT16_To_scRGB_float((WORD)v), fOrig = pfnToFloat((WORD)v);
        CHECK_SAME(fOurs, fOrig);
    }

    TestRandom rnd;
    int cFailures = 8;
    for (int iter = 0; iter < 400000; ++iter)
    {
        UINT argb = (UINT)rnd.Next();
        if (iter < 0x10000)
            argb = (argb & 0x00FF00FF) | ((UINT)(iter & 0xFF) << 8) | ((UINT)(iter >> 8) << 24);
        UINT uOurs = Premultiply(argb), uOrig = pfnPremultiply(argb);
        CHECK_SAME_LIMITED(uOurs, uOrig, cFailures);
        uOurs = Unpremultiply(argb);
        uOrig = pfnUnpremultiply(argb);
        CHECK_SAME_LIMITED(uOurs, uOrig, cFailures);

        D3DCOLORVALUE cOurs, cOrig;
        Convert_MilColorB_sRGB_To_MilColorF_scRGB(argb, cOurs);
        pfnBToScRGB(argb, cOrig);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
        Convert_MilColorB_sRGB_To_MilColorF_sRGB(argb, cOurs);
        pfnBToSRGB(argb, cOrig);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);

        // Colours: mostly 0..1.2, with the specials of NextFloat.
        D3DCOLORVALUE color;
        FillFloats(rnd, &color.r, 4);
        if (rnd.NextUInt(4) == 0)
            color.a = rnd.NextFloat();
        float f = color.r;
        WORD wOurs = Convert_scRGB_float_To_sRGB_UINT16(f), wOrig = pfnToWord(f);
        CHECK_SAME_LIMITED(wOurs, wOrig, cFailures);

        cOurs = color;
        cOrig = color;
        Premultiply(&cOurs);
        pfnPremultiplyF(&cOrig);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
        cOurs = color;
        cOrig = color;
        Unpremultiply(&cOurs);
        pfnUnpremultiplyF(&cOrig);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
        ClampAndPremultiply(&color, cOurs);
        pfnClamp(&color, cOrig);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);

        uOurs = Convert_MilColorF_scRGB_To_MilColorB_sRGB(&color);
        uOrig = pfnToB(&color);
        CHECK_SAME_LIMITED(uOurs, uOrig, cFailures);
        uOurs = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&color);
        uOrig = pfnToPB(&color);
        CHECK_SAME_LIMITED(uOurs, uOrig, cFailures);
        cOurs = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&color);
        cOrig = pfnToF(&color);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
        cOurs = Convert_MilColorF_scRGB_To_Premultiplied_MilColorF_sRGB(&color);
        cOrig = pfnToPF(&color);
        CHECK_SAME_LIMITED(cOurs, cOrig, cFailures);
    }

    // Every float step of the 16-bit encoder's range.
    for (UINT i = 0; i <= 0x100000; ++i)
    {
        float f = (float)i / 1048576.0f * 1.01f;
        WORD wOurs = Convert_scRGB_float_To_sRGB_UINT16(f), wOrig = pfnToWord(f);
        CHECK_SAME_LIMITED(wOurs, wOrig, cFailures);
    }
}

TEST(Diff_CloneColorPaletteResize)
{
    typedef ColorPalette *(*PFNCLONE)(const ColorPalette *, UINT, UINT);
    PFNCLONE pfnClone = Orig<PFNCLONE>(0x7FF4E169F30);
    if (!pfnClone)
        return;

    struct
    {
        UINT Flags, Count, Entries[16];
    } palette = { 3, 5, { 1, 2, 3, 4, 5 } };
    for (UINT cNew = 0; cNew < 16; ++cNew)
    {
        ColorPalette *pOurs = CloneColorPaletteResize(reinterpret_cast<ColorPalette *>(&palette), cNew);
        ColorPalette *pOrig = pfnClone(reinterpret_cast<ColorPalette *>(&palette), cNew, 0xFF000000);
        CHECK_EQ(pOurs == nullptr, pOrig == nullptr);
        if (pOurs && pOrig)
        {
            CHECK_EQ(pOurs->Count, cNew);
            CHECK(SameBits(pOurs, pOrig, 8 + 4 * cNew));
        }
        GpFree(pOurs);
        GpFree(pOrig);
    }
}

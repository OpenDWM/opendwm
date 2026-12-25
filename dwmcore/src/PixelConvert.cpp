// Globals.md section 4: the scan-line operators and their selectors. The halftoner's palette operators (StandardDither,
// ErrorDiffusion, ...) are in CHalftone.cpp, the scalar colour conversions in ColorConvert.cpp.
//
// Every operator converts pPP->width pixels from pSOP->pvSrc to pSOP->pvDest. 32bppARGB is B, G, R, A in memory (the
// packed 0xAARRGGBB of a little-endian UINT), 64bppARGB the same order in WORDs, 128bppABGR four floats R, G, B, A.

#include "PixelConvert.h"
#include "CFloat16.h"
#include "Instrumentation.h"
#include "WPF.h"

// 0x7FF4E1923D0..0x7FF4E1923D8 (.data)
float c_rWeightRed = 0.299f;
float c_rWeightGreen = 0.587f;
float c_rWeightBlue = 0.114f;

bool CCPUInfo::m_fHasMMX = false;

#include "ImagingTables.inc"

const float GammaLUT_sRGB_to_scRGB[256] = { GAMMALUT_SRGB_TO_SCRGB_DATA };     // 0x7FF4E17F180
const BYTE GammaLUT_scRGB_to_sRGB[3355] = { GAMMALUT_SCRGB_TO_SRGB_DATA };     // 0x7FF4E17B540
const UINT UnpremultiplyTable[256] = { UNPREMULTIPLYTABLE_DATA };               // 0x7FF4E180EC0

static const UINT s_rgDitherValues5[33] = { DITHER_VALUES5_DATA };              // 0x7FF4E1812F0
static const UINT s_rgDitherValues6[65] = { DITHER_VALUES6_DATA };              // 0x7FF4E181380
static const UINT s_rgDitherThresholdsR[16] = { DITHER_THRESHOLDS_R_DATA };     // 0x7FF4E1814C0
static const UINT s_rgDitherThresholdsG555[16] = { DITHER_THRESHOLDS_G555_DATA };   // 0x7FF4E181500
static const UINT s_rgDitherThresholdsG565[16] = { DITHER_THRESHOLDS_G565_DATA };   // 0x7FF4E181540
static const UINT s_rgDitherThresholdsB[16] = { DITHER_THRESHOLDS_B_DATA };     // 0x7FF4E181580

// The palette of the indexed formats (Convert_1/2/4/8_32bppARGB): pSOP->pData points at the ColorPalette pointer.
static const ColorPalette *OpPalette(const ScanOpParams *pSOP)
{
    return *reinterpret_cast<const ColorPalette *const *>(pSOP->pData);
}

// The sRGB byte of a linear value through GammaLUT_scRGB_to_sRGB (NaN and values <= 0 give 0, values >= 1 give 255).
static BYTE LinearToSRGBByte(float v)
{
    if (!(v > 0.0f))
        return 0;
    if (!(1.0f > v))
        return 0xFF;
    return GammaLUT_scRGB_to_sRGB[(UINT)(__int64)floor((double)(v * 3354.0f) + 0.5)];
}

// ---- Copies ----------------------------------------------------------------------------------------------------------

// 0x7FF4E16B620 Copy_1
void Copy_1(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, (pPP->width + 7) >> 3);
}

// 0x7FF4E16B644 Copy_4
void Copy_4(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, (4 * pPP->width + 4) >> 3);
}

// 0x7FF4E16B668 Copy_8
void Copy_8(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, pPP->width);
}

// 0x7FF4E16B684 Copy_16
void Copy_16(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, 2 * pPP->width);
}

// 0x7FF4E16B6A0 Copy_24
void Copy_24(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, 3 * pPP->width);
}

// 0x7FF4E10CF90 Copy_32
void Copy_32(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
        *pDst++ = *pSrc++;
}

// 0x7FF4E16B6BC Copy_48
void Copy_48(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, 6 * pPP->width);
}

// 0x7FF4E16B6DC Copy_64
void Copy_64(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT64 *pSrc = static_cast<const UINT64 *>(pSOP->pvSrc);
    UINT64 *pDst = static_cast<UINT64 *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
        *pDst++ = *pSrc++;
}

// 0x7FF4E16B708 Copy_128
void Copy_128(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    memcpy(pSOP->pvDest, pSOP->pvSrc, 16 * (size_t)pPP->width);
}

// ---- Unaligned scan lines --------------------------------------------------------------------------------------------

// 0x7FF4E168110 ReadUnalignedScanline
// Copies cBits bits that start bitOffset bits into pSrc[0] to a byte-aligned pDst; the bits of the last byte past cBits
// keep pDst's value.
void ReadUnalignedScanline(BYTE *pDst, const BYTE *pSrc, UINT cBits, UINT bitOffset)
{
    UINT shiftRight = 8 - bitOffset;
    for (UINT cBytes = cBits >> 3; cBytes; --cBytes)
    {
        *pDst++ = (BYTE)((pSrc[1] >> shiftRight) | (pSrc[0] << bitOffset));
        ++pSrc;
    }
    UINT cTail = cBits & 7;
    if (cTail)
    {
        BYTE b = (BYTE)(*pSrc << bitOffset);
        if (cTail > shiftRight)
            b |= (BYTE)(pSrc[1] >> shiftRight);
        *pDst = (BYTE)((~(0xFF >> cTail) & b) | (*pDst & (0xFF >> cTail)));
    }
}

// 0x7FF4E1681A8 WriteUnalignedScanline
// The inverse: writes cBits bits of pSrc to pDst starting bitOffset bits into pDst[0], keeping the other bits of the first
// and last bytes.
void WriteUnalignedScanline(BYTE *pDst, const BYTE *pSrc, UINT cBits, UINT bitOffset)
{
    UINT shiftLeft = 8 - bitOffset;
    if (cBits < shiftLeft)
    {
        BYTE mask = (BYTE)(((BYTE)(0xFF >> bitOffset) >> cBits) ^ (0xFF >> bitOffset));
        *pDst = (BYTE)((*pDst & ~mask) | (mask & (*pSrc >> bitOffset)));
        return;
    }

    UINT cBytes = (cBits - shiftLeft) >> 3;
    *pDst = (BYTE)((*pSrc >> bitOffset) | (*pDst & ~(0xFF >> bitOffset)));
    BYTE *p = pDst + 1;
    for (; cBytes; --cBytes)
    {
        BYTE next = pSrc[1];
        BYTE b = (BYTE)(*pSrc++ << shiftLeft);
        *p++ = (BYTE)((next >> bitOffset) | b);
    }
    UINT cTail = (cBits - shiftLeft) & 7;
    if (cTail)
    {
        BYTE b = (BYTE)(*pSrc << shiftLeft);
        if (cTail > bitOffset)
            b |= (BYTE)(pSrc[1] >> bitOffset);
        *p = (BYTE)((~(0xFF >> cTail) & b) | (*p & (0xFF >> cTail)));
    }
}

// ---- Indexed and gray formats ----------------------------------------------------------------------------------------

// 0x7FF4E16828C Quantize_8_4
// Packs 8-bit indices into nibbles (high nibble first); an odd last index goes into the high nibble of the last byte.
void Quantize_8_4(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    UINT width = pPP->width;
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = width >> 1; i; --i)
    {
        *pDst++ = (BYTE)((pSrc[0] << 4) | (pSrc[1] & 0xF));
        pSrc += 2;
    }
    if (width & 1)
        *pDst = (BYTE)((*pSrc << 4) | (*pDst & 0xF));
}

// 0x7FF4E1682E0 Quantize_8_2
void Quantize_8_2(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    int shift = 6;
    for (UINT i = pPP->width; i; --i)
    {
        *pDst &= (BYTE)~(3 << shift);
        *pDst = (BYTE)(*pDst | (*pSrc++ << shift));
        shift -= 2;
        if (shift < 0)
        {
            shift = 6;
            ++pDst;
        }
    }
}

// 0x7FF4E168330 Quantize_8_1
// Index 1 sets the bit, any other index clears it.
void Quantize_8_1(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    BYTE mask = 0x80;
    for (UINT i = pPP->width; i; --i)
    {
        if (*pSrc == 1)
            *pDst |= mask;
        else
            *pDst &= (BYTE)~mask;
        ++pSrc;
        mask >>= 1;
        if (!mask)
        {
            mask = 0x80;
            ++pDst;
        }
    }
}

// The luminance of B, G, R bytes, rounded: floor(G*wG + B*wB + R*wR + 0.5), summed in float, rounded in double.
static BYTE GrayFromBGR(const BYTE *p)
{
    return (BYTE)(int)floor((double)((float)p[1] * c_rWeightGreen + (float)p[0] * c_rWeightBlue +
                                     (float)p[2] * c_rWeightRed) + 0.5);
}

// 0x7FF4E168370 Convert_32bppARGB_8Gray
void Convert_32bppARGB_8Gray(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = GrayFromBGR(pSrc);
        pSrc += 4;
    }
}

// 0x7FF4E16840C Convert_32bppARGB_Grayscale
void Convert_32bppARGB_Grayscale(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        BYTE y = GrayFromBGR(pSrc);
        pDst[3] = pSrc[3];
        pDst[2] = y;
        pDst[1] = y;
        pDst[0] = y;
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E1684B8 Convert_4Gray_32bppARGB
void Convert_4Gray_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    UINT count = pPP->width;
    while (count)
    {
        BYTE b = *pSrc++;
        BYTE y = (BYTE)(17 * (b >> 4));
        pDst[3] = 0xFF;
        pDst[0] = y;
        pDst[1] = y;
        pDst[2] = y;
        if (--count == 0)
            break;
        y = (BYTE)(17 * (b & 0xF));
        pDst[7] = 0xFF;
        pDst[4] = y;
        pDst[5] = y;
        pDst[6] = y;
        pDst += 8;
        --count;
    }
}

// 0x7FF4E16851C Convert_2Gray_32bppARGB
void Convert_2Gray_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    UINT count = pPP->width;
    while (count)
    {
        BYTE b = *pSrc++;
        UINT n = count > 4 ? 4 : count;
        count -= n;
        do
        {
            BYTE y = (BYTE)(85 * (b >> 6));
            b = (BYTE)(b << 2);
            pDst[3] = 0xFF;
            pDst[0] = y;
            pDst[1] = y;
            pDst[2] = y;
            pDst += 4;
        } while (--n);
    }
}

// 0x7FF4E168584 Convert_8Gray_32bppARGB
void Convert_8Gray_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        BYTE y = *pSrc++;
        pDst[3] = 0xFF;
        pDst[0] = y;
        pDst[1] = y;
        pDst[2] = y;
        pDst += 4;
    }
}

// 0x7FF4E16A028 Convert_1_32bppARGB
// The palette's entries 0 and 1, most significant bit first.
void Convert_1_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const ColorPalette *pPalette = OpPalette(pSOP);
    UINT color0 = pPalette->Entries[0];
    UINT color1 = pPalette->Entries[1];
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    UINT count = pPP->width;
    while (count)
    {
        BYTE b = *pSrc++;
        UINT n = count > 8 ? 8 : count;
        count -= n;
        do
        {
            *pDst++ = (b & 0x80) ? color1 : color0;
            b = (BYTE)(b << 1);
        } while (--n);
    }
}

// 0x7FF4E16A09C Convert_1BW_32bppARGB
// Set bits are white, clear bits black.
void Convert_1BW_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    UINT count = pPP->width;
    while (count)
    {
        UINT b = *pSrc++;
        UINT n = count > 8 ? 8 : count;
        count -= n;
        do
        {
            *pDst++ = (b & 0x80) ? 0xFFFFFFFF : 0xFF000000;
            b *= 2;
        } while (--n);
    }
}

// 0x7FF4E16A164 Convert_2_32bppARGB
void Convert_2_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const ColorPalette *pPalette = OpPalette(pSOP);
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    UINT count = pPP->width;
    while (count)
    {
        BYTE b = *pSrc++;
        UINT n = count > 4 ? 4 : count;
        count -= n;
        do
        {
            *pDst++ = pPalette->Entries[b >> 6];
            b = (BYTE)(b << 2);
        } while (--n);
    }
}

// 0x7FF4E16A104 Convert_4_32bppARGB
void Convert_4_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const ColorPalette *pPalette = OpPalette(pSOP);
    UINT width = pPP->width;
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = width >> 1; i; --i)
    {
        BYTE b = *pSrc++;
        pDst[0] = pPalette->Entries[b >> 4];
        pDst[1] = pPalette->Entries[b & 0xF];
        pDst += 2;
    }
    if (width & 1)
        *pDst = pPalette->Entries[*pSrc >> 4];
}

// 0x7FF4E16A1D0 Convert_8_32bppARGB
void Convert_8_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const ColorPalette *pPalette = OpPalette(pSOP);
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
        *pDst++ = pPalette->Entries[*pSrc++];
}

// ---- 16, 24 and 48 bpp -----------------------------------------------------------------------------------------------

// 0x7FF4E16A208 Convert_555_32bppARGB
// Each 5-bit channel c becomes (c << 3) | (c >> 2).
void Convert_555_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        UINT b = p & 0x1F, g = (p >> 5) & 0x1F, r = (p >> 10) & 0x1F;
        *pDst++ = 0xFF000000 | (((r << 3) | (r >> 2)) << 16) | (((g << 3) | (g >> 2)) << 8) | ((b << 3) | (b >> 2));
    }
}

// 0x7FF4E16A278 Convert_565_32bppARGB
// The 5-bit channels as in 555, the 6-bit green as (g << 2) | (g >> 4).
void Convert_565_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        UINT b = p & 0x1F, g = (p >> 5) & 0x3F, r = p >> 11;
        *pDst++ = 0xFF000000 | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
    }
}

// 0x7FF4E16A2E4 Convert_24_32bppARGB
void Convert_24_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = 0xFF000000 | ((UINT)pSrc[2] << 16) | ((UINT)pSrc[1] << 8) | pSrc[0];
        pSrc += 3;
    }
}

// 0x7FF4E16A328 Convert_24BGR_32bppARGB
void Convert_24BGR_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = 0xFF000000 | ((UINT)pSrc[0] << 16) | ((UINT)pSrc[1] << 8) | pSrc[2];
        pSrc += 3;
    }
}

// 0x7FF4E16A36C Convert_48_64bppARGB
// The three WORDs unchanged (no swap), alpha 0xFFFF.
void Convert_48_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pDst[3] = 0xFFFF;
        pSrc += 3;
        pDst += 4;
    }
}

// 0x7FF4E16A3C0 Convert_16bppGray_64bppARGB
void Convert_16bppGray_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        WORD y = *pSrc++;
        pDst[0] = y;
        pDst[1] = y;
        pDst[2] = y;
        pDst[3] = 0xFFFF;
        pDst += 4;
    }
}

// A 10-bit channel widened to 16 bits: (c << 6) | (c >> 4).
static WORD Widen10(UINT bits)
{
    return (WORD)((WORD)(bits << 6) ^ ((bits >> 4) & 0x3F));
}

// 0x7FF4E16A408 Convert_32bppRGB101010_64bppARGB
// The channels from the low bits up go to WORDs 0, 1, 2; alpha 0xFFFF.
void Convert_32bppRGB101010_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        pDst[0] = Widen10(p);
        pDst[1] = Widen10(p >> 10);
        pDst[2] = Widen10(p >> 20);
        pDst[3] = 0xFFFF;
        pDst += 4;
    }
}

// 0x7FF4E16A69C Convert_32bppABGR2101010_64bppABGR
// As above, with the 2-bit alpha widened by 0x5555.
void Convert_32bppABGR2101010_64bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        pDst[0] = Widen10(p);
        pDst[1] = Widen10(p >> 10);
        pDst[2] = Widen10(p >> 20);
        pDst[3] = (WORD)(0x5555 * ((p >> 30) & 3));
        pDst += 4;
    }
}

// 0x7FF4E16A728 Convert_64bppABGR_32bppABGR2101010
void Convert_64bppABGR_32bppABGR2101010(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT high = (((UINT)pSrc[3] & 0xC000) << 12) | ((UINT)pSrc[1] & 0xFFC0) | (((UINT)pSrc[2] & 0xFFC0) << 10);
        *pDst++ = ((UINT)pSrc[0] >> 6) | (high << 4);
        pSrc += 4;
    }
}

// 0x7FF4E16A488 Convert_64bppARGB_48bppRGB
void Convert_64bppARGB_48bppRGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pSrc += 4;
        pDst += 3;
    }
}

// 0x7FF4E16A4C8 Convert_48bppRGB_64bppARGB
void Convert_48bppRGB_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pDst[3] = 0xFFFF;
        pSrc += 3;
        pDst += 4;
    }
}

// 0x7FF4E16A514 Convert_32bppARGB_64bppARGB
// Bytes B, G, R, A to WORDs R, G, B, A (x 257): the "64bppARGB" interchange is RGBA in memory.
void Convert_32bppARGB_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = (WORD)(257 * pSrc[2]);
        pDst[1] = (WORD)(257 * pSrc[1]);
        pDst[2] = (WORD)(257 * pSrc[0]);
        pDst[3] = (WORD)(257 * pSrc[3]);
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16A784 Convert_32bppARGB_64bppABGR
// The same conversion as Convert_32bppARGB_64bppARGB.
void Convert_32bppARGB_64bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    Convert_32bppARGB_64bppARGB(pPP, pSOP);
}

// 0x7FF4E16A574 Convert_64bppARGB_32bppARGB
// The high bytes of WORDs 2, 1, 0, 3.
void Convert_64bppARGB_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[5];
        pDst[1] = pSrc[3];
        pDst[2] = pSrc[1];
        pDst[3] = pSrc[7];
        pSrc += 8;
        pDst += 4;
    }
}

// 0x7FF4E16A9AC Convert_64bppABGR_32bppARGB
// The same result as Convert_64bppARGB_32bppARGB.
void Convert_64bppABGR_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = ((UINT)pSrc[2] >> 8) | (((UINT)pSrc[3] & 0xFF00) << 16) | ((UINT)pSrc[1] & 0xFF00) |
                  (((UINT)pSrc[0] & 0xFF00) << 8);
        pSrc += 4;
    }
}

// 0x7FF4E16A5B8 Convert_32bppCMYK_64bppARGB
// (255 - K) * (255 - C/M/Y) * 0x2041 >> 16 for WORDs 0..2 (bytes 2, 1, 0 of the source). The alpha WORD is 0x2000, as in
// the original.
void Convert_32bppCMYK_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT k = 255 - pSrc[3];
        pDst[0] = (WORD)((0x2041 * ((255 - (UINT)pSrc[2]) * k)) >> 16);
        pDst[1] = (WORD)((0x2041 * ((255 - (UINT)pSrc[1]) * k)) >> 16);
        pDst[2] = (WORD)((0x2041 * ((255 - (UINT)pSrc[0]) * k)) >> 16);
        pDst[3] = 0x2000;
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16A654 Convert_32bppABGR_32bppARGB
// Swaps bytes 0 and 2.
void Convert_32bppABGR_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = pSrc[2] | ((UINT)pSrc[1] << 8) | ((UINT)pSrc[0] << 16) | ((UINT)pSrc[3] << 24);
        pSrc += 4;
    }
}

// 0x7FF4E16A7EC Convert_64bppABGRFloat_128bppABGR
void Convert_64bppABGRFloat_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const CFloat16 *pSrc = static_cast<const CFloat16 *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[0];
        pDst[1] = pSrc[1];
        pDst[2] = pSrc[2];
        pDst[3] = pSrc[3];
        pSrc += 4;
        pDst += 4;
    }
}

// A float to half, saturating magnitudes above 65520 (including infinities and NaN) to 0x7FFF with the sign.
static WORD FloatToHalfSaturate(const UINT *pBits)
{
    if ((*pBits & 0x7FFFFFFF) <= 0x47FFEFFF)
    {
        float f;
        memcpy(&f, pBits, sizeof(f));
        return CFloat16(f).m_bits;
    }
    return (WORD)((*pBits >> 16) | 0x7FFF);
}

// 0x7FF4E16A864 Convert_128bppABGR_64bppABGRFloat
void Convert_128bppABGR_64bppABGRFloat(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = FloatToHalfSaturate(pSrc + 0);
        pDst[1] = FloatToHalfSaturate(pSrc + 1);
        pDst[2] = FloatToHalfSaturate(pSrc + 2);
        pDst[3] = FloatToHalfSaturate(pSrc + 3);
        pSrc += 4;
        pDst += 4;
    }
}

// ---- Gamma conversions -----------------------------------------------------------------------------------------------

// 0x7FF4E1685BC GammaConvert_128bppABGR_32bppARGB
// Linear R, G, B floats to sRGB bytes through the LUT; alpha floor(a * 255 + 0.5) clamped to 0..255.
void GammaConvert_128bppABGR_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = LinearToSRGBByte(pSrc[2]);
        pDst[1] = LinearToSRGBByte(pSrc[1]);
        pDst[2] = LinearToSRGBByte(pSrc[0]);
        int a = (int)floor((double)(pSrc[3] * 255.0f) + 0.5);
        pDst[3] = a <= 255 ? (BYTE)(a >= 0 ? a : 0) : 0xFF;
        pDst += 4;
        pSrc += 4;
    }
}

// 0x7FF4E168734 GammaConvert_32bppARGB_128bppABGR
void GammaConvert_32bppARGB_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const BYTE *pSrc = static_cast<const BYTE *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[2] = GammaLUT_sRGB_to_scRGB[pSrc[0]] / 255.0f;
        pDst[1] = GammaLUT_sRGB_to_scRGB[pSrc[1]] / 255.0f;
        pDst[0] = GammaLUT_sRGB_to_scRGB[pSrc[2]] / 255.0f;
        pDst[3] = (float)pSrc[3] / 255.0f;
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16AA00 GammaConvert_16bppGrayInt_128bppABGR
void GammaConvert_16bppGrayInt_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[3] = 1.0f;
        float y = Convert_sRGB_UINT16_To_scRGB_float(*pSrc++);
        pDst[0] = y;
        pDst[1] = y;
        pDst[2] = y;
        pDst += 4;
    }
}

// 0x7FF4E16AA50 GammaConvert_32bppGrayFloat_128bppABGR
// The gray float is already linear: copied to R, G, B with alpha 1.
void GammaConvert_32bppGrayFloat_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[3] = 0x3F800000;
        UINT y = *pSrc++;
        pDst[0] = y;
        pDst[1] = y;
        pDst[2] = y;
        pDst += 4;
    }
}

// The luminance of linear R, G, B floats: G*wG + B*wB + R*wR.
static float GrayFromRGBFloat(const float *p)
{
    return p[1] * c_rWeightGreen + p[2] * c_rWeightBlue + p[0] * c_rWeightRed;
}

// 0x7FF4E16AA90 GammaConvert_128bppABGR_16bppGrayInt
void GammaConvert_128bppABGR_16bppGrayInt(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = Convert_scRGB_float_To_sRGB_UINT16(GrayFromRGBFloat(pSrc));
        pSrc += 4;
    }
}

// 0x7FF4E16AB08 GammaConvert_128bppABGR_32bppGrayFloat
// Clamped to 0..1 (NaN gives 1).
void GammaConvert_128bppABGR_32bppGrayFloat(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        float y = GrayFromRGBFloat(pSrc);
        if (!(1.0f > y))
            y = 1.0f;
        if (!(y > 0.0f))
            y = 0.0f;
        *pDst++ = y;
        pSrc += 4;
    }
}

// 0x7FF4E16AB7C GammaConvert_64bppARGB_128bppABGR
void GammaConvert_64bppARGB_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        float color[4];
        color[0] = Convert_sRGB_UINT16_To_scRGB_float(pSrc[0]);
        color[1] = Convert_sRGB_UINT16_To_scRGB_float(pSrc[1]);
        color[2] = Convert_sRGB_UINT16_To_scRGB_float(pSrc[2]);
        color[3] = (float)pSrc[3] / 65535.0f;
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16AC00 GammaConvert_128bppABGR_64bppARGB
// Alpha: a * 65535 + 0.5 truncated, 0 for NaN and values <= 0, 0xFFFF from 65535 up.
void GammaConvert_128bppABGR_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = Convert_scRGB_float_To_sRGB_UINT16(pSrc[0]);
        pDst[1] = Convert_scRGB_float_To_sRGB_UINT16(pSrc[1]);
        pDst[2] = Convert_scRGB_float_To_sRGB_UINT16(pSrc[2]);
        float a = pSrc[3] * 65535.0f + 0.5f;        // g_fTranslucent_Draw_Scale (0.5)
        if (a > 0.0f)
            pDst[3] = a < 65535.0f ? (WORD)(int)a : (WORD)0xFFFF;
        else
            pDst[3] = 0;
        pSrc += 4;
        pDst += 4;
    }
}

// ---- 16bpp dither and quantization -----------------------------------------------------------------------------------

// 0x7FF4E16ACBC Dither_32bppARGB_565
// With pPP->fDither, a 4x4 ordered dither: the threshold of cell (x & 3, y & 3) is added to each channel before it is
// truncated (the R and G thresholds are pre-shifted to their byte). Otherwise Quantize_32bppARGB_565.
void Dither_32bppARGB_565(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    if (!pPP->fDither)
    {
        Quantize_32bppARGB_565(pPP, pSOP);
        return;
    }

    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    UINT x = pPP->x;
    UINT row = 4 * (pPP->y & 3);
    UINT count = pPP->width;
    do
    {
        UINT t = row + (x & 3);
        ++x;
        UINT p = *pSrc++;
        UINT b = s_rgDitherValues5[(s_rgDitherThresholdsB[t] + (p & 0xFF)) >> 3];
        UINT r = s_rgDitherValues5[(s_rgDitherThresholdsR[t] + (p & 0xFF0000)) >> 19];
        UINT g = s_rgDitherValues6[(s_rgDitherThresholdsG565[t] + (p & 0xFF00)) >> 10];
        *pDst++ = (WORD)(b + 32 * (g + (r << 6)));
    } while (--count);
}

// 0x7FF4E16AD88 Dither_32bppARGB_555
void Dither_32bppARGB_555(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    if (!pPP->fDither)
    {
        Quantize_32bppARGB_555(pPP, pSOP);
        return;
    }

    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    UINT x = pPP->x;
    UINT row = 4 * (pPP->y & 3);
    UINT count = pPP->width;
    do
    {
        UINT t = row + (x & 3);
        ++x;
        UINT p = *pSrc++;
        UINT b = s_rgDitherValues5[(s_rgDitherThresholdsB[t] + (p & 0xFF)) >> 3];
        UINT r = s_rgDitherValues5[(s_rgDitherThresholdsR[t] + (p & 0xFF0000)) >> 19];
        UINT g = s_rgDitherValues5[(s_rgDitherThresholdsG555[t] + (p & 0xFF00)) >> 11];
        *pDst++ = (WORD)(b + 32 * (g + 32 * r));
    } while (--count);
}

// 0x7FF4E16AE54 Quantize_32bppARGB_555
void Quantize_32bppARGB_555(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        *pDst++ = (WORD)(((p >> 3) & 0x1F) | (((p >> 11) & 0x1F) << 5) | (((p >> 19) & 0x1F) << 10));
    }
}

// 0x7FF4E16AEA8 Quantize_32bppARGB_565
// The red channel keeps the alpha bits above it, which the WORD store drops.
void Quantize_32bppARGB_565(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        *pDst++ = (WORD)(((p >> 3) & 0x1F) | (32 * (((p >> 19) << 6) | ((p >> 10) & 0x3F))));
    }
}

// 0x7FF4E16AEF8 Quantize_32bppARGB_24
void Quantize_32bppARGB_24(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        pDst[0] = (BYTE)p;
        pDst[2] = (BYTE)(p >> 16);
        pDst[1] = (BYTE)(p >> 8);
        pDst += 3;
    }
}

// 0x7FF4E16AF34 Quantize_32bppARGB_24BGR
void Quantize_32bppARGB_24BGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        pDst[2] = (BYTE)p;
        pDst[0] = (BYTE)(p >> 16);
        pDst[1] = (BYTE)(p >> 8);
        pDst += 3;
    }
}

// 0x7FF4E16AF70 Quantize_32bppARGB_32RGB
void Quantize_32bppARGB_32RGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
        *pDst++ = *pSrc++ | 0xFF000000;
}

// 0x7FF4E16AFA0 Quantize_64bppARGB_48
void Quantize_64bppARGB_48(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        pDst[0] = pSrc[0];
        pDst[2] = pSrc[2];
        pDst[1] = pSrc[1];
        pSrc += 4;
        pDst += 3;
    }
}

// 0x7FF4E16AFE0 Quantize_64bppARGB_16bppGray
// WORD 0 weighs as blue, WORD 2 as red; truncated, not rounded.
void Quantize_64bppARGB_16bppGray(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        *pDst++ = (WORD)(__int64)((float)pSrc[1] * c_rWeightGreen + (float)pSrc[0] * c_rWeightBlue +
                              (float)pSrc[2] * c_rWeightRed);
        pSrc += 4;
    }
}

// 0x7FF4E16B058 Quantize_128bppABGR_128RGB
void Quantize_128bppABGR_128RGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT color[4];
        memcpy(color, pSrc, sizeof(color));
        color[3] = 0x3F800000;
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// A float channel to 10 bits: floor(v * 1023 + 0.5) clamped to 0..1023.
static UINT FloatTo10(float v)
{
    int c = (int)floor((double)(v * 1023.0f) + 0.5);
    if (c < 0)
        return 0;
    return c > 1023 ? 1023 : (UINT)c;
}

// 0x7FF4E16B0A4 Quantize_128bppABGR_32bppRGB101010
// R in bits 20..29, G in 10..19, B in 0..9, and the top two bits set.
void Quantize_128bppABGR_32bppRGB101010(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        float color[4];
        memcpy(color, pSrc, sizeof(color));
        UINT r = FloatTo10(color[0]);
        UINT g = FloatTo10(color[1]);
        UINT b = FloatTo10(color[2]);
        *pDst++ = b | ((g | ((r | 0xFFFFFC00) << 10)) << 10);
        pSrc += 4;
    }
}

// One CMYK ink from a 16-bit channel times alpha: ~((c*a - (c*a >> 8)) >> 18) as a byte, ink 0 from c*a >= 2^26.
static BYTE InkFromChannel(UINT product)
{
    BYTE v = product >= 0x4000000 ? (BYTE)0xFF : (BYTE)((product - (product >> 8)) >> 18);
    return (BYTE)~v;
}

// 0x7FF4E16B1C0 Quantize_64bppARGB_32bppCMYK
// K is 0; byte 0 (cyan, from WORD 2) is off by 4 (~v + 4 instead of ~v). The original never advances the destination:
// every pixel is written to the first four bytes, so only the last pixel survives. Both kept (Globals.md 4.4).
void Quantize_64bppARGB_32bppCMYK(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    BYTE *pDst = static_cast<BYTE *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT a = pSrc[3];
        pDst[3] = 0;
        pDst[1] = InkFromChannel(a * pSrc[1]);
        pDst[2] = InkFromChannel(a * pSrc[0]);
        pDst[0] = (BYTE)(InkFromChannel(a * pSrc[2]) + 4);
        pSrc += 4;
    }
}

// ---- Alpha ----------------------------------------------------------------------------------------------------------

// 0x7FF4E16B2A4 AlphaDivide_32bppPARGB
void AlphaDivide_32bppPARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        if ((p >> 24) != 0xFF)
            p = (p >> 24) ? Unpremultiply(p) : 0;
        *pDst++ = p;
    }
}

// 0x7FF4E16B300 AlphaMultiply_32bppARGB
// The same rounding as Premultiply(UINT), inlined.
void AlphaMultiply_32bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const UINT *pSrc = static_cast<const UINT *>(pSOP->pvSrc);
    UINT *pDst = static_cast<UINT *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        UINT p = *pSrc++;
        UINT alpha = p & 0xFF000000;
        if (alpha != 0xFF000000)
            p = alpha ? Premultiply(p) : 0;
        *pDst++ = p;
    }
}

// 0x7FF4E16B398 AlphaDivide_64bppPARGB
// Each colour WORD becomes min((c << 16) / a, 0xFFFF).
void AlphaDivide_64bppPARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        WORD color[4];
        memcpy(color, pSrc, sizeof(color));
        UINT a = color[3];
        if (a != 0xFFFF)
        {
            if (a)
            {
                for (int c = 2; c >= 0; --c)
                {
                    UINT v = ((UINT)color[c] << 16) / a;
                    color[c] = v > 0xFFFF ? (WORD)0xFFFF : (WORD)v;
                }
            }
            else
            {
                memset(color, 0, sizeof(color));
            }
        }
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16B44C AlphaMultiply_64bppARGB
// Each colour WORD becomes (c * a) >> 16.
void AlphaMultiply_64bppARGB(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const WORD *pSrc = static_cast<const WORD *>(pSOP->pvSrc);
    WORD *pDst = static_cast<WORD *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        WORD color[4];
        memcpy(color, pSrc, sizeof(color));
        UINT a = color[3];
        if (a != 0xFFFF)
        {
            if (a)
            {
                color[2] = (WORD)((a * color[2]) >> 16);
                color[1] = (WORD)((a * color[1]) >> 16);
                color[0] = (WORD)((a * color[0]) >> 16);
            }
            else
            {
                memset(color, 0, sizeof(color));
            }
        }
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16B4D8 AlphaDivide_128bppPABGR
// Multiplies by 1/a (computed in float); a == 1 is copied, a == 0 gives transparent black (alpha 0 kept).
void AlphaDivide_128bppPABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        float color[4];
        memcpy(color, pSrc, sizeof(color));
        if (color[3] != 1.0f)
        {
            if (color[3] == 0.0f)
            {
                color[0] = color[1] = color[2] = 0.0f;
            }
            else
            {
                float rcp = 1.0f / color[3];
                color[0] = color[0] * rcp;
                color[1] = color[1] * rcp;
                color[2] = color[2] * rcp;
            }
        }
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// 0x7FF4E16B584 AlphaMultiply_128bppABGR
void AlphaMultiply_128bppABGR(const PipelineParams *pPP, const ScanOpParams *pSOP)
{
    const float *pSrc = static_cast<const float *>(pSOP->pvSrc);
    float *pDst = static_cast<float *>(pSOP->pvDest);
    for (UINT i = pPP->width; i; --i)
    {
        float color[4];
        memcpy(color, pSrc, sizeof(color));
        if (color[3] != 1.0f)
        {
            if (color[3] == 0.0f)
            {
                color[0] = color[1] = color[2] = 0.0f;
            }
            else
            {
                color[0] = color[0] * color[3];
                color[1] = color[1] * color[3];
                color[2] = color[2] * color[3];
            }
        }
        memcpy(pDst, color, sizeof(color));
        pSrc += 4;
        pDst += 4;
    }
}

// ---- Selectors -------------------------------------------------------------------------------------------------------

// 0x7FF4E0B44CC CHwHWNDRenderTarget::UpdatePresentProperties (a folded `ret`: the operator GetOp_ConvertFormat_
// InterchangeToNonHalftoned returns for the 16bpp formats when CCPUInfo::m_fHasMMX is set)
static void ScanOpNop(const PipelineParams *, const ScanOpParams *)
{
}

// 0x7FF4E10D9F4 GetOp_Copy
ScanOpFunc GetOp_Copy(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return Copy_128;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        return Copy_64;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return Copy_32;
    default:
        return nullptr;
    }
}

// 0x7FF4E169E7C GetOp_Copy
ScanOpFunc GetOp_Copy(MilPixelFormat::Enum format)
{
    switch (format)
    {
    case MilPixelFormat::Indexed1bpp:
    case MilPixelFormat::BlackWhite:
        return Copy_1;
    case MilPixelFormat::Indexed4bpp:
        return Copy_4;
    case MilPixelFormat::Indexed8bpp:
    case MilPixelFormat::Gray8bpp:
        return Copy_8;
    case MilPixelFormat::BGR16bpp555:
    case MilPixelFormat::BGR16bpp565:
        return Copy_16;
    case MilPixelFormat::BGR24bpp:
    case MilPixelFormat::RGB24bpp:
        return Copy_24;
    case MilPixelFormat::BGR32bpp:
    case MilPixelFormat::BGRA32bpp:
    case MilPixelFormat::PBGRA32bpp:
    case MilPixelFormat::Gray32bppFloat:
    case MilPixelFormat::BGR32bpp101010:
    case MilPixelFormat::CMYK32bpp:
        return Copy_32;
    case MilPixelFormat::RGB48bpp:
        return Copy_48;
    case MilPixelFormat::RGBA64bpp:
    case MilPixelFormat::PRGBA64bpp:
        return Copy_64;
    case MilPixelFormat::RGBA128bppFloat:
    case MilPixelFormat::PRGBA128bppFloat:
    case MilPixelFormat::RGB128bppFloat:
        return Copy_128;
    default:
        return nullptr;
    }
}

// 0x7FF4E169CE4 GetOp_ConvertFormat_ToInterchange
ScanOpFunc GetOp_ConvertFormat_ToInterchange(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        return Convert_64bppABGRFloat_128bppABGR;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        return Convert_32bppABGR2101010_64bppABGR;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        return Convert_32bppABGR_32bppARGB;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return Quantize_32bppARGB_32RGB;
    default:
        return nullptr;
    }
}

// 0x7FF4E169D24 GetOp_ConvertFormat_ToInterchange
// To the interchange format of GetNearestInterchangeFormat (32bppBGRA, 64bppRGBA or 128bppRGBAFloat).
ScanOpFunc GetOp_ConvertFormat_ToInterchange(MilPixelFormat::Enum format)
{
    switch (format)
    {
    case MilPixelFormat::Indexed1bpp:
        return Convert_1_32bppARGB;
    case MilPixelFormat::Indexed2bpp:
        return Convert_2_32bppARGB;
    case MilPixelFormat::Indexed4bpp:
        return Convert_4_32bppARGB;
    case MilPixelFormat::Indexed8bpp:
        return Convert_8_32bppARGB;
    case MilPixelFormat::BlackWhite:
        return Convert_1BW_32bppARGB;
    case MilPixelFormat::Gray2bpp:
        return Convert_2Gray_32bppARGB;
    case MilPixelFormat::Gray4bpp:
        return Convert_4Gray_32bppARGB;
    case MilPixelFormat::Gray8bpp:
        return Convert_8Gray_32bppARGB;
    case MilPixelFormat::BGR16bpp555:
        return Convert_555_32bppARGB;
    case MilPixelFormat::BGR16bpp565:
        return Convert_565_32bppARGB;
    case MilPixelFormat::Gray16bpp:
        return GammaConvert_16bppGrayInt_128bppABGR;
    case MilPixelFormat::BGR24bpp:
        return Convert_24_32bppARGB;
    case MilPixelFormat::RGB24bpp:
        return Convert_24BGR_32bppARGB;
    case MilPixelFormat::BGR32bpp:
        return Quantize_32bppARGB_32RGB;
    case MilPixelFormat::PBGRA32bpp:
        return AlphaDivide_32bppPARGB;
    case MilPixelFormat::Gray32bppFloat:
        return GammaConvert_32bppGrayFloat_128bppABGR;
    case MilPixelFormat::RGB48bppFixedPoint:
        return Convert_48_64bppARGB;
    case MilPixelFormat::Gray16bppFixedPoint:
        return Convert_16bppGray_64bppARGB;
    case MilPixelFormat::BGR32bpp101010:
        return Convert_32bppRGB101010_64bppARGB;
    case MilPixelFormat::RGB48bpp:
        return Convert_48bppRGB_64bppARGB;
    case MilPixelFormat::PRGBA64bpp:
        return AlphaDivide_64bppPARGB;
    case MilPixelFormat::PRGBA128bppFloat:
        return AlphaDivide_128bppPABGR;
    case MilPixelFormat::RGB128bppFloat:
        return Quantize_128bppABGR_128RGB;
    case MilPixelFormat::CMYK32bpp:
        return Convert_32bppCMYK_64bppARGB;
    default:
        return nullptr;
    }
}

// 0x7FF4E169B94 GetOp_ConvertFormat_InterchangeToNonHalftoned
ScanOpFunc GetOp_ConvertFormat_InterchangeToNonHalftoned(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        return Convert_128bppABGR_64bppABGRFloat;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        return Convert_64bppABGR_32bppABGR2101010;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        return Convert_32bppABGR_32bppARGB;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return Quantize_32bppARGB_32RGB;
    default:
        return nullptr;
    }
}

// 0x7FF4E169BD4 GetOp_ConvertFormat_InterchangeToNonHalftoned
// From the interchange format to the destination, for destinations that need no palette.
ScanOpFunc GetOp_ConvertFormat_InterchangeToNonHalftoned(MilPixelFormat::Enum format)
{
    switch (format)
    {
    case MilPixelFormat::Gray8bpp:
        return Convert_32bppARGB_8Gray;
    case MilPixelFormat::BGR16bpp555:
        return CCPUInfo::m_fHasMMX ? ScanOpNop : Dither_32bppARGB_555;
    case MilPixelFormat::BGR16bpp565:
        return CCPUInfo::m_fHasMMX ? ScanOpNop : Dither_32bppARGB_565;
    case MilPixelFormat::Gray16bpp:
        return GammaConvert_128bppABGR_16bppGrayInt;
    case MilPixelFormat::BGR24bpp:
        return Quantize_32bppARGB_24;
    case MilPixelFormat::RGB24bpp:
        return Quantize_32bppARGB_24BGR;
    case MilPixelFormat::BGR32bpp:
        return Quantize_32bppARGB_32RGB;
    case MilPixelFormat::PBGRA32bpp:
        return AlphaMultiply_32bppARGB;
    case MilPixelFormat::Gray32bppFloat:
        return GammaConvert_128bppABGR_32bppGrayFloat;
    case MilPixelFormat::RGB48bppFixedPoint:
        return Quantize_64bppARGB_48;
    case MilPixelFormat::Gray16bppFixedPoint:
        return Quantize_64bppARGB_16bppGray;
    case MilPixelFormat::BGR32bpp101010:
        return Quantize_128bppABGR_32bppRGB101010;
    case MilPixelFormat::RGB48bpp:
        return Convert_64bppARGB_48bppRGB;
    case MilPixelFormat::PRGBA64bpp:
        return AlphaMultiply_64bppARGB;
    case MilPixelFormat::PRGBA128bppFloat:
        return AlphaMultiply_128bppABGR;
    case MilPixelFormat::RGB128bppFloat:
        return Quantize_128bppABGR_128RGB;
    case MilPixelFormat::CMYK32bpp:
        return Quantize_64bppARGB_32bppCMYK;
    default:
        return nullptr;
    }
}

// ---- Palettes --------------------------------------------------------------------------------------------------------

// 0x7FF4E169F30 CloneColorPaletteResize
// A copy of pSrc with cNew entries (cNew >= pSrc->Count, else NULL); the new entries are opaque black. The third parameter
// is ignored in the binary (every caller passes 0xFF000000, the fill colour (guess)).
ColorPalette *CloneColorPaletteResize(const ColorPalette *pSrc, UINT cNew, UINT fill)
{
    UINT cOld = pSrc->Count;
    if (cNew < cOld)
        return nullptr;

    HRESULT hr;
    UINT line;
    if (!cOld)
    {
        line = 458;
        goto Overflow;
    }
    {
        UINT64 cbEntries = 4ull * (cOld - 1);
        if (cbEntries > 0xFFFFFFFF)
        {
            line = 459;
            goto Overflow;
        }
        UINT cbOld = (UINT)cbEntries + 12;
        if (cbOld < (UINT)cbEntries)
        {
            line = 460;
            goto Overflow;
        }
        UINT64 cbMore = 4ull * (cNew - cOld);
        if (cbMore > 0xFFFFFFFF)
        {
            line = 466;
            goto Overflow;
        }
        if ((UINT)cbMore + cbOld < (UINT)cbMore)
        {
            line = 467;
            goto Overflow;
        }

        ColorPalette *pNew = static_cast<ColorPalette *>(GpMalloc(0, (UINT)cbMore + cbOld));
        if (!pNew)
        {
            DoStackCapture(E_OUTOFMEMORY, 492);
            return nullptr;
        }
        memcpy(pNew, pSrc, cbOld);
        pNew->Count = cNew;
        for (UINT i = pSrc->Count; i < cNew; ++i)
            pNew->Entries[i] = fill;
        return pNew;
    }

Overflow:
    hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    DoStackCapture(hr, line);
    return nullptr;
}

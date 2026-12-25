#pragma once

// Globals.md section 4: the scan-line operators (Convert_*, Quantize_*, Copy_*, GammaConvert_*, Alpha*, Dither*), the
// palette operators of the halftoner (StandardDither, ErrorDiffusion, ...), their selectors (GetOp_*), and the scalar
// colour conversions (Premultiply, Convert_MilColor*, the sRGB/scRGB curves).

#include "dwmcore.h"
#include "PixelFormat.h"

// The run parameters of a scan pipeline (CScanPipeline +0x208), read by every operator.
struct PipelineParams
{
    UINT x;                 // +0x00 x of the first pixel (dither phase)
    UINT y;                 // +0x04 y of the scan line (dither phase)
    UINT width;             // +0x08 pixels in the scan line
    UINT fDither;           // +0x0C Dither_*: ordered dither when nonzero
};
static_assert(sizeof(PipelineParams) == 0x10, "PipelineParams layout");

struct OpSpecificData;

// The operands of one operator (a CScanPipeline item from +0x08).
struct ScanOpParams
{
    void *pvDest;               // +0x00 destination scan line
    const void *pvSrc;          // +0x08 source scan line
    void *pvReserved;           // +0x10 (not read by the operators)
    OpSpecificData *pData;      // +0x18 operator data: the palette holder (Convert_1..8) or the CHalftone (dither ops)
};
static_assert(sizeof(ScanOpParams) == 0x20, "ScanOpParams layout");

typedef void (*ScanOpFunc)(const PipelineParams *pPP, const ScanOpParams *pSOP);

// The GDI+-style palette: flags, count, then count 0xAARRGGBB entries (Globals.md 4.2).
struct ColorPalette
{
    UINT Flags;
    UINT Count;
    UINT Entries[1];
};

extern float c_rWeightRed;                  // 0x7FF4E1923D0 0.299
extern float c_rWeightGreen;                // 0x7FF4E1923D4 0.587
extern float c_rWeightBlue;                 // 0x7FF4E1923D8 0.114
extern const float GammaLUT_sRGB_to_scRGB[256];
extern const BYTE GammaLUT_scRGB_to_sRGB[3355];
extern const UINT UnpremultiplyTable[256];

// The original never sets it (the MMX operators were not built for x64); GetOp_ConvertFormat_InterchangeToNonHalftoned
// would then return a no-op instead of the 16bpp dither.
namespace CCPUInfo
{
    extern bool m_fHasMMX;                  // 0x7FF4E195338
}

// ---- Selectors (4.3) -------------------------------------------------------------------------------------------------

ScanOpFunc GetOp_Copy(DXGI_FORMAT format);
ScanOpFunc GetOp_Copy(MilPixelFormat::Enum format);
ScanOpFunc GetOp_ConvertFormat_ToInterchange(DXGI_FORMAT format);
ScanOpFunc GetOp_ConvertFormat_ToInterchange(MilPixelFormat::Enum format);
ScanOpFunc GetOp_ConvertFormat_InterchangeToNonHalftoned(DXGI_FORMAT format);
ScanOpFunc GetOp_ConvertFormat_InterchangeToNonHalftoned(MilPixelFormat::Enum format);

// ---- Operators (4.4, 4.5) --------------------------------------------------------------------------------------------

void ReadUnalignedScanline(BYTE *pDst, const BYTE *pSrc, UINT cBits, UINT bitOffset);
void WriteUnalignedScanline(BYTE *pDst, const BYTE *pSrc, UINT cBits, UINT bitOffset);

#define DECLARE_SCAN_OP(name) void name(const PipelineParams *pPP, const ScanOpParams *pSOP)
DECLARE_SCAN_OP(Copy_1);
DECLARE_SCAN_OP(Copy_4);
DECLARE_SCAN_OP(Copy_8);
DECLARE_SCAN_OP(Copy_16);
DECLARE_SCAN_OP(Copy_24);
DECLARE_SCAN_OP(Copy_32);
DECLARE_SCAN_OP(Copy_48);
DECLARE_SCAN_OP(Copy_64);
DECLARE_SCAN_OP(Copy_128);
DECLARE_SCAN_OP(Quantize_8_4);
DECLARE_SCAN_OP(Quantize_8_2);
DECLARE_SCAN_OP(Quantize_8_1);
DECLARE_SCAN_OP(Convert_32bppARGB_8Gray);
DECLARE_SCAN_OP(Convert_32bppARGB_Grayscale);
DECLARE_SCAN_OP(Convert_2Gray_32bppARGB);
DECLARE_SCAN_OP(Convert_4Gray_32bppARGB);
DECLARE_SCAN_OP(Convert_8Gray_32bppARGB);
DECLARE_SCAN_OP(Convert_1_32bppARGB);
DECLARE_SCAN_OP(Convert_1BW_32bppARGB);
DECLARE_SCAN_OP(Convert_2_32bppARGB);
DECLARE_SCAN_OP(Convert_4_32bppARGB);
DECLARE_SCAN_OP(Convert_8_32bppARGB);
DECLARE_SCAN_OP(Convert_555_32bppARGB);
DECLARE_SCAN_OP(Convert_565_32bppARGB);
DECLARE_SCAN_OP(Convert_24_32bppARGB);
DECLARE_SCAN_OP(Convert_24BGR_32bppARGB);
DECLARE_SCAN_OP(Convert_48_64bppARGB);
DECLARE_SCAN_OP(Convert_16bppGray_64bppARGB);
DECLARE_SCAN_OP(Convert_32bppRGB101010_64bppARGB);
DECLARE_SCAN_OP(Convert_64bppARGB_48bppRGB);
DECLARE_SCAN_OP(Convert_48bppRGB_64bppARGB);
DECLARE_SCAN_OP(Convert_32bppARGB_64bppARGB);
DECLARE_SCAN_OP(Convert_64bppARGB_32bppARGB);
DECLARE_SCAN_OP(Convert_32bppCMYK_64bppARGB);
DECLARE_SCAN_OP(Convert_32bppABGR_32bppARGB);
DECLARE_SCAN_OP(Convert_32bppABGR2101010_64bppABGR);
DECLARE_SCAN_OP(Convert_64bppABGR_32bppABGR2101010);
DECLARE_SCAN_OP(Convert_32bppARGB_64bppABGR);
DECLARE_SCAN_OP(Convert_64bppABGR_32bppARGB);
DECLARE_SCAN_OP(Convert_64bppABGRFloat_128bppABGR);
DECLARE_SCAN_OP(Convert_128bppABGR_64bppABGRFloat);
DECLARE_SCAN_OP(GammaConvert_128bppABGR_32bppARGB);
DECLARE_SCAN_OP(GammaConvert_32bppARGB_128bppABGR);
DECLARE_SCAN_OP(GammaConvert_16bppGrayInt_128bppABGR);
DECLARE_SCAN_OP(GammaConvert_32bppGrayFloat_128bppABGR);
DECLARE_SCAN_OP(GammaConvert_128bppABGR_16bppGrayInt);
DECLARE_SCAN_OP(GammaConvert_128bppABGR_32bppGrayFloat);
DECLARE_SCAN_OP(GammaConvert_64bppARGB_128bppABGR);
DECLARE_SCAN_OP(GammaConvert_128bppABGR_64bppARGB);
DECLARE_SCAN_OP(Dither_32bppARGB_565);
DECLARE_SCAN_OP(Dither_32bppARGB_555);
DECLARE_SCAN_OP(Quantize_32bppARGB_555);
DECLARE_SCAN_OP(Quantize_32bppARGB_565);
DECLARE_SCAN_OP(Quantize_32bppARGB_24);
DECLARE_SCAN_OP(Quantize_32bppARGB_24BGR);
DECLARE_SCAN_OP(Quantize_32bppARGB_32RGB);
DECLARE_SCAN_OP(Quantize_64bppARGB_48);
DECLARE_SCAN_OP(Quantize_64bppARGB_16bppGray);
DECLARE_SCAN_OP(Quantize_128bppABGR_128RGB);
DECLARE_SCAN_OP(Quantize_128bppABGR_32bppRGB101010);
DECLARE_SCAN_OP(Quantize_64bppARGB_32bppCMYK);
DECLARE_SCAN_OP(AlphaDivide_32bppPARGB);
DECLARE_SCAN_OP(AlphaMultiply_32bppARGB);
DECLARE_SCAN_OP(AlphaDivide_64bppPARGB);
DECLARE_SCAN_OP(AlphaMultiply_64bppARGB);
DECLARE_SCAN_OP(AlphaDivide_128bppPABGR);
DECLARE_SCAN_OP(AlphaMultiply_128bppABGR);
// The halftoner's palette operators (pSOP->pData is the CHalftone, docs/CHalftone.md).
DECLARE_SCAN_OP(Ordered16Dither);
DECLARE_SCAN_OP(StandardDither);
DECLARE_SCAN_OP(StandardDither8x8);
DECLARE_SCAN_OP(NearestColor);
DECLARE_SCAN_OP(ErrorDiffusion);
#undef DECLARE_SCAN_OP

// ---- Palettes (4.2) --------------------------------------------------------------------------------------------------

ColorPalette *CloneColorPaletteResize(const ColorPalette *pSrc, UINT cNew, UINT fill = 0xFF000000);

// ---- Scalar colour conversions (4.2) ---------------------------------------------------------------------------------

UINT Premultiply(UINT argb);
UINT Unpremultiply(UINT argb);
void Premultiply(D3DCOLORVALUE *pColor);
void Unpremultiply(D3DCOLORVALUE *pColor);
void ClampAndPremultiply(const D3DCOLORVALUE *pIn, D3DCOLORVALUE &out);
float Convert_sRGB_UINT16_To_scRGB_float(WORD value);
WORD Convert_scRGB_float_To_sRGB_UINT16(float value);
UINT Convert_MilColorF_scRGB_To_MilColorB_sRGB(const D3DCOLORVALUE *pColor);
D3DCOLORVALUE Convert_MilColorF_scRGB_To_MilColorF_sRGB(const D3DCOLORVALUE *pColor);
UINT Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(const D3DCOLORVALUE *pColor);
D3DCOLORVALUE Convert_MilColorF_scRGB_To_Premultiplied_MilColorF_sRGB(const D3DCOLORVALUE *pColor);
void Convert_MilColorB_sRGB_To_MilColorF_scRGB(UINT argb, D3DCOLORVALUE &color);
void Convert_MilColorB_sRGB_To_MilColorF_sRGB(UINT argb, D3DCOLORVALUE &color);
// OpenDWM (DirectComposition's colours): a D2D colour (sRGB, not premultiplied) as dwmcore's solid colours are, scRGB;
// each channel and alpha clamped to 0..1, NaN taken as 0.
D3DCOLORVALUE Convert_MilColorF_sRGB_To_MilColorF_scRGB(const D3DCOLORVALUE &color);
BYTE _GetAValue(ULONG argb);
BYTE _GetRValue(ULONG argb);
BYTE _GetGValue(ULONG argb);
BYTE _GetBValue(ULONG argb);

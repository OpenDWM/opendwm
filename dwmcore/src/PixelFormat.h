#pragma once

// Globals.md sections 4 (pixel-format helpers) and 6.3 (buffer size and stride checks).

#include "dwmcore.h"
#include <dxgiformat.h>

struct WICRect;

// The pixel formats. MilPfToWic maps a value N <= 31 to the WIC GUID {6FDDC324-4E03-4BFE-B185-3D77768DC9NN}, so the
// values are WIC's numbering; each name is that of the GUID (GUID_WICPixelFormat*). The values above 31 are the ones
// MilPfToWic and HrWicPfToMil list explicitly.
namespace MilPixelFormat
{
    enum Enum
    {
        DontCare = 0,
        Indexed1bpp = 1,
        Indexed2bpp = 2,
        Indexed4bpp = 3,
        Indexed8bpp = 4,
        BlackWhite = 5,
        Gray2bpp = 6,
        Gray4bpp = 7,
        Gray8bpp = 8,
        BGR16bpp555 = 9,
        BGR16bpp565 = 10,
        Gray16bpp = 11,
        BGR24bpp = 12,
        RGB24bpp = 13,
        BGR32bpp = 14,
        BGRA32bpp = 15,
        PBGRA32bpp = 16,
        Gray32bppFloat = 17,
        RGB48bppFixedPoint = 18,
        Gray16bppFixedPoint = 19,
        BGR32bpp101010 = 20,
        RGB48bpp = 21,
        RGBA64bpp = 22,
        PRGBA64bpp = 23,
        RGB96bppFixedPoint = 24,
        RGBA128bppFloat = 25,
        PRGBA128bppFloat = 26,
        RGB128bppFloat = 27,
        CMYK32bpp = 28,
        RGBA64bppFixedPoint = 29,
        RGBA128bppFixedPoint = 30,
        CMYK64bpp = 31,
        CMYKAlpha40bpp = 44,
        CMYKAlpha80bpp = 45,
        Alpha8bpp = 67,
        RGBA32bpp = 68,
        PRGBA32bpp = 69,
        BGRA16bpp5551 = 70,
        BGR48bpp = 71,
        BGRA64bpp = 72,
        PBGRA64bpp = 73,
        BGR48bppFixedPoint = 74,
        BGRA64bppFixedPoint = 75,
    };
}

// The WICBitmapDitherType values.
namespace MilBitmapDitherType
{
    enum Enum
    {
        None = 0,
        Ordered4x4 = 1,
        Ordered8x8 = 2,
        Ordered16x16 = 3,
        Spiral4x4 = 4,
        Spiral8x8 = 5,
        DualSpiral4x4 = 6,
        DualSpiral8x8 = 7,
        ErrorDiffusion = 8,
    };
}

// The WICBitmapPaletteType values (the fixed halftone types are colour cubes, docs/CPalette.md).
namespace MilBitmapPaletteType
{
    enum Enum
    {
        Custom = 0,
        MedianCut = 1,
        FixedBW = 2,
        FixedHalftone8 = 3,
        FixedHalftone27 = 4,
        FixedHalftone64 = 5,
        FixedHalftone125 = 6,
        FixedHalftone216 = 7,
        FixedHalftone252 = 8,
        FixedHalftone256 = 9,
        FixedGray4 = 10,
        FixedGray16 = 11,
        FixedGray256 = 12,
    };
}

// The render target initialization flags (bits read by CalcRenderTargetFormat; names in layer 8).
namespace MilRTInitialization
{
    enum FlagsEnum
    {
        UseFloatFormat = 0x20,          // (guess: names)
        Disable10BitFormat = 0x40,
        Allow10BitFormat = 0x80,
    };
}

template <typename E>
struct TMILFlagsEnum
{
    TMILFlagsEnum() : m_flags(0) {}
    TMILFlagsEnum(UINT flags) : m_flags(flags) {}
    operator UINT() const { return m_flags; }

    UINT m_flags;
};

// ---- Format properties (4.2) -----------------------------------------------------------------------------------------

// The DXGI formats dwmcore uses, in bits per pixel (0 for the others). Inlined in every DXGI function of the original
// (HrCheckBufferSize, CBitmap::CopyPixelsHelper, CSystemMemoryBitmap::Lock, ...).
inline BYTE GetDXGIFormatBitsPerPixel(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return 128;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        return 64;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return 32;
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_A8_UNORM:     // PORT10: XAML's masks
        return 8;
    default:
        return 0;
    }
}

BYTE GetPixelFormatSize(MilPixelFormat::Enum format);
DXGI_FORMAT PixelFormatToDXGIFormat(MilPixelFormat::Enum format);
MilPixelFormat::Enum DXGIFormatToPixelFormat(DXGI_FORMAT format, bool fPremultiplied);
bool HasAlphaChannel(DXGI_FORMAT format);
bool HasAlphaChannel(MilPixelFormat::Enum format);
bool HasLowPrecisionAlphaChannel(DXGI_FORMAT format);
HRESULT GetHighPrecisionAlphaFormat(DXGI_FORMAT *pFormat);
bool IsPremultipliedFormOf(MilPixelFormat::Enum premultiplied, MilPixelFormat::Enum format);
bool IsNoAlphaFormOf(DXGI_FORMAT noAlpha, DXGI_FORMAT format);
bool IsNoAlphaFormOf(MilPixelFormat::Enum noAlpha, MilPixelFormat::Enum format);
bool IsValidDitherType(MilBitmapDitherType::Enum type);
bool IsValidPaletteType(MilBitmapPaletteType::Enum type);
HRESULT CheckAlphaRatio(double ratio);
HRESULT MilPfToWic(MilPixelFormat::Enum format, GUID *pGuid);
HRESULT HrWicPfToMil(const GUID &guid, MilPixelFormat::Enum *pFormat);
DXGI_FORMAT GetNearestInterchangeFormat(DXGI_FORMAT format);
MilPixelFormat::Enum GetNearestInterchangeFormat(MilPixelFormat::Enum format);
void CalcRenderTargetFormat(DXGI_FORMAT format, TMILFlagsEnum<MilRTInitialization::FlagsEnum> flags,
                            DXGI_FORMAT *pFormat);

// ---- Buffer size and stride (6.3) ------------------------------------------------------------------------------------

HRESULT HrCalcRequiredBufferSizeWorker(UINT bitsPerPixel, UINT stride, UINT width, UINT height, UINT *pcbRequired);
HRESULT HrGetRequiredBufferSize(DXGI_FORMAT format, UINT stride, UINT width, UINT height, UINT *pcbRequired);
HRESULT HrCheckBufferSize(DXGI_FORMAT format, UINT stride, UINT width, UINT height, UINT cbBuffer);
HRESULT HrCheckBufferSize(MilPixelFormat::Enum format, UINT stride, UINT width, UINT height, UINT cbBuffer);
HRESULT HrCheckBufferSize(DXGI_FORMAT format, UINT stride, const WICRect *pRect, UINT cbBuffer);
HRESULT HrCheckBufferSize(MilPixelFormat::Enum format, UINT stride, const WICRect *pRect, UINT cbBuffer);
HRESULT HrCalcDWordAlignedScanlineStride(UINT width, DXGI_FORMAT format, UINT *pStride);
void ComputePrefilteredSize(UINT size, float factor, float scale, UINT &sizeOut);
void ScaleIntervalToPrefiltered(UINT &start, UINT &end, UINT size, UINT prefilteredSize);

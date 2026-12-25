// Globals.md sections 4 and 6.3: pixel-format helpers, buffer size and stride checks.

#include "PixelFormat.h"
#include "Instrumentation.h"
#include "CFloatFPU.h"
#include <initguid.h>
#include <wincodec.h>

namespace
{
    // The WIC formats outside the {6FDDC324-...-DC9NN} family, in HrWicPfToMil's order.
    struct WicFormat
    {
        const GUID *pGuid;
        MilPixelFormat::Enum format;
    };

    const WicFormat c_rgWicFormats[] =
    {
        { &GUID_WICPixelFormat40bppCMYKAlpha, MilPixelFormat::CMYKAlpha40bpp },
        { &GUID_WICPixelFormat80bppCMYKAlpha, MilPixelFormat::CMYKAlpha80bpp },
        { &GUID_WICPixelFormat8bppAlpha, MilPixelFormat::Alpha8bpp },
        { &GUID_WICPixelFormat32bppRGBA, MilPixelFormat::RGBA32bpp },
        { &GUID_WICPixelFormat32bppPRGBA, MilPixelFormat::PRGBA32bpp },
        { &GUID_WICPixelFormat64bppBGRA, MilPixelFormat::BGRA64bpp },
        { &GUID_WICPixelFormat64bppPBGRA, MilPixelFormat::PBGRA64bpp },
        { &GUID_WICPixelFormat48bppBGR, MilPixelFormat::BGR48bpp },
        { &GUID_WICPixelFormat16bppBGRA5551, MilPixelFormat::BGRA16bpp5551 },
        { &GUID_WICPixelFormat48bppBGRFixedPoint, MilPixelFormat::BGR48bppFixedPoint },
        { &GUID_WICPixelFormat64bppBGRAFixedPoint, MilPixelFormat::BGRA64bppFixedPoint },
    };
}

// ---------------------------------------------------------------------------------------------------------------------
// Format properties

// 0x7FF4E0F42E8 GetPixelFormatSize
// Bits per pixel; 0 for the formats without a defined size here.
BYTE GetPixelFormatSize(MilPixelFormat::Enum format)
{
    using namespace MilPixelFormat;
    switch (format)
    {
    case Indexed1bpp:
    case BlackWhite:
        return 1;
    case Indexed2bpp:
    case Gray2bpp:
        return 2;
    case Indexed4bpp:
    case Gray4bpp:
        return 4;
    case Indexed8bpp:
    case Gray8bpp:
        return 8;
    case BGR16bpp555:
    case BGR16bpp565:
    case Gray16bpp:
    case Gray16bppFixedPoint:
        return 16;
    case BGR24bpp:
    case RGB24bpp:
        return 24;
    case BGR32bpp:
    case BGRA32bpp:
    case PBGRA32bpp:
    case Gray32bppFloat:
    case BGR32bpp101010:
    case CMYK32bpp:
    case RGBA32bpp:
    case PRGBA32bpp:
        return 32;
    case CMYKAlpha40bpp:
        return 40;
    case RGB48bppFixedPoint:
    case RGB48bpp:
        return 48;
    case RGBA64bpp:
    case PRGBA64bpp:
    case RGBA64bppFixedPoint:
    case CMYK64bpp:
        return 64;
    case CMYKAlpha80bpp:
        return 80;
    case RGB96bppFixedPoint:
        return 96;
    case RGBA128bppFloat:
    case PRGBA128bppFloat:
    case RGB128bppFloat:
    case RGBA128bppFixedPoint:
        return 128;
    default:
        return 0;
    }
}

// 0x7FF4E0E3240 PixelFormatToDXGIFormat
// DXGI_FORMAT_UNKNOWN for the formats without a texture equivalent.
DXGI_FORMAT PixelFormatToDXGIFormat(MilPixelFormat::Enum format)
{
    switch (format)
    {
    case MilPixelFormat::Gray8bpp:
        return DXGI_FORMAT_R8_UNORM;
    case MilPixelFormat::BGR32bpp:
        return DXGI_FORMAT_B8G8R8X8_UNORM;
    case MilPixelFormat::PBGRA32bpp:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case MilPixelFormat::BGR32bpp101010:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case MilPixelFormat::PRGBA64bpp:
        return DXGI_FORMAT_R16G16B16A16_UNORM;
    case MilPixelFormat::PRGBA128bppFloat:
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case MilPixelFormat::PRGBA32bpp:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    default:
        return DXGI_FORMAT_UNKNOWN;
    }
}

// 0x7FF4E0E55A0 DXGIFormatToPixelFormat
// The textures hold premultiplied colors: fPremultiplied selects the premultiplied MIL format.
MilPixelFormat::Enum DXGIFormatToPixelFormat(DXGI_FORMAT format, bool fPremultiplied)
{
    int premultiplied = fPremultiplied ? 1 : 0;
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return (MilPixelFormat::Enum)(MilPixelFormat::RGBA128bppFloat + premultiplied);
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        return (MilPixelFormat::Enum)(MilPixelFormat::RGBA64bpp + premultiplied);
    case DXGI_FORMAT_R10G10B10A2_UNORM:
        return MilPixelFormat::BGR32bpp101010;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        return (MilPixelFormat::Enum)(MilPixelFormat::RGBA32bpp + premultiplied);
    case DXGI_FORMAT_R8_UNORM:
        return MilPixelFormat::Gray8bpp;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        return (MilPixelFormat::Enum)(MilPixelFormat::BGRA32bpp + premultiplied);
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return MilPixelFormat::BGR32bpp;
    default:
        return MilPixelFormat::DontCare;
    }
}

// 0x7FF4E0B57C0 HasAlphaChannel
// PORT10: A8 too, which the original does not know (CD3DDeviceLevel1::GetSupportedTextureFormat).
bool HasAlphaChannel(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT
        || format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM
        || format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_B8G8R8A8_UNORM
        || format == DXGI_FORMAT_A8_UNORM;
}

// 0x7FF4E16B858 HasAlphaChannel
// The indexed formats count as having alpha (their palette may).
bool HasAlphaChannel(MilPixelFormat::Enum format)
{
    using namespace MilPixelFormat;
    switch (format)
    {
    case Indexed1bpp:
    case Indexed2bpp:
    case Indexed4bpp:
    case Indexed8bpp:
    case BGRA32bpp:
    case PBGRA32bpp:
    case RGBA64bpp:
    case PRGBA64bpp:
    case RGBA128bppFloat:
    case PRGBA128bppFloat:
        return true;
    default:
        return false;
    }
}

// 0x7FF4E0D8540 HasLowPrecisionAlphaChannel
bool HasLowPrecisionAlphaChannel(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R10G10B10A2_UNORM;
}

// 0x7FF4E16B898 GetHighPrecisionAlphaFormat
HRESULT GetHighPrecisionAlphaFormat(DXGI_FORMAT *pFormat)
{
    if (*pFormat == DXGI_FORMAT_R10G10B10A2_UNORM)
    {
        *pFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
        return S_OK;
    }
    DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, 304);
    return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
}

// 0x7FF4E16B8CC IsPremultipliedFormOf
bool IsPremultipliedFormOf(MilPixelFormat::Enum premultiplied, MilPixelFormat::Enum format)
{
    switch (premultiplied)
    {
    case MilPixelFormat::PBGRA32bpp:
        return format == MilPixelFormat::BGRA32bpp;
    case MilPixelFormat::PRGBA64bpp:
        return format == MilPixelFormat::RGBA64bpp;
    case MilPixelFormat::PRGBA128bppFloat:
        return format == MilPixelFormat::RGBA128bppFloat;
    default:
        return false;
    }
}

// 0x7FF4E10DA3C IsNoAlphaFormOf
bool IsNoAlphaFormOf(DXGI_FORMAT noAlpha, DXGI_FORMAT format)
{
    if (noAlpha == DXGI_FORMAT_B8G8R8X8_UNORM)
        return format == DXGI_FORMAT_B8G8R8A8_UNORM;
    return false;
}

// 0x7FF4E16B8F4 IsNoAlphaFormOf
bool IsNoAlphaFormOf(MilPixelFormat::Enum noAlpha, MilPixelFormat::Enum format)
{
    if (noAlpha == MilPixelFormat::BGR32bpp)
        return format == MilPixelFormat::BGRA32bpp;
    if (noAlpha == MilPixelFormat::RGB128bppFloat)
        return format == MilPixelFormat::RGBA128bppFloat;
    return false;
}

// 0x7FF4E10D83C IsValidDitherType
bool IsValidDitherType(MilBitmapDitherType::Enum type)
{
    return (UINT)type <= 8;
}

// 0x7FF4E10D860 IsValidPaletteType
bool IsValidPaletteType(MilBitmapPaletteType::Enum type)
{
    return (UINT)type <= 12;
}

// 0x7FF4E10D814 CheckAlphaRatio
// A percentage: E_INVALIDARG outside [0, 100].
HRESULT CheckAlphaRatio(double ratio)
{
    if (ratio < 0.0 || ratio > 100.0)
        return E_INVALIDARG;
    return S_OK;
}

// 0x7FF4E162F88 MilPfToWic
// E_FAIL for the formats WIC does not know.
HRESULT MilPfToWic(MilPixelFormat::Enum format, GUID *pGuid)
{
    if (format <= 31)
    {
        *pGuid = GUID_WICPixelFormatDontCare;
        pGuid->Data4[7] = (BYTE)format;
        return S_OK;
    }

    for (const WicFormat &entry : c_rgWicFormats)
    {
        if (entry.format == format)
        {
            *pGuid = *entry.pGuid;
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E164FD8 HrWicPfToMil
// WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT (and MilPixelFormat::DontCare) for an unknown GUID and for
// GUID_WICPixelFormatDontCare itself.
HRESULT HrWicPfToMil(const GUID &guid, MilPixelFormat::Enum *pFormat)
{
    HRESULT hr = S_OK;
    MilPixelFormat::Enum format = MilPixelFormat::DontCare;
    if (guid.Data4[7] > 0x1F || memcmp(&guid, &GUID_WICPixelFormatDontCare, 15) != 0
        || (format = (MilPixelFormat::Enum)guid.Data4[7]) == MilPixelFormat::DontCare)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
        for (const WicFormat &entry : c_rgWicFormats)
        {
            if (guid == *entry.pGuid)
            {
                format = entry.format;
                hr = S_OK;
                break;
            }
        }
    }
    *pFormat = format;
    return hr;
}

// 0x7FF4E10DFD4 GetNearestInterchangeFormat
DXGI_FORMAT GetNearestInterchangeFormat(DXGI_FORMAT format)
{
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
        return DXGI_FORMAT_R32G32B32A32_FLOAT;
    if (format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM)
        return DXGI_FORMAT_R16G16B16A16_UNORM;
    return DXGI_FORMAT_B8G8R8A8_UNORM;
}

// 0x7FF4E169B4C GetNearestInterchangeFormat
// 32bppBGRA, 64bppRGBA or 128bppRGBAFloat, whichever keeps the source's precision.
MilPixelFormat::Enum GetNearestInterchangeFormat(MilPixelFormat::Enum format)
{
    using namespace MilPixelFormat;
    if (format <= Gray32bppFloat)
        return (format == Gray32bppFloat || format == Gray16bpp) ? RGBA128bppFloat : BGRA32bpp;
    if (format <= PRGBA64bpp)
        return RGBA64bpp;
    if (format <= RGB96bppFixedPoint)
        return BGRA32bpp;
    if (format > RGB128bppFloat)
        return format == CMYK32bpp ? RGBA64bpp : BGRA32bpp;
    return RGBA128bppFloat;
}

// 0x7FF4E153FAC CalcRenderTargetFormat
// R16G16B16A16_FLOAT when asked for a float target, R10G10B10A2 only when the format is that, 10-bit targets are allowed
// and not disabled, else R8G8B8A8.
void CalcRenderTargetFormat(DXGI_FORMAT format, TMILFlagsEnum<MilRTInitialization::FlagsEnum> flags,
                            DXGI_FORMAT *pFormat)
{
    if (flags & MilRTInitialization::UseFloatFormat)
        *pFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    else if (format != DXGI_FORMAT_R10G10B10A2_UNORM || (flags & MilRTInitialization::Disable10BitFormat)
             || !(flags & MilRTInitialization::Allow10BitFormat))
        *pFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    else
        *pFormat = format;
}

// ---------------------------------------------------------------------------------------------------------------------
// Buffer size and stride

// 0x7FF4E0B5F8C HrCalcRequiredBufferSizeWorker
// The bytes a buffer of height rows needs: full strides for all rows but the last, which only needs its pixels.
// E_INVALIDARG when the stride is shorter than a row.
HRESULT HrCalcRequiredBufferSizeWorker(UINT bitsPerPixel, UINT stride, UINT width, UINT height, UINT *pcbRequired)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    UINT cbRequired = 0;

    if (height)
    {
        UINT64 cBits = (UINT64)width * bitsPerPixel;
        if (cBits > 0xFFFFFFFF)
        {
            DoStackCapture(hrOverflow, 1440);
            return hrOverflow;
        }
        UINT cBitsRounded = (UINT)cBits + 7;
        if (cBitsRounded < (UINT)cBits)
        {
            DoStackCapture(hrOverflow, 1441);
            return hrOverflow;
        }

        UINT cbRow = cBitsRounded >> 3;
        if (stride < cbRow)
        {
            DoStackCapture(E_INVALIDARG, 1446);
            return E_INVALIDARG;
        }

        UINT64 cbRows = (UINT64)stride * (height - 1);
        if (cbRows > 0xFFFFFFFF)
        {
            DoStackCapture(hrOverflow, 1449);
            return hrOverflow;
        }
        UINT cbTotal = cbRow + (UINT)cbRows;
        if (cbTotal < (UINT)cbRows)
        {
            DoStackCapture(hrOverflow, 1450);
            return hrOverflow;
        }
        cbRequired = cbTotal;
    }

    *pcbRequired = cbRequired;
    return S_OK;
}

// 0x7FF4E16BF4C HrGetRequiredBufferSize
HRESULT HrGetRequiredBufferSize(DXGI_FORMAT format, UINT stride, UINT width, UINT height, UINT *pcbRequired)
{
    return HrCalcRequiredBufferSizeWorker(GetDXGIFormatBitsPerPixel(format), stride, width, height, pcbRequired);
}

// 0x7FF4E0B5F04 HrCheckBufferSize
// WINCODEC_ERR_INSUFFICIENTBUFFER when cbBuffer is too small.
HRESULT HrCheckBufferSize(DXGI_FORMAT format, UINT stride, UINT width, UINT height, UINT cbBuffer)
{
    UINT cbRequired = 0;
    HRESULT hr = HrCalcRequiredBufferSizeWorker(GetDXGIFormatBitsPerPixel(format), stride, width, height, &cbRequired);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1486);
        return hr;
    }
    if (cbRequired > cbBuffer)
    {
        DoStackCapture(WINCODEC_ERR_INSUFFICIENTBUFFER, 1490);
        return WINCODEC_ERR_INSUFFICIENTBUFFER;
    }
    return hr;
}

// 0x7FF4E16BE2C HrCheckBufferSize
HRESULT HrCheckBufferSize(MilPixelFormat::Enum format, UINT stride, UINT width, UINT height, UINT cbBuffer)
{
    UINT cbRequired = 0;
    HRESULT hr = HrCalcRequiredBufferSizeWorker(GetPixelFormatSize(format), stride, width, height, &cbRequired);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1542);
        return hr;
    }
    if (cbRequired > cbBuffer)
    {
        DoStackCapture(WINCODEC_ERR_INSUFFICIENTBUFFER, 1546);
        return WINCODEC_ERR_INSUFFICIENTBUFFER;
    }
    return hr;
}

// 0x7FF4E10DA60 HrCheckBufferSize
// The buffer holds the pixels of *pRect.
HRESULT HrCheckBufferSize(DXGI_FORMAT format, UINT stride, const WICRect *pRect, UINT cbBuffer)
{
    if (!pRect || pRect->Width < 0 || pRect->Height < 0)
    {
        DoStackCapture(E_INVALIDARG, 1509);
        return E_INVALIDARG;
    }

    UINT cbRequired = 0;
    HRESULT hr = HrCalcRequiredBufferSizeWorker(GetDXGIFormatBitsPerPixel(format), stride, pRect->Width, pRect->Height,
                                                &cbRequired);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1516);
        return hr;
    }
    if (cbRequired > cbBuffer)
    {
        DoStackCapture(WINCODEC_ERR_INSUFFICIENTBUFFER, 1520);
        return WINCODEC_ERR_INSUFFICIENTBUFFER;
    }
    return hr;
}

// 0x7FF4E16BEAC HrCheckBufferSize
HRESULT HrCheckBufferSize(MilPixelFormat::Enum format, UINT stride, const WICRect *pRect, UINT cbBuffer)
{
    if (!pRect || pRect->Width < 0 || pRect->Height < 0)
    {
        DoStackCapture(E_INVALIDARG, 1565);
        return E_INVALIDARG;
    }

    UINT cbRequired = 0;
    HRESULT hr = HrCalcRequiredBufferSizeWorker(GetPixelFormatSize(format), stride, pRect->Width, pRect->Height,
                                                &cbRequired);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1572);
        return hr;
    }
    if (cbRequired > cbBuffer)
    {
        DoStackCapture(WINCODEC_ERR_INSUFFICIENTBUFFER, 1576);
        return WINCODEC_ERR_INSUFFICIENTBUFFER;
    }
    return hr;
}

// 0x7FF4E0E49F0 HrCalcDWordAlignedScanlineStride
// The row size rounded up to a DWORD; 0 and an overflow error for an unknown format or a row of 2^31 bytes or more.
HRESULT HrCalcDWordAlignedScanlineStride(UINT width, DXGI_FORMAT format, UINT *pStride)
{
    BYTE bitsPerPixel = GetDXGIFormatBitsPerPixel(format);
    if (bitsPerPixel && width <= 0x7FFFFFF8u / bitsPerPixel)
    {
        *pStride = (((width * bitsPerPixel + 7) >> 3) + 3) & ~3u;
        return S_OK;
    }
    *pStride = 0;
    return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
}

// 0x7FF4E0F9990 ComputePrefilteredSize
// The size of a mipmap-like prefiltered image: size scaled by factor^n with n = floor(log(scale) / log(factor)), the
// largest such reduction that does not go below size * scale; size * scale itself when that does not apply. Rounded
// up, at least 1 and at most size.
void ComputePrefilteredSize(UINT size, float factor, float scale, UINT &sizeOut)
{
    float flSize = (float)(UINT64)size;
    float flScaled = flSize * scale;
    if (1.0f >= flScaled)
    {
        sizeOut = 1;
        return;
    }

    int result;
    float logFactor = logf(factor);
    float n;
    if (logFactor < 0.0f && _finite(n = logf(scale) / logFactor) && n < flSize)
    {
        int exponent = CFloatFPU::Floor(n);
        UINT e = exponent < 0 ? (UINT)-exponent : (UINT)exponent;
        float power = 1.0f;
        float base = factor;
        for (;;)
        {
            if (e & 1)
                power = power * base;
            e >>= 1;
            if (!e)
                break;
            base = base * base;
        }
        if (exponent < 0)
            power = 1.0f / power;
        result = CFloatFPU::Ceiling(flSize * power);
    }
    else
    {
        result = CFloatFPU::Ceiling(flScaled);
    }

    sizeOut = (UINT)result;
    if ((UINT)result > size)
        sizeOut = size;
}

// 0x7FF4E1572A8 ScaleIntervalToPrefiltered
// Maps [start, end) from size to prefilteredSize, widening it to whole pixels.
void ScaleIntervalToPrefiltered(UINT &start, UINT &end, UINT size, UINT prefilteredSize)
{
    start = (UINT)((UINT64)prefilteredSize * start / size);
    end = (UINT)(((UINT64)prefilteredSize * end + size - 1) / size);
}

// docs/CBitmapColorKey.md

#include "CBitmapColorKey.h"
#include "CFloat16.h"
#include "CFormatConverter.h"
#include "Instrumentation.h"
#include "PixelConvert.h"

// ---- ApplyRangeColorKey ----------------------------------------------------------------------------------------------

// 0x7FF4E15C4E4 ApplyRangeColorKey<GpCCR>
// Clears the pixels of the rectangle (rows of pb, cbStride apart) whose every channel is within [min, max].
static void ApplyRangeColorKey(const WICRect *prc, UINT cbStride, UINT cbBuffer, BYTE *pb, GpCCR &min, GpCCR &max,
                               const GpCCR *)
{
    UNREFERENCED_PARAMETER(cbBuffer);
    for (int y = 0; y < prc->Height; ++y, pb += cbStride)
    {
        BYTE *p = pb;
        for (int x = 0; x < prc->Width; ++x, p += 4)
        {
            if (min.a <= p[3] && p[3] <= max.a && min.r <= p[0] && p[0] <= max.r && min.g <= p[1] && p[1] <= max.g &&
                min.b <= p[2] && p[2] <= max.b)
                memset(p, 0, 4);
        }
    }
}

// 0x7FF4E15C578 ApplyRangeColorKey<GpCC>
// With pOpaque, the pixels outside the range get its alpha (32bppBGRX sources).
static void ApplyRangeColorKey(const WICRect *prc, UINT cbStride, UINT cbBuffer, BYTE *pb, GpCC &min, GpCC &max,
                               const GpCC *pOpaque)
{
    UNREFERENCED_PARAMETER(cbBuffer);
    for (int y = 0; y < prc->Height; ++y, pb += cbStride)
    {
        BYTE *p = pb;
        for (int x = 0; x < prc->Width; ++x, p += 4)
        {
            if (min.a > p[3] || p[3] > max.a || min.r > p[2] || p[2] > max.r || min.g > p[1] || p[1] > max.g ||
                min.b > p[0] || p[0] > max.b)
            {
                if (pOpaque)
                    p[3] = pOpaque->a;
            }
            else
            {
                memset(p, 0, 4);
            }
        }
    }
}

// 0x7FF4E15C628 ApplyRangeColorKey<GpCCRf16>
static void ApplyRangeColorKey(const WICRect *prc, UINT cbStride, UINT cbBuffer, BYTE *pb, GpCCRf16 &min,
                               GpCCRf16 &max, const GpCCRf16 *)
{
    UNREFERENCED_PARAMETER(cbBuffer);
    auto f = [](WORD bits) {
        CFloat16 h;
        h.m_bits = bits;
        return (float)h;
    };
    for (int y = 0; y < prc->Height; ++y, pb += cbStride)
    {
        WORD *p = reinterpret_cast<WORD *>(pb);
        for (int x = 0; x < prc->Width; ++x, p += 4)
        {
            if (f(p[3]) >= f(min.a) && f(max.a) >= f(p[3]) && f(p[0]) >= f(min.r) && f(max.r) >= f(p[0]) &&
                f(p[1]) >= f(min.g) && f(max.g) >= f(p[1]) && f(p[2]) >= f(min.b) && f(max.b) >= f(p[2]))
                memset(p, 0, 8);
        }
    }
}

// 0x7FF4E15C7CC ApplyRangeColorKey<_D3DCOLORVALUE>
static void ApplyRangeColorKey(const WICRect *prc, UINT cbStride, UINT cbBuffer, BYTE *pb, D3DCOLORVALUE &min,
                               D3DCOLORVALUE &max, const D3DCOLORVALUE *)
{
    UNREFERENCED_PARAMETER(cbBuffer);
    for (int y = 0; y < prc->Height; ++y, pb += cbStride)
    {
        float *p = reinterpret_cast<float *>(pb);
        for (int x = 0; x < prc->Width; ++x, p += 4)
        {
            if (p[3] >= min.a && max.a >= p[3] && p[0] >= min.r && max.r >= p[0] && p[1] >= min.g && max.g >= p[1] &&
                p[2] >= min.b && max.b >= p[2])
                memset(p, 0, 16);
        }
    }
}

// ---- CBitmapColorKey -------------------------------------------------------------------------------------------------

// 0x7FF4E15BB74 CBitmapColorKey::CBitmapColorKey
CBitmapColorKey::CBitmapColorKey()
{
    m_minF16 = {};
    m_maxF16 = {};
    m_pSource = nullptr;
    m_format = DXGI_FORMAT_UNKNOWN;
    m_fPremultiplied = false;
    m_colorSpace = ColorSpace_Unknown;
}

// 0x7FF4E15BC20 CBitmapColorKey::~CBitmapColorKey
// 0x7FF4E15BBE0 CBitmapColorKey::`scalar deleting destructor'
CBitmapColorKey::~CBitmapColorKey()
{
    if (m_pSource)
        m_pSource->Release();
}

// 0x7FF4E15BC6C CBitmapColorKey::Create
HRESULT CBitmapColorKey::Create(IMILBitmapSource *pSource, const CColorKey *pKey, CBitmapColorKey **ppBitmap)
{
    CBitmapColorKey *pBitmap = HeapNew<CBitmapColorKey>();
    if (!pBitmap)
    {
        DoStackCapture(E_OUTOFMEMORY, 74);
        return E_OUTOFMEMORY;
    }
    pBitmap->AddRef();
    HRESULT hr = pBitmap->Initialize(pSource, pKey);
    if (SUCCEEDED(hr))
    {
        *ppBitmap = pBitmap;
        pBitmap = nullptr;
    }
    else
    {
        DoStackCapture(hr, 78);
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E15BD20 CBitmapColorKey::IsSupportedColorKeyFormat
HRESULT CBitmapColorKey::IsSupportedColorKeyFormat(DXGI_FORMAT format)
{
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
        format == DXGI_FORMAT_R8G8B8A8_UNORM || (format > 86 && format <= 88))
        return S_OK;
    return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
}

// 0x7FF4E15BD48 CBitmapColorKey::GetSupportedColorKeyFormat
// The format itself, or 128bpp float for the others.
DXGI_FORMAT CBitmapColorKey::GetSupportedColorKeyFormat(DXGI_FORMAT format)
{
    return SUCCEEDED(IsSupportedColorKeyFormat(format)) ? format : DXGI_FORMAT_R32G32B32A32_FLOAT;
}

// 0x7FF4E15C0F4 CBitmapColorKey::Initialize
HRESULT CBitmapColorKey::Initialize(IMILBitmapSource *pSource, const CColorKey *pKey)
{
    DXGI_FORMAT format;
    bool fPremultiplied;
    ColorSpace colorSpace;
    HRESULT hr = DXGIFormatFromIBitmapSource(pSource, &format, &fPremultiplied, &colorSpace);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 335);
        return hr;
    }
    DXGI_FORMAT supported = GetSupportedColorKeyFormat(format);
    m_format = supported;
    if (format == supported)
    {
        m_pSource = pSource;
        pSource->AddRef();
    }
    else
    {
        hr = CFormatConverter::HrConvertBitmapNoHalftone(supported, m_fPremultiplied, pSource, &m_pSource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 348);
            return hr;
        }
    }
    hr = DXGIFormatFromIBitmapSource(m_pSource, &m_format, &m_fPremultiplied, &m_colorSpace);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 364);
        return hr;
    }
    hr = ProcessColorKey(pKey);
    if (FAILED(hr))
        DoStackCapture(hr, 369);
    return hr;
}

// A float to half, saturating magnitudes above 65520 to 0x7FFF with the sign.
static WORD HalfSaturate(float f)
{
    UINT bits;
    memcpy(&bits, &f, sizeof(bits));
    if ((bits & 0x7FFFFFFF) <= 0x47FFEFFF)
        return CFloat16(f).m_bits;
    return (WORD)((bits >> 16) | 0x7FFF);
}

// 0x7FF4E15BD68 CBitmapColorKey::ProcessColorKey
// The key (scRGB floats) in the pixel format: the float forms are re-encoded to sRGB for sRGB sources; the byte forms
// always go through the sRGB encoding of the original key.
HRESULT CBitmapColorKey::ProcessColorKey(const CColorKey *pKey)
{
    D3DCOLORVALUE min, max;
    if (m_colorSpace == ColorSpace_sRGB)
    {
        min = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&pKey->m_min);
        max = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&pKey->m_max);
    }
    else if (m_colorSpace == ColorSpace_scRGB)
    {
        min = pKey->m_min;
        max = pKey->m_max;
    }
    else
    {
        DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, 220);
        return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
    }

    switch (m_format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        m_minF = min;
        m_maxF = max;
        return S_OK;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        m_minF16.r = HalfSaturate(min.r);
        m_minF16.g = HalfSaturate(min.g);
        m_minF16.b = HalfSaturate(min.b);
        m_minF16.a = HalfSaturate(min.a);
        m_maxF16.r = HalfSaturate(max.r);
        m_maxF16.g = HalfSaturate(max.g);
        m_maxF16.b = HalfSaturate(max.b);
        m_maxF16.a = HalfSaturate(max.a);
        return S_OK;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    {
        UINT c = Convert_MilColorF_scRGB_To_MilColorB_sRGB(&pKey->m_min);
        m_minCCR = { (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c, (BYTE)(c >> 24) };
        c = Convert_MilColorF_scRGB_To_MilColorB_sRGB(&pKey->m_max);
        m_maxCCR = { (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c, (BYTE)(c >> 24) };
        return S_OK;
    }
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    {
        UINT c = Convert_MilColorF_scRGB_To_MilColorB_sRGB(&pKey->m_min);
        memcpy(&m_minCC, &c, 4);
        c = Convert_MilColorF_scRGB_To_MilColorB_sRGB(&pKey->m_max);
        memcpy(&m_maxCC, &c, 4);
        return S_OK;
    }
    default:
        DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, 301);
        return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
    }
}

// 0x7FF4E15C3B0 CBitmapColorKey::ApplyColorKeyToBuffer
HRESULT CBitmapColorKey::ApplyColorKeyToBuffer(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    switch (m_format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        ApplyRangeColorKey(prc, cbStride, cbBufferSize, pbBuffer, m_minF, m_maxF, nullptr);
        break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        ApplyRangeColorKey(prc, cbStride, cbBufferSize, pbBuffer, m_minF16, m_maxF16, nullptr);
        break;
    case DXGI_FORMAT_R8G8B8A8_UNORM:
        ApplyRangeColorKey(prc, cbStride, cbBufferSize, pbBuffer, m_minCCR, m_maxCCR, nullptr);
        break;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
        ApplyRangeColorKey(prc, cbStride, cbBufferSize, pbBuffer, m_minCC, m_maxCC, (const GpCC *)nullptr);
        break;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    {
        UINT opaque = 0xFF000000;
        ApplyRangeColorKey(prc, cbStride, cbBufferSize, pbBuffer, m_minCC, m_maxCC,
                           reinterpret_cast<const GpCC *>(&opaque));
        break;
    }
    default:
        DoStackCapture(WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT, 758);
        return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
    }
    return S_OK;
}

// 0x7FF4E15C1D4 CBitmapColorKey::HrFindInterface
HRESULT CBitmapColorKey::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILBitmapSource)
        *ppv = static_cast<IMILBitmapSource *>(this);
    else if (riid == IID_IDWMPixelFormat)
        *ppv = static_cast<IDWMPixelFormat *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E15C25C CBitmapColorKey::GetSize
HRESULT CBitmapColorKey::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    return m_pSource->GetSize(puiWidth, puiHeight);
}

// 0x7FF4E15C270 CBitmapColorKey::GetPixelFormat
// A 32bppBGRX source is keyed into premultiplied 32bppBGRA.
HRESULT CBitmapColorKey::GetPixelFormat(MilPixelFormat::Enum *pFormat)
{
    if (m_format == DXGI_FORMAT_B8G8R8X8_UNORM)
        *pFormat = MilPixelFormat::PBGRA32bpp;
    else
        *pFormat = DXGIFormatToPixelFormat(m_format, m_fPremultiplied);
    return S_OK;
}

// 0x7FF4E0E93A4 CBitmapColorKey::GetResolution
HRESULT CBitmapColorKey::GetResolution(double *pDpiX, double *pDpiY)
{
    *pDpiX = 96.0;
    *pDpiY = 96.0;
    return S_OK;
}

// 0x7FF4E155628 CFlipChain::ProcessSection (folded `return E_NOTIMPL`: the CopyPalette slot)
HRESULT CBitmapColorKey::CopyPalette(IMILPalette *pPalette)
{
    UNREFERENCED_PARAMETER(pPalette);
    return E_NOTIMPL;
}

// 0x7FF4E14B340 CMILBitmapSourceFromWic::GetCBitmapNoRef (folded)
HRESULT CBitmapColorKey::GetCBitmapNoRef(CBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(ppBitmap);
    return E_NOINTERFACE;
}

// 0x7FF4E15C2A4 CBitmapColorKey::CopyPixels
HRESULT CBitmapColorKey::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    WICRect rcAll = { 0, 0, 0, 0 };
    HRESULT hr;
    UINT line;
    if (!prc)
    {
        UINT width, height;
        hr = m_pSource->GetSize(&width, &height);
        if (FAILED(hr))
        {
            line = 491;
            goto Fail;
        }
        rcAll.Width = width;
        rcAll.Height = height;
        prc = &rcAll;
    }
    hr = HrCheckBufferSize(m_format, cbStride, prc, cbBufferSize);
    if (FAILED(hr))
    {
        line = 502;
        goto Fail;
    }
    hr = m_pSource->CopyPixels(prc, cbStride, cbBufferSize, pbBuffer);
    if (FAILED(hr))
    {
        line = 510;
        goto Fail;
    }
    hr = ApplyColorKeyToBuffer(prc, cbStride, cbBufferSize, pbBuffer);
    if (FAILED(hr))
    {
        line = 518;
        goto Fail;
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E15C8C8 CBitmapColorKey::GetPixelFormat
HRESULT CBitmapColorKey::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_format;
    return S_OK;
}

// 0x7FF4E15C8BC CBitmapColorKey::HasPremultipliedAlpha
BOOL CBitmapColorKey::HasPremultipliedAlpha()
{
    return m_fPremultiplied;
}

// 0x7FF4E0D723C CMilCrossThreadTransport::GetMarshalType (folded: the field at +0x30)
ColorSpace CBitmapColorKey::GetColorSpace()
{
    return m_colorSpace;
}

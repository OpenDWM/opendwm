// docs/CFormatConverter.md

#include "CFormatConverter.h"
#include "CMILBitmapSourceFromWic.h"
#include "CPalette.h"
#include "Instrumentation.h"

const IID IID_IWICDecoderBitmapSource = { 0x4BE49267, 0x6E40, 0x48C3,
                                          { 0xAF, 0x9B, 0x4B, 0x3D, 0xE6, 0xD8, 0x00, 0xC9 } };

// 0x7FF4E10E044 CFormatConverter::CFormatConverter
CFormatConverter::CFormatConverter()
{
    m_pSource = nullptr;
    m_pSourceBitmap = nullptr;
    m_pPalette = nullptr;
    m_fDXGI = FALSE;
    m_dstDXGIFormat = DXGI_FORMAT_UNKNOWN;
    m_fDstPremultiplied = false;
    m_srcDXGIFormat = DXGI_FORMAT_UNKNOWN;
    m_pRowBuffer = nullptr;
    m_width = 0;
    m_height = 0;
}

// 0x7FF4E10D550 CFormatConverter::~CFormatConverter
// 0x7FF4E10D510 CFormatConverter::`vector deleting destructor'
// 0x7FF4E165B80 [thunk]:CFormatConverter::`vector deleting destructor'`adjustor{16}'
CFormatConverter::~CFormatConverter()
{
    if (m_pSource)
        m_pSource->Release();
    if (m_pSourceBitmap)
        m_pSourceBitmap->Release();
    if (m_pPalette)
        m_pPalette->Release();
    GpFree(m_pRowBuffer);
}

// 0x7FF4E1654A0 CFormatConverter::HrFindInterface
HRESULT CFormatConverter::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILBitmapSource || riid == IID_IMILFormatConverter)
        *ppv = static_cast<IMILFormatConverter *>(this);
    else if (riid == IID_IDWMPixelFormat)
        *ppv = static_cast<IDWMPixelFormat *>(this);
    else if (riid == IID_IWICBitmapSource || riid == IID_IWICFormatConverter)
        *ppv = static_cast<IWICFormatConverter *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E14B340 CMILBitmapSourceFromWic::GetCBitmapNoRef (folded)
HRESULT CFormatConverter::GetCBitmapNoRef(CBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(ppBitmap);
    return E_NOINTERFACE;
}

// 0x7FF4E165264 CFormatConverter::HrCheckSrcPixelFormat
// The MIL formats the scan pipeline handles (1..17, 20..23, 25..27).
HRESULT CFormatConverter::HrCheckSrcPixelFormat(MilPixelFormat::Enum format)
{
    if (format > 0 && (format <= 17 || (format > 19 && (format <= 23 || (format > 24 && format <= 27)))))
        return S_OK;
    return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
}

// 0x7FF4E10DF00 CFormatConverter::HrCheckDstPixelFormat
HRESULT CFormatConverter::HrCheckDstPixelFormat(DXGI_FORMAT format)
{
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT ||
        (format > 9 && (format <= 11 || format == DXGI_FORMAT_R10G10B10A2_UNORM || format == DXGI_FORMAT_R8G8B8A8_UNORM ||
                        (format > 86 && format <= 88))))
        return S_OK;
    return WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
}

// 0x7FF4E165374 CFormatConverter::CheckDstPixelFormat (both IMILFormatConverter slots)
HRESULT CFormatConverter::CheckSrcPixelFormat(MilPixelFormat::Enum format)
{
    return HrCheckSrcPixelFormat(format);
}

HRESULT CFormatConverter::CheckDstPixelFormat(MilPixelFormat::Enum format)
{
    return HrCheckSrcPixelFormat(format);
}

// 0x7FF4E10DC60 CFormatConverter::Initialize
// Validates the formats, keeps the source (and its IMILBitmap form, which is locked instead of copied), collects the
// source and destination palettes (a predefined one for indexed destinations without a palette, gray ramps for the
// gray formats) and builds the scan pipeline. A converter is initialized once.
HRESULT CFormatConverter::Initialize(IMILBitmapSource *pSource, MilPixelFormat::Enum dstFormat,
                                     MilBitmapDitherType::Enum dither, IMILPalette *pPalette, double alphaThreshold,
                                     MilBitmapPaletteType::Enum paletteType)
{
    Enter();
    HRESULT hr = CheckAlphaRatio(alphaThreshold);
    UINT line;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 779);
        goto Fail;
    }
    if (!pSource || !IsValidDitherType(dither) || !IsValidPaletteType(paletteType))
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 787);
    }
    if (FAILED(hr))
        goto Palettes;
    if (m_pSource)
    {
        hr = WINCODEC_ERR_WRONGSTATE;
        DoStackCapture(hr, 796);
        goto Fail;
    }

    pSource->QueryInterface(IID_IMILBitmap, (void **)&m_pSourceBitmap);
    if (m_fDXGI)
    {
        m_dstFormat = DXGIFormatToPixelFormat(m_dstDXGIFormat, m_fDstPremultiplied);
    }
    else
    {
        m_dstFormat = dstFormat;
        m_dstDXGIFormat = PixelFormatToDXGIFormat(dstFormat);
        m_fDstPremultiplied = dstFormat == 16 || dstFormat == 23 || dstFormat == 26 || dstFormat == 69;
    }
    m_dither = dither;
    m_pPalette = pPalette;
    if (pPalette)
        pPalette->AddRef();
    if (!m_fDXGI && !m_pPalette && (UINT)(m_dstFormat - 1) <= 3 && paletteType >= 2)
    {
        CPalette *pNew = HeapNew<CPalette>();
        m_pPalette = pNew ? static_cast<IMILPalette *>(pNew) : nullptr;
        if (!m_pPalette)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 842);
        }
        else
        {
            m_pPalette->AddRef();
            hr = m_pPalette->InitializePredefined(paletteType, FALSE);
            if (FAILED(hr))
                DoStackCapture(hr, 847);
        }
    }

    m_paletteType = paletteType;
    m_alphaThreshold = (float)alphaThreshold;
    if (SUCCEEDED(hr))
    {
        HRESULT hrDXGI = DXGIFormatFromIBitmapSource(pSource, &m_srcDXGIFormat, nullptr, nullptr);
        if (FAILED(hrDXGI))
            DoStackCapture(hrDXGI, 860);
        hr = pSource->GetPixelFormat(&m_srcFormat);
        if (FAILED(hr))
        {
            line = 861;
            goto Trace;
        }
        if (m_fDXGI)
        {
            hr = HrCheckDstPixelFormat(m_dstDXGIFormat);
            if (FAILED(hr))
            {
                line = 882;
                goto Trace;
            }
            hr = HrCheckDstPixelFormat(m_srcDXGIFormat);
            if (FAILED(hr))
            {
                line = 894;
                goto Trace;
            }
        }
        else
        {
            hr = HrCheckSrcPixelFormat(m_dstFormat);
            if (FAILED(hr))
            {
                line = 886;
                goto Trace;
            }
            hr = HrCheckSrcPixelFormat(m_srcFormat);
            if (FAILED(hr))
            {
                line = 898;
                goto Trace;
            }
        }
        hr = pSource->GetSize(&m_width, &m_height);
        if (FAILED(hr))
        {
            line = 904;
            goto Trace;
        }
        if (!m_pSourceBitmap)
        {
            UINT stride;
            if (m_fDXGI)
            {
                hr = HrCalcDWordAlignedScanlineStride(m_width, m_srcDXGIFormat, &stride);
                if (FAILED(hr))
                {
                    line = 917;
                    goto Trace;
                }
            }
            else
            {
                BYTE bpp = GetPixelFormatSize(m_srcFormat);
                if (!bpp || m_width > 0x7FFFFFF8u / bpp)
                {
                    hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                    line = 923;
                    goto Trace;
                }
                stride = (((m_width * bpp + 7) >> 3) + 3) & ~3u;
            }
            void *pRow = GpMalloc(0, stride);
            m_rowStride = stride;
            m_pRowBuffer = static_cast<BYTE *>(pRow);
            if (!pRow)
            {
                hr = E_OUTOFMEMORY;
                line = 934;
                goto Trace;
            }
        }
        goto Palettes;

    Trace:
        DoStackCapture(hr, line);
    }

Palettes:
    m_srcPalette.Count = 0;
    if (SUCCEEDED(hr) && !m_fDXGI && (UINT)(m_srcFormat - 1) <= 3)
    {
        CPalette *pSrcPalette = HeapNew<CPalette>();
        if (!pSrcPalette)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 950);
        }
        else
        {
            pSrcPalette->AddRef();
            hr = pSource->CopyPalette(static_cast<IMILPalette *>(pSrcPalette));
            if (FAILED(hr))
                DoStackCapture(hr, 961);
        }
        m_srcPalette.Flags = 0;
        if (SUCCEEDED(hr))
        {
            IMILPalette *pMil = static_cast<IMILPalette *>(pSrcPalette);
            hr = pMil->GetColorCount(&m_srcPalette.Count);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 971);
            }
            else
            {
                UINT cActual = 0;
                hr = pMil->GetColors(m_srcPalette.Count, m_srcPalette.Entries, &cActual);
                if (FAILED(hr))
                    DoStackCapture(hr, 981);
            }
        }
        if (pSrcPalette)
            pSrcPalette->Release();
    }

    m_dstPalette.Flags = 0;
    if (!m_fDXGI)
    {
        if (m_dstFormat == MilPixelFormat::BlackWhite)
        {
            m_dstPalette.Entries[1] = 0xFFFFFFFF;
            m_dstPalette.Count = 2;
            m_dstPalette.Entries[0] = 0xFF000000;
        }
        else if (m_dstFormat == MilPixelFormat::Gray2bpp)
        {
            m_dstPalette.Count = 4;
            for (UINT i = 0; i < 4; ++i)
                m_dstPalette.Entries[i] = 0xFF000000 | (0x555555 * i);
        }
        else if (m_dstFormat == MilPixelFormat::Gray4bpp)
        {
            m_dstPalette.Count = 16;
            for (UINT i = 0; i < 16; ++i)
                m_dstPalette.Entries[i] = 0xFF000000 | (0x111111 * i);
        }
        else
        {
            if (FAILED(hr))
                goto Fail;
            if (m_pPalette)
            {
                hr = m_pPalette->GetColorCount(&m_dstPalette.Count);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1032);
                    goto Fail;
                }
                UINT cActual = 0;
                hr = m_pPalette->GetColors(m_dstPalette.Count, m_dstPalette.Entries, &cActual);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1042);
                    goto Fail;
                }
            }
        }
    }
    if (FAILED(hr))
        goto Fail;

    {
        ColorPalette *pDstPalette = nullptr;
        if (m_pPalette || m_dstFormat == 5 || m_dstFormat == 6 || m_dstFormat == 7)
            pDstPalette = reinterpret_cast<ColorPalette *>(&m_dstPalette);
        int threshold = (int)floor((double)(m_alphaThreshold * 2.55f) + 0.5);
        BYTE alphaThresholdByte = threshold <= 255 ? (BYTE)(threshold >= 0 ? threshold : 0) : 0xFF;
        if (m_fDXGI)
        {
            hr = m_pipeline.InitializeForFormatConversion(m_dstDXGIFormat, m_srcDXGIFormat, m_width,
                                                          alphaThresholdByte);
            line = 1069;
        }
        else
        {
            const ColorPalette *pSrcPalette =
                m_srcPalette.Count ? reinterpret_cast<const ColorPalette *>(&m_srcPalette) : nullptr;
            hr = m_pipeline.InitializeForFormatConversion(m_dstFormat, m_srcFormat, pSrcPalette, m_paletteType,
                                                          m_dither, pDstPalette, m_width, alphaThresholdByte);
            line = 1080;
        }
        if (SUCCEEDED(hr))
        {
            m_pSource = pSource;
            pSource->AddRef();
            Leave();
            return hr;
        }
        DoStackCapture(hr, line);
    }

Fail:
    DoStackCapture(hr, 1093);
    Leave();
    return hr;
}

// 0x7FF4E10E464 CFormatConverter::Initialize
HRESULT CFormatConverter::Initialize(IMILBitmapSource *pSource, DXGI_FORMAT dstFormat, bool fPremultiplied,
                                     double alphaThreshold)
{
    m_dstDXGIFormat = dstFormat;
    m_fDstPremultiplied = fPremultiplied;
    m_fDXGI = TRUE;
    return static_cast<IMILFormatConverter *>(this)->Initialize(pSource, MilPixelFormat::DontCare,
                                                               MilBitmapDitherType::None, nullptr, alphaThreshold,
                                                               MilBitmapPaletteType::Custom);
}

// 0x7FF4E1655C0 CFormatConverter::Initialize
HRESULT CFormatConverter::Initialize(IWICBitmapSource *pSource, REFWICPixelFormatGUID dstFormat,
                                     WICBitmapDitherType dither, IWICPalette *pPalette, double alphaThreshold,
                                     WICBitmapPaletteType paletteType)
{
    HRESULT hr;
    UINT line;
    IMILPalette *pMilPalette = nullptr;
    IMILBitmapSource *pMilSource = nullptr;
    Enter();
    if (!pSource)
    {
        hr = E_INVALIDARG;
        line = 711;
        goto Fail;
    }
    hr = CheckAlphaRatio(alphaThreshold);
    if (FAILED(hr))
    {
        line = 712;
        goto Fail;
    }
    if (pPalette)
    {
        hr = pPalette->QueryInterface(IID_IMILPalette, (void **)&pMilPalette);
        if (FAILED(hr))
        {
            line = 718;
            goto Fail;
        }
    }
    {
        MilPixelFormat::Enum format;
        hr = HrWicPfToMil(dstFormat, &format);
        if (FAILED(hr))
        {
            line = 720;
            goto Fail;
        }
        if (FAILED(pSource->QueryInterface(IID_IMILBitmapSource, (void **)&pMilSource)))
        {
            CMILBitmapSourceFromWic *pWrapper = HeapNew<CMILBitmapSourceFromWic>(static_cast<IWICBitmapSource *>(pSource));
            if (!pWrapper)
            {
                hr = E_OUTOFMEMORY;
                line = 727;
                goto Fail;
            }
            pWrapper->AddRef();
            pMilSource = static_cast<IMILBitmapSource *>(pWrapper);
        }
        hr = static_cast<IMILFormatConverter *>(this)->Initialize(pMilSource, format, (MilBitmapDitherType::Enum)dither,
                                                                 pMilPalette, alphaThreshold,
                                                                 (MilBitmapPaletteType::Enum)paletteType);
        if (SUCCEEDED(hr))
            goto Cleanup;
        line = 733;
    }

Fail:
    DoStackCapture(hr, line);
Cleanup:
    if (pMilPalette)
    {
        pMilPalette->Release();
        pMilPalette = nullptr;
    }
    if (pMilSource)
    {
        pMilSource->Release();
        pMilSource = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E165290 CFormatConverter::CanConvert
HRESULT CFormatConverter::CanConvert(REFWICPixelFormatGUID srcFormat, REFWICPixelFormatGUID dstFormat,
                                     BOOL *pfCanConvert)
{
    *pfCanConvert = FALSE;
    Enter();
    MilPixelFormat::Enum src, dst;
    HRESULT hr = HrWicPfToMil(dstFormat, &dst);
    UINT line;
    if (FAILED(hr))
    {
        line = 197;
        goto Fail;
    }
    hr = HrWicPfToMil(srcFormat, &src);
    if (FAILED(hr))
    {
        line = 198;
        goto Fail;
    }
    hr = static_cast<IMILFormatConverter *>(this)->CheckSrcPixelFormat(src);
    if (FAILED(hr))
    {
        line = 200;
        goto Fail;
    }
    hr = static_cast<IMILFormatConverter *>(this)->CheckDstPixelFormat(dst);
    if (FAILED(hr))
    {
        line = 201;
        goto Fail;
    }
    *pfCanConvert = TRUE;
    Leave();
    return hr;

Fail:
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E10E390 CFormatConverter::HrConvertBitmapNoHalftone
// The source itself when it is already in dstFormat, else a new converter (its IMILBitmapSource view).
HRESULT CFormatConverter::HrConvertBitmapNoHalftone(DXGI_FORMAT dstFormat, bool fPremultiplied,
                                                    IMILBitmapSource *pSource, IMILBitmapSource **ppConverted)
{
    DXGI_FORMAT format;
    HRESULT hr = DXGIFormatFromIBitmapSource(pSource, &format, nullptr, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1277);
        return hr;
    }
    if (format == dstFormat)
    {
        *ppConverted = pSource;
        pSource->AddRef();
        return hr;
    }
    CFormatConverter *pConverter = HeapNew<CFormatConverter>();
    if (!pConverter)
    {
        DoStackCapture(E_OUTOFMEMORY, 1296);
        return E_OUTOFMEMORY;
    }
    pConverter->AddRef();
    hr = pConverter->Initialize(pSource, dstFormat, fPremultiplied, 0.0);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1305);
        pConverter->Release();
    }
    else
    {
        *ppConverted = static_cast<IMILFormatConverter *>(pConverter);
    }
    return hr;
}

// 0x7FF4E10D1D4 CFormatConverter::CopyPixelsHelper
// Converts a locked rectangle of the source row by row.
HRESULT CFormatConverter::CopyPixelsHelper(int x, int y, UINT width, UINT height, UINT srcStride, UINT cbSrc,
                                           BYTE *pbSrc, UINT dstStride, UINT cbDst, BYTE *pbDst)
{
    HRESULT hr;
    if (m_fDXGI)
    {
        hr = HrCheckBufferSize(m_srcDXGIFormat, srcStride, width, height, cbSrc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 392);
            return hr;
        }
        hr = HrCheckBufferSize(m_dstDXGIFormat, dstStride, width, height, cbDst);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 398);
            return hr;
        }
    }
    else
    {
        hr = HrCheckBufferSize(m_srcFormat, srcStride, width, height, cbSrc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 406);
            return hr;
        }
        hr = HrCheckBufferSize(m_dstFormat, dstStride, width, height, cbDst);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 412);
            return hr;
        }
    }
    for (UINT i = 0; i < height; ++i)
    {
        m_pipeline.Run(pbDst, pbSrc, width, x, y + i);
        pbDst += dstStride;
        pbSrc += srcStride;
    }
    return hr;
}

// 0x7FF4E10CFBC CFormatConverter::CopyPixels
// 0x7FF4E165B90 [thunk]:CFormatConverter::CopyPixels`adjustor{16}'
// Locks an IMILBitmap source; otherwise reads the source a row at a time. After a copy of the whole image, WIC
// decoder sources are told to drop their cache.
HRESULT CFormatConverter::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    HRESULT hr;
    UINT line;
    IMILBitmapLock *pLock = nullptr;
    IWICDecoderBitmapSource *pDecoder = nullptr;
    WICRect rcAll = { 0, 0, 0, 0 };
    Enter();
    if (!pbBuffer)
    {
        hr = E_INVALIDARG;
        line = 517;
        goto Trace;
    }
    if (!prc)
    {
        hr = static_cast<IMILFormatConverter *>(this)->GetSize(reinterpret_cast<UINT *>(&rcAll.Width),
                                                               reinterpret_cast<UINT *>(&rcAll.Height));
        if (FAILED(hr))
        {
            line = 523;
            goto Trace;
        }
        prc = &rcAll;
    }
    if (m_fDXGI)
    {
        hr = HrCheckBufferSize(m_dstDXGIFormat, cbStride, prc, cbBufferSize);
        if (FAILED(hr))
        {
            line = 529;
            goto Trace;
        }
    }
    else
    {
        hr = HrCheckBufferSize(m_dstFormat, cbStride, prc, cbBufferSize);
        if (FAILED(hr))
        {
            line = 533;
            goto Trace;
        }
    }

    if (m_pSourceBitmap)
    {
        hr = m_pSourceBitmap->Lock(prc, MilBitmapLock_Read, &pLock);
        if (FAILED(hr))
        {
            line = 549;
            goto Trace;
        }
        BYTE *pbLock = nullptr;
        UINT cbLock = 0, width, height, lockStride;
        hr = pLock->GetDataPointer(&cbLock, &pbLock);
        if (FAILED(hr))
        {
            line = 555;
            goto Trace;
        }
        hr = pLock->GetSize(&width, &height);
        if (FAILED(hr))
        {
            line = 559;
            goto Trace;
        }
        hr = pLock->GetStride(&lockStride);
        if (FAILED(hr))
        {
            line = 563;
            goto Trace;
        }
        hr = CopyPixelsHelper(prc->X, prc->Y, width, height, lockStride, cbLock, pbLock, cbStride, cbBufferSize,
                              pbBuffer);
        if (FAILED(hr))
        {
            line = 575;
            goto Trace;
        }
        goto Cleanup;
    }

    if (!m_pSource)
    {
        hr = WINCODEC_ERR_NOTINITIALIZED;
        line = 591;
        goto Trace;
    }
    {
        WICRect rcRow = { prc->X, prc->Y, prc->Width, 1 };
        BOOL fWholeImage = FALSE;
        if (!prc->X && !prc->Y && (UINT)prc->Width == m_width)
            fWholeImage = (UINT)prc->Height == m_height;
        int x = prc->X;
        int y = prc->Y, yEnd = prc->Height + prc->Y;
        UINT width = prc->Width;
        while (y < yEnd)
        {
            hr = m_pSource->CopyPixels(&rcRow, m_rowStride, m_rowStride, m_pRowBuffer);
            if (FAILED(hr))
            {
                line = 632;
                goto Trace;
            }
            m_pipeline.Run(pbBuffer, m_pRowBuffer, width, x, y);
            pbBuffer += cbStride;
            ++rcRow.Y;
            ++y;
        }
        if (!fWholeImage)
            goto Cleanup;
        hr = m_pSource->QueryInterface(IID_IWICDecoderBitmapSource, (void **)&pDecoder);
        if (FAILED(hr))
        {
            if (hr == E_NOINTERFACE)
                hr = S_OK;
            goto Cleanup;
        }
        hr = pDecoder->ReleaseCachedData();
        if (FAILED(hr))
        {
            line = 658;
            goto Trace;
        }
        goto Cleanup;
    }

Trace:
    DoStackCapture(hr, line);
Cleanup:
    if (pLock)
        pLock->Release();
    if (pDecoder)
        pDecoder->Release();
    if (FAILED(hr))
        DoStackCapture(hr, 675);
    Leave();
    return hr;
}

// 0x7FF4E1658C0 CFormatConverter::GetSize
// 0x7FF4E165B70 [thunk]:CFormatConverter::GetSize`adjustor{16}'
HRESULT CFormatConverter::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    HRESULT hr = WINCODEC_ERR_NOTINITIALIZED;
    Enter();
    if (!puiWidth || !puiHeight)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, puiWidth ? 1167 : 1166);
    }
    else if (m_pSource)
    {
        *puiWidth = m_width;
        *puiHeight = m_height;
        Leave();
        return S_OK;
    }
    DoStackCapture(hr, 1177);
    Leave();
    return hr;
}

// 0x7FF4E16597C CFormatConverter::GetResolution
// 0x7FF4E165BA0 [thunk]:CFormatConverter::GetResolution`adjustor{16}'
HRESULT CFormatConverter::GetResolution(double *pDpiX, double *pDpiY)
{
    HRESULT hr = WINCODEC_ERR_NOTINITIALIZED;
    Enter();
    if (!m_pSource || FAILED(hr = m_pSource->GetResolution(pDpiX, pDpiY)))
        DoStackCapture(hr, 1192);
    Leave();
    return hr;
}

// 0x7FF4E165A18 CFormatConverter::CopyPalette
HRESULT CFormatConverter::CopyPalette(IMILPalette *pPalette)
{
    HRESULT hr;
    UINT line;
    Enter();
    if (m_pPalette)
    {
        hr = pPalette->InitializeFromPalette(m_pPalette);
        if (SUCCEEDED(hr))
        {
            Leave();
            return hr;
        }
        line = 1222;
    }
    else
    {
        hr = WINCODEC_ERR_PALETTEUNAVAILABLE;
        line = 1217;
    }
    DoStackCapture(hr, line);
    DoStackCapture(hr, 1225);
    Leave();
    return hr;
}

// 0x7FF4E165AAC CFormatConverter::CopyPalette
HRESULT CFormatConverter::CopyPalette(IWICPalette *pPalette)
{
    HRESULT hr;
    UINT line;
    IMILPalette *pMilPalette = nullptr;
    Enter();
    if (!pPalette)
    {
        hr = E_INVALIDARG;
        line = 1235;
    }
    else
    {
        hr = pPalette->QueryInterface(IID_IMILPalette, (void **)&pMilPalette);
        if (FAILED(hr))
        {
            line = 1237;
        }
        else
        {
            hr = static_cast<IMILFormatConverter *>(this)->CopyPalette(pMilPalette);
            if (SUCCEEDED(hr))
                goto Cleanup;
            line = 1238;
        }
    }
    DoStackCapture(hr, line);
Cleanup:
    if (pMilPalette)
    {
        pMilPalette->Release();
        pMilPalette = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E1657B0 CFormatConverter::GetPixelFormat
HRESULT CFormatConverter::GetPixelFormat(MilPixelFormat::Enum *pFormat)
{
    HRESULT hr = E_INVALIDARG;
    Enter();
    if (pFormat)
    {
        hr = S_OK;
        *pFormat = m_dstFormat;
    }
    else
    {
        DoStackCapture(E_INVALIDARG, 1125);
    }
    Leave();
    return hr;
}

// 0x7FF4E165830 CFormatConverter::GetPixelFormat
HRESULT CFormatConverter::GetPixelFormat(WICPixelFormatGUID *pFormat)
{
    Enter();
    MilPixelFormat::Enum format;
    HRESULT hr = static_cast<IMILFormatConverter *>(this)->GetPixelFormat(&format);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1136);
    }
    else
    {
        hr = MilPfToWic(format, pFormat);
        if (FAILED(hr))
            DoStackCapture(hr, 1137);
    }
    Leave();
    return hr;
}

// 0x7FF4E165384 CFormatConverter::GetPixelFormat
HRESULT CFormatConverter::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    HRESULT hr = E_INVALIDARG;
    Enter();
    if (pFormat)
    {
        hr = S_OK;
        if (m_fDXGI)
        {
            *pFormat = m_dstDXGIFormat;
        }
        else
        {
            *pFormat = PixelFormatToDXGIFormat(m_dstFormat);
            if (*pFormat == DXGI_FORMAT_UNKNOWN)
            {
                hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
                DoStackCapture(hr, 733);
            }
            if (FAILED(hr))
                DoStackCapture(hr, 232);
        }
    }
    Leave();
    return hr;
}

// 0x7FF4E16542C CFormatConverter::HasPremultipliedAlpha
BOOL CFormatConverter::HasPremultipliedAlpha()
{
    Enter();
    BOOL f;
    if (m_fDXGI)
        f = m_fDstPremultiplied;
    else
        f = m_dstFormat == 16 || m_dstFormat == 23 || m_dstFormat == 26 || m_dstFormat == 69;
    Leave();
    return f;
}

// 0x7FF4E165BB0 CFormatConverter::GetColorSpace
// From the destination format (no lock).
ColorSpace CFormatConverter::GetColorSpace()
{
    if (!m_fDXGI)
    {
        int format = m_dstFormat;
        if (format > 23)
        {
            if (format <= 27)
                return ColorSpace_scRGB;
            if ((UINT)(format - 68) > 1)
                return ColorSpace_Unknown;
        }
        else if (format < 20)
        {
            if (format <= 0)
                return ColorSpace_Unknown;
            if (format > 16)
                return ColorSpace_scRGB;
        }
        return ColorSpace_sRGB;
    }
    DXGI_FORMAT format = m_dstDXGIFormat;
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
        return ColorSpace_scRGB;
    if (format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
        format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM || (format > 86 && format <= 88))
        return ColorSpace_sRGB;
    return ColorSpace_Unknown;
}

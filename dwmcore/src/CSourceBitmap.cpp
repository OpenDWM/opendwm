// docs/CSourceBitmap.md, docs/CCompressedSourceBitmap.md

#include "CSourceBitmap.h"
#include "Instrumentation.h"

// windowscodecs.dll (the SDK headers do not declare it).
extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT SDKVersion, IWICImagingFactory **ppFactory);

// 0x7FF4E0F426C CSourceBitmap::CSourceBitmap
CSourceBitmap::CSourceBitmap()
{
    m_pSource = nullptr;
    m_pSourceBitmap = nullptr;
}

// 0x7FF4E0E5E94 CSourceBitmap::~CSourceBitmap
// 0x7FF4E0E5F20 CUnknownNoRefWrapper<CSourceBitmap>::`scalar deleting destructor' (CSourceBitmap's slot too)
// 0x7FF4E164594 [thunk]:CSourceBitmap::`vector deleting destructor'`adjustor{112}'
CSourceBitmap::~CSourceBitmap()
{
    if (m_pSource)
        m_pSource->Release();
    if (m_pSourceBitmap)
        m_pSourceBitmap->Release();
}

// 0x7FF4E0F4470 CSourceBitmap::HrInit
// Keeps the source even when its description fails (the caller sees the failure).
HRESULT CSourceBitmap::HrInit(IMILBitmapSource *pSource)
{
    HRESULT hr = E_INVALIDARG;
    if (pSource)
    {
        hr = HrInitDataFromBitmapSource(pSource, nullptr);
        if (FAILED(hr))
            DoStackCapture(hr, 1237);
        else
            pSource->QueryInterface(IID_IMILBitmap, (void **)&m_pSourceBitmap);
        m_pSource = pSource;
        pSource->AddRef();
    }
    return hr;
}

// 0x7FF4E0F9C98 CSourceBitmap::CopyPixels
// 0x7FF4E1645C4 [thunk]:CSourceBitmap::CopyPixels`adjustor{24}'
HRESULT CSourceBitmap::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    Enter();
    HRESULT hr = m_pSource->CopyPixels(prc, cbStride, cbBufferSize, pbBuffer);
    Leave();
    return hr;
}

// 0x7FF4E0F4900 CSourceBitmap::Lock
// Reads the rectangle into a buffer the lock owns (writes to it are lost).
HRESULT CSourceBitmap::Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock)
{
    HRESULT hr;
    Enter();
    if (m_pSourceBitmap)
    {
        hr = m_pSourceBitmap->Lock(prcLock, flags, ppLock);
        Leave();
        return hr;
    }

    RECT rc;
    BYTE *pbBuffer = nullptr;
    hr = HrCheckPixelRect(prcLock, &rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1299);
    }
    else
    {
        UINT height = rc.bottom - rc.top;
        UINT stride = 0;
        hr = HrCalcDWordAlignedScanlineStride(rc.right - rc.left, m_format, &stride);
        if (FAILED(hr))
            DoStackCapture(hr, 1312);
        UINT cb = height * stride;
        if (SUCCEEDED(hr))
        {
            hr = (UINT64)height * stride > 0xFFFFFFFF ? HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW) : S_OK;
            if (SUCCEEDED(hr))
            {
                pbBuffer = static_cast<BYTE *>(GpMalloc(0, cb));
                if (!pbBuffer)
                {
                    hr = E_OUTOFMEMORY;
                    DoStackCapture(hr, 1331);
                }
                if (SUCCEEDED(hr))
                {
                    hr = GetIMILBitmap()->CopyPixels(prcLock, stride, cb, pbBuffer);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 1341);
                        GpFree(pbBuffer);
                        pbBuffer = nullptr;
                    }
                    else
                    {
                        hr = HrLock(rc.right - rc.left, rc.bottom - rc.top, m_format, m_fPremultiplied, m_colorSpace,
                                    stride, cb, pbBuffer, flags, ppLock, TRUE);
                        if (SUCCEEDED(hr))
                        {
                            Leave();
                            return hr;
                        }
                        DoStackCapture(hr, 1362);
                    }
                }
            }
        }
        GpFree(pbBuffer);
    }
    Leave();
    return hr;
}

// 0x7FF4E10525C CSourceBitmap::Unlock
// Also frees the CSystemMemoryBitmap pixels, which a source bitmap never has (NULL).
HRESULT CSourceBitmap::Unlock(CBitmapLock *pLock)
{
    HRESULT hr = CBitmap::Unlock(pLock);
    if (FAILED(hr))
        DoStackCapture(hr, 1390);
    GpFree(m_pPixels);
    m_pPixels = nullptr;
    return hr;
}

// ---- CCompressedSourceBitmap -----------------------------------------------------------------------------------------

// 0x7FF4E164720 CCompressedSourceBitmap::CCompressedSourceBitmap
CCompressedSourceBitmap::CCompressedSourceBitmap()
{
    m_pSource = nullptr;
    m_pSourceBitmap = nullptr;
    m_pStream = nullptr;
    m_pvData = nullptr;
    m_cbData = 0;
}

// 0x7FF4E101814 CCompressedSourceBitmap::CCompressedSourceBitmap
// Takes ownership of pvData (GpFree'd by the destructor).
CCompressedSourceBitmap::CCompressedSourceBitmap(void *pvData, ULONG cbData)
{
    m_pvData = pvData;
    m_cbData = cbData;
    m_pSource = nullptr;
    m_pSourceBitmap = nullptr;
    m_pStream = nullptr;
}

// 0x7FF4E1191D0 CCompressedSourceBitmap::~CCompressedSourceBitmap
// 0x7FF4E11918C CCompressedSourceBitmap::`vector deleting destructor'
// 0x7FF4E1649C0 [thunk]:CCompressedSourceBitmap::`vector deleting destructor'`adjustor{112}'
CCompressedSourceBitmap::~CCompressedSourceBitmap()
{
    if (m_pvData)
        GpFree(m_pvData);
    if (m_pStream)
    {
        m_pStream->Release();
        m_pStream = nullptr;
    }
}

// 0x7FF4E1018BC CCompressedSourceBitmap::HrInitFromSource
// Takes ownership of pStream; decodes once to report the format and size.
HRESULT CCompressedSourceBitmap::HrInitFromSource(IWICStream *pStream, double dpiX, double dpiY,
                                                  MilPixelFormat::Enum *pFormat, UINT *puiWidth, UINT *puiHeight)
{
    m_dpiXSource = dpiX;
    m_dpiYSource = dpiY;
    m_pStream = pStream;
    HRESULT hr = DecodeBitmap();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1533);
        return hr;
    }
    hr = m_pSource->GetPixelFormat(pFormat);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1536);
        return hr;
    }
    hr = m_pSource->GetSize(puiWidth, puiHeight);
    if (FAILED(hr))
        DoStackCapture(hr, 1539);
    return hr;
}

// 0x7FF4E1647B0 CCompressedSourceBitmap::HrInitFromPixels
// Copies the encoded bytes, wraps them in a WIC memory stream and decodes once.
HRESULT CCompressedSourceBitmap::HrInitFromPixels(void *pvData, ULONG cbData, double dpiX, double dpiY,
                                                  MilPixelFormat::Enum *pFormat, UINT *puiWidth, UINT *puiHeight)
{
    HRESULT hr;
    UINT line;
    m_pvData = GpMalloc(0, cbData);
    if (!m_pvData)
    {
        hr = E_OUTOFMEMORY;
        line = 1476;
        goto Fail;
    }
    m_cbData = cbData;
    memcpy(m_pvData, pvData, cbData);
    hr = GetWICStream(m_pvData, cbData);
    if (FAILED(hr))
    {
        line = 1483;
        goto Fail;
    }
    m_dpiXSource = dpiX;
    m_dpiYSource = dpiY;
    hr = DecodeBitmap();
    if (FAILED(hr))
    {
        line = 1489;
        goto Fail;
    }
    hr = m_pSource->GetPixelFormat(pFormat);
    if (FAILED(hr))
    {
        line = 1492;
        goto Fail;
    }
    hr = m_pSource->GetSize(puiWidth, puiHeight);
    if (FAILED(hr))
    {
        line = 1495;
        goto Fail;
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    GpFree(m_pvData);
    m_pvData = nullptr;
    m_cbData = 0;
    return hr;
}

// 0x7FF4E1648E0 CCompressedSourceBitmap::GetWICStream
HRESULT CCompressedSourceBitmap::GetWICStream(void *pvData, ULONG cbData)
{
    HRESULT hr = E_FAIL;
    IWICImagingFactory *pFactory = nullptr;
    if (pvData && cbData)
    {
        UINT line;
        hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &pFactory);
        if (FAILED(hr))
        {
            line = 1566;
        }
        else
        {
            hr = pFactory->CreateStream(&m_pStream);
            if (FAILED(hr))
            {
                line = 1567;
            }
            else if (!m_pStream)
            {
                hr = E_HANDLE;
                line = 1568;
            }
            else
            {
                hr = m_pStream->InitializeFromMemory(static_cast<BYTE *>(pvData), cbData);
                if (SUCCEEDED(hr))
                    goto Cleanup;
                line = 1570;
            }
        }
        DoStackCapture(hr, line);
    }
Cleanup:
    if (pFactory)
        pFactory->Release();
    return hr;
}

// 0x7FF4E10310C CCompressedSourceBitmap::DecodeBitmap
// Decodes frame 0 of the stream with the Microsoft decoders, converted to 32bppPBGRA and cached in a WIC bitmap, which
// becomes the source (as IMILBitmap: Windows 7's WIC bitmap implements it).
HRESULT CCompressedSourceBitmap::DecodeBitmap()
{
    HRESULT hr = E_FAIL;
    IWICImagingFactory *pFactory = nullptr;
    IWICBitmapDecoder *pDecoder = nullptr;
    IWICBitmapFrameDecode *pFrame = nullptr;
    IWICBitmap *pWicBitmap = nullptr;
    IWICFormatConverter *pConverter = nullptr;
    IMILBitmapSource *pSource = nullptr;
    UINT line;
    if (!m_pStream)
        return hr;

    hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &pFactory);
    if (FAILED(hr))
    {
        line = 1606;
        goto Fail;
    }
    {
        LARGE_INTEGER zero = {};
        m_pStream->Seek(zero, STREAM_SEEK_SET, nullptr);
    }
    hr = pFactory->CreateDecoderFromStream(m_pStream, &GUID_VendorMicrosoft, WICDecodeMetadataCacheOnDemand,
                                           &pDecoder);
    if (FAILED(hr))
    {
        line = 1611;
        goto Fail;
    }
    if (!pDecoder)
    {
        hr = E_HANDLE;
        line = 1612;
        goto Fail;
    }
    hr = pDecoder->GetFrame(0, &pFrame);
    if (FAILED(hr))
    {
        line = 1614;
        goto Fail;
    }
    hr = pFactory->CreateFormatConverter(&pConverter);
    if (FAILED(hr))
    {
        line = 1615;
        goto Fail;
    }
    hr = pConverter->Initialize(pFrame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom);
    if (FAILED(hr))
    {
        line = 1624;
        goto Fail;
    }
    hr = pFactory->CreateBitmapFromSource(pConverter, WICBitmapCacheOnLoad, &pWicBitmap);
    if (FAILED(hr))
    {
        line = 1626;
        goto Fail;
    }
    if (!pWicBitmap)
    {
        hr = E_HANDLE;
        line = 1627;
        goto Fail;
    }
    hr = pWicBitmap->QueryInterface(IID_IMILBitmap, (void **)&pSource);
    if (FAILED(hr))
    {
        line = 1633;
        goto Fail;
    }
    if (!pSource)
    {
        hr = E_HANDLE;
        line = 1634;
        goto Fail;
    }
    hr = pWicBitmap->SetResolution(m_dpiXSource, m_dpiYSource);
    if (FAILED(hr))
    {
        line = 1636;
        goto Fail;
    }
    hr = HrInitDataFromBitmapSource(pSource, nullptr);
    if (FAILED(hr))
    {
        line = 1638;
        goto Fail;
    }
    m_pSource = pSource;
    pSource->AddRef();
    goto Cleanup;

Fail:
    DoStackCapture(hr, line);
Cleanup:
    if (pFactory)
        pFactory->Release();
    if (pDecoder)
        pDecoder->Release();
    if (pFrame)
        pFrame->Release();
    if (pWicBitmap)
        pWicBitmap->Release();
    if (pConverter)
        pConverter->Release();
    if (pSource)
        pSource->Release();
    return hr;
}

// 0x7FF4E1059F8 CCompressedSourceBitmap::RemoveSystemMemoryCopy
// Drops the decoded WIC bitmap (the next CopyPixels decodes again).
void CCompressedSourceBitmap::RemoveSystemMemoryCopy()
{
    if (m_pPixels)
    {
        GpFree(m_pPixels);
        m_pPixels = nullptr;
    }
    if (m_pSource)
    {
        m_pSource->Release();
        m_pSource = nullptr;
    }
}

// 0x7FF4E105940 CCompressedSourceBitmap::CopyPixels
// 0x7FF4E1649E0 [thunk]:CCompressedSourceBitmap::CopyPixels`adjustor{24}'
HRESULT CCompressedSourceBitmap::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    HRESULT hr;
    Enter();
    if (!m_pSource)
    {
        hr = DecodeBitmap();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1678);
            goto Done;
        }
    }
    hr = m_pSource->CopyPixels(prc, cbStride, cbBufferSize, pbBuffer);
    if (FAILED(hr))
        DoStackCapture(hr, 1686);
Done:
    RemoveSystemMemoryCopy();
    Leave();
    return hr;
}

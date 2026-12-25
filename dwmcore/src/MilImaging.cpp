// The MIL imaging IIDs and the free bitmap helpers (Globals.md section 6.4).

#include "MilImaging.h"
#include "CSourceBitmap.h"
#include "CDemandBitmap.h"
#include "Instrumentation.h"
#include "TMilRect.h"

const IID IID_IMILBitmapSource = { 0x7543696A, 0xBC8D, 0x46B0, { 0x5F, 0x81, 0x8D, 0x95, 0x72, 0x89, 0x72, 0xBE } };
const IID IID_IMILBitmap = { 0xB1784D3F, 0x8115, 0x4763, { 0x13, 0xAA, 0x32, 0xED, 0xDB, 0x68, 0x29, 0x4A } };
const IID IID_IMILBitmapLock = { 0xA67B2B53, 0x8FA1, 0x4155, { 0x8F, 0x64, 0x0C, 0x24, 0x7A, 0x8F, 0x84, 0xCD } };
const IID IID_IMILCBitmapLock = { 0x64CD1766, 0x561C, 0x4379, { 0x85, 0x7A, 0xFF, 0x70, 0xF3, 0x6C, 0xD8, 0x2C } };
const IID IID_IMILPalette = { 0xCA8E206F, 0xF22C, 0x4AF7, { 0x6F, 0xBA, 0x7B, 0xED, 0x5E, 0xB1, 0xC9, 0x2F } };
const IID IID_IMILFormatConverter = { 0x7E2A746F, 0x25C5, 0x4851, { 0xB3, 0xAF, 0x44, 0x3B, 0x79, 0x63, 0x9E, 0xC0 } };
const IID IID_IMILBitmapScaler = { 0xA767B0F0, 0x1C8C, 0x4AEF, { 0x56, 0x8F, 0xAD, 0xF9, 0x6D, 0xCF, 0xD5, 0xCB } };
const IID IID_IDWMCBitmapThis = { 0xA6C2852A, 0x805A, 0x481B, { 0x9D, 0xED, 0xE1, 0x21, 0x5C, 0x7F, 0xBD, 0xA2 } };
const IID IID_IDWMPixelFormat = { 0x18A0A88E, 0x19AA, 0x4455, { 0xB0, 0xCF, 0x98, 0xCB, 0xEA, 0x89, 0x86, 0x3B } };

// The colour space of a MIL pixel format: 1 for the integer formats, 2 for the float and fixed-point ones.
static HRESULT ColorSpaceFromPixelFormat(MilPixelFormat::Enum format, ColorSpace *pColorSpace)
{
    if (format > 23)
    {
        if (format <= 27)
        {
            *pColorSpace = ColorSpace_scRGB;
            return S_OK;
        }
        if (format > 67 && format <= 69)
        {
            *pColorSpace = ColorSpace_sRGB;
            return S_OK;
        }
    }
    else if (format >= 20)
    {
        *pColorSpace = ColorSpace_sRGB;
        return S_OK;
    }
    else if (format > 0)
    {
        *pColorSpace = format <= 16 ? ColorSpace_sRGB : ColorSpace_scRGB;
        return S_OK;
    }
    return WINCODEC_ERR_INTERNALERROR;
}

// 0x7FF4E0B5CB0 DXGIFormatFromIBitmapSource
// Through IDWMPixelFormat when the source has it; otherwise from the MIL pixel format (which must have a DXGI form).
HRESULT DXGIFormatFromIBitmapSource(IMILBitmapSource *pSource, DXGI_FORMAT *pFormat, bool *pfPremultiplied,
                                    ColorSpace *pColorSpace)
{
    HRESULT hr;
    UINT line;
    *pFormat = DXGI_FORMAT_UNKNOWN;
    IDWMPixelFormat *pPixelFormat = nullptr;
    if (SUCCEEDED(pSource->QueryInterface(IID_IDWMPixelFormat, (void **)&pPixelFormat)))
    {
        hr = pPixelFormat->GetPixelFormat(pFormat);
        if (FAILED(hr))
        {
            line = 515;
            goto Trace;
        }
        if (pfPremultiplied)
            *pfPremultiplied = pPixelFormat->HasPremultipliedAlpha() != 0;
        if (pColorSpace)
            *pColorSpace = pPixelFormat->GetColorSpace();
        goto Cleanup;
    }
    {
        MilPixelFormat::Enum format;
        hr = pSource->GetPixelFormat(&format);
        if (FAILED(hr))
        {
            line = 534;
            goto Trace;
        }
        hr = S_OK;
        *pFormat = PixelFormatToDXGIFormat(format);
        if (*pFormat)
        {
            if (pfPremultiplied)
                *pfPremultiplied = format == MilPixelFormat::PBGRA32bpp || format == MilPixelFormat::PRGBA64bpp ||
                                   format == MilPixelFormat::PRGBA128bppFloat || format == MilPixelFormat::PRGBA32bpp;
        }
        else
        {
            hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
            DoStackCapture(hr, 733);
        }
        if (FAILED(hr))
        {
            line = 535;
            goto Trace;
        }
        if (pColorSpace)
        {
            hr = ColorSpaceFromPixelFormat(format, pColorSpace);
            if (FAILED(hr))
            {
                line = 540;
                goto Trace;
            }
        }
    }
    goto Cleanup;

Trace:
    DoStackCapture(hr, line);
Cleanup:
    if (pPixelFormat)
        pPixelFormat->Release();
    return hr;
}

// 0x7FF4E0C6524 DXGIFormatFromIBitmapLock
// The same for a lock; the alpha and colour space outputs are not written.
HRESULT DXGIFormatFromIBitmapLock(IMILBitmapLock *pLock, DXGI_FORMAT *pFormat, bool *pfPremultiplied,
                                  ColorSpace *pColorSpace)
{
    UNREFERENCED_PARAMETER(pfPremultiplied);
    UNREFERENCED_PARAMETER(pColorSpace);
    HRESULT hr;
    *pFormat = DXGI_FORMAT_UNKNOWN;
    IDWMPixelFormat *pPixelFormat = nullptr;
    if (SUCCEEDED(pLock->QueryInterface(IID_IDWMPixelFormat, (void **)&pPixelFormat)))
    {
        hr = pPixelFormat->GetPixelFormat(pFormat);
        if (FAILED(hr))
            DoStackCapture(hr, 575);
    }
    else
    {
        MilPixelFormat::Enum format;
        hr = pLock->GetPixelFormat(&format);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 594);
        }
        else
        {
            hr = S_OK;
            *pFormat = PixelFormatToDXGIFormat(format);
            if (*pFormat == DXGI_FORMAT_UNKNOWN)
            {
                hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;
                DoStackCapture(hr, 733);
            }
            if (FAILED(hr))
                DoStackCapture(hr, 595);
        }
    }
    if (pPixelFormat)
        pPixelFormat->Release();
    return hr;
}

// 0x7FF4E0F4360 HrCreateBitmapFromSource
// The source's own CBitmap when it is one (unless a copy is asked for), else a new CSourceBitmap (on demand),
// CDemandBitmap (bands) or CSystemMemoryBitmap (copy) over it.
HRESULT HrCreateBitmapFromSource(IMILBitmapSource *pSource, MilBitmapCreateCacheOption::Enum option,
                                 CBitmap **ppBitmap)
{
    HRESULT hr;
    CBitmap *pBitmap = nullptr;
    if (option != MilBitmapCreateCacheOption::CacheOnLoad)
    {
        IDWMCBitmapThis *pThis = nullptr;
        hr = pSource->QueryInterface(IID_IDWMCBitmapThis, (void **)&pThis);
        if (SUCCEEDED(hr))
        {
            if (!pThis)
                goto Existing;
            hr = pThis->GetDWMCBitmapNoRef(&pBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 481);
        }
        if (pThis)
            pThis->Release();
    Existing:
        if (SUCCEEDED(hr))
        {
            pBitmap->AddRef();
            goto Done;
        }
    }

    hr = S_OK;
    switch (option)
    {
    case MilBitmapCreateCacheOption::CacheOnDemand:
        pBitmap = HeapNew<CSourceBitmap>();
        break;
    case MilBitmapCreateCacheOption::CacheDemandBands:
        pBitmap = HeapNew<CDemandBitmap>();
        break;
    case MilBitmapCreateCacheOption::CacheOnLoad:
        pBitmap = HeapNew<CSystemMemoryBitmap>();
        break;
    default:
        hr = E_INVALIDARG;
        DoStackCapture(hr, 1135);
        break;
    }
    if (!pBitmap)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 1140);
        goto Cleanup;
    }
    pBitmap->AddRef();
    if (FAILED(hr))
        goto Cleanup;
    hr = pBitmap->HrInit(pSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1149);
        goto Cleanup;
    }

Done:
    pBitmap->AddRef();
    *ppBitmap = pBitmap;
Cleanup:
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E110078 GetBitmapSourceBounds
// (0, 0, width, height) in float, the size read as signed integers.
HRESULT GetBitmapSourceBounds(IMILBitmapSource *pSource, MilRectF *prc)
{
    UINT width, height;
    HRESULT hr = pSource->GetSize(&width, &height);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 274);
        return hr;
    }
    prc->left = 0.0f;
    prc->top = 0.0f;
    prc->right = (float)(int)width;
    prc->bottom = (float)(int)height;
    return hr;
}

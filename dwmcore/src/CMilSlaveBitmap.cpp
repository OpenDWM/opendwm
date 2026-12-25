// docs/CMilSlaveBitmap.md

#include "CMilSlaveBitmap.h"
#include "CDrawingContext.h"
#include "CBitmap.h"
#include "CMilSlaveHandleTable.h"
#include "CPalette.h"
#include "CSourceBitmap.h"
#include "NtDll.h"
#include "PixelFormat.h"

// The expected failure of UpdateSource (MILINSTRUMENTATIONHRESULTLIST 0x7FF4E182B10).
static const HRESULT s_rgUpdateSourceIgnore[] = { E_HANDLE };

// 0x7FF4E0E1E30 CMilSlaveBitmap::CMilSlaveBitmap
// The factory does not zero the object.
CMilSlaveBitmap::CMilSlaveBitmap(CComposition *pComposition)
{
    UNREFERENCED_PARAMETER(pComposition);
    m_width = 0;
    m_height = 0;
    m_stride = 0;
    m_offset = 0;
    m_hSection = nullptr;
    m_pvView = nullptr;
    m_pBitmap = nullptr;
    m_format = DXGI_FORMAT_UNKNOWN;
    m_fPremultiplied = true;
    m_colorSpace = static_cast<ColorSpace>(0);
}

// 0x7FF4E0F07EC CMilSlaveBitmap::~CMilSlaveBitmap
CMilSlaveBitmap::~CMilSlaveBitmap()
{
    Dispose();
}

// 0x7FF4E0DE930 CMilSlaveBitmap::IsOfType
bool CMilSlaveBitmap::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_BITMAPSOURCE || type == TYPE_IMAGESOURCE;
}

// 0x7FF4E0DC654 CMilSlaveBitmap::Dispose
void CMilSlaveBitmap::Dispose()
{
    if (m_pBitmap)
    {
        m_pBitmap->Release();
        m_pBitmap = nullptr;
    }
    UnmapSection();
}

// 0x7FF4E0DC67C CMilSlaveBitmap::UnmapSection
void CMilSlaveBitmap::UnmapSection()
{
    if (m_pvView)
    {
        NtUnmapViewOfSection(GetCurrentProcess(), m_pvView);
        m_pvView = nullptr;
    }
    if (m_hSection)
    {
        CloseHandle(m_hSection);
        m_hSection = nullptr;
    }
}

// (inlined three times: ProcessSource, ProcessPixels, ProcessSection; and in Initialize)
// The DXGI format of a pixel format, whether it is premultiplied, and its colour space: the 8-bit and packed formats
// are sRGB, the fixed-point and float ones scRGB; other formats fail.
HRESULT CMilSlaveBitmap::SetPixelFormat(MilPixelFormat::Enum format)
{
    m_format = PixelFormatToDXGIFormat(format);
    m_fPremultiplied = format == MilPixelFormat::PBGRA32bpp || format == MilPixelFormat::PRGBA64bpp ||
                       format == MilPixelFormat::PRGBA128bppFloat || format == MilPixelFormat::PRGBA32bpp;
    if ((format >= MilPixelFormat::Indexed1bpp && format <= MilPixelFormat::PBGRA32bpp) ||
        (format >= MilPixelFormat::BGR32bpp101010 && format <= MilPixelFormat::PRGBA64bpp) ||
        format == MilPixelFormat::RGBA32bpp || format == MilPixelFormat::PRGBA32bpp)
    {
        m_colorSpace = ColorSpace_sRGB;
    }
    else if ((format >= MilPixelFormat::Gray32bppFloat && format <= MilPixelFormat::Gray16bppFixedPoint) ||
             (format >= MilPixelFormat::RGB96bppFixedPoint && format <= MilPixelFormat::RGB128bppFloat))
    {
        m_colorSpace = ColorSpace_scRGB;
    }
    else
    {
        return WINCODEC_ERR_INTERNALERROR;
    }
    return S_OK;
}

// 0x7FF4E0F4804 CMilSlaveBitmap::ProcessSource
HRESULT CMilSlaveBitmap::ProcessSource(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_SOURCE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(SetPixelFormat(static_cast<MilPixelFormat::Enum>(pCmd->pixelFormat)), 461);
    m_width = pCmd->width;
    m_height = pCmd->height;
    m_offset = pCmd->offset;
    m_stride = pCmd->stride;
    {
        IMILBitmap *pBitmap;
        memcpy(&pBitmap, &pCmd->pBitmap, sizeof(pBitmap));
        IFC(UpdateSource(pBitmap), 468);
    }
Cleanup:
    return hr;
}

// 0x7FF4E0F48B0 CMilSlaveBitmap::UpdateSource
// Takes the client's reference on the bitmap.
HRESULT CMilSlaveBitmap::UpdateSource(IMILBitmap *pBitmap)
{
    HRESULT hr = S_OK;
    Dispose();
    if (pBitmap)
    {
        m_pBitmap = pBitmap;
    }
    else
    {
        hr = E_HANDLE;
        MilInstrumentationCheckHR(3, s_rgUpdateSourceIgnore, ARRAYSIZE(s_rgUpdateSourceIgnore), hr, 495);
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14F594 CMilSlaveBitmap::ProcessPixels
// The rows (height * stride bytes) and the palette's colours, padded to 4 bytes, must be exactly the blob.
HRESULT CMilSlaveBitmap::ProcessPixels(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_PIXELS *pCmd,
                                       const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = E_INVALIDARG;
    IMILBitmap *pBitmap = nullptr;
    IMILPalette *pPalette = nullptr;
    CBitmap *pCachedBitmap = nullptr;
    CBitmap *pFailedBitmap = nullptr;
    const BYTE *pbData = static_cast<const BYTE *>(pvData);
    UINT cbPixels = 0;

    Dispose();
    if (!pbData)
        goto Cleanup;

    {
        unsigned __int64 cbPixels64 = static_cast<unsigned __int64>(pCmd->height) * pCmd->stride;
        if (cbPixels64 > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 345);
        cbPixels = static_cast<UINT>(cbPixels64);

        unsigned __int64 cbColors64 = 4ull * pCmd->cPaletteColors;
        if (cbColors64 > 0xFFFFFFFF)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 349);
        UINT cbColors = static_cast<UINT>(cbColors64);

        UINT cbTotal = cbColors + cbPixels;
        if (cbTotal < cbColors)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 351);
        UINT cbAligned = (cbTotal + 3) & ~3u;
        if (cbAligned < cbTotal)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 357);
        if (cbAligned != cbData)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 365);
    }

    m_width = pCmd->width;
    m_height = pCmd->height;
    IFC(SetPixelFormat(static_cast<MilPixelFormat::Enum>(pCmd->pixelFormat)), 372);
    m_stride = pCmd->stride;
    m_offset = pCmd->offset;

    // The buffer size given is the whole blob (rows and colours).
    IFC(MILCreateBitmapFromMemory(m_width, m_height, m_format, m_fPremultiplied, m_colorSpace, m_stride, cbData,
                                  const_cast<BYTE *>(pbData), &pBitmap),
        387);
    IFC(pBitmap->SetResolution(pCmd->dpiX, pCmd->dpiY), 389);

    if (pCmd->cPaletteColors)
    {
        CPalette *pCPalette = HeapNew<CPalette>();
        pPalette = pCPalette ? static_cast<IMILPalette *>(pCPalette) : nullptr;
        if (!pPalette)
            IFCFAIL(E_OUTOFMEMORY, 402);
        pPalette->AddRef();
        IFC(pPalette->InitializeCustom(reinterpret_cast<UINT *>(const_cast<BYTE *>(pbData) + cbPixels),
                                       pCmd->cPaletteColors),
            407);
        IFC(pBitmap->SetPalette(pPalette), 409);
    }

    hr = HrCreateBitmapFromSource(pBitmap, MilBitmapCreateCacheOption::CacheOnLoad, &pCachedBitmap);
    if (SUCCEEDED(hr))
    {
        m_pBitmap = pCachedBitmap ? static_cast<IMILBitmap *>(pCachedBitmap) : nullptr;
    }
    else
    {
        DoStackCapture(hr, 419);
        pFailedBitmap = pCachedBitmap;
    }

Cleanup:
    if (pBitmap)
        pBitmap->Release();
    if (pPalette)
        pPalette->Release();
    if (pFailedBitmap)
        pFailedBitmap->Release();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14F47C CMilSlaveBitmap::ProcessCompressedPixels
HRESULT CMilSlaveBitmap::ProcessCompressedPixels(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_BITMAP_COMPRESSEDPIXELS *pCmd, const void *pvData,
                                                 UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = E_INVALIDARG;
    Dispose();
    if (pvData)
    {
        CCompressedSourceBitmap *pBitmap = HeapNew<CCompressedSourceBitmap>();
        if (!pBitmap)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 195);
        }
        else
        {
            pBitmap->AddRef();
            MilPixelFormat::Enum format;
            hr = pBitmap->HrInitFromPixels(const_cast<void *>(pvData), cbData, pCmd->dpiX, pCmd->dpiY, &format,
                                           &m_width, &m_height);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 206);
            }
            else
            {
                hr = Initialize(format, pBitmap);
                if (FAILED(hr))
                    DoStackCapture(hr, 209);
            }
            pBitmap->Release();
        }
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E101FC0 CMilSlaveBitmap::ProcessCompressedSource
HRESULT CMilSlaveBitmap::ProcessCompressedSource(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_BITMAP_COMPRESSEDSOURCE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    Dispose();
    CCompressedSourceBitmap *pBitmap = HeapNew<CCompressedSourceBitmap>(pCmd->pBuffer, static_cast<ULONG>(pCmd->cbBuffer));
    if (!pBitmap)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 253);
    }
    else
    {
        pBitmap->AddRef();
        MilPixelFormat::Enum format;
        hr = pBitmap->HrInitFromSource(pCmd->pStream, pCmd->dpiX, pCmd->dpiY, &format, &m_width, &m_height);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 263);
        }
        else
        {
            hr = Initialize(format, pBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 266);
        }
        pBitmap->Release();
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E10209C CMilSlaveBitmap::Initialize
// The stride of a decoded bitmap (DWORD aligned) and its format; the bitmap gets a reference.
HRESULT CMilSlaveBitmap::Initialize(MilPixelFormat::Enum format, CCompressedSourceBitmap *pBitmap)
{
    HRESULT hr = S_OK;
    BYTE bpp = GetPixelFormatSize(format);
    if (bpp && m_width <= 0x7FFFFFF8u / bpp)
    {
        m_stride = (((m_width * bpp + 7) >> 3) + 3) & ~3u;
    }
    else
    {
        m_stride = 0;
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    IFC(hr, 286);
    IFC(SetPixelFormat(format), 290);

    m_offset = 0;
    m_pBitmap = pBitmap ? static_cast<IMILBitmap *>(pBitmap) : nullptr;
    if (pBitmap)
        pBitmap->AddRef();

Cleanup:
    return hr;
}

// 0x7FF4E14F1AC CMilSlaveBitmap::ProcessSection
// Maps the client's section (the server's duplicate of its handle) and wraps the pixels at the offset; the section
// and the view stay open with the bitmap.
HRESULT CMilSlaveBitmap::ProcessSection(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_SECTION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = E_INVALIDARG;
    HANDLE hSection = nullptr;
    void *pvView = nullptr;
    IMILBitmap *pBitmap = nullptr;

    Dispose();
    if (!pCmd || !pCmd->hSection)
        goto Cleanup;

    hSection = pCmd->hSection <= 0xFFFFFFFF ? reinterpret_cast<HANDLE>(pCmd->hSection) : INVALID_HANDLE_VALUE;
    {
        LARGE_INTEGER offset;
        offset.QuadPart = 0;
        SIZE_T cbView = 0;
        NTSTATUS status = NtMapViewOfSection(hSection, GetCurrentProcess(), &pvView, 0, 0, &offset, &cbView,
                                             c_ViewUnmap, 0, PAGE_READWRITE);
        if (status < 0)
            IFCFAIL(status | 0x10000000, 102);
    }

    m_width = pCmd->width;
    m_height = pCmd->height;
    IFC(SetPixelFormat(static_cast<MilPixelFormat::Enum>(pCmd->pixelFormat)), 110);
    m_stride = pCmd->stride;
    m_offset = pCmd->offset;

    {
        // The bytes of the rows: the last one counts only its pixels (the DXGI bits per pixel, inlined).
        UINT cbPixels = 0;
        if (pCmd->height)
        {
            UINT bpp;
            switch (m_format)
            {
            case DXGI_FORMAT_R32G32B32A32_FLOAT: bpp = 128; break;
            case DXGI_FORMAT_R16G16B16A16_FLOAT:
            case DXGI_FORMAT_R16G16B16A16_UNORM: bpp = 64; break;
            case DXGI_FORMAT_R10G10B10A2_UNORM:
            case DXGI_FORMAT_R8G8B8A8_UNORM:
            case DXGI_FORMAT_B8G8R8A8_UNORM:
            case DXGI_FORMAT_B8G8R8X8_UNORM: bpp = 32; break;
            case DXGI_FORMAT_R8_UNORM: bpp = 8; break;
            default: bpp = 0; break;
            }
            cbPixels = m_stride * (pCmd->height - 1) + static_cast<UINT>((static_cast<int>(pCmd->width * bpp) + 7) / 8);
        }

        IFC(MILCreateBitmapFromMemory(m_width, m_height, m_format, m_fPremultiplied, m_colorSpace, m_stride, cbPixels,
                                      static_cast<BYTE *>(pvView) + pCmd->offset, &pBitmap),
            123);
    }
    IFC(pBitmap->SetResolution(pCmd->dpiX, pCmd->dpiY), 125);

    m_hSection = hSection;
    m_pvView = pvView;
    m_pBitmap = pBitmap;
    hSection = nullptr;
    pvView = nullptr;
    pBitmap = nullptr;

Cleanup:
    if (pvView)
        NtUnmapViewOfSection(GetCurrentProcess(), pvView);
    if (hSection)
        CloseHandle(hSection);
    if (pBitmap)
        pBitmap->Release();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0EF500 CMilSlaveBitmap::HasContent
bool CMilSlaveBitmap::HasContent()
{
    return m_pBitmap != nullptr;
}

// 0x7FF4E0EF4CC CMilSlaveBitmap::GetResolution
HRESULT CMilSlaveBitmap::GetResolution(double *pDpiX, double *pDpiY)
{
    HRESULT hr;
    if (!m_pBitmap)
        IFCFAIL(WINCODEC_ERR_NOTINITIALIZED, 74);
    IFC(m_pBitmap->GetResolution(pDpiX, pDpiY), 70);
Cleanup:
    return hr;
}

// 0x7FF4E0C76E0 CMilSlaveBitmap::GetBitmapSource
HRESULT CMilSlaveBitmap::GetBitmapSource(IMILBitmapSource **ppSource)
{
    IMILBitmapSource *pSource = m_pBitmap;
    if (pSource)
        pSource->AddRef();
    *ppSource = pSource;
    return S_OK;
}

// 0x7FF4E0B7750 CMilSlaveBitmap::GetPixelFormat
HRESULT STDMETHODCALLTYPE CMilSlaveBitmap::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_format;
    return S_OK;
}

// 0x7FF4E14B7E8 CMilSlaveBitmap::HasPremultipliedAlpha
BOOL STDMETHODCALLTYPE CMilSlaveBitmap::HasPremultipliedAlpha()
{
    return m_fPremultiplied;
}

// 0x7FF4E0C7654 CMilSlaveBitmap::GetColorSpace (the folded body of CShape::GetFigureCount)
ColorSpace STDMETHODCALLTYPE CMilSlaveBitmap::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E14F198 CMilSlaveBitmap::Draw
HRESULT CMilSlaveBitmap::Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode)
{
    return pContext->DrawBitmap(this, wrapMode);
}

// 0x7FF4E110044 CMilSlaveBitmap::GetBounds
HRESULT CMilSlaveBitmap::GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds)
{
    UNREFERENCED_PARAMETER(pBounder);
    if (!m_pBitmap)
    {
        DoStackCapture(WINCODEC_ERR_NOTINITIALIZED, 524);
        return WINCODEC_ERR_NOTINITIALIZED;
    }
    HRESULT hr = GetBitmapSourceBounds(m_pBitmap, prcBounds);
    if (FAILED(hr))
        DoStackCapture(hr, 520);
    return hr;
}

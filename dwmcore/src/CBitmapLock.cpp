// docs/CBitmapLock.md, docs/CBitmapLockUnaligned.md

#include "CBitmapLock.h"
#include "Instrumentation.h"
#include "PixelConvert.h"

// 0x7FF4E0C547C CBitmapLock::CBitmapLock
CBitmapLock::CBitmapLock()
{
    m_fValid = FALSE;
    m_fOwnsData = FALSE;
    m_pBitmap = nullptr;
}

// 0x7FF4E0C5AB8 CBitmapLock::~CBitmapLock
// 0x7FF4E0C5A78 CBitmapLock::`scalar deleting destructor'
CBitmapLock::~CBitmapLock()
{
    Unlock();
}

// 0x7FF4E0C5B24 CBitmapLock::Unlock
// Hands the lock back to the bitmap (IMILBitmap::Unlock), drops the bitmap and frees an owned buffer.
void CBitmapLock::Unlock()
{
    if (m_pBitmap)
    {
        m_pBitmap->Unlock(this);
        if (m_pBitmap)
        {
            m_pBitmap->Release();
            m_pBitmap = nullptr;
        }
        if (m_fOwnsData)
        {
            GpFree(m_pbData);
            m_pbData = nullptr;
        }
    }
    m_fValid = FALSE;
}

// 0x7FF4E0C5990 CBitmapLock::HrInit
HRESULT CBitmapLock::HrInit(IMILBitmap *pBitmap, UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                            ColorSpace colorSpace, UINT stride, UINT cbData, void *pvData, ULONG flags,
                            BOOL fOwnsData)
{
    HRESULT hr = HrCheckBufferSize(format, stride, width, height, cbData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1486);
        return hr;
    }
    m_fValid = TRUE;
    m_width = width;
    m_fOwnsData = fOwnsData;
    m_height = height;
    m_fPremultiplied = fPremultiplied;
    m_format = format;
    m_colorSpace = colorSpace;
    m_stride = stride;
    m_cbData = cbData;
    m_pBitmap = pBitmap;
    m_pbData = static_cast<BYTE *>(pvData);
    pBitmap->AddRef();
    m_flags = flags;
    return hr;
}

// 0x7FF4E0C54F0 CBitmapLock::GetFlags
ULONG CBitmapLock::GetFlags()
{
    return m_flags;
}

// 0x7FF4E0C5BF8 CBitmapLock::CheckValid
HRESULT CBitmapLock::CheckValid()
{
    return m_fValid == 0 ? WINCODEC_ERR_WRONGSTATE : S_OK;
}

// 0x7FF4E0C5C14 CBitmapLock::HrFindInterface
// IMILCBitmapLock answers the object itself (the CMILCOMBase pointer).
HRESULT CBitmapLock::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILBitmapLock)
        *ppv = static_cast<IMILBitmapLock *>(this);
    else if (riid == IID_IWICBitmapLock)
        *ppv = static_cast<IWICBitmapLock *>(this);
    else if (riid == IID_IMILCBitmapLock)
        *ppv = static_cast<CMILCOMBase *>(this);
    else if (riid == IID_IDWMPixelFormat)
        *ppv = static_cast<IDWMPixelFormat *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E10D778 CBitmapLock::GetSize
// 0x7FF4E162F78 [thunk]:CBitmapLock::GetSize`adjustor{8}' (the IWICBitmapLock slot)
HRESULT CBitmapLock::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    HRESULT hr;
    UINT line;
    Enter();
    if (!puiWidth)
    {
        line = 1551;
        hr = E_INVALIDARG;
    }
    else if (!puiHeight)
    {
        line = 1552;
        hr = E_INVALIDARG;
    }
    else
    {
        hr = CheckValid();
        if (SUCCEEDED(hr))
        {
            *puiWidth = m_width;
            *puiHeight = m_height;
            Leave();
            return hr;
        }
        line = 1554;
    }
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E0C5B78 CBitmapLock::GetStride
// 0x7FF4E162EF8 [thunk]:CBitmapLock::GetStride`adjustor{8}'
HRESULT CBitmapLock::GetStride(UINT *pcbStride)
{
    HRESULT hr;
    UINT line;
    Enter();
    if (pcbStride)
    {
        hr = CheckValid();
        if (SUCCEEDED(hr))
        {
            *pcbStride = m_stride;
            Leave();
            return hr;
        }
        line = 1571;
    }
    else
    {
        hr = E_INVALIDARG;
        line = 1569;
    }
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E0C5500 CBitmapLock::GetDataPointer
// 0x7FF4E162F28 [thunk]:CBitmapLock::GetDataPointer`adjustor{8}'
HRESULT CBitmapLock::GetDataPointer(UINT *pcbBufferSize, BYTE **ppbData)
{
    HRESULT hr;
    UINT line;
    Enter();
    if (!ppbData)
    {
        line = 1588;
        hr = E_INVALIDARG;
    }
    else if (!pcbBufferSize)
    {
        line = 1589;
        hr = E_INVALIDARG;
    }
    else
    {
        hr = CheckValid();
        if (SUCCEEDED(hr))
        {
            *pcbBufferSize = m_cbData;
            *ppbData = m_pbData;
            Leave();
            return hr;
        }
        line = 1591;
    }
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E162A40 CBitmapLock::GetPixelFormat
HRESULT CBitmapLock::GetPixelFormat(MilPixelFormat::Enum *pFormat)
{
    HRESULT hr;
    Enter();
    if (!pFormat)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 1622);
    }
    else
    {
        hr = CheckValid();
        if (FAILED(hr))
            DoStackCapture(hr, 1624);
        else
            *pFormat = DXGIFormatToPixelFormat(m_format, m_fPremultiplied);
    }
    Leave();
    return hr;
}

// 0x7FF4E1629B0 CBitmapLock::GetPixelFormat
// The IWICBitmapLock form: the MIL format through MilPfToWic.
HRESULT CBitmapLock::GetPixelFormat(WICPixelFormatGUID *pFormat)
{
    Enter();
    MilPixelFormat::Enum format;
    HRESULT hr = static_cast<IMILBitmapLock *>(this)->GetPixelFormat(&format);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1606);
    }
    else
    {
        hr = MilPfToWic(format, pFormat);
        if (FAILED(hr))
            DoStackCapture(hr, 1610);
    }
    Leave();
    return hr;
}

// 0x7FF4E0C5CCC CBitmapLock::GetPixelFormat
HRESULT CBitmapLock::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    HRESULT hr;
    UINT line;
    Enter();
    if (pFormat)
    {
        hr = CheckValid();
        if (SUCCEEDED(hr))
        {
            *pFormat = m_format;
            Leave();
            return hr;
        }
        line = 1641;
    }
    else
    {
        hr = E_INVALIDARG;
        line = 1639;
    }
    DoStackCapture(hr, line);
    Leave();
    return hr;
}

// 0x7FF4E162AE0 CBitmapLock::HasPremultipliedAlpha
BOOL CBitmapLock::HasPremultipliedAlpha()
{
    Enter();
    BOOL f = m_fPremultiplied;
    Leave();
    return f;
}

// 0x7FF4E162B2C CBitmapLock::GetColorSpace
ColorSpace CBitmapLock::GetColorSpace()
{
    Enter();
    ColorSpace colorSpace = m_colorSpace;
    Leave();
    return colorSpace;
}

// ---- CBitmapLockUnaligned --------------------------------------------------------------------------------------------

// 0x7FF4E162B78 CBitmapLockUnaligned::CBitmapLockUnaligned
CBitmapLockUnaligned::CBitmapLockUnaligned()
{
    m_pbSource = nullptr;
}

// 0x7FF4E162C14 CBitmapLockUnaligned::~CBitmapLockUnaligned
// 0x7FF4E162BD4 CBitmapLockUnaligned::`scalar deleting destructor'
CBitmapLockUnaligned::~CBitmapLockUnaligned()
{
    UnlockUnaligned();
}

// 0x7FF4E162C70 CBitmapLockUnaligned::HrInit
// Allocates an aligned copy of the rectangle (filled for read locks) and locks that copy; the copy is not owned by
// CBitmapLock, UnlockUnaligned writes it back (write locks) and frees it.
HRESULT CBitmapLockUnaligned::HrInit(IMILBitmap *pBitmap, UINT width, UINT height, DXGI_FORMAT format,
                                     bool fPremultiplied, ColorSpace colorSpace, UINT srcStride, UINT cbSrc,
                                     void *pvSrc, ULONG flags, UINT bitOffset, UINT cBitsPerRow)
{
    m_pbSource = static_cast<BYTE *>(pvSrc);
    m_cbSource = cbSrc;
    m_flags = flags;
    m_bitOffset = bitOffset;
    m_srcStride = srcStride;
    m_cBitsPerRow = cBitsPerRow;

    UINT stride;
    HRESULT hr = HrCalcDWordAlignedScanlineStride(width, format, &stride);
    if (FAILED(hr))
        DoStackCapture(hr, 1749);

    BYTE *pbAligned = nullptr;
    if (SUCCEEDED(hr))
    {
        hr = WPF::HrMalloc(0, stride, height, &pbAligned);
        if (FAILED(hr))
            DoStackCapture(hr, 1758);
    }
    UINT cbAligned = height * stride;
    if (FAILED(hr))
        goto Fail;

    if (m_flags & MilBitmapLock_Read)
    {
        const BYTE *pSrc = m_pbSource;
        BYTE *pDst = pbAligned;
        for (UINT y = height; y; --y)
        {
            ReadUnalignedScanline(pDst, pSrc, cBitsPerRow, bitOffset);
            pSrc += srcStride;
            pDst += stride;
        }
    }

    hr = CBitmapLock::HrInit(pBitmap, width, height, format, fPremultiplied, colorSpace, stride, cbAligned, pbAligned,
                             flags, FALSE);
    if (SUCCEEDED(hr))
        return hr;
    DoStackCapture(hr, 1797);

Fail:
    GpFree(pbAligned);
    return hr;
}

// 0x7FF4E162E5C CBitmapLockUnaligned::UnlockUnaligned
void CBitmapLockUnaligned::UnlockUnaligned()
{
    const BYTE *pSrc = m_pbData;
    if (pSrc && (m_flags & MilBitmapLock_Write))
    {
        BYTE *pDst = m_pbSource;
        for (UINT y = 0; y < m_height; ++y)
        {
            WriteUnalignedScanline(pDst, pSrc, m_cBitsPerRow, m_bitOffset);
            pSrc += m_stride;
            pDst += m_srcStride;
        }
    }
    GpFree(m_pbData);
    m_pbData = nullptr;
}

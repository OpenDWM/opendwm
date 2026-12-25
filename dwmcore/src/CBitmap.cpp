// docs/CBitmap.md

#include "CBitmap.h"
#include "CBitmapLock.h"
#include "CPalette.h"
#include "Instrumentation.h"

// 0x7FF4E0DC9E0 CBitmap::CBitmap
CBitmap::CBitmap()
{
    m_serial = 1;
    m_fDirtyListInvalid = TRUE;
    m_pPalette = nullptr;
    m_width = 0;
    m_height = 0;
    m_dpiX = 0.0f;
    m_dpiY = 0.0f;
    m_format = DXGI_FORMAT_UNKNOWN;
    m_fPremultiplied = false;
    m_colorSpace = ColorSpace_Unknown;
    m_pDirtyRects = nullptr;
    m_cDirtyRects = 0;
    m_dirtyBaseSerial = 0;
    m_dirtyLastSerial = 0;
}

// 0x7FF4E0DC8C4 CBitmap::~CBitmap
// 0x7FF4E161FA0 CBitmap::`vector deleting destructor'
// 0x7FF4E162F08 [thunk]:CBitmap::`vector deleting destructor'`adjustor{112}'
CBitmap::~CBitmap()
{
    WPF::g_pProcessHeap->Free(m_pDirtyRects);
    if (m_pPalette)
        m_pPalette->Release();
    m_lockState.CheckNoLocks();
}

// 0x7FF4E0B5AF4 CBitmap::HrFindInterface
HRESULT CBitmap::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILResourceCache)
        *ppv = static_cast<IMILResourceCache *>(this);
    else if (riid == IID_IMILBitmap || riid == IID_IMILBitmapSource)
        *ppv = static_cast<IMILBitmap *>(this);
    else if (riid == IID_IDWMCBitmapThis)
        *ppv = static_cast<IDWMCBitmapThis *>(this);
    else if (riid == IID_IDWMPixelFormat)
        *ppv = static_cast<IDWMPixelFormat *>(this);
    else if (riid == IID_IWICBitmap || riid == IID_IWICBitmapSource)
        *ppv = static_cast<IWICBitmap *>(this);
    else
        return E_NOINTERFACE;
    return S_OK;
}

// 0x7FF4E15D098 CBitmap::HrInit
HRESULT CBitmap::HrInit(IMILBitmapSource *pSource)
{
    UNREFERENCED_PARAMETER(pSource);
    return E_FAIL;
}

// 0x7FF4E0B44A8 (a folded `xor eax, eax`: CBitmap's SourceState slot)
CBitmap::SourceStateEnum CBitmap::SourceState() const
{
    return SourceState_Valid;
}

// 0x7FF4E14B340 CMILBitmapSourceFromWic::GetCBitmapNoRef (folded: every IMILBitmapSource answers E_NOINTERFACE)
HRESULT CBitmap::GetCBitmapNoRef(CBitmap **ppBitmap)
{
    UNREFERENCED_PARAMETER(ppBitmap);
    return E_NOINTERFACE;
}

// 0x7FF4E0C0F40 CBitmap::GetSize
// 0x7FF4E14B290 [thunk]:CBitmap::GetSize`adjustor{24}'
HRESULT CBitmap::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    Enter();
    if (puiWidth && puiHeight)
    {
        *puiWidth = m_width;
        *puiHeight = m_height;
        Leave();
        return S_OK;
    }
    Leave();
    return E_INVALIDARG;
}

// 0x7FF4E0E5530 CBitmap::GetPixelFormat
HRESULT CBitmap::GetPixelFormat(MilPixelFormat::Enum *pFormat)
{
    Enter();
    if (pFormat)
    {
        *pFormat = DXGIFormatToPixelFormat(m_format, m_fPremultiplied);
        Leave();
        return S_OK;
    }
    Leave();
    return E_INVALIDARG;
}

// 0x7FF4E0EF554 CBitmap::GetResolution
// 0x7FF4E14B280 [thunk]:CBitmap::GetResolution`adjustor{24}'
HRESULT CBitmap::GetResolution(double *pDpiX, double *pDpiY)
{
    Enter();
    if (pDpiX && pDpiY)
    {
        *pDpiX = m_dpiX;
        *pDpiY = m_dpiY;
        Leave();
        return S_OK;
    }
    Leave();
    return E_INVALIDARG;
}

// 0x7FF4E162738 CBitmap::SetResolution
// 0x7FF4E14B2A0 [thunk]:CBitmap::SetResolution`adjustor{24}'
HRESULT CBitmap::SetResolution(double dpiX, double dpiY)
{
    Enter();
    m_dpiX = (float)dpiX;
    m_dpiY = (float)dpiY;
    BumpSerial();
    Leave();
    return S_OK;
}

// 0x7FF4E162400 CBitmap::CopyPalette
// WINCODEC_ERR_PALETTEUNAVAILABLE when the bitmap has none.
HRESULT CBitmap::CopyPalette(IMILPalette *pPalette)
{
    Enter();
    HRESULT hr;
    if (!pPalette)
        hr = E_INVALIDARG;
    else if (!m_pPalette)
        hr = WINCODEC_ERR_PALETTEUNAVAILABLE;
    else
    {
        hr = pPalette->InitializeFromPalette(static_cast<IMILPalette *>(m_pPalette));
        if (FAILED(hr))
            DoStackCapture(hr, 314);
    }
    Leave();
    return hr;
}

// 0x7FF4E14B2B0 CBitmap::CopyPalette
HRESULT CBitmap::CopyPalette(IWICPalette *pPalette)
{
    HRESULT hr;
    IMILPalette *pMilPalette = nullptr;
    if (!pPalette)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 284);
    }
    else
    {
        hr = pPalette->QueryInterface(IID_IMILPalette, (void **)&pMilPalette);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 286);
        }
        else
        {
            hr = static_cast<IMILBitmap *>(this)->CopyPalette(pMilPalette);
            if (FAILED(hr))
                DoStackCapture(hr, 287);
        }
    }
    if (pMilPalette)
        pMilPalette->Release();
    return hr;
}

// 0x7FF4E162570 CBitmap::SetPalette
// Creates the palette on first use and copies pPalette into it; a failed copy drops the palette again.
HRESULT CBitmap::SetPalette(IMILPalette *pPalette)
{
    Enter();
    HRESULT hr;
    if (!m_pPalette)
    {
        m_pPalette = HeapNew<CPalette>();
        if (!m_pPalette)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 385);
            goto Fail;
        }
        m_pPalette->AddRef();
    }
    hr = static_cast<IMILPalette *>(m_pPalette)->InitializeFromPalette(pPalette);
    if (SUCCEEDED(hr))
    {
        Leave();
        return hr;
    }

Fail:
    if (m_pPalette)
    {
        m_pPalette->Release();
        m_pPalette = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E1624AC CBitmap::SetPalette
HRESULT CBitmap::SetPalette(IWICPalette *pPalette)
{
    HRESULT hr;
    IMILPalette *pMilPalette = nullptr;
    Enter();
    if (!pPalette)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 363);
    }
    else
    {
        hr = pPalette->QueryInterface(IID_IMILPalette, (void **)&pMilPalette);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 365);
        }
        else
        {
            hr = static_cast<IMILBitmap *>(this)->SetPalette(pMilPalette);
            if (FAILED(hr))
                DoStackCapture(hr, 366);
        }
    }
    if (pMilPalette)
    {
        pMilPalette->Release();
        pMilPalette = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E162380 CBitmap::GetPixelFormat
HRESULT CBitmap::GetPixelFormat(WICPixelFormatGUID *pFormat)
{
    Enter();
    MilPixelFormat::Enum format;
    HRESULT hr = static_cast<IMILBitmap *>(this)->GetPixelFormat(&format);
    if (SUCCEEDED(hr))
        hr = MilPfToWic(format, pFormat);
    Leave();
    return hr;
}

// 0x7FF4E16264C CBitmap::Lock
// The IWICBitmap lock: the IMILBitmap lock, answered as IWICBitmapLock.
HRESULT CBitmap::Lock(const WICRect *prcLock, DWORD flags, IWICBitmapLock **ppLock)
{
    HRESULT hr;
    UINT line;
    IMILBitmapLock *pLock = nullptr;
    Enter();
    if (!prcLock)
    {
        hr = E_INVALIDARG;
        line = 418;
    }
    else if (!ppLock)
    {
        hr = E_INVALIDARG;
        line = 419;
    }
    else
    {
        hr = static_cast<IMILBitmap *>(this)->Lock(prcLock, flags, &pLock);
        if (FAILED(hr))
        {
            line = 421;
        }
        else
        {
            hr = pLock->QueryInterface(IID_IWICBitmapLock, (void **)ppLock);
            if (SUCCEEDED(hr))
                goto Cleanup;
            line = 423;
        }
    }
    DoStackCapture(hr, line);

Cleanup:
    if (pLock)
    {
        pLock->Release();
        pLock = nullptr;
    }
    Leave();
    return hr;
}

// 0x7FF4E0C55B0 CBitmap::Unlock
HRESULT CBitmap::Unlock(CBitmapLock *pLock)
{
    ULONG flags = pLock->GetFlags();
    Enter();
    if (flags & MilBitmapLock_Write)
        m_lockState.UnlockWrite();
    else if (flags & MilBitmapLock_Read)
        m_lockState.UnlockRead();
    Leave();
    return S_OK;
}

// 0x7FF4E0BAE74 CBitmap::GetDWMCBitmapNoRef
HRESULT CBitmap::GetDWMCBitmapNoRef(CBitmap **ppBitmap)
{
    *ppBitmap = this;
    return S_OK;
}

// 0x7FF4E0BAE60 CBitmap::GetPixelFormat
HRESULT CBitmap::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_format;
    return S_OK;
}

// 0x7FF4E0BAE50 CBitmap::HasPremultipliedAlpha
BOOL CBitmap::HasPremultipliedAlpha()
{
    return m_fPremultiplied;
}

// 0x7FF4E0BAE40 CBitmap::GetColorSpace
ColorSpace CBitmap::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E0C4810 CBitmap::GetUniquenessToken
// The content serial (through the CMILResourceCache view).
HRESULT CBitmap::GetUniquenessToken(UINT *pToken)
{
    if (!pToken)
        return E_INVALIDARG;
    *pToken = m_serial;
    return S_OK;
}

// 0x7FF4E0B48A4 CBitmap::AddDirtyRect
// Records a changed rectangle for the device realizations: nothing is tracked while no device caches the bitmap. The
// list restarts when another writer changed the serial or GetDirtyRects consumed it; a full-bitmap rectangle (or NULL)
// empties it, which means "everything"; beyond five rectangles they collapse into their union.
HRESULT CBitmap::AddDirtyRect(const RECT *prc)
{
    HRESULT hr = S_OK;
    if (prc && (prc->left < 0 || prc->top < 0 || prc->right <= prc->left || (UINT)prc->right > m_width ||
                prc->bottom <= prc->top || (UINT)prc->bottom > m_height))
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 508);
        goto Done;
    }
    if (!m_slots.m_cCount)
        goto Done;

    if (m_fDirtyListInvalid || m_dirtyLastSerial != m_serial)
    {
        m_cDirtyRects = 0;
        m_fDirtyListInvalid = FALSE;
    }

    if (!prc || ((UINT)(prc->right - prc->left) == m_width && (UINT)(prc->bottom - prc->top) == m_height))
    {
        m_cDirtyRects = 0;
        goto Done;
    }

    {
        const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc =
            *reinterpret_cast<const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> *>(prc);
        UINT count = m_cDirtyRects;
        if (count)
        {
            const MilRectU &first = m_pDirtyRects[0];
            if (rc.right <= rc.left)
                goto Done;
            if (rc.bottom <= rc.top || (rc.left >= first.left && rc.top >= first.top && rc.right <= first.right &&
                                        rc.bottom <= first.bottom))
                goto Done;
        }
        else
        {
            m_dirtyBaseSerial = m_serial;
        }

        if (count < 5)
        {
            if (!m_pDirtyRects)
            {
                m_pDirtyRects = static_cast<TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> *>(
                    WPF::g_pProcessHeap->Alloc(5 * sizeof(MilRectU)));
                if (!m_pDirtyRects)
                {
                    hr = E_OUTOFMEMORY;
                    DoStackCapture(hr, 575);
                    goto Done;
                }
            }
            m_pDirtyRects[m_cDirtyRects++] = rc;
        }
        else
        {
            do
                m_pDirtyRects[0].Union(m_pDirtyRects[--m_cDirtyRects]);
            while (m_cDirtyRects > 1);
            m_pDirtyRects[0].Union(rc);
        }
    }

Done:
    BumpSerial();
    if (FAILED(hr))
        m_cDirtyRects = 0;
    else
        m_dirtyLastSerial = m_serial;
    return hr;
}

// 0x7FF4E0C65D4 CBitmap::GetDirtyRects
// The rectangles changed since *pSerial (which receives the current serial). False when the caller must assume the
// whole bitmap changed; true with no rectangles when nothing changed.
bool CBitmap::GetDirtyRects(const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> **ppRects, UINT *pcRects,
                            UINT *pSerial)
{
    UINT serialOld = *pSerial;
    UINT serial = m_serial;
    m_fDirtyListInvalid = TRUE;
    *pSerial = serial;
    if (serialOld == m_dirtyBaseSerial && m_dirtyLastSerial == serial && m_cDirtyRects != 0)
    {
        *pcRects = m_cDirtyRects;
        *ppRects = m_pDirtyRects;
        return true;
    }
    *ppRects = nullptr;
    *pcRects = 0;
    return serialOld == serial;
}

// 0x7FF4E0C52E4 CBitmap::HrCheckPixelRect
// *prcOut = the bitmap bounds clipped to *prc. E_INVALIDARG unless *prc is non-empty and entirely inside the bitmap;
// arithmetic overflow for negative or overflowing coordinates. NULL means the whole bitmap.
HRESULT CBitmap::HrCheckPixelRect(const WICRect *prc, RECT *prcOut)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    SetRect(prcOut, 0, 0, m_width, m_height);
    if (!prc)
        return S_OK;

    RECT rc;
    rc.left = prc->X;
    rc.top = prc->Y;
    UINT line;
    if (prc->X < 0)
    {
        line = 678;
        goto Overflow;
    }
    if (prc->Width < 0)
    {
        line = 679;
        goto Overflow;
    }
    {
        UINT right = (UINT)prc->X + (UINT)prc->Width;
        if (right < (UINT)prc->X)
        {
            line = 680;
            goto Overflow;
        }
        if (right > 0x7FFFFFFF)
        {
            line = 681;
            goto Overflow;
        }
        rc.right = right;
    }
    if (prc->Y < 0)
    {
        line = 683;
        goto Overflow;
    }
    if (prc->Height < 0)
    {
        line = 684;
        goto Overflow;
    }
    {
        UINT bottom = (UINT)prc->Y + (UINT)prc->Height;
        if (bottom < (UINT)prc->Y)
        {
            line = 685;
            goto Overflow;
        }
        if (bottom > 0x7FFFFFFF)
        {
            line = 686;
            goto Overflow;
        }
        rc.bottom = bottom;
    }

    IntersectRect(prcOut, &rc, prcOut);
    if (!IsRectEmpty(&rc) && EqualRect(prcOut, &rc))
        return S_OK;
    return E_INVALIDARG;

Overflow:
    DoStackCapture(hrOverflow, line);
    return hrOverflow;
}

// 0x7FF4E0F40D0 CBitmap::HrInitDataFromBitmapSource
// Size, format, alpha, colour space and resolution from the source; fails for the formats CBitmap cannot hold and for
// sizes whose stride or buffer would pass 2^31. The rectangle is ignored in the binary (callers pass NULL).
HRESULT CBitmap::HrInitDataFromBitmapSource(IMILBitmapSource *pSource, WICRect *prc)
{
    UNREFERENCED_PARAMETER(prc);
    HRESULT hr = pSource->GetSize(&m_width, &m_height);
    if (FAILED(hr))
        DoStackCapture(hr, 884);

    hr = DXGIFormatFromIBitmapSource(pSource, &m_format, &m_fPremultiplied, &m_colorSpace);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 903);
        goto Fail;
    }
    {
        BYTE bpp = GetDXGIFormatBitsPerPixel(m_format);
        if (!bpp)
        {
            hr = WINCODEC_ERR_UNKNOWNIMAGEFORMAT;
            DoStackCapture(hr, 910);
            goto Fail;
        }
        if (m_width >= 0x7FFFFFFFu / bpp)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            DoStackCapture(hr, 914);
            goto Fail;
        }
    }
    {
        UINT stride;
        hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &stride);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 926);
            goto Fail;
        }
        if (m_height && stride >= 0x7FFFFFFFu / m_height)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            DoStackCapture(hr, 933);
            goto Fail;
        }
    }
    {
        double dpiX = 0.0, dpiY = 0.0;
        hr = pSource->GetResolution(&dpiX, &dpiY);
        if (FAILED(hr))
            DoStackCapture(hr, 943);
        m_dpiX = (float)dpiX;
        m_dpiY = (float)dpiY;
        if (SUCCEEDED(hr))
            return hr;
    }

Fail:
    if (m_pPalette)
    {
        m_pPalette->Release();
        m_pPalette = nullptr;
    }
    return hr;
}

// 0x7FF4E0C5838 CBitmap::HrLock
// Takes the read or write lock and wraps the rectangle (pvData, already offset to its first pixel) in a CBitmapLock.
// A write lock bumps the serial.
HRESULT CBitmap::HrLock(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace,
                        UINT stride, UINT cbData, void *pvData, ULONG flags, IMILBitmapLock **ppLock, BOOL fOwnsData)
{
    HRESULT hr;
    if (flags & MilBitmapLock_Write)
    {
        hr = m_lockState.LockWrite();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 729);
            return hr;
        }
    }
    else if (flags & MilBitmapLock_Read)
    {
        hr = m_lockState.LockRead();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 733);
            return hr;
        }
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 737);
        return hr;
    }

    CBitmapLock *pLock = HeapNew<CBitmapLock>();
    if (!pLock)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 742);
    }
    else
    {
        pLock->AddRef();
        hr = pLock->HrInit(GetIMILBitmap(), width, height, format, fPremultiplied, colorSpace, stride, cbData, pvData,
                           flags, fOwnsData);
        if (SUCCEEDED(hr))
        {
            if (flags & MilBitmapLock_Write)
                BumpSerial();
            *ppLock = static_cast<IMILBitmapLock *>(pLock);
            return hr;
        }
        DoStackCapture(hr, 755);
    }

    if (flags & MilBitmapLock_Write)
        m_lockState.UnlockWrite();
    else if (flags & MilBitmapLock_Read)
        m_lockState.UnlockRead();
    if (pLock)
        pLock->Release();
    return hr;
}

// 0x7FF4E1627D0 CBitmap::HrLockUnaligned
// The same with a CBitmapLockUnaligned, for rectangles whose left edge is not on a byte boundary.
HRESULT CBitmap::HrLockUnaligned(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                 ColorSpace colorSpace, UINT bitOffset, UINT cBitsPerRow, UINT stride, UINT cbData,
                                 void *pvData, ULONG flags, IMILBitmapLock **ppLock)
{
    HRESULT hr;
    if (flags & MilBitmapLock_Write)
    {
        hr = m_lockState.LockWrite();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 812);
            return hr;
        }
    }
    else if (flags & MilBitmapLock_Read)
    {
        hr = m_lockState.LockRead();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 816);
            return hr;
        }
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 820);
        return hr;
    }

    CBitmapLockUnaligned *pLock = HeapNew<CBitmapLockUnaligned>();
    if (!pLock)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 825);
    }
    else
    {
        pLock->AddRef();
        hr = pLock->HrInit(GetIMILBitmap(), width, height, format, fPremultiplied, colorSpace, stride, cbData, pvData,
                           flags, bitOffset, cBitsPerRow);
        if (SUCCEEDED(hr))
        {
            if (flags & MilBitmapLock_Write)
                BumpSerial();
            *ppLock = static_cast<IMILBitmapLock *>(pLock);
            return hr;
        }
        DoStackCapture(hr, 840);
    }

    if (flags & MilBitmapLock_Write)
        m_lockState.UnlockWrite();
    else if (flags & MilBitmapLock_Read)
        m_lockState.UnlockRead();
    if (pLock)
        pLock->Release();
    return hr;
}

// 0x7FF4E161FE0 CBitmap::CopyPixelsHelper
// Row-by-row copy of (width * bpp + 7) / 8 bytes after checking both buffers.
HRESULT CBitmap::CopyPixelsHelper(DXGI_FORMAT format, UINT width, UINT height, UINT srcStride, UINT cbSrc, BYTE *pbSrc,
                                  UINT dstStride, UINT cbDst, BYTE *pbDst)
{
    HRESULT hr = HrCheckBufferSize(format, srcStride, width, height, cbSrc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 89);
        return hr;
    }
    hr = HrCheckBufferSize(format, dstStride, width, height, cbDst);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 96);
        return hr;
    }

    BYTE bpp = GetDXGIFormatBitsPerPixel(format);
    if (!bpp || width > 0x7FFFFFF8u / bpp)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 98);
        return hr;
    }
    UINT cbRow = (width * bpp + 7) >> 3;
    if (cbRow > dstStride)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 103);
        return hr;
    }
    for (UINT y = height; y; --y)
    {
        memcpy(pbDst, pbSrc, cbRow);
        pbDst += dstStride;
        pbSrc += srcStride;
    }
    return hr;
}

// 0x7FF4E162144 CBitmap::CopyPixels
// 0x7FF4E14B270 [thunk]:CBitmap::CopyPixels`adjustor{24}'
// Locks the rectangle for reading through the concrete Lock and copies it out.
HRESULT CBitmap::CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    if (!pbBuffer)
        return E_INVALIDARG;

    HRESULT hr = S_OK;
    IMILBitmapLock *pLock = nullptr;
    UINT width = 0, height = 0, lockStride = 0;
    WICRect rcAll;
    RECT rc;
    Enter();
    if (!prc)
    {
        rcAll.X = 0;
        rcAll.Y = 0;
        if (m_width > 0x7FFFFFFF)
        {
            rcAll.Width = -1;
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            goto Copy;
        }
        rcAll.Width = m_width;
        if (m_height > 0x7FFFFFFF)
        {
            rcAll.Height = -1;
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            goto Copy;
        }
        rcAll.Height = m_height;
        prc = &rcAll;
    }

    hr = HrCheckPixelRect(prc, &rc);
    if (FAILED(hr))
        goto Copy;
    {
        UINT line;
        hr = GetIMILBitmap()->Lock(prc, MilBitmapLock_Read, &pLock);
        if (FAILED(hr))
        {
            line = 200;
        }
        else
        {
            hr = HrCheckBufferSize(m_format, cbStride, prc, cbBufferSize);
            if (FAILED(hr))
            {
                line = 208;
            }
            else
            {
                hr = pLock->GetSize(&width, &height);
                if (FAILED(hr))
                {
                    line = 213;
                }
                else
                {
                    hr = pLock->GetStride(&lockStride);
                    if (SUCCEEDED(hr))
                        goto Copy;
                    line = 220;
                }
            }
        }
        DoStackCapture(hr, line);
    }

Copy:
    if (SUCCEEDED(hr))
    {
        UINT cbLock = 0;
        BYTE *pbLock = nullptr;
        hr = pLock->GetDataPointer(&cbLock, &pbLock);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 228);
        }
        else
        {
            hr = CopyPixelsHelper(m_format, prc->Width, height, lockStride, cbLock, pbLock, cbStride, cbBufferSize,
                                  pbBuffer);
            if (FAILED(hr))
                DoStackCapture(hr, 243);
        }
    }
    if (pLock)
        pLock->Release();
    Leave();
    return hr;
}

// docs/CSystemMemoryBitmap.md, docs/CClientMemoryBitmap.md

#include "CSystemMemoryBitmap.h"
#include "Instrumentation.h"

// 0x7FF4E0DCFB0 CSystemMemoryBitmap::CSystemMemoryBitmap
CSystemMemoryBitmap::CSystemMemoryBitmap()
{
    m_stride = 0;
    m_pPixels = nullptr;
}

// 0x7FF4E0DCE08 CSystemMemoryBitmap::~CSystemMemoryBitmap
// 0x7FF4E10BBD0 CSystemMemoryBitmap::`vector deleting destructor'
// 0x7FF4E164A00 [thunk]:CSystemMemoryBitmap::`vector deleting destructor'`adjustor{112}'
CSystemMemoryBitmap::~CSystemMemoryBitmap()
{
    if (m_pPixels)
        GpFree(m_pPixels);
}

// 0x7FF4E0F9BE8 CSystemMemoryBitmap::HrInit
HRESULT CSystemMemoryBitmap::HrInit(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                    ColorSpace colorSpace, BOOL fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    UINT stride;
    HRESULT hr = HrCalcDWordAlignedScanlineStride(width, format, &stride);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 235);
        return hr;
    }
    hr = WPF::HrMalloc(0, stride, height, &m_pPixels);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 242);
        return hr;
    }
    m_width = width;
    m_height = height;
    m_fPremultiplied = fPremultiplied;
    m_format = format;
    m_colorSpace = colorSpace;
    m_stride = stride;
    return hr;
}

// 0x7FF4E1645F4 CSystemMemoryBitmap::HrInit
// A copy of the whole source.
HRESULT CSystemMemoryBitmap::HrInit(IMILBitmapSource *pSource)
{
    HRESULT hr = E_INVALIDARG;
    if (pSource)
    {
        UINT line;
        hr = HrInitDataFromBitmapSource(pSource, nullptr);
        if (FAILED(hr))
        {
            line = 277;
        }
        else
        {
            hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &m_stride);
            if (FAILED(hr))
            {
                line = 283;
            }
            else
            {
                hr = WPF::HrMalloc(0, m_stride, m_height, &m_pPixels);
                if (FAILED(hr))
                {
                    line = 294;
                }
                else
                {
                    WICRect rc = { 0, 0, (INT)m_width, (INT)m_height };
                    hr = pSource->CopyPixels(&rc, m_stride, rc.Height * m_stride, m_pPixels);
                    if (SUCCEEDED(hr))
                        return hr;
                    line = 300;
                }
            }
        }
        DoStackCapture(hr, line);
    }
    if (m_pPixels)
    {
        GpFree(m_pPixels);
        m_pPixels = nullptr;
    }
    return hr;
}

// 0x7FF4E0F9E8C CSystemMemoryBitmap::UnsafeUpdateFromSource
// Copies rcSource of the source to (xDest, yDest) of the pixels, unchecked. Only for whole-byte formats.
HRESULT CSystemMemoryBitmap::UnsafeUpdateFromSource(IMILBitmapSource *pSource, MilRectU &rcSource, UINT xDest,
                                                    UINT yDest)
{
    int width = rcSource.right - rcSource.left;
    int height = rcSource.bottom - rcSource.top;
    WICRect rc = { (INT)rcSource.left, (INT)rcSource.top, width, height };
    UINT cbPixel = GetDXGIFormatBitsPerPixel(m_format) >> 3;
    HRESULT hr = pSource->CopyPixels(&rc, m_stride, width * cbPixel + m_stride * (height - 1),
                                     m_pPixels + xDest * cbPixel + (UINT64)(yDest * m_stride));
    if (FAILED(hr))
        DoStackCapture(hr, 210);
    return hr;
}

// The bytes a lock of `height` rows of `width` pixels spans: (height - 1) full strides and the last row.
static UINT LockedBytes(DXGI_FORMAT format, UINT width, UINT height, UINT stride)
{
    if (!height)
        return 0;
    return stride * (height - 1) + (int)(width * GetDXGIFormatBitsPerPixel(format) + 7) / 8;
}

// 0x7FF4E0C5634 CSystemMemoryBitmap::Lock
// Locks the rectangle in place: a CBitmapLock when its left edge is byte aligned, a CBitmapLockUnaligned otherwise.
HRESULT CSystemMemoryBitmap::Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock)
{
    RECT rc;
    Enter();
    HRESULT hr = HrCheckPixelRect(prcLock, &rc);
    if (FAILED(hr))
        DoStackCapture(hr, 84);
    else
    {
        BYTE bpp = GetDXGIFormatBitsPerPixel(m_format);
        int bitLeft = rc.left * bpp;
        UINT width = rc.right - rc.left;
        UINT height = rc.bottom - rc.top;
        BYTE *pbFirst = m_pPixels + bitLeft / 8 + (__int64)(rc.top * (int)m_stride);
        UINT cb = LockedBytes(m_format, width, height, m_stride);
        if (((BYTE)rc.left * bpp & 7) == 0)
        {
            hr = HrLock(width, height, m_format, m_fPremultiplied, m_colorSpace, m_stride, cb, pbFirst, flags, ppLock,
                        FALSE);
            if (FAILED(hr))
                DoStackCapture(hr, 122);
        }
        else
        {
            hr = HrLockUnaligned(width, height, m_format, m_fPremultiplied, m_colorSpace, ((BYTE)rc.left * bpp) & 7,
                                 rc.right * bpp - bitLeft, m_stride, cb, pbFirst, flags, ppLock);
            if (FAILED(hr))
                DoStackCapture(hr, 145);
        }
    }
    Leave();
    return hr;
}

// ---- CClientMemoryBitmap ---------------------------------------------------------------------------------------------

// 0x7FF4E0DCEC0 CClientMemoryBitmap::~CClientMemoryBitmap
// 0x7FF4E0DCE80 CClientMemoryBitmap::`vector deleting destructor'
// 0x7FF4E14B260 [thunk]:CClientMemoryBitmap::`vector deleting destructor'`adjustor{112}'
// The pixels belong to the client.
CClientMemoryBitmap::~CClientMemoryBitmap()
{
    m_pPixels = nullptr;
}

// 0x7FF4E0C4720 CClientMemoryBitmap::SourceState
CBitmap::SourceStateEnum CClientMemoryBitmap::SourceState() const
{
    return m_pPixels == nullptr ? SourceState_NoPixels : SourceState_Valid;
}

// 0x7FF4E0DD028 CClientMemoryBitmap::HrInit
HRESULT CClientMemoryBitmap::HrInit(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                    ColorSpace colorSpace, UINT cbBuffer, void *pvPixels, UINT stride)
{
    HRESULT hr;
    UINT line;
    if (!width || !height || !pvPixels || !stride)
    {
        hr = E_INVALIDARG;
        line = 1076;
    }
    else if (height >= 0x7FFFFFFF / stride)
    {
        hr = E_INVALIDARG;
        line = 1081;
    }
    else
    {
        hr = HrCheckBufferSize(format, stride, width, height, cbBuffer);
        if (SUCCEEDED(hr))
        {
            m_width = width;
            m_height = height;
            m_fPremultiplied = fPremultiplied;
            m_pPixels = static_cast<BYTE *>(pvPixels);
            m_format = format;
            m_stride = stride;
            m_colorSpace = colorSpace;
            return hr;
        }
        line = 1090;
    }
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0DD138 MILHrCreateBitmapFromMemory
// A CClientMemoryBitmap over the caller's pixels, as IMILBitmap.
HRESULT MILHrCreateBitmapFromMemory(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                    ColorSpace colorSpace, UINT stride, UINT cbBuffer, BYTE *pbBuffer,
                                    IMILBitmap **ppBitmap)
{
    CClientMemoryBitmap *pBitmap = HeapNew<CClientMemoryBitmap>();
    if (!pBitmap)
    {
        DoStackCapture(E_OUTOFMEMORY, 347);
        return E_OUTOFMEMORY;
    }
    pBitmap->AddRef();
    HRESULT hr = pBitmap->HrInit(width, height, format, fPremultiplied, colorSpace, cbBuffer, pbBuffer, stride);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 363);
    }
    else
    {
        hr = pBitmap->QueryInterface(IID_IMILBitmap, (void **)ppBitmap);
        if (FAILED(hr))
            DoStackCapture(hr, 368);
    }
    pBitmap->Release();
    return hr;
}

// 0x7FF4E0E2E20 MILCreateBitmapFromMemory
HRESULT MILCreateBitmapFromMemory(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                  ColorSpace colorSpace, UINT stride, UINT cbBuffer, BYTE *pbBuffer,
                                  IMILBitmap **ppBitmap)
{
    return MILHrCreateBitmapFromMemory(width, height, format, fPremultiplied, colorSpace, stride, cbBuffer, pbBuffer,
                                       ppBitmap);
}

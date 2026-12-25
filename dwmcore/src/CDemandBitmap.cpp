// docs/CDemandBitmap.md

#include "CDemandBitmap.h"
#include "Instrumentation.h"

static void FreeEntry(CDemandBitmap::BitmapEntry *pEntry)
{
    GpFree(pEntry->pbData);
    WPF::g_pProcessHeap->Free(pEntry);
}

// 0x7FF4E165C30 CDemandBitmap::CDemandBitmap
CDemandBitmap::CDemandBitmap()
{
    m_pSource = nullptr;
    m_pEntries = nullptr;
    m_cReadAheadRows = 0;
    m_pRetired = nullptr;
}

// BUG FIX (dwmcore.md §16.4): the binary frees a band as soon as a newer band covers it, although a lock taken
// earlier may still point into it (read locks overlap). A band dropped while locks are outstanding is kept on
// m_pRetired until the next Lock that finds the bitmap unlocked, or until the bitmap is destroyed.
void CDemandBitmap::RetireEntry(BitmapEntry *pEntry)
{
    if (m_lockState.m_state == 0)
    {
        FreeEntry(pEntry);
        return;
    }
    pEntry->pPrev = nullptr;
    pEntry->pNext = m_pRetired;
    m_pRetired = pEntry;
}

void CDemandBitmap::FreeRetiredEntries()
{
    for (BitmapEntry *pEntry = m_pRetired; pEntry;)
    {
        BitmapEntry *pNext = pEntry->pNext;
        FreeEntry(pEntry);
        pEntry = pNext;
    }
    m_pRetired = nullptr;
}

// 0x7FF4E165CF0 CDemandBitmap::~CDemandBitmap
// 0x7FF4E165CB0 CDemandBitmap::`scalar deleting destructor'
// 0x7FF4E166908 [thunk]:CDemandBitmap::`vector deleting destructor'`adjustor{112}'
CDemandBitmap::~CDemandBitmap()
{
    for (BitmapEntry *pEntry = m_pEntries; pEntry;)
    {
        BitmapEntry *pNext = pEntry->pNext;
        FreeEntry(pEntry);
        pEntry = pNext;
    }
    FreeRetiredEntries();
    if (m_pSource)
        m_pSource->Release();
}

// 0x7FF4E165DB0 CDemandBitmap::HrInit
HRESULT CDemandBitmap::HrInit(IMILBitmapSource *pSource)
{
    HRESULT hr;
    UINT line;
    if (!pSource)
    {
        hr = E_INVALIDARG;
        line = 76;
    }
    else
    {
        hr = HrInitDataFromBitmapSource(pSource, nullptr);
        if (FAILED(hr))
        {
            line = 81;
        }
        else
        {
            hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &m_stride);
            if (SUCCEEDED(hr))
            {
                m_pSource = pSource;
                m_cReadAheadRows = m_height / 96;
                pSource->AddRef();
                return hr;
            }
            line = 88;
        }
    }
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E165E54 CDemandBitmap::Lock
// Finds or reads the band holding the rows and locks the rectangle inside it. A write lock of whole rows does not read
// the source.
HRESULT CDemandBitmap::Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock)
{
    RECT rc;
    HRESULT hr = HrCheckPixelRect(prcLock, &rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 150);
        return hr;
    }

    if (m_pRetired && m_lockState.m_state == 0)
        FreeRetiredEntries();

    LockState state;
    state.pSource = nullptr;
    state.width = m_width;
    state.stride = m_stride;
    state.top = rc.top;
    state.bottom = rc.bottom;
    if ((flags & MilBitmapLock_Read) || rc.left || (UINT)rc.right != m_width)
        state.pSource = m_pSource;

    BitmapEntry *pEntry;
    hr = HrGetCacheEntry(&state, &pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 185);
        return hr;
    }

    BYTE bpp = GetDXGIFormatBitsPerPixel(m_format);
    UINT stride = m_stride;
    UINT bitLeft = rc.left * bpp;
    UINT width = rc.right - rc.left;
    UINT height = rc.bottom - rc.top;
    BYTE *pbFirst = pEntry->pbData + (bitLeft >> 3) + (UINT)(stride * (rc.top - pEntry->top));
    UINT cb = height ? stride * (height - 1) + (int)(width * bpp + 7) / 8 : 0;
    if (bitLeft & 7)
    {
        hr = HrLockUnaligned(width, height, m_format, m_fPremultiplied, m_colorSpace, bitLeft & 7,
                             rc.right * bpp - bitLeft, stride, cb, pbFirst, flags, ppLock);
        if (FAILED(hr))
            DoStackCapture(hr, 255);
    }
    else
    {
        hr = HrLock(width, height, m_format, m_fPremultiplied, m_colorSpace, stride, cb, pbFirst, flags, ppLock,
                    FALSE);
        if (FAILED(hr))
            DoStackCapture(hr, 233);
    }
    return hr;
}

// 0x7FF4E1661B0 CDemandBitmap::HrGetCacheEntry
// Reads the rows missing between the cached bands around the request (with read-ahead at an open end), merges the new
// band in, and looks again; the second pass must find one band covering the request, otherwise E_FAIL.
HRESULT CDemandBitmap::HrGetCacheEntry(LockState *pState, BitmapEntry **ppEntry)
{
    *ppEntry = nullptr;
    int cPasses = 0;
    for (;;)
    {
        BitmapEntry *pTop = nullptr, *pBottom = nullptr;
        HRESULT hr = HrLookupCacheEntries(pState, &pTop, &pBottom);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 283);
            return hr;
        }

        int top, bottom;
        bool fReadAheadDown = false;
        if (pTop)
        {
            if (!pBottom)
            {
                top = pTop->bottom;
                bottom = pState->bottom;
                fReadAheadDown = true;
            }
            else
            {
                if (pTop == pBottom)
                {
                    *ppEntry = pTop;
                    return S_OK;
                }
                top = pTop->bottom;
                bottom = pBottom->top;
            }
        }
        else
        {
            if (pBottom)
            {
                bottom = pBottom->top;
            }
            else
            {
                bottom = pState->bottom;
                fReadAheadDown = true;
            }
            top = pState->top - m_cReadAheadRows;
            if (top < 0)
                top = 0;
        }
        if (fReadAheadDown)
        {
            bottom += m_cReadAheadRows;
            if ((UINT)bottom > m_height)
                bottom = m_height;
        }

        LockState band = *pState;
        band.top = top;
        band.bottom = bottom;
        BitmapEntry *pEntry = nullptr;
        hr = HrGetDataFromSource(&band, &pEntry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 392);
            return hr;
        }
        hr = HrInsertCacheEntry(pState, pEntry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 398);
            if (pEntry)
                FreeEntry(pEntry);
            return hr;
        }
        if (++cPasses > 1)
            return E_FAIL;
    }
}

// 0x7FF4E166364 CDemandBitmap::HrLookupCacheEntries
// The bands holding the first and the last requested row.
HRESULT CDemandBitmap::HrLookupCacheEntries(LockState *pState, BitmapEntry **ppTop, BitmapEntry **ppBottom)
{
    *ppTop = nullptr;
    *ppBottom = nullptr;
    UINT top = pState->top, bottom = pState->bottom;
    for (BitmapEntry *pEntry = m_pEntries; pEntry; pEntry = pEntry->pNext)
    {
        if (top >= pEntry->top && top < pEntry->bottom)
            *ppTop = pEntry;
        if (bottom > pEntry->top && bottom <= pEntry->bottom)
            *ppBottom = pEntry;
        if (*ppTop && *ppBottom)
            break;
        if (bottom < pEntry->top)
            break;
    }
    return S_OK;
}

// 0x7FF4E1663BC CDemandBitmap::HrInsertCacheEntry
// Grows the new band over the bands it touches, drops the bands it now covers, and links it in by top row.
HRESULT CDemandBitmap::HrInsertCacheEntry(LockState *pState, BitmapEntry *pEntry)
{
    HRESULT hr = S_OK;
    for (BitmapEntry *p = m_pEntries; p; p = p->pNext)
    {
        hr = HrMergeCacheEntries(pState, p, pEntry);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 489);
            return hr;
        }
    }

    for (BitmapEntry *p = m_pEntries; p;)
    {
        if (p->top < pEntry->top || p->bottom > pEntry->bottom)
        {
            p = p->pNext;
            continue;
        }
        BitmapEntry *pPrev = p->pPrev, *pNext = p->pNext;
        if (pPrev)
            pPrev->pNext = pNext;
        else
            m_pEntries = pNext;
        if (pNext)
            pNext->pPrev = pPrev;
        RetireEntry(p);
        p = pNext;
    }

    BitmapEntry *pPrev = nullptr, *p = m_pEntries;
    for (; p; p = p->pNext)
    {
        if (p->top > pEntry->top)
            break;
        pPrev = p;
    }
    pEntry->pPrev = pPrev;
    pEntry->pNext = p;
    if (pPrev)
        pPrev->pNext = pEntry;
    else
        m_pEntries = pEntry;
    if (p)
        p->pPrev = pEntry;
    return hr;
}

// Overflow-checked stride * rows.
static HRESULT StrideRows(UINT stride, UINT rows, UINT *pcb)
{
    UINT64 cb = (UINT64)stride * rows;
    if (cb > 0xFFFFFFFF)
    {
        *pcb = 0xFFFFFFFF;
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    *pcb = (UINT)cb;
    return S_OK;
}

// 0x7FF4E1664E4 CDemandBitmap::HrMergeCacheEntries
// Extends pEntry with the rows of pExisting above it (when pEntry starts inside pExisting) and below it (when it ends
// inside pExisting).
HRESULT CDemandBitmap::HrMergeCacheEntries(LockState *pState, BitmapEntry *pExisting, BitmapEntry *pEntry)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    HRESULT hr = S_OK;
    BYTE *pbNew = nullptr;
    UINT stride = pState->stride;
    UINT line;

    if (pEntry->top > pExisting->top && pEntry->top <= pExisting->bottom)
    {
        if ((UINT64)stride * (pEntry->bottom - pExisting->top) > 0xFFFFFFFF)
        {
            hr = hrOverflow;
            line = 586;
            goto Fail;
        }
        pbNew = static_cast<BYTE *>(GpMalloc(0, stride * (pEntry->bottom - pExisting->top)));
        if (!pbNew)
            return E_OUTOFMEMORY;
        UINT cbAbove, cbBelow, cbSkip;
        hr = StrideRows(stride, pExisting->bottom - pExisting->top, &cbAbove);
        if (FAILED(hr))
        {
            line = 596;
            goto Fail;
        }
        memcpy(pbNew, pExisting->pbData, cbAbove);
        hr = StrideRows(stride, pEntry->bottom - pExisting->bottom, &cbBelow);
        if (FAILED(hr))
        {
            line = 601;
            goto Fail;
        }
        hr = StrideRows(stride, pExisting->bottom - pEntry->top, &cbSkip);
        if (FAILED(hr))
        {
            line = 602;
            goto Fail;
        }
        memcpy(pbNew + cbAbove, pEntry->pbData + cbSkip, cbBelow);
        GpFree(pEntry->pbData);
        pEntry->pbData = pbNew;
        pEntry->top = pExisting->top;
    }

    if (pEntry->bottom >= pExisting->top && pEntry->bottom < pExisting->bottom)
    {
        hr = (UINT64)stride * (pExisting->bottom - pEntry->top) > 0xFFFFFFFF ? hrOverflow : S_OK;
        if (FAILED(hr))
        {
            line = 621;
            goto Fail;
        }
        pbNew = static_cast<BYTE *>(GpMalloc(0, stride * (pExisting->bottom - pEntry->top)));
        if (!pbNew)
            return E_OUTOFMEMORY;
        UINT cbAbove, cbExisting;
        hr = StrideRows(stride, pExisting->top - pEntry->top, &cbAbove);
        if (FAILED(hr))
        {
            line = 631;
            goto Fail;
        }
        memcpy(pbNew, pEntry->pbData, cbAbove);
        hr = StrideRows(stride, pExisting->bottom - pExisting->top, &cbExisting);
        if (FAILED(hr))
        {
            line = 636;
            goto Fail;
        }
        memcpy(pbNew + cbAbove, pExisting->pbData, cbExisting);
        GpFree(pEntry->pbData);
        pEntry->pbData = pbNew;
        pEntry->bottom = pExisting->bottom;
    }
    return hr;

Fail:
    DoStackCapture(hr, line);
    GpFree(pbNew);
    return hr;
}

// 0x7FF4E166748 CDemandBitmap::HrGetDataFromSource
// A new band of the requested rows, read from the source (or left uninitialized without one).
HRESULT CDemandBitmap::HrGetDataFromSource(LockState *pState, BitmapEntry **ppEntry)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    HRESULT hr;
    UINT line;
    BYTE *pbData = nullptr;
    WICRect rc;
    rc.X = 0;
    if (pState->top > 0x7FFFFFFF)
    {
        hr = hrOverflow;
        line = 666;
        goto Trace;
    }
    rc.Y = pState->top;
    if (pState->width > 0x7FFFFFFF)
    {
        hr = hrOverflow;
        line = 670;
        goto Trace;
    }
    rc.Width = pState->width;
    if (pState->bottom < pState->top)
    {
        hr = hrOverflow;
        line = 677;
        goto Trace;
    }
    {
        UINT rows = pState->bottom - pState->top;
        if (rows > 0x7FFFFFFF)
        {
            hr = hrOverflow;
            line = 682;
            goto Trace;
        }
        rc.Height = rows;
        UINT cb;
        hr = StrideRows(pState->stride, rows, &cb);
        if (FAILED(hr))
        {
            line = 687;
            goto Trace;
        }

        hr = WPF::HrMalloc(0, pState->stride, rows, &pbData);
        if (FAILED(hr))
        {
            line = 695;
            goto Fail;
        }
        if (pState->pSource)
        {
            hr = pState->pSource->CopyPixels(&rc, pState->stride, cb, pbData);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 701);
                goto Free;
            }
        }

        BitmapEntry *pEntry = static_cast<BitmapEntry *>(WPF::g_pProcessHeap->Alloc(sizeof(BitmapEntry)));
        if (pEntry)
            memset(pEntry, 0, sizeof(*pEntry));
        if (!pEntry)
        {
            hr = E_OUTOFMEMORY;
            line = 730;
            goto Fail;
        }
        pEntry->pbData = pbData;
        *ppEntry = pEntry;
        pEntry->top = pState->top;
        pEntry->bottom = pState->bottom;
        return hr;
    }

Trace:
    DoStackCapture(hr, line);
    return hr;

Fail:
    DoStackCapture(hr, line);
Free:
    if (pbData)
        GpFree(pbData);
    return hr;
}

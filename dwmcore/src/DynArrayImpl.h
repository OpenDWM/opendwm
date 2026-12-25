#pragma once

// docs/DynArrayImpl.md: the growable array with optional inline storage. The element size is passed to each call.
// fZeroMemory (WPF's template argument) zeroes the inline storage at construction and the new capacity when the
// array grows. Both instances exist in the binary; some of their methods are specialized there for their callers'
// constants (noted per method).

#include "WPF.h"
#include "Instrumentation.h"

template <int fZeroMemory>
class DynArrayImpl
{
public:
    DynArrayImpl(void *pInline, UINT cInline, UINT reserved = 0, UINT cbElement = 0);
    ~DynArrayImpl();

    HRESULT Grow(UINT cbElement, UINT cAdd, int fExact);
    HRESULT AddMultiple(UINT cbElement, UINT cAdd, void **ppNew);
    HRESULT AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pSrc);
    void ShrinkToSize(UINT cbElement);

    void *m_pData;      // +0x00 current storage (the heap block or m_pInline)
    void *m_pInline;    // +0x08 inline storage given to the constructor (may be NULL)
    UINT m_cInline;     // +0x10 inline capacity, in elements
    UINT m_cCapacity;   // +0x14 capacity, in elements
    UINT m_cCount;      // +0x18 elements in use
};
static_assert(sizeof(DynArrayImpl<0>) == 0x20, "DynArrayImpl layout");
static_assert(offsetof(DynArrayImpl<0>, m_cCount) == 0x18, "DynArrayImpl layout");

// 0x7FF4E0B101C DynArrayImpl<0>::DynArrayImpl<0>
// 0x7FF4E0DB2B0 DynArrayImpl<1>::DynArrayImpl<1>
// The third argument is not used by the binary (the count always starts at 0).
template <int fZeroMemory>
DynArrayImpl<fZeroMemory>::DynArrayImpl(void *pInline, UINT cInline, UINT reserved, UINT cbElement)
{
    UNREFERENCED_PARAMETER(reserved);

    m_cCount = 0;
    m_pData = pInline;
    m_pInline = pInline;
    m_cInline = cInline;
    m_cCapacity = cInline;
    if constexpr (fZeroMemory != 0)
    {
        if (pInline)
            memset(pInline, 0, cbElement * cInline);
    }
}

// 0x7FF4E0B1C34 DynArrayImpl<1>::~DynArrayImpl<1> (also the <0> destructor: folded)
// Frees the heap block only; the elements are not destroyed.
template <int fZeroMemory>
DynArrayImpl<fZeroMemory>::~DynArrayImpl()
{
    if (m_pData != m_pInline)
    {
        WPF::g_pProcessHeap->Free(m_pData);
        m_pData = nullptr;
    }
}

// 0x7FF4E0B4428 DynArrayImpl<0>::Grow
// 0x7FF4E0DCC98 DynArrayImpl<1>::Grow (fExact is always 0 there)
// Makes room for cAdd more elements without changing the count. Unless fExact, the capacity grows by
// max(min(max(capacity, 16), 8092), what is missing). On failure the array is unchanged.
template <int fZeroMemory>
HRESULT DynArrayImpl<fZeroMemory>::Grow(UINT cbElement, UINT cAdd, int fExact)
{
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);

    UINT cNeeded = m_cCount + cAdd;
    if (cNeeded < m_cCount)
    {
        DoStackCapture(hrOverflow, 228);
        return hrOverflow;
    }

    UINT cCapacity = m_cCapacity;
    if (cNeeded <= cCapacity)
        return S_OK;

    UINT64 cbNeeded64 = (UINT64)cbElement * cNeeded;
    if (cbNeeded64 > 0xFFFFFFFF)
    {
        DoStackCapture(hrOverflow, 237);
        return hrOverflow;
    }
    UINT cbNew = (UINT)cbNeeded64;

    UINT cNew;
    if (fExact)
    {
        cNew = cNeeded;
    }
    else
    {
        UINT cStep = cCapacity > 16 ? cCapacity : 16;
        if (cStep >= 8092)
            cStep = 8092;
        if (cNeeded - cCapacity > cStep)
            cStep = cNeeded - cCapacity;

        cNew = cCapacity + cStep;
        if (cNew < cCapacity || (UINT64)cbElement * cNew > 0xFFFFFFFF)
            cNew = cNeeded;
        else
            cbNew = cbElement * cNew;
    }

    if (cNew > 0xFFFFFFFF / cbElement)
    {
        DoStackCapture(hrOverflow, 263);
        return hrOverflow;
    }

    void *pNew = nullptr;
    HRESULT hr;
    if (m_pData == m_pInline)
    {
        hr = WPF::HrAlloc(0, cbNew, &pNew);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 270);
            return hr;
        }
        if (m_cCount)
            memcpy(pNew, m_pData, cbElement * m_cCount);
    }
    else
    {
        pNew = m_pData;
        hr = WPF::g_pProcessHeap->Realloc(&pNew, cbNew);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 295);
            return hr;
        }
    }

    // The <1> instance zeroes from the old capacity (elements between the count and the old capacity are not zeroed
    // again when the array leaves its inline storage).
    if constexpr (fZeroMemory != 0)
        memset((BYTE *)pNew + cbElement * m_cCapacity, 0, cbElement * (cNew - m_cCapacity));

    m_cCapacity = cNew;
    m_pData = pNew;
    return hr;
}

// 0x7FF4E0BA3DC DynArrayImpl<0>::AddMultiple
// 0x7FF4E0E12BC DynArrayImpl<1>::AddMultiple
// Appends cAdd elements (uninitialized, or zero for <1>); *ppNew (optional) receives the first one.
template <int fZeroMemory>
HRESULT DynArrayImpl<fZeroMemory>::AddMultiple(UINT cbElement, UINT cAdd, void **ppNew)
{
    HRESULT hr = Grow(cbElement, cAdd, FALSE);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 405);
        return hr;
    }

    if (ppNew)
        *ppNew = (BYTE *)m_pData + cbElement * m_cCount;
    m_cCount += cAdd;
    return hr;
}

// 0x7FF4E0C7F40 DynArrayImpl<0>::AddMultipleAndSet
// 0x7FF4E0DCDBC DynArrayImpl<1>::AddMultipleAndSet (specialized for one 8-byte element)
template <int fZeroMemory>
HRESULT DynArrayImpl<fZeroMemory>::AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pSrc)
{
    HRESULT hr = Grow(cbElement, cAdd, FALSE);
    if (SUCCEEDED(hr))
    {
        memcpy((BYTE *)m_pData + cbElement * m_cCount, pSrc, cbElement * cAdd);
        m_cCount += cAdd;
    }
    return hr;
}

// 0x7FF4E0B1C58 DynArrayImpl<0>::ShrinkToSize
// 0x7FF4E0B1E18 DynArrayImpl<1>::ShrinkToSize (specialized for 8-byte elements)
// Reduces the capacity to the count, moving back to the inline storage when it fits. With a count of 0 this frees the
// heap block.
template <int fZeroMemory>
void DynArrayImpl<fZeroMemory>::ShrinkToSize(UINT cbElement)
{
    if (m_pData == m_pInline)
        return;

    UINT64 cb = (UINT64)cbElement * m_cCount;
    if (cb > 0xFFFFFFFF)
        return;

    if (m_cCount <= m_cInline)
    {
        memcpy(m_pInline, m_pData, (UINT)cb);
        WPF::g_pProcessHeap->Free(m_pData);
        m_pData = m_pInline;
        m_cCapacity = m_cInline;
    }
    else
    {
        void *pv = m_pData;
        if (SUCCEEDED(WPF::g_pProcessHeap->Realloc(&pv, (UINT)cb)))
        {
            m_pData = pv;
            m_cCapacity = m_cCount;
        }
    }
}

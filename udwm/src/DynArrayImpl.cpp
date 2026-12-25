#include "DynArrayImpl.h"
#include "Globals.h"

// 0x7FF72FA20B0 DynArrayImpl<0>::DynArrayImpl<0>
template <int N>
DynArrayImpl<N>::DynArrayImpl(void *pInline, UINT cInline)
    : m_pData(pInline), m_pInline(pInline), m_cInline(cInline), m_cCapacity(cInline), m_cCount(0)
{
}

// 0x7FF72FA2190 DynArrayImpl<0>::~DynArrayImpl<0>
// Frees the heap block only; elements are not destroyed.
template <int N>
DynArrayImpl<N>::~DynArrayImpl()
{
    if (m_pData != m_pInline)
    {
        WPF::g_pProcessHeap->Free(m_pData);
        m_pData = nullptr;
    }
}

// 0x7FF72FA2430 DynArrayImpl<0>::Grow
// Makes room for cAdd more elements without changing the count. Capacity grows by max(16, capacity),
// at most 8092 elements per step, and at least by what is needed. On failure the array is unchanged.
template <int N>
HRESULT DynArrayImpl<N>::Grow(UINT cbElement, UINT cAdd)
{
    UINT cNeeded = m_cCount + cAdd;
    if (cNeeded < m_cCount)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 228);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }

    UINT cCapacity = m_cCapacity;
    if (cNeeded <= cCapacity)
        return S_OK;

    UINT64 cbNeeded = (UINT64)cbElement * cNeeded;
    if (cbNeeded > 0xFFFFFFFF)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 237);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }

    UINT cGrow = cCapacity > 16 ? cCapacity : 16;
    if (cGrow >= 8092)
        cGrow = 8092;
    if (cNeeded - cCapacity > cGrow)
        cGrow = cNeeded - cCapacity;

    UINT cNew = cCapacity + cGrow;
    UINT64 cbNew = (UINT64)cbElement * cNew;
    if (cNew < cCapacity || cbNew > 0xFFFFFFFF)
    {
        cNew = cNeeded;
        cbNew = cbNeeded;
    }

    if (cNew > 0xFFFFFFFF / cbElement)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 263);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }

    void *pNew = nullptr;
    HRESULT hr;
    if (m_pData == m_pInline)
    {
        hr = WPF::HrAlloc(0, (UINT)cbNew, &pNew);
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
        hr = WPF::g_pProcessHeap->Realloc(&pNew, (UINT)cbNew);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 295);
            return hr;
        }
    }

    m_cCapacity = cNew;
    m_pData = pNew;
    return hr;
}

// 0x7FF72FA3000 DynArrayImpl<0>::AddMultiple
// Appends cAdd uninitialized elements; *ppNew (optional) receives the first one.
template <int N>
HRESULT DynArrayImpl<N>::AddMultiple(UINT cbElement, UINT cAdd, void **ppNew)
{
    HRESULT hr = Grow(cbElement, cAdd);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 405);
        return hr;
    }

    if (ppNew)
        *ppNew = (BYTE *)m_pData + cbElement * m_cCount;
    m_cCount += cAdd;
    return S_OK;
}

// 0x7FF72FA25B0 DynArrayImpl<0>::AddMultipleAndSet
template <int N>
HRESULT DynArrayImpl<N>::AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pSrc)
{
    HRESULT hr = Grow(cbElement, cAdd);
    if (SUCCEEDED(hr))
    {
        memcpy((BYTE *)m_pData + cbElement * m_cCount, pSrc, cbElement * cAdd);
        m_cCount += cAdd;
    }
    return hr;
}

// 0x7FF72FA1010 DynArrayImpl<0>::ShrinkToSize
// Reduces the capacity to the count, moving back to the inline buffer when it fits. With a count of 0
// this frees the heap block.
template <int N>
void DynArrayImpl<N>::ShrinkToSize(UINT cbElement)
{
    if (m_pData == m_pInline)
        return;

    UINT64 cb = (UINT64)cbElement * m_cCount;
    if (cb > 0xFFFFFFFF)
        return;

    if (m_cCount <= m_cInline)
    {
        if (cb)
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

// 0x7FF72FDF4CC DynArrayImpl<0>::DetachData
// Hands the buffer to the caller (heap block, freed with g_pProcessHeap->Free) and empties the array.
// The binary uses 8 for the element size (its only caller passes 8).
template <int N>
HRESULT DynArrayImpl<N>::DetachData(UINT cbElement, void **ppData)
{
    void *pv = m_pData;
    if (m_pData == m_pInline)
    {
        HRESULT hr = WPF::HrMalloc(0, cbElement, m_cCapacity, &pv);
        if (FAILED(hr))
        {
            *ppData = nullptr;
            return hr;
        }
        if (m_cCount)
            memcpy(pv, m_pData, cbElement * m_cCount);
    }

    m_pData = nullptr;
    m_cCapacity = 0;
    m_cCount = 0;
    *ppData = pv;
    return S_OK;
}

template class DynArrayImpl<0>;

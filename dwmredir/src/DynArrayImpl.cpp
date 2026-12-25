#include "DynArrayImpl.h"

// 0x7FF719824C0 DynArrayImpl<0>::DynArrayImpl<0>
template <int N>
DynArrayImpl<N>::DynArrayImpl(void *pInline, UINT cInline, UINT cCapacity, UINT cCount)
    : m_pData(pInline), m_pInline(pInline), m_cInline(cInline), m_cCapacity(cCapacity), m_cCount(cCount)
{
}

// 0x7FF719835B0 DynArrayImpl<0>::~DynArrayImpl<0>
// Frees the heap block only: the elements are not destroyed.
template <int N>
DynArrayImpl<N>::~DynArrayImpl()
{
    if (m_pData != m_pInline)
    {
        WPF::g_pProcessHeap->Free(m_pData);
        m_pData = nullptr;
    }
}

// 0x7FF71981FC0 DynArrayImpl<0>::Grow
// Makes room for cAdd more elements without changing the count. Capacity grows by max(16, capacity), at most 8092
// elements per step, and at least by what is needed. On failure the array is unchanged.
template <int N>
HRESULT DynArrayImpl<N>::Grow(UINT cbElement, UINT cAdd, BOOL)
{
    UINT cNeeded = m_cCount + cAdd;
    if (cNeeded < m_cCount)
    {
        DoStackCapture(c_hrArithmeticOverflow, 228);
        return c_hrArithmeticOverflow;
    }

    UINT cCapacity = m_cCapacity;
    if (cNeeded <= cCapacity)
        return S_OK;

    UINT64 cbNeeded = (UINT64)cbElement * cNeeded;
    if (cbNeeded > 0xFFFFFFFF)
    {
        DoStackCapture(c_hrArithmeticOverflow, 237);
        return c_hrArithmeticOverflow;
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
        DoStackCapture(c_hrArithmeticOverflow, 263);
        return c_hrArithmeticOverflow;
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

// 0x7FF719821B8 DynArrayImpl<0>::AddMultiple
// The new elements are left as they are. The third parameter is unused: its only caller, InsertAt, reads m_pData itself.
template <int N>
HRESULT DynArrayImpl<N>::AddMultiple(UINT cbElement, UINT cAdd, void **)
{
    HRESULT hr = Grow(cbElement, cAdd, FALSE);
    if (FAILED(hr))
        DoStackCapture(hr, 405);
    else
        m_cCount += cAdd;
    return hr;
}

// 0x7FF71988870 DynArrayImpl<0>::AddMultipleAndSet
template <int N>
HRESULT DynArrayImpl<N>::AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pvSource)
{
    HRESULT hr = Grow(cbElement, cAdd, FALSE);
    if (SUCCEEDED(hr))
    {
        memcpy((BYTE *)m_pData + cbElement * m_cCount, pvSource, cbElement * cAdd);
        m_cCount += cAdd;
    }
    return hr;
}

// 0x7FF71981DA0 DynArrayImpl<0>::ShrinkToSize
// Reduces the capacity to the count, moving back to the inline buffer when it fits. With a count of 0 this frees the
// heap block.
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

template class DynArrayImpl<0>;

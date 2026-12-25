#pragma once

// docs/DynArrayImpl.md: a growable array whose element size is passed to each call, and its typed view DynArray<T>. The binary
// has one instantiation, DynArrayImpl<0>, and every caller adds one element at a time, so cAdd is built in as 1 in its
// Grow, AddMultiple and AddMultipleAndSet. No user has an inline buffer: it is always NULL.

#include <stddef.h>
#include <string.h>

#include "Instrumentation.h"
#include "WPF.h"

template <int N>
class DynArrayImpl
{
public:
    DynArrayImpl(void *pInline, UINT cInline, UINT cCapacity, UINT cCount);
    ~DynArrayImpl();

    HRESULT Grow(UINT cbElement, UINT cAdd, BOOL fUnused);
    HRESULT AddMultiple(UINT cbElement, UINT cAdd, void **ppNewUnused);
    HRESULT AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pvSource);
    void ShrinkToSize(UINT cbElement);

    void *m_pData;      // +0x00 current buffer (heap block or m_pInline)
    void *m_pInline;    // +0x08 inline buffer given to the constructor
    UINT m_cInline;     // +0x10 inline capacity, in elements
    UINT m_cCapacity;   // +0x14 capacity, in elements
    UINT m_cCount;      // +0x18 elements in use
};
static_assert(sizeof(DynArrayImpl<0>) == 0x20, "DynArrayImpl layout");
static_assert(offsetof(DynArrayImpl<0>, m_cCount) == 0x18, "DynArrayImpl layout");

template <typename T, int N = 0>
class DynArray : public DynArrayImpl<N>
{
public:
    DynArray() : DynArrayImpl<N>(nullptr, 0, 0, 0) {}

    UINT GetCount() const { return this->m_cCount; }
    UINT GetCapacity() const { return this->m_cCapacity; }
    T *GetDataBuffer() const { return (T *)this->m_pData; }
    T &operator[](UINT i) const { return ((T *)this->m_pData)[i]; }

    // Inlined at each call in the binary (dynarray.h, lines 0xB0 and 0xBB): a store when the capacity allows, else
    // AddMultipleAndSet.
    HRESULT Add(const T &value)
    {
        HRESULT hr = S_OK;
        UINT cNew = this->m_cCount + 1;
        if (cNew < this->m_cCount)
        {
            hr = c_hrArithmeticOverflow;
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xB0);
        }
        else if (cNew > this->m_cCapacity)
        {
            hr = this->AddMultipleAndSet(sizeof(T), 1, &value);
            if (FAILED(hr))
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xBB);
        }
        else
        {
            ((T *)this->m_pData)[this->m_cCount] = value;
            this->m_cCount = cNew;
        }
        return hr;
    }

    // 0x7FF71982118 DynArray<CMilWindowContext *,0>::InsertAt
    // Inserting at the count appends.
    HRESULT InsertAt(const T &value, UINT index)
    {
        if (index > this->m_cCount)
        {
            MilInstrumentationCheckHR(5, nullptr, 0, E_INVALIDARG, 0x1AC);
            return E_INVALIDARG;
        }
        HRESULT hr = this->AddMultiple(sizeof(T), 1, nullptr);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x1B5);
            return hr;
        }
        T *p = (T *)this->m_pData;
        for (UINT i = this->m_cCount - 1; i > index; --i)
            p[i] = p[i - 1];
        p[index] = value;
        return hr;
    }
};

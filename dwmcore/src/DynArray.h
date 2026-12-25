#pragma once

// docs/DynArray.md: the typed view of DynArrayImpl (DynArray<T, fZeroMemory>).

#include "DynArrayImpl.h"

template <typename T, int fZeroMemory = 0>
class DynArray : public DynArrayImpl<fZeroMemory>
{
public:
    DynArray() : DynArrayImpl<fZeroMemory>(nullptr, 0, 0, sizeof(T)) {}
    DynArray(T *pInline, UINT cInline) : DynArrayImpl<fZeroMemory>(pInline, cInline, 0, sizeof(T)) {}

    UINT GetCount() const { return this->m_cCount; }
    UINT GetCapacity() const { return this->m_cCapacity; }
    T *GetDataBuffer() const { return (T *)this->m_pData; }
    T &operator[](UINT i) const { return ((T *)this->m_pData)[i]; }
    T &Last() const { return ((T *)this->m_pData)[this->m_cCount - 1]; }

    HRESULT Add(const T &value);
    HRESULT AddMultiple(UINT cAdd, T **ppNew) { return DynArrayImpl<fZeroMemory>::AddMultiple(sizeof(T), cAdd, (void **)ppNew); }
    HRESULT AddMultipleAndSet(const T *pSrc, UINT cAdd) { return DynArrayImpl<fZeroMemory>::AddMultipleAndSet(sizeof(T), cAdd, pSrc); }
    HRESULT ReserveSpace(UINT cAdd, int fExact = FALSE) { return this->Grow(sizeof(T), cAdd, fExact); }
    void SetCount(UINT c) { this->m_cCount = c; }
    void Reset(bool fShrink = true)
    {
        this->m_cCount = 0;
        if (fShrink)
            this->ShrinkToSize(sizeof(T));
    }

    // The index of the first element equal to value, or GetCount() when there is none.
    UINT Find(const T &value) const
    {
        UINT i = 0;
        while (i < this->m_cCount && !(((T *)this->m_pData)[i] == value))
            i++;
        return i;
    }

    HRESULT RemoveAt(UINT index);
    HRESULT InsertAt(const T &value, UINT index);

    // Removes the first element equal to value, shifting the rest down (the loop the binary inlines everywhere).
    // Returns whether it was found.
    bool Remove(const T &value)
    {
        UINT i = Find(value);
        if (i >= this->m_cCount)
            return false;
        for (; i + 1 < this->m_cCount; i++)
            ((T *)this->m_pData)[i] = ((T *)this->m_pData)[i + 1];
        this->m_cCount--;
        return true;
    }
};

// Inlined everywhere in the binary (e.g. MilVisualTarget_AttachToHwnd, CHeap::InsertElement): a store when the capacity
// allows, else AddMultipleAndSet.
template <typename T, int fZeroMemory>
HRESULT DynArray<T, fZeroMemory>::Add(const T &value)
{
    HRESULT hr = S_OK;
    UINT cNew = this->m_cCount + 1;
    if (cNew < this->m_cCount)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 176);
    }
    else if (cNew > this->m_cCapacity)
    {
        hr = DynArrayImpl<fZeroMemory>::AddMultipleAndSet(sizeof(T), 1, &value);
        if (FAILED(hr))
            DoStackCapture(hr, 187);
    }
    else
    {
        ((T *)this->m_pData)[this->m_cCount] = value;
        this->m_cCount = cNew;
    }
    return hr;
}

// 0x7FF4E1466C8 DynArray<MilVisualRenderParameter,0>::RemoveAt
// Shifts the following elements down (bytewise copies).
template <typename T, int fZeroMemory>
HRESULT DynArray<T, fZeroMemory>::RemoveAt(UINT index)
{
    if (index >= this->m_cCount)
    {
        DoStackCapture(E_INVALIDARG, 381);
        return E_INVALIDARG;
    }

    T *p = (T *)this->m_pData;
    for (UINT i = index; i < this->m_cCount - 1; i++)
        memcpy(&p[i], &p[i + 1], sizeof(T));
    this->m_cCount--;
    return S_OK;
}

// 0x7FF4E173AA8 DynArray<MILGradientStop,0>::InsertAt
// Specialized in the binary for index 0 (its only caller inserts at the front).
template <typename T, int fZeroMemory>
HRESULT DynArray<T, fZeroMemory>::InsertAt(const T &value, UINT index)
{
    HRESULT hr = DynArrayImpl<fZeroMemory>::AddMultiple(sizeof(T), 1, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 437);
        return hr;
    }

    T *p = (T *)this->m_pData;
    for (UINT i = this->m_cCount - 1; i > index; i--)
        memcpy(&p[i], &p[i - 1], sizeof(T));
    memcpy(&p[index], &value, sizeof(T));
    return hr;
}

#pragma once

#include "WPF.h"

// docs/DynArrayImpl.md: growable array whose element size is passed to each call. The binary has a single
// instantiation, DynArrayImpl<0>; the inline buffer is NULL at every call site.
template <int N>
class DynArrayImpl
{
public:
    DynArrayImpl(void *pInline, UINT cInline);
    ~DynArrayImpl();

    HRESULT Grow(UINT cbElement, UINT cAdd);
    HRESULT AddMultiple(UINT cbElement, UINT cAdd, void **ppNew);
    HRESULT AddMultipleAndSet(UINT cbElement, UINT cAdd, const void *pSrc);
    void ShrinkToSize(UINT cbElement);
    HRESULT DetachData(UINT cbElement, void **ppData);

    void *m_pData;      // +0x00 current buffer (heap block or m_pInline)
    void *m_pInline;    // +0x08 inline buffer given to the constructor
    UINT m_cInline;     // +0x10 inline capacity, in elements
    UINT m_cCapacity;   // +0x14 capacity, in elements
    UINT m_cCount;      // +0x18 elements in use
};
static_assert(sizeof(DynArrayImpl<0>) == 0x20, "DynArrayImpl layout");
static_assert(offsetof(DynArrayImpl<0>, m_cCount) == 0x18, "DynArrayImpl layout");

// Typed view used by owners (the binary has e.g. DynArray<CTopLevelWindow::WindowFrame *, 0>).
template <typename T>
class DynArray : public DynArrayImpl<0>
{
public:
    DynArray() : DynArrayImpl<0>(nullptr, 0) {}

    UINT GetCount() const { return m_cCount; }
    T *GetData() const { return (T *)m_pData; }
    T &operator[](UINT i) const { return ((T *)m_pData)[i]; }

    HRESULT Add(const T &value) { return AddMultipleAndSet(sizeof(T), 1, &value); }
    HRESULT AddMultiple(UINT cAdd, T **ppNew) { return DynArrayImpl<0>::AddMultiple(sizeof(T), cAdd, (void **)ppNew); }
    void Reset() { m_cCount = 0; ShrinkToSize(sizeof(T)); }

    // The index of the first element equal to value, or GetCount() when there is none.
    UINT Find(const T &value) const
    {
        UINT i = 0;
        while (i < m_cCount && !(((T *)m_pData)[i] == value))
            i++;
        return i;
    }

    // Removes the first element equal to value, shifting the rest down (the inlined loop the binary uses
    // everywhere). Returns whether it was found.
    bool Remove(const T &value)
    {
        UINT i = Find(value);
        if (i >= m_cCount)
            return false;
        for (; i + 1 < m_cCount; i++)
            ((T *)m_pData)[i] = ((T *)m_pData)[i + 1];
        m_cCount--;
        return true;
    }
};

#pragma once

// docs/DynArrayImpl.md: a growable array whose element size is passed to each call. The binary has one instantiation,
// DynArrayImpl<0>, one element type (void *) and one user (CDwmAppHost::s_rgWaitHandles), so its code has the element
// size, the count and the object built in. The inline buffer is NULL.

#include <stddef.h>

#include "WPF.h"

template <int N>
class DynArrayImpl
{
public:
    DynArrayImpl(void *pInline, UINT cInline, UINT cCapacity, UINT cCount);
    ~DynArrayImpl();

    HRESULT Grow(UINT cbElement, UINT cAdd, BOOL fUnused);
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

template <typename T>
class DynArrayUntracked : public DynArrayImpl<0>
{
public:
    DynArrayUntracked() : DynArrayImpl<0>(nullptr, 0, 0, 0) {}

    UINT GetCount() const { return m_cCount; }
    T *GetData() const { return (T *)m_pData; }
    T &operator[](UINT i) const { return ((T *)m_pData)[i]; }

    HRESULT Add(const T &value);
};

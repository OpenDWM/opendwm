#pragma once

// docs/CDynamicArray.md: an array of fixed-size elements in zeroed process-heap memory, growing by 16.

#include "WPF.h"

// One slot: Iterate calls it with the address of each element, not with the element.
class CDynamicArrayCallback
{
public:
    virtual BOOL Callback(void *pvElement, ULONG index) = 0;
};

class CDynamicArray
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    explicit CDynamicArray(SIZE_T cbElement);
    virtual ~CDynamicArray();

    virtual BOOL Add(const void *pvElement);
    // MSVC puts overloaded virtuals in the vtable in reverse order: Remove(ULONG) is at +0x10, this one at +0x18.
    virtual BOOL Remove(const void *pvElement);
    virtual BOOL Remove(ULONG index);

    BOOL Get(void *pvElement, ULONG index) const;
    BOOL Iterate(CDynamicArrayCallback *pCallback);
    ULONG GetCount() const;

protected:
    SIZE_T m_cbElement;     // +0x08
    ULONG m_cCount;         // +0x10
    ULONG m_cCapacity;      // +0x14
    BYTE *m_pbData;         // +0x18
};
static_assert(sizeof(CDynamicArray) == 0x20, "CDynamicArray layout");

#pragma once

// docs/CBufferDispenser.md: a bump allocator over a caller's buffer with a process-heap fallback. Each allocation has
// an 8-byte header before it: the dispenser (buffer allocation) or the heap block with bit 0 set. The buffer space comes
// back only when every buffer allocation has been freed.

#include "dwmcore.h"

class CBufferDispenser
{
public:
    CBufferDispenser(void *pvBuffer, SIZE_T cbBuffer);

    // A NULL dispenser allocates from the heap. The binary only aligns to 8 bytes (every caller's alignment).
    void *Allocate(SIZE_T cb, SIZE_T cbAlignment, __int64 flags);
    static void FreeInternal(void *pv);

private:
    struct BufferAllocationHeader
    {
        UINT_PTR owner;     // the CBufferDispenser, or the heap block | 1
    };

    UINT_PTR AllocateFromBuffer(SIZE_T cb, SIZE_T cbAlignment, __int64 flags);
    UINT_PTR AllocateFromHeap(SIZE_T cb, SIZE_T cbAlignment, __int64 flags);
    void FreeFromBuffer(BufferAllocationHeader *pHeader);
    static void FreeFromHeap(BufferAllocationHeader *pHeader);

    UINT_PTR m_pBase;       // +0x00 8-byte aligned start of the buffer
    UINT_PTR m_pNext;       // +0x08
    SIZE_T m_cbRemaining;   // +0x10
    UINT m_cLive;           // +0x18 buffer allocations not yet freed
};
static_assert(sizeof(CBufferDispenser) == 0x20, "CBufferDispenser layout");

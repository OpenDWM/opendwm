// docs/CBufferDispenser.md

#include "CBufferDispenser.h"
#include "WPF.h"

// 0x7FF4E0C0B1C CBufferDispenser::CBufferDispenser
CBufferDispenser::CBufferDispenser(void *pvBuffer, SIZE_T cbBuffer)
{
    m_cLive = 0;
    UINT_PTR pAligned = ((UINT_PTR)pvBuffer + 7) & ~(UINT_PTR)7;
    m_pBase = pAligned;
    m_pNext = pAligned;
    m_cbRemaining = (UINT_PTR)pvBuffer - pAligned + cbBuffer;
}

// 0x7FF4E0C0290 CBufferDispenser::Allocate
void *CBufferDispenser::Allocate(SIZE_T cb, SIZE_T cbAlignment, __int64 flags)
{
    SIZE_T cbNeeded = cb + sizeof(BufferAllocationHeader);
    if (cbNeeded <= cb)
        return nullptr;

    if (this && m_cbRemaining >= cbNeeded)
        return (void *)AllocateFromBuffer(cbNeeded, cbAlignment, flags);
    return (void *)AllocateFromHeap(cbNeeded, cbAlignment, flags);
}

// 0x7FF4E0C02E0 CBufferDispenser::AllocateFromBuffer
UINT_PTR CBufferDispenser::AllocateFromBuffer(SIZE_T cb, SIZE_T cbAlignment, __int64 flags)
{
    UNREFERENCED_PARAMETER(cbAlignment);
    UNREFERENCED_PARAMETER(flags);

    UINT_PTR p = (m_pNext + sizeof(BufferAllocationHeader) + 7) & ~(UINT_PTR)7;
    ((BufferAllocationHeader *)p - 1)->owner = (UINT_PTR)this;
    m_pNext += cb;
    m_cbRemaining -= cb;
    ++m_cLive;
    return p;
}

// 0x7FF4E172590 CBufferDispenser::AllocateFromHeap
UINT_PTR CBufferDispenser::AllocateFromHeap(SIZE_T cb, SIZE_T cbAlignment, __int64 flags)
{
    UNREFERENCED_PARAMETER(cbAlignment);
    UNREFERENCED_PARAMETER(flags);

    UINT_PTR p = 0;
    UINT_PTR pBlock = (UINT_PTR)WPF::g_pProcessHeap->Alloc(cb);
    if (pBlock)
    {
        p = (pBlock + sizeof(BufferAllocationHeader) + 7) & ~(UINT_PTR)7;
        ((BufferAllocationHeader *)p - 1)->owner = pBlock | 1;
    }
    return p;
}

// 0x7FF4E0C0490 CBufferDispenser::FreeInternal
void CBufferDispenser::FreeInternal(void *pv)
{
    BufferAllocationHeader *pHeader = (BufferAllocationHeader *)pv - 1;
    if (pHeader->owner & 1)
        FreeFromHeap(pHeader);
    else
        ((CBufferDispenser *)pHeader->owner)->FreeFromBuffer(pHeader);
}

// 0x7FF4E0C04B4 CBufferDispenser::FreeFromBuffer
// The last live allocation gives the whole buffer back.
void CBufferDispenser::FreeFromBuffer(BufferAllocationHeader *pHeader)
{
    UNREFERENCED_PARAMETER(pHeader);

    if (m_cLive-- == 1)
    {
        SIZE_T cbUsed = m_pNext - m_pBase;
        m_pNext = m_pBase;
        m_cbRemaining += cbUsed;
    }
}

// 0x7FF4E1725CC CBufferDispenser::FreeFromHeap
void CBufferDispenser::FreeFromHeap(BufferAllocationHeader *pHeader)
{
    WPF::g_pProcessHeap->Free((void *)(pHeader->owner - 1));
}

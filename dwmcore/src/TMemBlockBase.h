#pragma once

// docs/TMemBlockBase.md: a fixed-size element pool. Elements are carved, from the end, out of heap blocks of
// 8 + n * sizeof(T) bytes with n = 4096 / sizeof(T); freed elements go on a free list (their first QWORD is the link).
// Nothing is returned to the heap before the pool is destroyed. Elements are not constructed or destroyed here.

#include "WPF.h"
#include "Instrumentation.h"

template <typename T>
class TMemBlockBase
{
public:
    // A block: the link to the next block, then the elements.
    struct TMemBlock
    {
        // 0x7FF4E0C4110 TMemBlockBase<CTessellator::CVertexRef>::TMemBlock::TMemBlock (shared, empty)
        TMemBlock() {}

        TMemBlock *pNext;
    };

    static const UINT c_cElementsPerBlock = 4096 / sizeof(T);
    static const SIZE_T c_cbBlock = sizeof(TMemBlock) + c_cElementsPerBlock * sizeof(T);

    TMemBlockBase();
    ~TMemBlockBase();

    HRESULT Allocate(T **ppElement);
    void Free(T *pElement);

    TMemBlock *m_pBlocks;       // +0x00 the newest block first
    UINT m_cRemaining;          // +0x08 elements not yet carved from the head block
    void *m_pFreeList;          // +0x10
};
static_assert(sizeof(TMemBlockBase<__int64>) == 0x18, "TMemBlockBase layout");

// 0x7FF4E0D0BEC TMemBlockBase<CScanner::CChain>::TMemBlockBase<CScanner::CChain>
template <typename T>
TMemBlockBase<T>::TMemBlockBase() : m_pBlocks(nullptr), m_cRemaining(0), m_pFreeList(nullptr)
{
}

// 0x7FF4E0CE8BC TMemBlockBase<CScanner::CChain>::~TMemBlockBase<CScanner::CChain>
template <typename T>
TMemBlockBase<T>::~TMemBlockBase()
{
    while (m_pBlocks)
    {
        TMemBlock *pBlock = m_pBlocks;
        m_pBlocks = pBlock->pNext;
        WPF::g_pProcessHeap->Free(pBlock);
    }
}

// 0x7FF4E0D0850 TMemBlockBase<CScanner::CChain>::Allocate
// 0x7FF4E0D07B4 TMemBlockBase<CScanner::CVertex>::Allocate
// 0x7FF4E0D04E0 TMemBlockBase<RobustIntersections::CLineSegmentIntersection>::Allocate (also runs the constructor)
// 0x7FF4E0D15F4 TMemBlockBase<CTessellator::CVertexRef>::Allocate
// 0x7FF4E0D24B0 TMemBlockBase<COutline::CPreFigure>::Allocate
template <typename T>
HRESULT TMemBlockBase<T>::Allocate(T **ppElement)
{
    void *pElement = m_pFreeList;
    if (pElement)
    {
        m_pFreeList = *(void **)pElement;
    }
    else
    {
        if (!m_cRemaining)
        {
            void *pv = WPF::g_pProcessHeap->Alloc(c_cbBlock);
            TMemBlock *pBlock = pv ? new (pv) TMemBlock() : nullptr;
            if (!pBlock)
            {
                DoStackCapture(E_OUTOFMEMORY, 245);
                return E_OUTOFMEMORY;
            }
            pBlock->pNext = m_pBlocks;
            m_pBlocks = pBlock;
            m_cRemaining = c_cElementsPerBlock;
        }
        pElement = (BYTE *)m_pBlocks + sizeof(TMemBlock) + sizeof(T) * --m_cRemaining;
    }
    *ppElement = (T *)pElement;
    return S_OK;
}

// 0x7FF4E0D04CC TMemBlockBase<CScanner::CVertex>::Free
template <typename T>
void TMemBlockBase<T>::Free(T *pElement)
{
    *(void **)pElement = m_pFreeList;
    m_pFreeList = pElement;
}

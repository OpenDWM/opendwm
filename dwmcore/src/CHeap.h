#pragma once

// docs/CHeap.md: a 1-based binary max-heap of 8-byte element handles (slot 0 is an unused sentinel), stored in a
// DynArrayImpl<0>. The binary has two instances, both for CScanner (layer 2): CHeap<CScanner::CMasterChain,6> and
// CHeap<CScanner::CCandidateChain,6>; the candidate heap also records each element's slot in the element.
//
// T supplies the order and, optionally, the slot bookkeeping:
//   int HeapCompare(const T &other) const      1 when *this belongs above other (CScanner::CVertex::CompareWith)
//   static const bool c_fTracksHeapIndex
//   void SetHeapIndex(UINT index) const;  UINT GetHeapIndex() const     (only when c_fTracksHeapIndex)
// The inline storage holds cInline + 1 slots (guess: the scanner's layout is checked in layer 2).

#include "DynArray.h"

template <typename T, UINT cInline>
class CHeap
{
public:
    CHeap() : m_array(m_rgInline, cInline + 1)
    {
        T sentinel = T();
        m_array.Add(sentinel);
    }

    bool IsEmpty() const { return m_array.GetCount() <= 1; }
    UINT GetCount() const { return m_array.GetCount() - 1; }

    HRESULT InsertElement(T element);
    T GetTopElement() const;
    void Pop();
    void Remove(T element);

private:
    void RemoveByIndex(UINT index);
    UINT BubbleUp(UINT index);
    void PushDown(UINT index);
    void Swap(UINT a, UINT b);

    static bool Above(const T &a, const T &b) { return a.HeapCompare(b) == 1; }

    DynArray<T, 0> m_array;         // +0x00
    T m_rgInline[cInline + 1];      // +0x20
};

// 0x7FF4E0CECD4 CHeap<CScanner::CMasterChain,6>::InsertElement
// 0x7FF4E0D1250 CHeap<CScanner::CCandidateChain,6>::InsertElement
template <typename T, UINT cInline>
HRESULT CHeap<T, cInline>::InsertElement(T element)
{
    HRESULT hr = m_array.Add(element);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 316);
        return hr;
    }

    UINT index = m_array.m_cCount - 1;
    if constexpr (T::c_fTracksHeapIndex)
        element.SetHeapIndex(index);
    BubbleUp(index);
    return hr;
}

// 0x7FF4E0CECC0 CHeap<CScanner::CCandidateChain,6>::GetTopElement
template <typename T, UINT cInline>
T CHeap<T, cInline>::GetTopElement() const
{
    return m_array[1];
}

// 0x7FF4E0CEF18 CHeap<CScanner::CMasterChain,6>::Pop
// 0x7FF4E0CF548 CHeap<CScanner::CCandidateChain,6>::Pop
template <typename T, UINT cInline>
void CHeap<T, cInline>::Pop()
{
    RemoveByIndex(1);
}

// 0x7FF4E0CECA8 CHeap<CScanner::CCandidateChain,6>::Remove
template <typename T, UINT cInline>
void CHeap<T, cInline>::Remove(T element)
{
    RemoveByIndex(element.GetHeapIndex());
}

// 0x7FF4E0CEF28 CHeap<CScanner::CMasterChain,6>::RemoveByIndex (specialized for index 1)
// 0x7FF4E0CF558 CHeap<CScanner::CCandidateChain,6>::RemoveByIndex
// The last element fills the hole, then moves up or down to its place.
template <typename T, UINT cInline>
void CHeap<T, cInline>::RemoveByIndex(UINT index)
{
    UINT last = m_array.m_cCount - 1;
    if constexpr (T::c_fTracksHeapIndex)
        m_array[index].SetHeapIndex(0);

    if (index >= last)
    {
        m_array.RemoveAt(last);
        return;
    }

    m_array[index] = m_array[last];
    if constexpr (T::c_fTracksHeapIndex)
        m_array[index].SetHeapIndex(index);
    m_array.RemoveAt(last);

    if (BubbleUp(index) == index)
        PushDown(index);
}

// 0x7FF4E0CF114 CHeap<CScanner::CMasterChain,6>::BubbleUp
// 0x7FF4E0D12B4 CHeap<CScanner::CCandidateChain,6>::BubbleUp
// Returns the final slot.
template <typename T, UINT cInline>
UINT CHeap<T, cInline>::BubbleUp(UINT index)
{
    while (index > 1)
    {
        if (!Above(m_array[index], m_array[index >> 1]))
            break;
        Swap(index, index >> 1);
        index >>= 1;
    }
    return index;
}

// 0x7FF4E0CF164 CHeap<CScanner::CMasterChain,6>::PushDown
// 0x7FF4E0CEE80 CHeap<CScanner::CCandidateChain,6>::PushDown
// Swaps with the child above the node; when both are, with the left one unless the right is above the left.
template <typename T, UINT cInline>
void CHeap<T, cInline>::PushDown(UINT index)
{
    UINT cCount = m_array.m_cCount;
    while (index < cCount)
    {
        UINT left = 2 * index;
        UINT right = left + 1;
        bool fLeft = left < cCount && Above(m_array[left], m_array[index]);
        bool fRight = right < cCount && Above(m_array[right], m_array[index]);

        UINT next;
        if (fLeft && (!fRight || Above(m_array[left], m_array[right])))
        {
            Swap(left, index);
            next = left;
        }
        else if (fRight)
        {
            Swap(right, index);
            next = right;
        }
        else
        {
            next = cCount;
        }
        index = next;
    }
}

// 0x7FF4E0D1338 CHeap<CScanner::CMasterChain,6>::Swap
// 0x7FF4E0D1E58 CHeap<CScanner::CCandidateChain,6>::Swap
template <typename T, UINT cInline>
void CHeap<T, cInline>::Swap(UINT a, UINT b)
{
    if constexpr (T::c_fTracksHeapIndex)
    {
        m_array[a].SetHeapIndex(b);
        m_array[b].SetHeapIndex(a);
    }
    T t = m_array[a];
    m_array[a] = m_array[b];
    m_array[b] = t;
}

// docs/CPtrArrayBase.md

#include "CPtrArrayBase.h"
#include "WPF.h"
#include "Instrumentation.h"

namespace
{
    const UINT_PTR c_tagSingle = 1;
    const UINT_PTR c_tagBlock = 2;
    const UINT_PTR c_tagMask = 3;

    // The heap block: count, capacity, elements.
    struct Block
    {
        SIZE_T cCount;
        SIZE_T cCapacity;
        UINT_PTR rgElements[1];
    };
}

// 0x7FF4E0B5600 CPtrArrayBase::operator[]
// 0 for an index past the end.
UINT_PTR CPtrArrayBase::operator[](SIZE_T index) const
{
    SIZE_T cCount = GetCount();
    if (index >= cCount)
        return 0;

    UINT_PTR p = m_data & ~c_tagMask;
    if (cCount == 1)
        return p;
    return reinterpret_cast<Block *>(p)->rgElements[index];
}

// 0x7FF4E0DAE70 CPtrArrayBase::Clear
void CPtrArrayBase::Clear()
{
    if (m_data & c_tagBlock)
        GpFree(reinterpret_cast<void *>(m_data & ~c_tagMask));
    m_data = 0;
}

// 0x7FF4E0DBB28 CPtrArrayBase::Remove
// Removes the first occurrence. A block that would keep one element is freed, the element goes back into the word.
bool CPtrArrayBase::Remove(UINT_PTR element)
{
    SIZE_T cCount = GetCount();
    if (!cCount)
        return false;

    UINT_PTR p = m_data & ~c_tagMask;
    if (cCount == 1)
    {
        if (element != p)
            return false;
        m_data = 0;
        return true;
    }

    Block *pBlock = reinterpret_cast<Block *>(p);
    UINT i = 0;
    while (i < cCount && pBlock->rgElements[i] != element)
        ++i;
    if (i >= cCount)
        return false;

    SIZE_T cNew = cCount - 1;
    if (cNew == 1)
    {
        UINT_PTR remaining = pBlock->rgElements[1 - i];
        GpFree(pBlock);
        m_data = remaining | c_tagSingle;
    }
    else
    {
        if (i < cNew)
            memmove(&pBlock->rgElements[i], &pBlock->rgElements[i + 1], sizeof(UINT_PTR) * (cNew - i));
        pBlock->cCount = cNew;
    }
    return true;
}

// 0x7FF4E0DBD40 CPtrArrayBase::InsertAt
// The first block holds 4 elements; a full block grows to 1.5 times its capacity (computed in double).
HRESULT CPtrArrayBase::InsertAt(UINT_PTR element, SIZE_T index)
{
    HRESULT hr = S_OK;
    SIZE_T cCount = GetCount();
    if (index > cCount)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 42);
        return hr;
    }
    if (element & c_tagMask)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 52);
        return hr;
    }

    if (!cCount)
    {
        m_data = element | c_tagSingle;
        return hr;
    }

    UINT_PTR p = m_data & ~c_tagMask;
    if (cCount == 1)
    {
        Block *pBlock = nullptr;
        hr = WPF::HrMalloc(0, sizeof(UINT_PTR), 2 + 4, &pBlock);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 87);
            return hr;
        }
        pBlock->cCount = 2;
        pBlock->cCapacity = 4;
        pBlock->rgElements[1 - index] = p;
        pBlock->rgElements[index] = element;
        m_data = reinterpret_cast<UINT_PTR>(pBlock) | c_tagBlock;
        return hr;
    }

    Block *pBlock = reinterpret_cast<Block *>(p);
    SIZE_T cCapacity = pBlock->cCapacity;
    if (cCount != cCapacity)
    {
        if (index < cCount)
            memmove(&pBlock->rgElements[index + 1], &pBlock->rgElements[index], sizeof(UINT_PTR) * (cCount - index));
        pBlock->rgElements[index] = element;
        ++pBlock->cCount;
        return hr;
    }

    // Header (2) plus the new capacity.
    SIZE_T cAlloc = 2 + (SIZE_T)((double)cCapacity * 1.5);
    if (cAlloc <= cCapacity)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 122);
        return hr;
    }

    Block *pNew = nullptr;
    hr = WPF::HrMalloc(0, sizeof(UINT_PTR), cAlloc, &pNew);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 130);
        return hr;
    }

    Block *pOld = reinterpret_cast<Block *>(m_data & ~c_tagMask);
    if (index)
        memcpy(pNew->rgElements, pOld->rgElements, sizeof(UINT_PTR) * index);
    pNew->rgElements[index] = element;
    if (index < cCount)
        memcpy(&pNew->rgElements[index + 1], &pOld->rgElements[index], sizeof(UINT_PTR) * (cCount - index));
    GpFree(pOld);
    pNew->cCount = cCount + 1;
    pNew->cCapacity = cAlloc - 2;
    m_data = reinterpret_cast<UINT_PTR>(pNew) | c_tagBlock;
    return hr;
}

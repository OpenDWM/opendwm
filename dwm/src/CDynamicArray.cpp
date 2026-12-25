#include "CDynamicArray.h"

#include <string.h>

namespace
{
    const ULONG c_cGrowBy = 16;
}

// 0x100003E10 CDynamicArray::CDynamicArray
// The original has 8 built in: every array holds pointers.
CDynamicArray::CDynamicArray(SIZE_T cbElement) : m_cbElement(cbElement), m_cCount(0), m_cCapacity(0), m_pbData(nullptr)
{
}

// 0x10000806C CDynamicArray::~CDynamicArray
CDynamicArray::~CDynamicArray()
{
    if (m_pbData)
    {
        HeapFree(g_hProcessHeap, 0, m_pbData);
        m_pbData = nullptr;
    }
}

// 0x100008FAC CDynamicArray::Add
// A failed growth only shows as the array being full. A failed first allocation is retried by the next Add.
BOOL CDynamicArray::Add(const void *pvElement)
{
    if (!m_pbData && m_cbElement <= MAXSIZE_T / c_cGrowBy)
    {
        m_pbData = (BYTE *)HeapAlloc(g_hProcessHeap, HEAP_ZERO_MEMORY, c_cGrowBy * m_cbElement);
        if (m_pbData)
            m_cCapacity = c_cGrowBy;
    }

    if (!m_pbData)
        return FALSE;

    if (m_cCount == m_cCapacity)
    {
        ULONG cCapacity = m_cCapacity + c_cGrowBy;
        if (cCapacity >= m_cCapacity && m_cbElement <= MAXSIZE_T / cCapacity)
        {
            BYTE *pbData = (BYTE *)HeapReAlloc(g_hProcessHeap, HEAP_ZERO_MEMORY, m_pbData, m_cbElement * cCapacity);
            if (pbData)
            {
                m_cCapacity = cCapacity;
                m_pbData = pbData;
            }
        }
    }

    if (m_cCount >= m_cCapacity)
        return FALSE;

    memcpy(m_pbData + m_cbElement * m_cCount, pvElement, m_cbElement);
    ++m_cCount;
    return TRUE;
}

// 0x100011058 CDynamicArray::Remove
// By the address of an element. The upper bound is inclusive, as in the original: the address one past the last
// element passes, and drops the last element.
BOOL CDynamicArray::Remove(const void *pvElement)
{
    BYTE *pbLast = m_pbData;
    BYTE *pbElement = (BYTE *)pvElement;
    if (!pbLast || !pbElement || pbElement < pbLast || pbElement > pbLast + m_cbElement * m_cCount ||
        (SIZE_T)(pbElement - pbLast) % m_cbElement != 0)
    {
        return FALSE;
    }

    if (m_cCount > 1)
        pbLast += m_cbElement * (m_cCount - 1);
    if (pbLast > pbElement)
        memmove(pbElement, pbElement + m_cbElement, pbLast - pbElement);
    memset(pbLast, 0, m_cbElement);
    --m_cCount;
    return TRUE;
}

// 0x1000082D0 CDynamicArray::Remove
BOOL CDynamicArray::Remove(ULONG index)
{
    BYTE *pbLast = m_pbData;
    if (!pbLast || index >= m_cCount)
        return FALSE;

    BYTE *pbElement = pbLast + m_cbElement * index;
    if (m_cCount > 1)
        pbLast += m_cbElement * (m_cCount - 1);
    if (pbLast > pbElement)
        memmove(pbElement, pbElement + m_cbElement, pbLast - pbElement);
    memset(pbLast, 0, m_cbElement);
    --m_cCount;
    return TRUE;
}

// 0x100008370 CDynamicArray::Get
BOOL CDynamicArray::Get(void *pvElement, ULONG index) const
{
    if (!m_pbData || index >= m_cCount)
        return FALSE;

    memcpy(pvElement, m_pbData + m_cbElement * index, m_cbElement);
    return TRUE;
}

// 0x10000A100 CDynamicArray::Iterate
// From the last element to the first, so that the callback may remove the one it is given. Stops when the callback
// returns FALSE. The result only says whether the callback ran.
BOOL CDynamicArray::Iterate(CDynamicArrayCallback *pCallback)
{
    BOOL fCalled = FALSE;
    if (m_pbData)
    {
        ULONG index = m_cCount;
        while (index)
        {
            --index;
            fCalled = TRUE;
            if (!pCallback->Callback(m_pbData + index * m_cbElement, index))
                break;
        }
    }
    return fCalled;
}

// 0x10000A408 CDynamicArray::GetCount
ULONG CDynamicArray::GetCount() const
{
    return m_cCount;
}

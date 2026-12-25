// docs/CMILResourceCacheIndexManager.md

#include "CMILResourceCacheIndexManager.h"

extern "C" {
NTSYSAPI VOID NTAPI RtlInitializeBitMap(RTL_BITMAP_ *BitMapHeader, PULONG BitMapBuffer, ULONG SizeOfBitMap);
NTSYSAPI VOID NTAPI RtlSetBits(RTL_BITMAP_ *BitMapHeader, ULONG StartingIndex, ULONG NumberToSet);
NTSYSAPI VOID NTAPI RtlClearBits(RTL_BITMAP_ *BitMapHeader, ULONG StartingIndex, ULONG NumberToClear);
NTSYSAPI ULONG NTAPI RtlFindClearBitsAndSet(RTL_BITMAP_ *BitMapHeader, ULONG NumberToFind, ULONG HintIndex);
}

// 0x7FF4E10B544 sub_7FF4E10B544 (static initializer; destructor 0x7FF4E174CF0)
CMILResourceCacheIndexManager g_ResourceCacheIndexManager;

// 0x7FF4E10B570 CMILResourceCacheIndexManager::CMILResourceCacheIndexManager
// Without the critical section the manager stays unusable (AllocateIndex fails).
CMILResourceCacheIndexManager::CMILResourceCacheIndexManager()
{
    m_lock.m_fInitialized = false;
    if (SUCCEEDED(m_lock.Init()))
    {
        m_bits = 0;
        RtlInitializeBitMap(&m_bitmap, &m_bits, 32);
        RtlSetBits(&m_bitmap, 0, 1);
    }
}

// 0x7FF4E16C370 CMILResourceCacheIndexManager::~CMILResourceCacheIndexManager
CMILResourceCacheIndexManager::~CMILResourceCacheIndexManager()
{
    m_lock.DeInit();
}

// 0x7FF4E1045D4 CMILResourceCacheIndexManager::AllocateIndex
// *pIndex is 0xFFFFFFFF (with E_OUTOFMEMORY) when all indices are in use.
HRESULT CMILResourceCacheIndexManager::AllocateIndex(ULONG *pIndex)
{
    HRESULT hr = S_OK;
    if (!m_lock.m_fInitialized)
        return E_FAIL;

    m_lock.Enter();
    ULONG index = RtlFindClearBitsAndSet(&m_bitmap, 1, 0);
    *pIndex = index;
    if (index == 0xFFFFFFFF)
        hr = E_OUTOFMEMORY;
    m_lock.Leave();
    return hr;
}

// 0x7FF4E117FFC CMILResourceCacheIndexManager::ReleaseIndex
HRESULT CMILResourceCacheIndexManager::ReleaseIndex(ULONG index)
{
    m_lock.Enter();
    RtlClearBits(&m_bitmap, index, 1);
    m_lock.Leave();
    return S_OK;
}

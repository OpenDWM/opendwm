#pragma once

// docs/CMILResourceCacheIndexManager.md: the process-wide allocator of resource cache indices (1..31; index 0 is
// reserved), a 32-bit RTL bitmap under a critical section. One global instance.

#include "CCriticalSection.h"

struct RTL_BITMAP_
{
    ULONG SizeOfBitMap;
    ULONG *Buffer;
};

class CMILResourceCacheIndexManager
{
public:
    CMILResourceCacheIndexManager();
    ~CMILResourceCacheIndexManager();

    HRESULT AllocateIndex(ULONG *pIndex);
    HRESULT ReleaseIndex(ULONG index);

    CCriticalSection m_lock;        // +0x00 (flag at +0x28)
    RTL_BITMAP_ m_bitmap;           // +0x30
    ULONG m_bits;                   // +0x40
};
static_assert(offsetof(CMILResourceCacheIndexManager, m_bitmap) == 0x30, "CMILResourceCacheIndexManager layout");
static_assert(offsetof(CMILResourceCacheIndexManager, m_bits) == 0x40, "CMILResourceCacheIndexManager layout");

extern CMILResourceCacheIndexManager g_ResourceCacheIndexManager;      // 0x7FF4E189280

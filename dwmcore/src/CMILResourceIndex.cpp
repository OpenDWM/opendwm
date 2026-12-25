// docs/CMILResourceIndex.md

#include "CMILResourceIndex.h"
#include "CMILResourceCache.h"

// 0x7FF4E1045B8 CMILResourceIndex::AcquireIndex
HRESULT CMILResourceIndex::AcquireIndex()
{
    return CMILResourceCache::AllocateResourceIndex(&m_index);
}

// 0x7FF4E117FCC CMILResourceIndex::~CMILResourceIndex
CMILResourceIndex::~CMILResourceIndex()
{
    if (m_index != 0xFFFFFFFF)
        CMILResourceCache::ReleaseResourceIndex(m_index);
}

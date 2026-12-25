// docs/CMILCacheableResourceDummy.md

#include "CMILCacheableResourceDummy.h"

CMILCacheableResourceDummy g_MILCacheableResourceDummy;

// 0x7FF4E16C39C CMILCacheableResourceDummy::CacheAddRef
// The sentinel can never be stored as a resource.
HRESULT CMILCacheableResourceDummy::CacheAddRef()
{
    return E_POINTER;
}

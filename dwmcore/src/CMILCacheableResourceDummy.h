#pragma once

// docs/CMILCacheableResourceDummy.md: the "slot is being inspected" sentinel of CMILResourceCache. Only the address of
// the global instance matters; its methods do nothing.

#include "CMILCacheableResource.h"

class CMILCacheableResourceDummy : public IMILCacheableResource
{
public:
    // Vtable 0x7FF4E179740; slots 0, 1, 3 and 4 are shared folded bodies in the original.
    ULONG STDMETHODCALLTYPE AddRef() override { return 0; }
    ULONG STDMETHODCALLTYPE Release() override { return 0; }
    void CacheRelease() override {}
    bool IsValid() override { return false; }

private:
    HRESULT CacheAddRef() override;
};

extern CMILCacheableResourceDummy g_MILCacheableResourceDummy;     // 0x7FF4E18D688

#pragma once

// docs/CMILCacheableResource.md: the interface of objects stored in a CMILResourceCache slot, and the base that
// implements CacheRelease as Release.

#include "dwmcore.h"

class IMILCacheableResource
{
public:
    virtual ULONG STDMETHODCALLTYPE AddRef() = 0;      // +0x00
    virtual ULONG STDMETHODCALLTYPE Release() = 0;     // +0x08
    virtual HRESULT CacheAddRef() = 0;                 // +0x10 the cache takes a reference; may refuse
    virtual void CacheRelease() = 0;                   // +0x18 the cache drops its reference
    virtual bool IsValid() = 0;                        // +0x20 false: the cache drops the entry
};

class CMILCacheableResource : public IMILCacheableResource
{
public:
    void CacheRelease() override;
};

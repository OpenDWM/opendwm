#pragma once

// docs/CMILResourceCache.md: a table of cached resources indexed by the small numbers CMILResourceCacheIndexManager
// hands out, guarded by one interlocked reader/writer word.

#include "CMILCacheableResource.h"
#include "DynArrayImpl.h"

// {181FA62C-0133-43D4-8D5C-639C3487783F} (0x7FF4E17AD60)
extern const IID IID_IMILResourceCache;

class IMILResourceCache : public IUnknown
{
public:
    virtual HRESULT GetResource(ULONG index, IMILCacheableResource **ppResource) = 0;     // +0x18
    virtual HRESULT SetResource(ULONG index, IMILCacheableResource *pResource) = 0;       // +0x20
    virtual HRESULT GetUniquenessToken(UINT *pToken) = 0;                                 // +0x28
};

class CMILResourceCache : public IMILResourceCache
{
public:
    // Vtable 0x7FF4E17ACD0 (the IUnknown slots come from the derived class).
    HRESULT GetResource(ULONG index, IMILCacheableResource **ppResource) override;
    HRESULT SetResource(ULONG index, IMILCacheableResource *pResource) override;
    HRESULT GetUniquenessToken(UINT *pToken) override;

    HRESULT ReleaseResources();

    static HRESULT AllocateResourceIndex(ULONG *pIndex);
    static HRESULT ReleaseResourceIndex(ULONG index);

protected:
    CMILResourceCache();
    ~CMILResourceCache();

    HRESULT EnsureCount(UINT count);

public:
    // Lock word: > 0 readers inside; 0x80000000 an exclusive writer (growth, ReleaseResources); 0x40000000 with the
    // writer bit makes readers fail with E_ACCESSDENIED instead of waiting.
    enum : LONG
    {
        LOCK_EXCLUSIVE = (LONG)0x80000000,
        LOCK_REFUSE = 0x40000000,
    };

    DynArrayImpl<0> m_slots;                    // +0x08 IMILCacheableResource * per index
    IMILCacheableResource *m_rgInline[2];       // +0x28
    volatile LONG m_lock;                       // +0x38
};
static_assert(offsetof(CMILResourceCache, m_slots) == 0x08, "CMILResourceCache layout");
static_assert(offsetof(CMILResourceCache, m_rgInline) == 0x28, "CMILResourceCache layout");
static_assert(offsetof(CMILResourceCache, m_lock) == 0x38, "CMILResourceCache layout");

// docs/CMILResourceCache.md

#include "CMILResourceCache.h"
#include "CMILCacheableResourceDummy.h"
#include "CMILResourceCacheIndexManager.h"

const IID IID_IMILResourceCache = { 0x181FA62C, 0x0133, 0x43D4, { 0x8D, 0x5C, 0x63, 0x9C, 0x34, 0x87, 0x78, 0x3F } };

// 0x7FF4E0DC998 CMILResourceCache::CMILResourceCache
CMILResourceCache::CMILResourceCache() : m_slots(m_rgInline, ARRAYSIZE(m_rgInline))
{
    m_lock = 0;
}

// 0x7FF4E0DC890 CMILResourceCache::~CMILResourceCache
// Drops the cached references from the top down. Takes no lock: the owner is quiescent.
CMILResourceCache::~CMILResourceCache()
{
    while (m_slots.m_cCount != 0)
    {
        IMILCacheableResource *pResource = ((IMILCacheableResource **)m_slots.m_pData)[--m_slots.m_cCount];
        if (pResource)
            pResource->CacheRelease();
    }
}

// 0x7FF4E0BBCC8 CMILResourceCache::GetResource
// Hands out an AddRef'd reference to a valid entry (NULL for an empty slot or an index past the count). While it
// looks at the slot, the slot holds the dummy sentinel so another GetResource on the same index waits.
HRESULT CMILResourceCache::GetResource(ULONG index, IMILCacheableResource **ppResource)
{
    LONG lock = InterlockedIncrement(&m_lock);
    if (lock < 0)
    {
        if (lock & LOCK_REFUSE)
        {
            // BUG FIX (dwmcore.md section 16.2): the original returns without giving its reader count back.
            InterlockedAdd(&m_lock, -1);
            return E_ACCESSDENIED;
        }
        while (m_lock < 0)
            SleepEx(0, TRUE);
    }

    *ppResource = nullptr;
    if (index < m_slots.m_cCount)
    {
        IMILCacheableResource *volatile *pSlot = &((IMILCacheableResource **)m_slots.m_pData)[index];
        IMILCacheableResource *pResource;
        do
        {
            pResource = *pSlot;
            if (pResource == &g_MILCacheableResourceDummy)
            {
                SleepEx(0, TRUE);
                pResource = nullptr;
            }
        } while (pResource != InterlockedCompareExchangePointer((PVOID volatile *)pSlot, &g_MILCacheableResourceDummy,
                                                                pResource));

        if (pResource)
        {
            if (!pResource->IsValid())
            {
                pResource->CacheRelease();
                pResource = nullptr;
            }
            else
            {
                pResource->AddRef();
                *ppResource = pResource;
            }
        }

        // Put the entry back, unless SetResource replaced the sentinel meanwhile: then the cache's reference to the
        // entry is dropped.
        if (InterlockedCompareExchangePointer((PVOID volatile *)pSlot, pResource, &g_MILCacheableResourceDummy)
            != &g_MILCacheableResourceDummy)
        {
            if (pResource)
                pResource->CacheRelease();
        }
    }

    InterlockedAdd(&m_lock, -1);
    return S_OK;
}

// 0x7FF4E0DDCC0 CMILResourceCache::SetResource
// Stores pResource (CacheAddRef'd; NULL clears the slot) and CacheReleases the entry it replaces.
HRESULT CMILResourceCache::SetResource(ULONG index, IMILCacheableResource *pResource)
{
    HRESULT hr = S_OK;
    LONG lock = InterlockedIncrement(&m_lock);
    if (lock < 0)
    {
        if (lock & LOCK_REFUSE)
        {
            // BUG FIX (dwmcore.md section 16.2): the original returns without giving its reader count back.
            InterlockedAdd(&m_lock, -1);
            return E_ACCESSDENIED;
        }
        while (m_lock < 0)
            SleepEx(0, TRUE);
    }

    if (index >= m_slots.m_cCount)
    {
        hr = EnsureCount(index + 1);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 554);
            goto Cleanup;
        }
    }

    {
        IMILCacheableResource *volatile *pSlot = &((IMILCacheableResource **)m_slots.m_pData)[index];
        if (pResource)
        {
            hr = pResource->CacheAddRef();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 566);
                goto Cleanup;
            }
        }

        IMILCacheableResource *pOld =
            (IMILCacheableResource *)InterlockedExchangePointer((PVOID volatile *)pSlot, pResource);
        if (pOld)
            pOld->CacheRelease();
    }

Cleanup:
    InterlockedAdd(&m_lock, -1);
    return hr;
}

// 0x7FF4E0DDD64 CMILResourceCache::EnsureCount
// Called with one reader hold; takes the lock exclusively to grow the table (new slots are NULL), then turns the
// exclusive hold back into one reader hold.
HRESULT CMILResourceCache::EnsureCount(UINT count)
{
    HRESULT hr = S_OK;

    InterlockedAdd(&m_lock, -1);
    while (InterlockedCompareExchange(&m_lock, LOCK_EXCLUSIVE, 0) != 0)
        SleepEx(0, TRUE);

    if (count > m_slots.m_cCount)
    {
        UINT cAdd = count - m_slots.m_cCount;
        if (count <= m_slots.m_cCapacity || SUCCEEDED(hr = m_slots.Grow(sizeof(void *), cAdd, TRUE)))
        {
            memset((IMILCacheableResource **)m_slots.m_pData + m_slots.m_cCount, 0, sizeof(void *) * cAdd);
            m_slots.m_cCount = count;
        }
        else
        {
            DoStackCapture(hr, 828);
        }
    }

    LONG lock;
    do
    {
        lock = m_lock;
    } while (lock != InterlockedCompareExchange(&m_lock, lock - 0x7FFFFFFF, lock));
    return hr;
}

// 0x7FF4E16C3B8 CMILResourceCache::ReleaseResources
// Drops every cached reference; the count and capacity are kept.
HRESULT CMILResourceCache::ReleaseResources()
{
    while (InterlockedCompareExchange(&m_lock, LOCK_EXCLUSIVE, 0) != 0)
        SleepEx(0, TRUE);

    IMILCacheableResource **ppSlot = (IMILCacheableResource **)m_slots.m_pData;
    for (UINT c = m_slots.m_cCount; c; --c, ++ppSlot)
    {
        if (*ppSlot)
        {
            (*ppSlot)->CacheRelease();
            *ppSlot = nullptr;
        }
    }

    m_lock = 0;
    return S_OK;
}

// 0x7FF4E16C3A8 CMILResourceCache::GetUniquenessToken
// No token: 0, with the success code 1 (S_FALSE).
HRESULT CMILResourceCache::GetUniquenessToken(UINT *pToken)
{
    *pToken = 0;
    return S_FALSE;
}

// 0x7FF4E1045C0 CMILResourceCache::AllocateResourceIndex
HRESULT CMILResourceCache::AllocateResourceIndex(ULONG *pIndex)
{
    return g_ResourceCacheIndexManager.AllocateIndex(pIndex);
}

// 0x7FF4E117FE8 CMILResourceCache::ReleaseResourceIndex
HRESULT CMILResourceCache::ReleaseResourceIndex(ULONG index)
{
    return g_ResourceCacheIndexManager.ReleaseIndex(index);
}

// docs/CD3DResourceManager.md

#include "CD3DResourceManager.h"
#include "CD3DSurface.h"
#include "CD3DTexture.h"
#include "CMediaControl.h"

static const UINT c_cMaxRecycledFrames = 60;     // OpenDWM: a second, over the pauses between two hovered tiles

static void InitializeListHeadLocal(LIST_ENTRY *pHead)
{
    pHead->Flink = pHead;
    pHead->Blink = pHead;
}

static void RemoveEntryListLocal(LIST_ENTRY *pEntry)
{
    LIST_ENTRY *pBlink = pEntry->Blink;
    LIST_ENTRY *pFlink = pEntry->Flink;
    pBlink->Flink = pFlink;
    pFlink->Blink = pBlink;
}

static void InsertTailListLocal(LIST_ENTRY *pHead, LIST_ENTRY *pEntry)
{
    LIST_ENTRY *pBlink = pHead->Blink;
    pEntry->Blink = pBlink;
    pEntry->Flink = pHead;
    pBlink->Flink = pEntry;
    pHead->Blink = pEntry;
}

// 0x7FF4E104420 CD3DResourceManager::CD3DResourceManager
CD3DResourceManager::CD3DResourceManager()
{
    InitializeListHeadLocal(&m_nonEvictable);
    InitializeListHeadLocal(&m_previousFrames);
    InitializeListHeadLocal(&m_currentFrame);
    InitializeListHeadLocal(&m_useContext);
    InitializeSListHead(&m_unusedList);
    m_pReleasedList = nullptr;
    m_pRecycledList = nullptr;
    m_cbVideoMemory = 0;
    m_cbVideoMemoryPeak = 0;
    m_uUseContextDepth = 0;
}

// 0x7FF4E1178C0 CD3DResourceManager::~CD3DResourceManager
// The lists are empty by then (the device destroys every resource first).
CD3DResourceManager::~CD3DResourceManager()
{
}

// 0x7FF4E10448C CD3DResourceManager::Init
void CD3DResourceManager::Init(CD3DDeviceLevel1 *pDevice)
{
    m_pDevice = pDevice;
}

// 0x7FF4E0DD320 CD3DResourceManager::RegisterResource
void CD3DResourceManager::RegisterResource(CD3DResource *pResource)
{
    if (pResource->m_fEvictable)
    {
        InsertTailListLocal(&m_useContext, &pResource->m_link);
        Use(*pResource);
    }
    else
    {
        InsertTailListLocal(&m_nonEvictable, &pResource->m_link);
    }
    AddToVideoMemoryUsage(pResource->m_cbSize);
}

// 0x7FF4E0BF178 CD3DResourceManager::Use
// The first use of an evictable resource in a use context moves it to the tail of the use-context list.
void CD3DResourceManager::Use(const CD3DResource &resource)
{
    if (resource.m_fEvictable && resource.m_uUseContext == 0)
    {
        CD3DResource &r = const_cast<CD3DResource &>(resource);
        r.m_uUseContext = m_uUseContextDepth;
        RemoveEntryListLocal(&r.m_link);
        InsertTailListLocal(&m_useContext, &r.m_link);
    }
}

// 0x7FF4E0BC6F0 CD3DResourceManager::ExitUseContext
// The resources used in the innermost context are the tail of the use-context list; they move, in order, to the
// tail of the current frame's list.
void CD3DResourceManager::ExitUseContext()
{
    LIST_ENTRY *pLast = m_useContext.Blink;
    LIST_ENTRY *p = pLast;
    while (p != &m_useContext && FromLink(p)->m_uUseContext == m_uUseContextDepth)
    {
        FromLink(p)->m_uUseContext = 0;
        p = p->Blink;
    }

    LIST_ENTRY *pFirst = p->Flink;
    if (pFirst != &m_useContext)
    {
        // Cut [pFirst, pLast] out of the use-context list and append it to the current frame's list.
        p->Flink = &m_useContext;
        m_useContext.Blink = p;
        LIST_ENTRY *pTail = m_currentFrame.Blink;
        pTail->Flink = pFirst;
        pFirst->Blink = pTail;
        m_currentFrame.Blink = pLast;
        pLast->Flink = &m_currentFrame;
    }
    m_uUseContextDepth--;
}

// 0x7FF4E116744 CD3DResourceManager::SetAsNotEvictable
void CD3DResourceManager::SetAsNotEvictable(CD3DResource *pResource)
{
    if (pResource->m_fEvictable)
    {
        RemoveEntryListLocal(&pResource->m_link);
        InsertTailListLocal(&m_nonEvictable, &pResource->m_link);
        pResource->m_fEvictable = false;
    }
}

// 0x7FF4E0C36A0 CD3DResourceManager::EndFrame
// Appends the current frame's resources to the previous frames' list.
void CD3DResourceManager::EndFrame()
{
    if (m_currentFrame.Flink != &m_currentFrame)
    {
        LIST_ENTRY *pTail = m_previousFrames.Blink;
        pTail->Flink = &m_currentFrame;
        m_previousFrames.Blink = m_currentFrame.Blink;
        m_currentFrame.Blink->Flink = &m_previousFrames;
        m_currentFrame.Blink = pTail;
        // Unlink the now-empty current-frame head from the middle of the previous frames' list.
        LIST_ENTRY *pBlink = m_currentFrame.Blink;
        LIST_ENTRY *pFlink = m_currentFrame.Flink;
        pBlink->Flink = pFlink;
        pFlink->Blink = pBlink;
        m_currentFrame.Blink = &m_currentFrame;
        m_currentFrame.Flink = &m_currentFrame;
    }
    for (SLIST_ENTRY **ppLink = &m_pRecycledList; *ppLink;)
    {
        if (++FromSListEntry(*ppLink)->m_cRecycledFrames > c_cMaxRecycledFrames)
            ReleaseRecycled(ppLink);
        else
            ppLink = &(*ppLink)->Next;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// OpenDWM: recycled textures. An effect draws each of its passes into a texture of its own, and creating them took most
// of a frame of 19041's Start (docs/win10-19041-plan.md section 6, 2026-12-23). One whose last reference went is used
// again, in the same frame or the next ones. The evictions above treat it as any other resource.

// False: not one to keep. One whose surface someone still holds is not: its content would change under them.
bool CD3DResourceManager::Recycle(CD3DResource *pResource)
{
    if (!pResource->m_fRecyclable || !pResource->IsValid())
        return false;
    CD3DSurface **ppLevels = static_cast<CD3DTexture *>(pResource)->m_rgpSurfaceLevels;
    if (ppLevels && ppLevels[0] && ppLevels[0]->GetRefCount() != 1)
        return false;
    pResource->AddRef();
    pResource->m_cRecycledFrames = 0;
    pResource->m_slistEntry.Next = m_pRecycledList;
    m_pRecycledList = &pResource->m_slistEntry;
    return true;
}

CD3DTexture *CD3DResourceManager::UnlinkRecycled(SLIST_ENTRY **ppLink)
{
    CD3DResource *pResource = FromSListEntry(*ppLink);
    *ppLink = pResource->m_slistEntry.Next;
    return static_cast<CD3DTexture *>(pResource);
}

void CD3DResourceManager::ReleaseRecycled(SLIST_ENTRY **ppLink)
{
    CD3DTexture *pTexture = UnlinkRecycled(ppLink);
    pTexture->m_fRecyclable = false;
    pTexture->Release();
}

bool CD3DResourceManager::ReleaseAllRecycled()
{
    const bool fAny = m_pRecycledList != nullptr;
    while (m_pRecycledList)
        ReleaseRecycled(&m_pRecycledList);
    return fAny;
}

CD3DTexture *CD3DResourceManager::TakeRecycledTexture(const D3D10_TEXTURE2D_DESC &desc)
{
    // Those released in this frame.
    SLIST_ENTRY *p = InterlockedFlushSList(&m_unusedList);
    while (p)
    {
        SLIST_ENTRY *pNext = p->Next;
        if (!Recycle(FromSListEntry(p)))
            InterlockedPushEntrySList(&m_unusedList, p);
        p = pNext;
    }
    for (SLIST_ENTRY **ppLink = &m_pRecycledList; *ppLink;)
    {
        const CD3DTexture *pTexture = static_cast<CD3DTexture *>(FromSListEntry(*ppLink));
        if (!pTexture->IsValid())       // evicted
        {
            ReleaseRecycled(ppLink);
        }
        else if (memcmp(&pTexture->GetDesc(), &desc, sizeof(desc)) == 0)
        {
            CD3DTexture *pTaken = UnlinkRecycled(ppLink);
            SetAsNotEvictable(pTaken);
            pTaken->m_uUseContext = 0;
            return pTaken;
        }
        else
        {
            ppLink = &(*ppLink)->Next;
        }
    }
    return nullptr;
}

// 0x7FF4E0B44D8 CD3DResourceManager::DestroyReleasedResourcesFromLastFrame
UINT CD3DResourceManager::DestroyReleasedResourcesFromLastFrame()
{
    SLIST_ENTRY *pList = m_pReleasedList;
    m_pReleasedList = nullptr;
    return DestroyListOfReleasedResources(pList);
}

// 0x7FF4E0B44F0 CD3DResourceManager::DestroyListOfReleasedResources
UINT CD3DResourceManager::DestroyListOfReleasedResources(SLIST_ENTRY *pList)
{
    UINT c = 0;
    for (SLIST_ENTRY *p = pList; p; c++)
    {
        CD3DResource *pResource = FromSListEntry(p);
        p = p->Next;
        DestroyResource(pResource);
        delete pResource;
    }
    return c;
}

// 0x7FF4E0B4534 CD3DResourceManager::DestroyResources
// Destroys the resources whose last reference went since the last call. Unless style is All, the ones that ask for a
// delayed release (textures: the GPU may still read them) wait on the released list for the next frame.
UINT CD3DResourceManager::DestroyResources(DestroyResourcesStyle style)
{
    UINT c = 0;
    SLIST_ENTRY *p = InterlockedFlushSList(&m_unusedList);
    while (p)
    {
        SLIST_ENTRY *pNext = p->Next;
        CD3DResource *pResource = FromSListEntry(p);
        if (style == DestroyResourcesStyle_HonorDelayedRelease && Recycle(pResource))
        {
            // OpenDWM: kept for TakeRecycledTexture.
        }
        else if (style == DestroyResourcesStyle_HonorDelayedRelease && pResource->RequiresDelayedRelease())
        {
            p->Next = m_pReleasedList;
            m_pReleasedList = p;
        }
        else
        {
            c++;
            DestroyResource(pResource);
            delete pResource;
        }
        p = pNext;
    }
    return c;
}

// 0x7FF4E0BA3A4 CD3DResourceManager::FreeSomeVideoMemory
// For E_OUTOFMEMORY: frees the cheapest thing first (the released resources, then the unused ones), else evicts the
// least recently used resource of the previous frames, else the most recent one of this frame. True when the caller
// should retry.
bool CD3DResourceManager::FreeSomeVideoMemory(HRESULT hr)
{
    if (hr != E_OUTOFMEMORY)
        return false;

    if (ReleaseAllRecycled())       // OpenDWM
        return true;
    if (DestroyReleasedResourcesFromLastFrame())
        return true;
    if (DestroyResources(DestroyResourcesStyle_HonorDelayedRelease))
        return true;
    if (DestroyReleasedResourcesFromLastFrame())
        return true;

    CD3DResource *pVictim = FindLRUResourceInAPreviousFrame();
    if (!pVictim)
        pVictim = FindMRUResourceInCurrentFrame();
    if (!pVictim)
        return false;

    if (InterlockedIncrement(&pVictim->m_cRef) == 1)
    {
        // Its last reference is gone: another thread is handing it to the unused list.
        pVictim->m_cRef = 0;
        Sleep(1);
    }
    else
    {
        InvalidateAndDestroyResource(pVictim);
        if (InterlockedDecrement(&pVictim->m_cRef) == 0)
            delete pVictim;
    }
    return true;
}

// 0x7FF4E1171F8 CD3DResourceManager::TryReleaseNonResidentVideoMemoryResources
void CD3DResourceManager::TryReleaseNonResidentVideoMemoryResources()
{
    TryReleaseNonResidentVideoMemoryResourcesInList(&m_previousFrames);
    DestroyResources(DestroyResourcesStyle_HonorDelayedRelease);
}

// 0x7FF4E117220 CD3DResourceManager::TryReleaseNonResidentVideoMemoryResourcesInList
void CD3DResourceManager::TryReleaseNonResidentVideoMemoryResourcesInList(LIST_ENTRY *pList)
{
    LIST_ENTRY *p = pList->Flink;
    while (p != pList)
    {
        CD3DResource *pResource = FromLink(p);
        p = p->Flink;
        if (InterlockedIncrement(&pResource->m_cRef) == 1)
        {
            pResource->m_cRef = 0;
        }
        else
        {
            pResource->CheckD3DResidencyAndDestroy();
            pResource->Release();
        }
    }
}

// 0x7FF4E117898 CD3DResourceManager::AreActiveResources
bool CD3DResourceManager::AreActiveResources()
{
    return m_nonEvictable.Flink != &m_nonEvictable || m_previousFrames.Flink != &m_previousFrames ||
           m_currentFrame.Flink != &m_currentFrame || m_useContext.Flink != &m_useContext;
}

// 0x7FF4E117A44 CD3DResourceManager::DestroyAllResources
// The resources whose last reference is going on another thread are left alone; this waits until all of them are on
// the unused list and then destroys everything there.
void CD3DResourceManager::DestroyAllResources()
{
    ReleaseAllRecycled();       // OpenDWM
    if (AreActiveResources())
    {
        DestroyReleasedResourcesFromLastFrame();
        UINT cPending = DestroySomeActiveResources();
        while (QueryDepthSList(&m_unusedList) != cPending)
            Sleep(1);
        DestroyResources(DestroyResourcesStyle_All);
    }
}

// 0x7FF4E117AAC CD3DResourceManager::DestroySomeActiveResources
UINT CD3DResourceManager::DestroySomeActiveResources()
{
    UINT c = DestroyListOfResources(&m_nonEvictable);
    c += DestroyListOfResources(&m_previousFrames);
    c += DestroyListOfResources(&m_currentFrame);
    return c + DestroyListOfResources(&m_useContext);
}

// 0x7FF4E117B00 CD3DResourceManager::DestroyListOfResources
// Returns the number of resources it skipped because their last reference is going.
UINT CD3DResourceManager::DestroyListOfResources(LIST_ENTRY *pList)
{
    UINT cPending = 0;
    LIST_ENTRY *pCursor = pList;
    while (pCursor->Flink != pList)
    {
        LIST_ENTRY *p = pCursor->Flink;
        CD3DResource *pResource = FromLink(p);
        if (InterlockedIncrement(&pResource->m_cRef) == 1)
        {
            pResource->m_cRef = 0;
            cPending++;
            pCursor = p;
        }
        else
        {
            InvalidateAndDestroyResource(pResource);
            if (InterlockedDecrement(&pResource->m_cRef) == 0)
                delete pResource;
        }
    }
    return cPending;
}

// 0x7FF4E0DDE28 CD3DResourceManager::DestroyResource
// Releases the D3D objects and detaches the resource from the manager (its last Release then deletes it directly).
void CD3DResourceManager::DestroyResource(CD3DResource *pResource)
{
    pResource->ReleaseD3DResources();
    pResource->m_pManager = nullptr;
    RemoveEntryListLocal(&pResource->m_link);
    SubtractFromVideoMemoryUsage(pResource->m_cbSize);
}

// 0x7FF4E116E54 CD3DResourceManager::InvalidateAndDestroyResource
void CD3DResourceManager::InvalidateAndDestroyResource(CD3DResource *pResource)
{
    pResource->m_fValid = false;
    DestroyResource(pResource);
}

// 0x7FF4E0DD364 CD3DResourceManager::AddToVideoMemoryUsage
void CD3DResourceManager::AddToVideoMemoryUsage(UINT cb)
{
    if (g_pMediaControl)
    {
        CMediaControlFile *pData = g_pMediaControl->GetDataPtr();
        DWORD dwNew = (DWORD)InterlockedExchangeAdd((volatile LONG *)&pData->dwVideoMemory, (LONG)cb) + cb;
        if (dwNew > pData->dwVideoMemoryPeak)
            InterlockedExchange((volatile LONG *)&pData->dwVideoMemoryPeak, (LONG)dwNew);
    }
    m_cbVideoMemory += cb;
    if (m_cbVideoMemoryPeak < m_cbVideoMemory)
        m_cbVideoMemoryPeak = m_cbVideoMemory;
}

// 0x7FF4E0DDE70 CD3DResourceManager::SubtractFromVideoMemoryUsage
void CD3DResourceManager::SubtractFromVideoMemoryUsage(UINT cb)
{
    if (g_pMediaControl)
    {
        CMediaControlFile *pData = g_pMediaControl->GetDataPtr();
        DWORD dwNew = (DWORD)InterlockedExchangeAdd((volatile LONG *)&pData->dwVideoMemory, -(LONG)cb) - cb;
        if (dwNew < pData->dwVideoMemoryLow)
            InterlockedExchange((volatile LONG *)&pData->dwVideoMemoryLow, (LONG)dwNew);
    }
    m_cbVideoMemory -= cb;
}

// 0x7FF4E0DDEA0 CD3DResourceManager::UnusedNotification
// The last Release of a resource (any thread).
void CD3DResourceManager::UnusedNotification(CMILPoolResource *pUnused)
{
    InterlockedPushEntrySList(&m_unusedList, &static_cast<CD3DResource *>(pUnused)->m_slistEntry);
}

// 0x7FF4E0F6AEC CD3DResourceManager::UnusableNotification
// CD3DResource::DestroyAndRelease: destroy it now.
void CD3DResourceManager::UnusableNotification(CMILPoolResource *pUnusable)
{
    DestroyResource(static_cast<CD3DResource *>(pUnusable));
    DestroyReleasedResourcesFromLastFrame();
}

// 0x7FF4E157968 CD3DResourceManager::FindLRUResourceInAPreviousFrame
CD3DResource *CD3DResourceManager::FindLRUResourceInAPreviousFrame() const
{
    if (m_previousFrames.Flink != &m_previousFrames)
        return FromLink(m_previousFrames.Flink);
    return nullptr;
}

// 0x7FF4E157984 CD3DResourceManager::FindMRUResourceInCurrentFrame
CD3DResource *CD3DResourceManager::FindMRUResourceInCurrentFrame() const
{
    if (m_currentFrame.Blink != &m_currentFrame)
        return FromLink(m_currentFrame.Blink);
    return nullptr;
}

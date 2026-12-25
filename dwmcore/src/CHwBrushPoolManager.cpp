// docs/CHwBrushPoolManager.md

#include "CHwBrushPoolManager.h"
#include "CHwCacheablePoolBrush.h"
#include "Instrumentation.h"

// 0x7FF4E1044F0 CHwBrushPoolManager::CHwBrushPoolManager
CHwBrushPoolManager::CHwBrushPoolManager(CD3DDeviceLevel1 *pDevice)
{
    InitializeSListHead(&m_unusedPushed);
    m_brushes.Blink = &m_brushes;
    m_brushes.Flink = &m_brushes;
    m_cUnused = 0;
    m_pUnusedHead = nullptr;
    m_pUnusedTail = nullptr;
    m_cRef = 0;
    m_pDevice = pDevice;
}

// 0x7FF4E117E60 CHwBrushPoolManager::~CHwBrushPoolManager
CHwBrushPoolManager::~CHwBrushPoolManager()
{
    ReleaseUnusedBrushes();
}

// 0x7FF4E1182A0 CHwBrushPoolManager::Release
// The pool lets go: the unused brushes are freed, the ones in use are marked invalid (they free themselves when
// given back).
void CHwBrushPoolManager::Release()
{
    ReleaseUnusedBrushes();
    MarkAllBrushesInvalid();
    if (InterlockedDecrement(&m_cRef) == -1)
        delete this;
}

// 0x7FF4E117E74 CHwBrushPoolManager::ReleaseUnusedBrushes
void CHwBrushPoolManager::ReleaseUnusedBrushes()
{
    ConsolidateUnusedLists();
    if (m_pUnusedHead)
    {
        do
        {
            CHwCacheablePoolBrush *pBrush = m_pUnusedHead;
            CHwCacheablePoolBrush *pNext = pBrush->m_pNextUnused;
            if (pBrush)
                delete static_cast<CMILPoolResource *>(pBrush);
            m_pUnusedHead = pNext;
        } while (m_pUnusedHead);
        m_pUnusedTail = nullptr;
        m_cUnused = 0;
    }
}

// 0x7FF4E117EA4 CHwBrushPoolManager::ConsolidateUnusedLists
// Moves the given-back brushes to the end of the unused queue, oldest first.
void CHwBrushPoolManager::ConsolidateUnusedLists()
{
    SLIST_ENTRY *pEntry = InterlockedFlushSList(&m_unusedPushed);
    if (!pEntry)
        return;

    CHwCacheablePoolBrush *pNewTail = CONTAINING_RECORD(pEntry, CHwCacheablePoolBrush, m_pNextUnused);
    CHwCacheablePoolBrush *pNext = nullptr;
    CHwCacheablePoolBrush *pBrush;
    do
    {
        pBrush = CONTAINING_RECORD(pEntry, CHwCacheablePoolBrush, m_pNextUnused);
        pEntry = pEntry->Next;
        pBrush->m_pNextUnused = pNext;
        m_cUnused++;
        pNext = pBrush;
    } while (pEntry);

    if (m_pUnusedTail)
        m_pUnusedTail->m_pNextUnused = pBrush;
    else
        m_pUnusedHead = pBrush;
    m_pUnusedTail = pNewTail;
}

// 0x7FF4E1182F0 CHwBrushPoolManager::MarkAllBrushesInvalid
void CHwBrushPoolManager::MarkAllBrushesInvalid()
{
    for (LIST_ENTRY *p = m_brushes.Flink; p != &m_brushes; p = p->Flink)
        CONTAINING_RECORD(p, CHwCacheablePoolBrush, m_link)->m_fValid = FALSE;
}

// 0x7FF4E15C9E4 CHwBrushPoolManager::AddToList
void CHwBrushPoolManager::AddToList(CHwCacheablePoolBrush *pBrush)
{
    LIST_ENTRY *pEntry = &pBrush->m_link;
    LIST_ENTRY *pFirst = m_brushes.Flink;
    pEntry->Blink = &m_brushes;
    pEntry->Flink = pFirst;
    pFirst->Blink = pEntry;
    m_brushes.Flink = pEntry;
}

// 0x7FF4E15CA04 CHwBrushPoolManager::Remove
// Takes the brush out of the unused queue.
void CHwBrushPoolManager::Remove(CHwCacheablePoolBrush *pBrush)
{
    CHwCacheablePoolBrush **ppLink = &m_pUnusedHead;
    if (!m_pUnusedHead)
        return;
    CHwCacheablePoolBrush *p;
    do
    {
        p = *ppLink;
        if (p == pBrush)
            break;
        ppLink = &p->m_pNextUnused;
    } while (p->m_pNextUnused);

    if (*ppLink)
    {
        m_cUnused--;
        *ppLink = pBrush->m_pNextUnused;
        if (!*ppLink)
        {
            // The new tail is the brush holding the link (or none).
            m_pUnusedTail = m_cUnused ? CONTAINING_RECORD(ppLink, CHwCacheablePoolBrush, m_pNextUnused) : nullptr;
        }
    }
}

// 0x7FF4E15CA50 CHwBrushPoolManager::UnusedNotification
// A brush's last reference went: it is queued for reuse (lock-free: any thread may release).
void CHwBrushPoolManager::UnusedNotification(CMILPoolResource *pUnused)
{
    CHwCacheablePoolBrush *pBrush = pUnused ? static_cast<CHwCacheablePoolBrush *>(pUnused) : nullptr;
    InterlockedPushEntrySList(&m_unusedPushed, reinterpret_cast<SLIST_ENTRY *>(&pBrush->m_pNextUnused));
    if (InterlockedDecrement(&m_cRef) == -1)
        delete this;
}

// 0x7FF4E15CAA4 CHwBrushPoolManager::UnusableNotification
void CHwBrushPoolManager::UnusableNotification(CMILPoolResource *pUnusable)
{
    Remove(pUnusable ? static_cast<CHwCacheablePoolBrush *>(pUnusable) : nullptr);
}

// 0x7FF4E15CAC0 CHwBrushPoolManager::AllocateHwBrush
// An unused brush (the oldest that is still valid and takes the brush and context; the others are freed), else a new
// one.
HRESULT CHwBrushPoolManager::AllocateHwBrush(CMILBrush *pBrush, const CHwBrushContext &context,
                                             CHwBrush **const ppHwBrush)
{
    ConsolidateUnusedLists();

    HRESULT hr = E_FAIL;
    do
    {
        CHwCacheablePoolBrush *pCandidate = m_pUnusedHead;
        if (!pCandidate)
            break;
        Remove(pCandidate);
        if (pCandidate->IsValid())
        {
            hr = pCandidate->SetBrushAndContext(pBrush, context);
            if (SUCCEEDED(hr))
            {
                *ppHwBrush = static_cast<CHwBrush *>(pCandidate);
                (*ppHwBrush)->AddRef();
                continue;
            }
            DoStackCapture(hr, 443);
        }
        if (FAILED(hr))
            delete static_cast<CMILPoolResource *>(pCandidate);
    } while (FAILED(hr));

    if (SUCCEEDED(hr))
    {
        InterlockedIncrement(&m_cRef);
    }
    else
    {
        hr = CreateHwBrush(pBrush, context, ppHwBrush);
        if (SUCCEEDED(hr))
            InterlockedIncrement(&m_cRef);
        else
            DoStackCapture(hr, 472);
    }
    return hr;
}

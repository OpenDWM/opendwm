// docs/CWindowManager.md.

#include "CWindowManager.h"
#include "CComposition.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilGdiSpriteBitmap.h"
#include "CMilHwndBitmapDuce.h"
#include "CPartitionManager.h"
#include "CSlaveHWndRenderTarget.h"
#include "CWindowNode.h"
#include "CWindowRenderTarget.h"

// 0x7FF4E144BF0 SafeReplaceInterface<CWindowNode>
template <typename T>
static void SafeReplaceInterface(T *&pField, T *pNew)
{
    if (pField != pNew)
    {
        if (pField)
            pField->Release();
        pField = pNew;
        if (pNew)
            pNew->AddRef();
    }
}

static CMILWindowAssociationMapEntry *NewEntry()
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CMILWindowAssociationMapEntry));
    return static_cast<CMILWindowAssociationMapEntry *>(pv);
}

static void FreeEntry(CMILWindowAssociationMapEntry *pEntry)
{
    pEntry->m_targets.Clear();
    WPF::g_pProcessHeap->Free(pEntry);
}

// 0x7FF4E100ED4 CWindowManager::Create
HRESULT CWindowManager::Create(CPartitionManager *pPartitionManager, CWindowManager **ppWindowManager)
{
    UNREFERENCED_PARAMETER(pPartitionManager);
    CWindowManager *pWindowManager = HeapNewClear<CWindowManager>();
    if (!pWindowManager)
    {
        DoStackCapture(E_OUTOFMEMORY, 60);
        return E_OUTOFMEMORY;
    }
    pWindowManager->m_pPartitionManager = g_pPartitionManager;
    pWindowManager->AddRef();
    *ppWindowManager = pWindowManager;
    return S_OK;
}

// 0x7FF4E100F54 CWindowManager::CWindowManager
CWindowManager::CWindowManager() : m_entries(nullptr, 0), m_windowTargets(nullptr, 0)
{
    CGenericTableMap<UINT64, SPRITEENTRY>::Initialize(&m_spriteTable);
}

// 0x7FF4E11A014 CWindowManager::~CWindowManager
CWindowManager::~CWindowManager()
{
    if (m_pDesktopTarget)
    {
        m_pDesktopTarget->Release();
        m_pDesktopTarget = nullptr;
    }
    for (;;)
    {
        void *pRestart = nullptr;
        void *pEntry = RtlEnumerateGenericTableWithoutSplaying(&m_spriteTable, &pRestart);
        if (!pEntry)
            break;
        RtlDeleteElementGenericTable(&m_spriteTable, pEntry);
    }
}

// 0x7FF4E0FE804 CWindowManager::SetDesktopTarget
void CWindowManager::SetDesktopTarget(CSlaveHWndRenderTarget *pTarget)
{
    if (m_pDesktopTarget)
        m_pDesktopTarget->Release();
    m_pDesktopTarget = pTarget;
    if (pTarget)
        pTarget->AddRef();
}

// 0x7FF4E144BD0 CWindowManager::SetRootWindowTarget
void CWindowManager::SetRootWindowTarget(CWindowRenderTarget *pTarget)
{
    SafeReplaceInterface(m_pRootWindowTarget, pTarget);
}

// 0x7FF4E144BE0 CWindowManager::SetHostingWindowNode
void CWindowManager::SetHostingWindowNode(CWindowNode *pNode)
{
    SafeReplaceInterface(m_pHostingNode, pNode);
}

// 0x7FF4E14486C CWindowManager::FindHostedWindowManager
// The window manager of the composition whose target is connected to the hosting node (host key 1).
HRESULT CWindowManager::FindHostedWindowManager(CWindowManager **ppWindowManager)
{
    for (UINT i = 0; i < m_windowTargets.GetCount(); i++)
    {
        CWindowRenderTarget *pTarget = m_windowTargets[i];
        if (pTarget && pTarget->m_pWindowNode->m_hostKey == 1)
        {
            *ppWindowManager = pTarget->m_pCompositionRef->m_pWindowManager;
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E1447F8 CWindowManager::DirtySprite
HRESULT CWindowManager::DirtySprite(CComposition *pComposition, CMilSlaveHandleTable *pTable, UINT64 hSprite,
                                    UINT64 param)
{
    UNREFERENCED_PARAMETER(pComposition);
    HRESULT hr = S_OK;
    UINT64 key = hSprite;
    SPRITEENTRY *pEntry = static_cast<SPRITEENTRY *>(RtlLookupElementGenericTable(&m_spriteTable, &key));
    if (pEntry && pEntry->pNode && pEntry->pNode->m_pSpriteImage)
    {
        hr = pEntry->pNode->m_pSpriteImage->NotifyDirty(pTable, 3, param);
        if (FAILED(hr))
            DoStackCapture(hr, 345);
    }
    return hr;
}

// 0x7FF4E0C14E0 CWindowManager::UpdateDependentPartitions
// After a frame of pComposition, a rendering pass for each other composition that shows one of its window targets.
HRESULT CWindowManager::UpdateDependentPartitions(CComposition *pComposition)
{
    HRESULT hr = S_OK;
    UINT cTargets = m_windowTargets.GetCount();
    DynArray<CComposition *, 0> partitions(nullptr, 0);

    for (UINT i = 0; i < cTargets; i++)
    {
        CWindowRenderTarget *pTarget = m_windowTargets[i];
        if (pTarget && pTarget->m_pCompositionRef == pComposition)
        {
            CWindowNode *pNode = pTarget->m_pWindowNode;
            if (pNode && pNode->m_pCompositionRef != pComposition &&
                partitions.Find(pNode->m_pCompositionRef) >= partitions.GetCount())
            {
                hr = partitions.Add(pNode->m_pCompositionRef);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 510);
                    return hr;
                }
            }
        }
    }

    for (UINT i = 0; i < partitions.GetCount(); i++)
        m_pPartitionManager->ScheduleRenderingPass(partitions[i]);
    return hr;
}

// 0x7FF4E0C7B90 CWindowManager::AddEntry
HRESULT CWindowManager::AddEntry(CMILWindowAssociationMapEntry *pEntry)
{
    return m_entries.Add(pEntry);
}

// 0x7FF4E0DB490 CWindowManager::FindEntry
HRESULT CWindowManager::FindEntry(UINT64 key, CMILWindowAssociationMapEntry **ppEntry)
{
    for (UINT i = 0; i < m_entries.GetCount(); i++)
    {
        if (m_entries[i]->m_key == key)
        {
            *ppEntry = m_entries[i];
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E0F1330 CWindowManager::RemoveEntry
HRESULT CWindowManager::RemoveEntry(UINT64 key)
{
    for (UINT i = 0; i < m_entries.GetCount(); i++)
    {
        CMILWindowAssociationMapEntry *pEntry = m_entries[i];
        if (pEntry->m_key == key)
        {
            m_entries.Remove(pEntry);
            FreeEntry(pEntry);
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E0DB434 CWindowManager::UpdateSpriteNode
// Only in the kernel-to-DWM marshal type.
HRESULT CWindowManager::UpdateSpriteNode(CComposition *pComposition, UINT64 hSprite, CWindowNode *pNode)
{
    HRESULT hr = S_OK;
    if (pComposition->GetMarshalType() != 4)
        return hr;

    UINT64 key = hSprite;
    SPRITEENTRY *pEntry = static_cast<SPRITEENTRY *>(RtlLookupElementGenericTable(&m_spriteTable, &key));
    if (pNode)
    {
        if (!pEntry)
        {
            hr = CreateSpriteEntry(hSprite, pNode);
            if (FAILED(hr))
                DoStackCapture(hr, 373);
            return hr;
        }
    }
    else if (!pEntry)
    {
        return hr;
    }

    pEntry->pNode = pNode;
    if (!pNode)
        RtlDeleteElementGenericTable(&m_spriteTable, pEntry);
    return hr;
}

// 0x7FF4E1448D8 CWindowManager::CreateSpriteEntry
HRESULT CWindowManager::CreateSpriteEntry(UINT64 hSprite, CWindowNode *pNode)
{
    SPRITEENTRY entry = {hSprite, pNode};
    if (!RtlInsertElementGenericTable(&m_spriteTable, &entry, sizeof(entry), nullptr))
    {
        DoStackCapture(E_OUTOFMEMORY, 548);
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

// 0x7FF4E0E1D38 CWindowManager::AddWindowNode
// PORT10: the node's window's hwnd bitmaps show it (10240's AddWindowNode, CHwndBitmap::SetVisual).
HRESULT CWindowManager::AddWindowNode(CWindowNode *pNode)
{
    HRESULT hr;
    CMILWindowAssociationMapEntry *pEntry = nullptr;
    if (SUCCEEDED(FindEntry(pNode->m_hostKey, &pEntry)))
    {
        hr = MakeConnection(pNode, pEntry->GetLastTarget());
        if (FAILED(hr))
            return TraceHR(hr, 245);
        pEntry->m_pNode = pNode;
        return ShowInHwndBitmaps(pNode);
    }

    pEntry = NewEntry();
    if (!pEntry)
    {
        DoStackCapture(E_OUTOFMEMORY, 252);
        return E_OUTOFMEMORY;
    }
    pEntry->m_key = pNode->m_hostKey;
    pEntry->m_pNode = pNode;
    hr = AddEntry(pEntry);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 257);
        FreeEntry(pEntry);
        return hr;
    }
    return ShowInHwndBitmaps(pNode);
}

// 0x7FF4E0F1294 CWindowManager::RemoveWindowNode
// PORT10: the hwnd bitmaps that showed the node show nothing (10240's RemoveWindowNode, CHwndBitmap::SetVisual).
HRESULT CWindowManager::RemoveWindowNode(CWindowNode *pNode)
{
    for (UINT i = 0; i < m_hwndBitmaps.GetCount(); i++)
    {
        if (m_hwndBitmaps[i]->GetNode() == pNode)
            m_hwndBitmaps[i]->SetNode(nullptr);
    }

    CMILWindowAssociationMapEntry *pEntry = nullptr;
    HRESULT hr = FindEntry(pNode->m_hostKey, &pEntry);
    if (SUCCEEDED(hr))
    {
        CWindowRenderTarget *pTarget = pEntry->GetLastTarget();
        if (pTarget)
        {
            hr = BreakConnection(pNode, pTarget);
            if (FAILED(hr))
                return TraceHR(hr, 300);
            pEntry->m_pNode = nullptr;
        }
        else
        {
            hr = RemoveEntry(pNode->m_hostKey);
            if (FAILED(hr))
                return TraceHR(hr, 310);
        }
    }
    return hr;
}

// 0x7FF4E1444C4 CWindowManager::AddWindowTarget
HRESULT CWindowManager::AddWindowTarget(CWindowRenderTarget *pTarget)
{
    HRESULT hr;
    CMILWindowAssociationMapEntry *pEntry = nullptr;
    if (SUCCEEDED(FindEntry(pTarget->m_hwnd, &pEntry)))
    {
        if (pEntry->m_pNode)
        {
            CWindowRenderTarget *pLast = pEntry->GetLastTarget();
            if (pLast)
            {
                hr = BreakConnection(pEntry->m_pNode, pLast);
                if (FAILED(hr))
                    return TraceHR(hr, 117);
            }
            hr = MakeConnection(pEntry->m_pNode, pTarget);
            if (FAILED(hr))
                return TraceHR(hr, 120);
        }
        return TraceHR(pEntry->m_targets.Add(pTarget), 123);
    }

    pEntry = NewEntry();
    if (!pEntry)
    {
        DoStackCapture(E_OUTOFMEMORY, 128);
        return E_OUTOFMEMORY;
    }
    pEntry->m_key = pTarget->m_hwnd;
    hr = pEntry->m_targets.Add(pTarget);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 132);
    }
    else
    {
        hr = AddEntry(pEntry);
        if (SUCCEEDED(hr))
            return hr;
        DoStackCapture(hr, 134);
    }
    FreeEntry(pEntry);
    return hr;
}

// 0x7FF4E144698 CWindowManager::RemoveWindowTarget
HRESULT CWindowManager::RemoveWindowTarget(CWindowRenderTarget *pTarget)
{
    CMILWindowAssociationMapEntry *pEntry = nullptr;
    HRESULT hr = FindEntry(pTarget->m_hwnd, &pEntry);
    if (SUCCEEDED(hr))
    {
        pEntry->m_targets.Remove(pTarget);
        if (pEntry->m_pNode)
        {
            hr = BreakConnection(pEntry->m_pNode, pTarget);
            if (FAILED(hr))
                return TraceHR(hr, 177);
            CWindowRenderTarget *pLast = pEntry->GetLastTarget();
            if (pLast)
            {
                hr = MakeConnection(pEntry->m_pNode, pLast);
                if (FAILED(hr))
                    return TraceHR(hr, 184);
            }
        }
        else if (!pEntry->GetLastTarget())
        {
            hr = RemoveEntry(pTarget->m_hwnd);
            if (FAILED(hr))
                return TraceHR(hr, 195);
        }
    }
    return hr;
}

// 0x7FF4E144924 CWindowManager::MakeConnection
HRESULT CWindowManager::MakeConnection(CWindowNode *pNode, CWindowRenderTarget *pTarget)
{
    HRESULT hr;
    if (pNode->m_createFlags == 1)
    {
        hr = pTarget->EnsureCachedVisualImage();
        if (FAILED(hr))
            return TraceHR(hr, 585);
    }
    hr = pTarget->RefreshBackground();
    if (FAILED(hr))
        return TraceHR(hr, 588);

    if (pTarget->m_pCachedVisualImage)
    {
        hr = pNode->RegisterNotifier(pTarget->m_pCachedVisualImage);
        if (FAILED(hr))
            return TraceHR(hr, 592);
    }
    else
    {
        hr = pNode->InsertChildAt(pTarget->m_pRootVisual, 0);
        if (FAILED(hr))
            return TraceHR(hr, 596);
    }

    if (pNode->m_pDxClip)
    {
        hr = pTarget->SetClip(pNode->m_pDxClip);
        if (FAILED(hr))
            return TraceHR(hr, 603);
    }

    pTarget->SetOffset((float)(pNode->m_rcClient.left - pNode->m_rcContent.left),
                       (float)(pNode->m_rcClient.top - pNode->m_rcContent.top));
    CMilVisual::PropagateFlags(pNode, TRUE, FALSE, FALSE);
    CMilVisual::PropagateFlags(pTarget->m_pRootVisual, FALSE, TRUE, FALSE);
    pTarget->m_pWindowNode = pNode;
    pNode->m_pWindowTarget = pTarget;

    hr = m_windowTargets.Add(pTarget);
    if (FAILED(hr))
        DoStackCapture(hr, 626);
    return hr;
}

// 0x7FF4E144AC0 CWindowManager::BreakConnection
HRESULT CWindowManager::BreakConnection(CWindowNode *pNode, CWindowRenderTarget *pTarget)
{
    HRESULT hr;
    if (pTarget->m_pCachedVisualImage)
    {
        pNode->UnRegisterNotifierPublic(pTarget->m_pCachedVisualImage);
    }
    else
    {
        hr = pNode->RemoveChild(pTarget->m_pRootVisual);
        if (FAILED(hr))
            return TraceHR(hr, 667);
    }

    pTarget->m_pWindowNode = nullptr;
    pNode->m_pWindowTarget = nullptr;
    SetLastError(0);
    if (!m_windowTargets.Remove(pTarget))
        return TraceHR(HrFromLastError(), 673);

    hr = pTarget->m_pRootVisual->SetClip(nullptr);
    if (FAILED(hr))
        DoStackCapture(hr, 675);
    return hr;
}

// PORT10: OpenDWM (CWindowManager.h). The bitmap shows its window's node, if the window has one.
HRESULT CWindowManager::AddHwndBitmap(CMilHwndBitmapDuce *pBitmap)
{
    if (m_hwndBitmaps.Find(pBitmap) == m_hwndBitmaps.GetCount())
    {
        HRESULT hr = m_hwndBitmaps.Add(pBitmap);
        if (FAILED(hr))
            return TraceHR(hr, 43521);
    }
    CMILWindowAssociationMapEntry *pEntry = nullptr;
    CWindowNode *pNode = SUCCEEDED(FindEntry(pBitmap->GetHwnd(), &pEntry)) ? pEntry->m_pNode : nullptr;
    return TraceHR(pBitmap->SetNode(pNode), 43522);
}

void CWindowManager::RemoveHwndBitmap(CMilHwndBitmapDuce *pBitmap)
{
    m_hwndBitmaps.Remove(pBitmap);
}

// PORT10: the hwnd bitmaps of the node's window show it.
HRESULT CWindowManager::ShowInHwndBitmaps(CWindowNode *pNode)
{
    for (UINT i = 0; i < m_hwndBitmaps.GetCount(); i++)
    {
        if (m_hwndBitmaps[i]->GetHwnd() == pNode->m_hostKey)
        {
            HRESULT hr = m_hwndBitmaps[i]->SetNode(pNode);
            if (FAILED(hr))
                return TraceHR(hr, 43523);
        }
    }
    return S_OK;
}

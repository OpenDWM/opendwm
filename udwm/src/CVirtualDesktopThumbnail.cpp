// PORT10: not in the original (CVirtualDesktopThumbnail.h; docs/dcomp-plan.md D5b).

#include "CVirtualDesktopThumbnail.h"

#include <string.h>

#include "CDesktopManager.h"
#include "CResource.h"
#include "CThumbnailData.h"
#include "CThumbnailVisual.h"
#include "CVisual.h"
#include "CWindowData.h"
#include "Globals.h"
#include "ResourceHelper.h"
#include "WPF.h"

CVirtualDesktopThumbnail::CVirtualDesktopThumbnail()
    : m_pDestination(nullptr), m_pRoot(nullptr), m_pClip(nullptr), m_opacity(255), m_fVisible(true)
{
    m_id.QuadPart = 0;
    SetRectEmpty(&m_rcSource);
}

CVirtualDesktopThumbnail::~CVirtualDesktopThumbnail()
{
    ClearWindows();
    ReleaseInterface(m_pClip);
    ReleaseInterface(m_pRoot);
}

void __cdecl CVirtualDesktopThumbnail::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

HRESULT CVirtualDesktopThumbnail::Create(LARGE_INTEGER id, CWindowData *pDestination,
                                         CVirtualDesktopThumbnail **ppThumbnail)
{
    *ppThumbnail = nullptr;
    CVirtualDesktopThumbnail *pThumbnail = HeapNew<CVirtualDesktopThumbnail>();
    if (!pThumbnail)
    {
        MilTrace(E_OUTOFMEMORY, 40020);
        return E_OUTOFMEMORY;
    }
    pThumbnail->m_id = id;
    pThumbnail->m_pDestination = pDestination;
    HRESULT hr = CVisual::Create(CDesktopManager::s_pDesktopManagerInstance->m_pChannel, &pThumbnail->m_pRoot);
    if (FAILED(hr))
    {
        MilTrace(hr, 40021);
        delete pThumbnail;
        return hr;
    }
    *ppThumbnail = pThumbnail;
    return hr;
}

// As a shared thumbnail's (CThumbnailData::AttachToSharedVisual): above the shared visual's children.
HRESULT CVirtualDesktopThumbnail::AttachToSharedVisual(HANDLE hShared)
{
    MILCMD_VISUAL_ATTACHTOSHAREDVISUAL cmd = { MilCmdVisualAttachToSharedVisual, 0, reinterpret_cast<UINT64>(hShared) };
    HRESULT hr = m_pRoot->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40022);
    return hr;
}

void CVirtualDesktopThumbnail::DetachFromSharedVisual()
{
    MILCMD_VISUAL_DETACHFROMSHAREDVISUAL cmd = { MilCmdVisualDetachFromSharedVisual, 0 };
    HRESULT hr = m_pRoot->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40023);
}

HRESULT CVirtualDesktopThumbnail::Update(CWindowData *const *ppIncluded, UINT cIncluded, CWindowData *const *ppExcluded,
                                         UINT cExcluded, const RECT &rcSource, SIZE size, const LIST_ENTRY *pWindows)
{
    const int cxSource = rcSource.right - rcSource.left;
    const int cySource = rcSource.bottom - rcSource.top;
    if (!(m_pDestination->m_flags2 & WD2_EXCLUDED_FROM_PEEK) || cxSource <= 0 || cySource <= 0 || size.cx <= 0 ||
        size.cy <= 0)
        return E_INVALIDARG;

    m_included.Reset();
    m_excluded.Reset();
    HRESULT hr = S_OK;
    for (UINT i = 0; i < cIncluded && SUCCEEDED(hr); i++)
        hr = m_included.Add(ppIncluded[i]);
    for (UINT i = 0; i < cExcluded && SUCCEEDED(hr); i++)
        hr = m_excluded.Add(ppExcluded[i]);
    if (FAILED(hr))
    {
        MilTrace(hr, 40024);
        return hr;
    }

    m_rcSource = rcSource;
    m_pRoot->SetScale((double)size.cx / cxSource, (double)size.cy / cySource);
    const SIZE sizeRoot = { cxSource, cySource };
    hr = m_pRoot->SetSize(&sizeRoot);
    if (SUCCEEDED(hr))
    {
        const bool fFirstClip = !m_pClip;
        hr = ResourceHelper::CreateRectangleGeometry(0, 0, cxSource, cySource, &m_pClip);
        if (SUCCEEDED(hr) && fFirstClip)
            hr = m_pRoot->SetClip(m_pClip);
    }
    if (FAILED(hr))
    {
        MilTrace(hr, 40025);
        return hr;
    }

    ClearWindows();
    for (const LIST_ENTRY *p = pWindows->Flink; p != pWindows && SUCCEEDED(hr); p = p->Flink)
    {
        CWindowData *pWindowData = CONTAINING_RECORD(p, CWindowData, m_link);
        if (IsInSnapshot(pWindowData))
            hr = AddWindow(pWindowData);
    }
    if (FAILED(hr))
        MilTrace(hr, 40026);
    return hr;
}

HRESULT CVirtualDesktopThumbnail::UpdateProperties(const DWM_THUMBNAIL_PROPERTIES &properties)
{
    if (properties.dwFlags & DWM_TNP_OPACITY)
        m_opacity = properties.opacity;
    if (properties.dwFlags & DWM_TNP_VISIBLE)
        m_fVisible = properties.fVisible != FALSE;
    m_pRoot->SetOpacity(m_fVisible ? (double)m_opacity / 255.0 : 0.0);
    return S_OK;
}

void CVirtualDesktopThumbnail::OnWindowDestroyed(CWindowData *pWindowData)
{
    while (m_included.Remove(pWindowData))
        ;
    while (m_excluded.Remove(pWindowData))
        ;
    for (UINT i = m_windows.GetCount(); i-- > 0;)
    {
        if (m_windows[i]->m_pSourceWindow == pWindowData)
            RemoveWindow(i);
    }
}

HRESULT CVirtualDesktopThumbnail::Render()
{
    HRESULT hr = m_pRoot->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 40027);
    return hr;
}

CWindowData *CVirtualDesktopThumbnail::GetWindow(UINT i) const
{
    return m_windows[i]->m_pSourceWindow;
}

// 10240's v_ShouldIncludeInSnapshot, and the checks of _SnapshotWindows before it (CVirtualDesktopThumbnail.h).
bool CVirtualDesktopThumbnail::IsInSnapshot(CWindowData *pWindowData) const
{
    if (pWindowData == m_pDestination || !pWindowData->m_pTopLevel || !pWindowData->IsVisible() ||
        pWindowData->IsMinimized() || (pWindowData->m_flags2 & WD2_EXCLUDED_FROM_PEEK))
        return false;
    CWindowData *pRepresentative = pWindowData;
    if (!(pWindowData->m_dwExStyle & WS_EX_APPWINDOW))
    {
        for (UINT c = 0; c < 64 && pRepresentative->m_pOwner && (pRepresentative->m_pOwner->m_dwStyle & WS_VISIBLE); c++)
            pRepresentative = pRepresentative->m_pOwner;
    }
    if (m_included.Find(pRepresentative) < m_included.GetCount())
        return true;
    return m_excluded.Find(pRepresentative) == m_excluded.GetCount() && !pWindowData->IsCloaked();
}

// A thumbnail of the window at its place in the screen's part, on top of the ones before it: the live window
// (fSourceFlag: never iconic, the desktop window not stretched to the screen), not clipped by a destination window
// (fShared), and no messages to the application (no fNotify).
HRESULT CVirtualDesktopThumbnail::AddWindow(CWindowData *pWindowData)
{
    CThumbnailData *pData = static_cast<CThumbnailData *>(WPF::g_pProcessHeap->Alloc(sizeof(CThumbnailData)));
    if (!pData)
        return E_OUTOFMEMORY;
    memset(pData, 0, sizeof(*pData));
    pData->m_pDestWindow = m_pDestination;
    pData->m_pSourceWindow = pWindowData;
    pData->m_fSourceFlag = 1;
    pData->m_fShared = 1;
    HRESULT hr = m_windows.Add(pData);
    if (FAILED(hr))
    {
        WPF::g_pProcessHeap->Free(pData);
        return hr;
    }

    DWM_THUMBNAIL_PROPERTIES properties = {};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
    properties.rcDestination = pWindowData->m_rcVisual;
    OffsetRect(&properties.rcDestination, -m_rcSource.left, -m_rcSource.top);
    properties.fVisible = TRUE;
    hr = pData->UpdateProperties(&properties);
    if (SUCCEEDED(hr))
        hr = pData->EnsureThumbnailVisual();
    if (SUCCEEDED(hr))
        hr = m_pRoot->AddChild(pData->m_pVisual, true);
    if (FAILED(hr))
        RemoveWindow(m_windows.GetCount() - 1);
    return hr;
}

void CVirtualDesktopThumbnail::RemoveWindow(UINT i)
{
    CThumbnailData *pData = m_windows[i];
    m_windows.Remove(pData);
    if (pData->m_pVisual)
    {
        if (pData->m_pVisual->GetParent() == m_pRoot)
            m_pRoot->RemoveChild(pData->m_pVisual);
        ReleaseInterface(pData->m_pVisual);
    }
    WPF::g_pProcessHeap->Free(pData);
}

void CVirtualDesktopThumbnail::ClearWindows()
{
    while (m_windows.GetCount())
        RemoveWindow(m_windows.GetCount() - 1);
}

#include "CWindowList.h"
#include "CDesktopManager.h"
#include "CDwmWinSqm.h"
#include "CFlip3D.h"
#include "CGenericTableMap.h"
#include "CIconicBitmapRegistry.h"
#include "CLivePreview.h"
#include "CMagnifierControl.h"
#include "CResource.h"
#include "CSecondaryWindowRepresentation.h"
#include "CThumbnailData.h"
#include "CThumbnailVisual.h"
#include "CVirtualDesktopThumbnail.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "CTransitionScheduler.h"
#include "CWindowArrangementTransition.h"
#include "CWindowData.h"
#include "CWindowIconic.h"
#include "CWindowSnapshot.h"
#include "Globals.h"
#include "UdwmEtw.h"
#include "platform/Accent.h"
#include "platform/FrameMetrics.h"
#include "platform/MitHitTest.h"
#include "platform/Platform.h"

typedef CGenericTableMap<HWND, void> PointerTable;                     // the pending-destroy and maximized tables
typedef CGenericTableMap<LARGE_INTEGER, CThumbnailData> ThumbnailTable;

const UINT WM_DWMWINDOWMAXIMIZEDCHANGE_ = 0x321;

static CWindowData *RecordFromLink(LIST_ENTRY *pLink)
{
    return CONTAINING_RECORD(pLink, CWindowData, m_link);
}

// PORT10: a window is about to be shown, hidden, cloaked, moved or destroyed: the transition scheduler keeps its state
// from before (docs/CTransitionScheduler.md).
static void NoteTransitionChange(CWindowData *pWindowData)
{
    if (CTransitionScheduler *pTransitions = Desk()->m_pTransitions)
        pTransitions->OnWindowChanging(pWindowData);
}

// Unlinks a record and leaves its entry as a self-loop, so unlinking again (or a record that was never linked) is
// harmless. BUG FIX (udwm.md §16.15): the original only unlinks in ImmediateDestroySprite and does not reset the
// entry; see docs/udwm.md section 7 for the protocol-order case this defends against.
static void UnlinkWindow(CWindowData *pWindowData)
{
    LIST_ENTRY *pLink = &pWindowData->m_link;
    pLink->Blink->Flink = pLink->Flink;
    pLink->Flink->Blink = pLink->Blink;
    pLink->Flink = pLink;
    pLink->Blink = pLink;
}

// The inlined "append to a DynArray" with its overflow check (lines 0xB0 / 0xBB in the binary).
template <typename T>
static HRESULT AppendChecked(DynArray<T> &array, const T &value)
{
    if (array.GetCount() + 1 < array.GetCount())
    {
        MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 0xB0);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    HRESULT hr = array.Add(value);
    if (FAILED(hr))
        MilTrace(hr, 0xBB);
    return hr;
}

// ---- Construction ---------------------------------------------------------------------------------------

// 0x7FF72FB6BEC CWindowList::CWindowList
CWindowList::CWindowList()
{
    PointerTable::Initialize(&m_pendingDestroySprites);
    ThumbnailTable::Initialize(&m_thumbnails);
    PointerTable::Initialize(&m_maximizedWindows);
    m_listHead.Blink = &m_listHead;
    m_listHead.Flink = &m_listHead;
    m_hwndShell = (HWND)-1;
}

// 0x7FF72FC08A0 CWindowList::~CWindowList
// Pending sprite destroys run now. Window records still in the list are not freed (as in the original), and the
// thumbnail elements are dropped without releasing their visuals.
CWindowList::~CWindowList()
{
    while (!RtlIsGenericTableEmpty(&m_pendingDestroySprites))
    {
        void *pRestart = nullptr;
        CWindowData **ppWindowData =
            (CWindowData **)RtlEnumerateGenericTableWithoutSplaying(&m_pendingDestroySprites, &pRestart);
        ImmediateDestroySprite(*ppWindowData);
    }

    if (m_pArrangement)
    {
        m_pArrangement->~CWindowArrangementTransition();
        WPF::g_pProcessHeap->Free(m_pArrangement);
        m_pArrangement = nullptr;
    }

    // PORT10: the virtual desktops shown in applications' trees (docs/dcomp-plan.md D5b), before the records they show.
    while (m_virtualDesktops.GetCount())
    {
        CVirtualDesktopThumbnail *pDesktop = m_virtualDesktops[m_virtualDesktops.GetCount() - 1];
        m_virtualDesktops.Remove(pDesktop);
        delete pDesktop;
    }

    RTL_GENERIC_TABLE *rgpTables[] = { &m_maximizedWindows, &m_thumbnails, &m_pendingDestroySprites };
    for (RTL_GENERIC_TABLE *pTable : rgpTables)
    {
        for (;;)
        {
            void *pRestart = nullptr;
            void *pElement = RtlEnumerateGenericTableWithoutSplaying(pTable, &pRestart);
            if (!pElement)
                break;
            RtlDeleteElementGenericTable(pTable, pElement);
        }
    }
}

// 0x7FF72FC0860 CWindowList::`vector deleting destructor' (frees through the process heap)
void __cdecl CWindowList::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// ---- Records --------------------------------------------------------------------------------------------

// 0x7FF72FA1038 CWindowList::GetSyncedWindowData
// The record of a window, created and synced on first use. With fStrict, a window without a sprite gets no new
// record (*ppWindowData is NULL). A new record is not linked into the window list.
HRESULT CWindowList::GetSyncedWindowData(IDwmWindow *pWindow, bool fStrict, CWindowData **ppWindowData)
{
    CWindowData *pWindowData = (CWindowData *)pWindow->GetClientData();
    if (pWindowData || (fStrict && !pWindow->GetSpriteHandle()))
    {
        *ppWindowData = pWindowData;
        return S_OK;
    }

    pWindowData = HeapNew<CWindowData>();
    if (!pWindowData)
    {
        MilTrace(E_OUTOFMEMORY, 0x2E3);
        return E_OUTOFMEMORY;
    }
    pWindowData->m_pWindow = pWindow;
    pWindow->SetClientData(pWindowData);
    pWindowData->m_hwnd = pWindow->GetWindowHandle();

    HRESULT hr = SyncWindowData(pWindow, pWindowData);
    if (FAILED(hr))
    {
        // The original leaks the record here (docs/CWindowList.md, open question 5); SyncWindowData cannot fail.
        MilTrace(hr, 0x2E8);
        return hr;
    }
    *ppWindowData = pWindowData;
    return hr;
}

// 0x7FF72FA6390 CWindowList::GetSyncedWindowDataByHwnd
HRESULT CWindowList::GetSyncedWindowDataByHwnd(HWND hwnd, CWindowData **ppWindowData)
{
    HRESULT hr = S_OK;
    *ppWindowData = nullptr;
    if (hwnd)
    {
        IDwmWindow *pWindow = Desk()->m_pRedirectionManager->LookupWindow(hwnd);
        if (pWindow)
        {
            hr = GetSyncedWindowData(pWindow, false, ppWindowData);
            if (FAILED(hr))
                MilTrace(hr, 0x2C2);
        }
    }
    return hr;
}

// 0x7FF72FA6924 CWindowList::SyncWindowData
// Refreshes the record from every IDwmWindow getter.
HRESULT CWindowList::SyncWindowData(IDwmWindow *pWindow, CWindowData *pWindowData)
{
    pWindowData->m_hSprite = pWindow->GetSpriteHandle();
    pWindow->GetRect(&pWindowData->m_rcWindow);
    pWindow->GetClientRect(&pWindowData->m_rcClient);
    pWindow->GetContentRect(&pWindowData->m_rcContent);
    pWindowData->m_dwStyle = pWindow->GetStyle();
    pWindowData->m_dwExStyle = pWindow->GetExStyle();
    pWindowData->m_dwClsStyle = pWindow->GetClsStyle();

    BYTE &flags0 = pWindowData->m_flags0;
    flags0 = (BYTE)((flags0 & ~WD0_VISIBLE) | (pWindow->IsVisible() ? WD0_VISIBLE : 0));
    flags0 = (BYTE)((flags0 & ~WD0_DPIAWARE) | (pWindow->IsDpiAware() ? WD0_DPIAWARE : 0));
    flags0 = (BYTE)((flags0 & ~WD0_FOREGROUND) | (pWindow->IsForeground() ? WD0_FOREGROUND : 0));
    pWindowData->m_bSourceAlpha = pWindow->GetSourceConstantAlpha();
    pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_FORCE_ICONIC)
                                   | (pWindow->ShouldForceIconicRepresentation() ? WD1_FORCE_ICONIC : 0));
    pWindowData->m_flip3DPolicy = pWindow->GetFlip3DWindowPolicy();
    flags0 = (BYTE)((flags0 & ~WD0_TRANSITIONS_DISABLED)
                    | (pWindow->ShouldForceTransitionsDisabled() ? WD0_TRANSITIONS_DISABLED : 0));
    pWindowData->m_flags2 = (BYTE)((pWindowData->m_flags2 & ~WD2_EXCLUDED_FROM_PEEK)
                                   | (pWindow->IsExcludedFromLivePreview() ? WD2_EXCLUDED_FROM_PEEK : 0));
    pWindowData->m_flags3 = (BYTE)((pWindowData->m_flags3 & ~WD3_FORCE_ACTIVE_APPEARANCE)
                                   | (pWindow->IsForceActiveWindowAppearance() ? WD3_FORCE_ACTIVE_APPEARANCE : 0));
    // PORT10: the cloak state, as 10240's (0x18002EE50). Windows 7's dwmredir has no IsCloaked slot, and nothing is
    // cloaked there.
    if (!Platform::IsWin7())
        pWindowData->m_flags4 = (BYTE)((pWindowData->m_flags4 & ~WD4_CLOAKED) | (pWindow->IsCloaked() ? WD4_CLOAKED : 0));
    // PORT10: the accent policy (docs/accent-plan.md), as the cloak state: Windows 7's dwmredir has no GetAccentPolicy slot.
    // 10240's state 4 as none (platform/Accent.h).
    if (!Platform::IsWin7())
        pWindowData->m_accent = Accent::AsDrawn(pWindow->GetAccentPolicy());
    // PORT10: the window's DPI (docs/dpi-plan.md). Windows 7's win32k never says one.
    pWindowData->m_dpi = pWindow->GetDpi();

    HasIconicBitmapChange(pWindow);
    CheckForMaximizedChange(pWindowData);
    pWindowData->m_rcVisual = pWindowData->m_rcWindow;
    pWindowData->m_dwThemeAttributes = GetWindowThemeAttributes(pWindowData->m_hwnd);
    return S_OK;
}

// 0x7FF72FC10FC CWindowList::FindWindowDataByHwnd
// Only linked records are found.
CWindowData *CWindowList::FindWindowDataByHwnd(HWND hwnd)
{
    if (!hwnd)
        return nullptr;
    for (LIST_ENTRY *pLink = m_listHead.Flink; pLink != &m_listHead; pLink = pLink->Flink)
    {
        if (RecordFromLink(pLink)->m_hwnd == hwnd)
            return RecordFromLink(pLink);
    }
    return nullptr;
}

// 0x7FF72FDAE80 CWindowList::FindTabWindowData
CWindowData *CWindowList::FindTabWindowData(HWND hwnd)
{
    CDwmLock lock;
    for (UINT i = 0; i < m_iconicBitmapWindows.GetCount(); i++)
    {
        if (m_iconicBitmapWindows[i]->m_hwnd == hwnd)
            return m_iconicBitmapWindows[i];
    }
    return nullptr;
}

// ---- Window and sprite lifetime ----------------------------------------------------------------------------

// 0x7FF72FDA240 CWindowList::CreateWindow
// Only creates the record; it is synced and linked later.
HRESULT CWindowList::CreateWindow(IDwmWindow *pWindow)
{
    CDwmLock lock;
    if (pWindow->GetClientData())
        AssertW(nullptr, L"pwdData == 0", L"CWindowList::CreateWindow", L"windowlist.cpp", 0x23A);

    CWindowData *pWindowData = HeapNew<CWindowData>();
    if (!pWindowData)
    {
        MilTrace(E_OUTOFMEMORY, 0x23D);
        return E_OUTOFMEMORY;
    }
    pWindowData->m_pWindow = pWindow;
    pWindow->SetClientData(pWindowData);
    pWindowData->m_hwnd = pWindow->GetWindowHandle();
    return S_OK;
}

// 0x7FF72FA2308 CWindowList::DestroyWindow
// The record goes now, or with its pending sprite destroy.
HRESULT CWindowList::DestroyWindow(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x370);
        return hr;
    }
    if (!pWindowData)
        return hr;

    if (pWindowData->m_pWindow)
    {
        pWindowData->m_pWindow->SetClientData(nullptr);
        pWindowData->m_pWindow = nullptr;
    }
    HWND hwnd = pWindowData->m_hwnd;
    if (!(pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING))
        ImmediateDestroyWindow(pWindowData);
    if (m_pArrangement && hwnd == m_pArrangement->m_hwnd)
        m_pArrangement->OnWindowDestroyed();
    return hr;
}

// 0x7FF72FA290C CWindowList::ImmediateDestroyWindow
// Detaches the record from everything that references it and frees it.
void CWindowList::ImmediateDestroyWindow(CWindowData *pWindowData)
{
    if (pWindowData->m_flags2 & WD2_HAS_ICONIC_BITMAP)
        m_iconicBitmapWindows.Remove(pWindowData);

    while (pWindowData->m_thumbsOut.GetCount())
        UnregisterThumbnail(pWindowData->m_thumbsOut[0]);
    while (pWindowData->m_thumbsIn.GetCount())
        UnregisterThumbnail(pWindowData->m_thumbsIn[0]);
    // PORT10: a virtual desktop thumbnail (docs/dcomp-plan.md D5b) shows the window no more, and goes with its destination
    // (10240's CVirtualDesktopThumbnail::NotifyWindowDestruction 0x180098E90).
    for (UINT i = m_virtualDesktops.GetCount(); i-- > 0;)
    {
        CVirtualDesktopThumbnail *pDesktop = m_virtualDesktops[i];
        if (pDesktop->m_pDestination == pWindowData)
            RemoveVirtualDesktop(pDesktop);
        else
            pDesktop->OnWindowDestroyed(pWindowData);
    }

    SetOwner(pWindowData, nullptr);
    pWindowData->ClearSnapshot(false, true);
    ReleaseInterface(pWindowData->m_pIconic);
    while (pWindowData->m_ownedWindows.GetCount())
        SetOwner(pWindowData->m_ownedWindows[pWindowData->m_ownedWindows.GetCount() - 1], nullptr);

    Desk()->m_pLivePreview->OnWindowShowHide(pWindowData, nullptr, true);
    if (pWindowData->m_p3D)
    {
        Desk()->m_pSceneRootVisual->RemoveChild(pWindowData->m_p3D);
        ReleaseInterface(pWindowData->m_p3D);
    }
    if (pWindowData->m_pTopLevel)
    {
        Desk()->m_pSceneRootVisual->RemoveChild(pWindowData->m_pTopLevel);
        ReleaseInterface(pWindowData->m_pTopLevel);
    }
    MitHitTest::MarkDirty();        // PORT10
    pWindowData->ForceDisconnectClientNode();
    Desk()->m_pIconicRegistry->WindowDestroyed(pWindowData);
    ReleaseInterface(pWindowData->m_pClipResource);
    ReleaseInterface(pWindowData->m_pGdiSurface);

    // BUG FIX (udwm.md §16.15, see UnlinkWindow): a record freed while still linked would leave a dangling entry.
    UnlinkWindow(pWindowData);

    FreeWindowData(pWindowData);
}

// 0x7FF72FAF8C0 CWindowList::CreateSprite
// The window got a sprite: it joins the window list at the bottom and is shown if visible.
HRESULT CWindowList::CreateSprite(IDwmWindow *pWindow)
{
    CDwmLock lock;
    bool fHadRecord = true;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 598);
        return hr;
    }
    if (!pWindowData)
    {
        if (!pWindow->GetWindowHandle())
        {
            hr = GetSyncedWindowData(pWindow, false, &pWindowData);
            if (FAILED(hr))
            {
                MilTrace(hr, 602);
                return hr;
            }
            fHadRecord = false;
        }
        if (!pWindowData)
        {
            hr = E_HANDLE;
            MilTrace(hr, 606);
            return hr;
        }
    }

    if (pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING)
        ImmediateDestroySprite(pWindowData);

    if (!pWindowData->m_hClientNode)
    {
        hr = pWindow->GetClientNode(Desk()->m_pChannel, &pWindowData->m_hClientNode);
        if (FAILED(hr))
        {
            MilTrace(hr, 620);
            return hr;
        }
    }

    hr = SyncWindowData(pWindow, pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x270);
        return hr;
    }

    // Append at the tail (the top). BUG FIX (udwm.md §16.15): unlinking first is not in the original; it keeps a
    // record that ZOrder already linked from being linked twice.
    UnlinkWindow(pWindowData);
    LIST_ENTRY *pLink = &pWindowData->m_link;
    pLink->Flink = &m_listHead;
    pLink->Blink = m_listHead.Blink;
    m_listHead.Blink->Flink = pLink;
    m_listHead.Blink = pLink;

    pWindowData->ClearSnapshot(true, false);
    hr = Desk()->m_pFlip3D->OnWindowCreate(pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 639);
        return hr;
    }
    hr = ClipChange(pWindow);
    if (FAILED(hr))
    {
        MilTrace(hr, 641);
        return hr;
    }
    if (pWindowData->IsVisible())
    {
        hr = ShowHide(pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 645);
            return hr;
        }
    }
    if (WinSqmIsOptedIn_CachedInDwm() && fHadRecord)
        pWindowData->m_flags3 |= WD3_SQM_ELIGIBLE;
    return hr;
}

// 0x7FF72FBAC14 CWindowList::DestroySprite
// Destroys the sprite now, or after the window's close animation (CTopLevelWindow3D decides). A window without an
// HWND has nothing else, so its record goes too.
HRESULT CWindowList::DestroySprite(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 817);
        return hr;
    }
    if (!pWindowData)
    {
        hr = E_HANDLE;
        MilTrace(hr, 819);
        return hr;
    }

    if (WinSqmIsOptedIn_CachedInDwm() && (pWindowData->m_flags2 & WD2_SQM_TRACKED))
    {
        g_DwmWinSqmInstance.WindowDestroyed(pWindowData);
        pWindowData->m_flags2 &= ~WD2_SQM_TRACKED;
    }

    bool fImmediate = true;
    NoteTransitionChange(pWindowData);
    if (pWindowData->m_p3D)
    {
        hr = pWindowData->m_p3D->BeginDestroySprite(&fImmediate);
        if (FAILED(hr))
        {
            MilTrace(hr, 833);
            return hr;
        }
    }

    if (fImmediate)
    {
        ImmediateDestroySprite(pWindowData);
    }
    else
    {
        // BUG FIX (udwm.md §16.23): the record is marked before the snapshot, so the snapshot keeps the window's own
        // frame (CWindowSnapshot::Initialize). The original marked it after, and the close animation of a window with
        // DX content switched to the inactive Flip3D frame as it started. 10240's (0x18002ED30) marks it first.
        pWindowData->m_flags0 |= WD0_SPRITE_DESTROY_PENDING;
        MitHitTest::MarkDirty();    // PORT10: closing animation must not occlude windows behind it
        if (pWindowData->m_flags1 & WD1_DXCONTENT)
            pWindowData->SnapshotWindow();
        if (!RtlInsertElementGenericTable(&m_pendingDestroySprites, &pWindowData, sizeof(pWindowData), nullptr))
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 854);
            return hr;
        }
    }

    if (!pWindow->GetWindowHandle())
    {
        hr = DestroyWindow(pWindow);
        if (FAILED(hr))
            MilTrace(hr, 859);
    }
    return hr;
}

// 0x7FF72FBAAF8 CWindowList::ImmediateDestroySprite
// The record leaves the window list and the scene; it is freed here when its window is already gone.
void CWindowList::ImmediateDestroySprite(CWindowData *pWindowData)
{
    Desk()->m_pFlip3D->OnWindowDestroy(pWindowData);
    UnlinkWindow(pWindowData);
    if (pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING)
    {
        RtlDeleteElementGenericTable(&m_pendingDestroySprites, &pWindowData);
        pWindowData->m_flags0 &= ~WD0_SPRITE_DESTROY_PENDING;
    }

    bool fWasVisible = pWindowData->IsVisible();
    pWindowData->m_hSprite = nullptr;
    pWindowData->m_flags0 &= ~WD0_VISIBLE;
    if (!Desk()->m_bRedirShuttingDown)
    {
        CheckForMaximizedChange(pWindowData);
        if (fWasVisible)
            ShowHide(pWindowData);
        else
            pWindowData->OnVisibilityUpdated();
    }

    if (pWindowData->m_p3D)
        Desk()->m_pSceneRootVisual->RemoveChild(pWindowData->m_p3D);
    if (pWindowData->m_pTopLevel)
        Desk()->m_pSceneRootVisual->RemoveChild(pWindowData->m_pTopLevel);
    MitHitTest::MarkDirty();        // PORT10
    if (pWindowData->m_hwnd == m_hwndShell)
        UpdateDesktopWindowReplacement();
    if (!pWindowData->m_pWindow)
        ImmediateDestroyWindow(pWindowData);
}

// 0x7FF72FBBB88 CWindowList::QueueDestroySprite
HRESULT CWindowList::QueueDestroySprite(CWindowData *pWindowData)
{
    return AppendChecked(m_pendingSprites, pWindowData);
}

// 0x7FF72FA1180 CWindowList::DestroyPendingSprites
void CWindowList::DestroyPendingSprites()
{
    for (UINT i = 0; i < m_pendingSprites.GetCount(); i++)
        ImmediateDestroySprite(m_pendingSprites[i]);
    m_pendingSprites.Reset();
}

// 0x7FF72FDAD58 CWindowList::ClearAllSnapshotRepresentations
HRESULT CWindowList::ClearAllSnapshotRepresentations()
{
    for (LIST_ENTRY *pLink = m_listHead.Flink; pLink != &m_listHead; pLink = pLink->Flink)
        RecordFromLink(pLink)->ClearSnapshot(true, false);
    return S_OK;
}

// ---- Visibility, z-order, owners -----------------------------------------------------------------------

// 0x7FF72FAF324 CWindowList::IsSpecialViewWindow
// The Flip3D and live-preview input windows.
bool CWindowList::IsSpecialViewWindow(const CWindowData *pWindowData)
{
    HWND hwnd = pWindowData->m_hwnd;
    return hwnd && (hwnd == Desk()->m_hwndFlip3DHook || hwnd == Desk()->m_hwndLivePreviewHook);
}

// 0x7FF72FB08D8 CWindowList::FindPrecedingVisibleWindow
// The nearest window visual at or below pStart (toward the list head) that is in the scene.
CVisual *CWindowList::FindPrecedingVisibleWindow(LIST_ENTRY *pStart)
{
    for (LIST_ENTRY *pLink = pStart; pLink != &m_listHead; pLink = pLink->Blink)
    {
        CTopLevelWindow *pTopLevel = RecordFromLink(pLink)->m_pTopLevel;
        if (pTopLevel && pTopLevel->GetParent())
            return pTopLevel;
    }
    return nullptr;
}

// 0x7FF72FAF358 CWindowList::ShowHide
// A visible window gets its visuals (created on first show) placed in the scene and refreshed. Flip3D, then live
// preview, then the 3D window decide how the change is shown. For the Flip3D input window, the Flip3D visual is
// moved to the window's z-position instead.
HRESULT CWindowList::ShowHide(CWindowData *pWindowData)
{
    // Sampled before IsSpecialViewWindow (r9b in the binary, docs/CWindowList.md).
    MitHitTest::MarkDirty();        // PORT10
    bool fVisible = pWindowData->IsVisible();
    bool fSkip = false;
    bool fHandled = false;
    HRESULT hr;

    if (IsSpecialViewWindow(pWindowData))
    {
        CFlip3D *pFlip3D = Desk()->m_pFlip3D;
        if (pWindowData->m_hwnd == Desk()->m_hwndFlip3DHook && pFlip3D->GetParent())
        {
            hr = Desk()->m_pSceneRootVisual->m_children.InsertRelative(
                pFlip3D, FindPrecedingVisibleWindow(&pWindowData->m_link), true, true);
            if (FAILED(hr))
            {
                MilTrace(hr, 1226);
                return hr;
            }
        }
    }
    else if (fVisible)
    {
        bool fCreated = false;
        if (!pWindowData->m_pTopLevel)
        {
            CTopLevelWindow *pTopLevel = nullptr;
            hr = CTopLevelWindow::Create(Desk()->m_pChannel, &pTopLevel);
            if (FAILED(hr))
            {
                MilTrace(hr, 1244);
                return hr;
            }
            pTopLevel->SetWindowData(pWindowData);

            CTopLevelWindow3D *p3D = HeapNew<CTopLevelWindow3D>();
            if (!p3D)
            {
                hr = E_OUTOFMEMORY;
                MilTrace(hr, 0x27);
            }
            else
            {
                hr = p3D->Initialize(Desk()->m_pChannel);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x27);
                    ReleaseInterface(p3D);
                }
            }
            if (FAILED(hr))
            {
                MilTrace(hr, 0x4E0);
                pTopLevel->Release();   // BUG FIX (udwm.md §16.13): leaked in the original
                return hr;
            }

            p3D->m_pWindowData = pWindowData;
            pWindowData->m_pTopLevel = pTopLevel;
            pWindowData->m_p3D = p3D;
            if (pWindowData->m_flags3 & WD3_INIT_CONTEXTUAL_OPACITY)
            {
                hr = pTopLevel->SetHasContextualizedOpacity(true);
                if (FAILED(hr))
                {
                    MilTrace(hr, 1256);
                    return hr;
                }
                hr = pTopLevel->ApplyContextualizedOpacityParameter(0.0);
                if (FAILED(hr))
                {
                    MilTrace(hr, 1257);
                    return hr;
                }
                pWindowData->m_flags3 &= ~WD3_INIT_CONTEXTUAL_OPACITY;
            }
            if (WinSqmIsOptedIn_CachedInDwm() && (pWindowData->m_flags3 & WD3_SQM_ELIGIBLE)
                && g_DwmWinSqmInstance.IsTopLevelAppWindow(pWindowData))
            {
                g_DwmWinSqmInstance.WindowCreated(pWindowData);
                pWindowData->m_flags2 |= WD2_SQM_TRACKED;
            }
            fCreated = true;
        }

        CTopLevelWindow *pTopLevel = pWindowData->m_pTopLevel;
        hr = Desk()->m_pSceneRootVisual->InsertChildAfter(pTopLevel, FindPrecedingVisibleWindow(&pWindowData->m_link));
        if (FAILED(hr))
        {
            MilTrace(hr, 1275);
            return hr;
        }
        pTopLevel->OnClientAreaUpdated();
        pTopLevel->OnWindowStyleUpdated();
        pTopLevel->OnTitleUpdated();
        pTopLevel->OnIconUpdated();
        pTopLevel->OnSourceConstantAlphaUpdated();
        pTopLevel->OnWindowScaleUpdated();
        pWindowData->OnColorizationUpdated();
        pTopLevel->OnBlurBehindUpdated();
        pTopLevel->OnClientGlassUpdated();
        pTopLevel->OnAccentPolicyUpdated();     // PORT10: docs/accent-plan.md
        OnPositionChange(pWindowData);
        hr = OnSizeChange(pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 1295);
            return hr;
        }
        OnContentBoundsChange(pWindowData);
        OnGDISurfaceChange(pWindowData);
        hr = UpdateThumbnailsForNewWindow(pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 1299);
            return hr;
        }

        hr = Desk()->m_pFlip3D->OnWindowShowHide(pWindowData, &fSkip);
        if (FAILED(hr))
        {
            MilTrace(hr, 1302);
            return hr;
        }
        if (!fSkip)
        {
            hr = Desk()->m_pLivePreview->OnWindowShowHide(pWindowData, &fHandled, false);
            if (FAILED(hr))
            {
                MilTrace(hr, 1307);
                return hr;
            }
            if (!fHandled)
            {
                hr = pWindowData->m_p3D->ShowWindow(true, fCreated);
                if (FAILED(hr))
                {
                    MilTrace(hr, 1314);
                    return hr;
                }
            }
        }

        BYTE flags4 = pWindowData->m_flags4;
        if (flags4 & WD4_PARAMETRIZED_RENDERING)
        {
            hr = pTopLevel->OnParametrizedRenderingChange((flags4 & WD4_RENDER_FOR_CAPTURE) != 0,
                                                          (flags4 & WD4_NEEDS_CONTEXTUAL_OPACITY) != 0,
                                                          pWindowData->m_contextualizedOpacity);
            if (FAILED(hr))
            {
                MilTrace(hr, 1322);
                return hr;
            }
        }
        goto VisibilityUpdated;
    }

    // Hidden windows and the special views.
    hr = Desk()->m_pFlip3D->OnWindowShowHide(pWindowData, &fSkip);
    if (FAILED(hr))
    {
        MilTrace(hr, 1328);
        return hr;
    }
    if (!fSkip)
    {
        hr = Desk()->m_pLivePreview->OnWindowShowHide(pWindowData, &fHandled, false);
        if (FAILED(hr))
        {
            MilTrace(hr, 1333);
            return hr;
        }
        if (!fHandled && pWindowData->m_p3D)
        {
            hr = pWindowData->m_p3D->ShowWindow(false, false);
            if (FAILED(hr))
            {
                MilTrace(hr, 1339);
                return hr;
            }
        }
    }

VisibilityUpdated:
    hr = pWindowData->OnVisibilityUpdated();
    if (FAILED(hr))
    {
        MilTrace(hr, 1345);
        return hr;
    }
    if (pWindowData->m_hwnd == m_hwndShell)
    {
        hr = UpdateDesktopWindowReplacement();
        if (FAILED(hr))
            MilTrace(hr, 1353);
    }
    return hr;
}

// 0x7FF72FAF6D0 CWindowList::ShowHide
HRESULT CWindowList::ShowHide(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x47C);
        return hr;
    }
    if (pWindowData)
    {
        bool fVisible = pWindow->IsVisible();
        if (fVisible != pWindowData->IsVisible())
        {
            NoteTransitionChange(pWindowData);
            pWindowData->m_flags0 = (BYTE)((pWindowData->m_flags0 & ~WD0_VISIBLE) | (fVisible ? WD0_VISIBLE : 0));
            hr = ShowHide(pWindowData);
            if (FAILED(hr))
                MilTrace(hr, 0x488);
        }
    }
    return hr;
}

// 0x7FF72FA3738 CWindowList::ZOrder
// Moves the window right above pInsertAfter (to the bottom for NULL), then its visual right above the nearest
// window visual below it, and keeps the owner's owned-window array in z-order (bottom to top).
HRESULT CWindowList::ZOrder(IDwmWindow *pWindow, IDwmWindow *pInsertAfter)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 1502);
        return hr;
    }
    if (!pWindowData)
    {
        hr = E_HANDLE;
        MilTrace(hr, 0x5E0);
        return hr;
    }

    LIST_ENTRY *pAnchor = &m_listHead;
    if (pInsertAfter)
    {
        CWindowData *pAfter = nullptr;
        hr = GetSyncedWindowData(pInsertAfter, true, &pAfter);
        if (FAILED(hr))
        {
            MilTrace(hr, 1512);
            return hr;
        }
        if (!pAfter)
        {
            hr = E_HANDLE;
            MilTrace(hr, 0x5ED);
            return hr;
        }
        pAnchor = &pAfter->m_link;
        // Not in the original: a window that is not in the list has no place to give (and the scan below would not end).
        if (pAnchor->Flink == pAnchor)
        {
            hr = E_HANDLE;
            MilTrace(hr, 0x5ED);
            return hr;
        }
    }

    LIST_ENTRY *pLink = &pWindowData->m_link;
    if (pLink == pAnchor->Flink)
        return hr;

    // A never-linked record is a self-loop, so the unlink is harmless.
    pLink->Blink->Flink = pLink->Flink;
    pLink->Flink->Blink = pLink->Blink;
    pLink->Flink = pAnchor->Flink;
    pLink->Blink = pAnchor;
    pAnchor->Flink->Blink = pLink;
    pAnchor->Flink = pLink;
    MitHitTest::MarkDirty();        // PORT10

    if (pWindowData->m_pTopLevel)
    {
        CVisual *pReference = nullptr;
        for (LIST_ENTRY *pScan = pAnchor; pScan != &m_listHead && !pReference; pScan = pScan->Blink)
        {
            CWindowData *pBelow = RecordFromLink(pScan);
            // BUG FIX (udwm.md §16.24): the original takes a visual that is out of the scene too. InsertRelative then
            // fails, and the window stays drawn at its old place, above or below windows it is not above or below.
            if (pBelow->m_pTopLevel && pBelow->m_pTopLevel->GetParent())
                pReference = pBelow->m_pTopLevel;
            if (!pReference && pBelow->m_hwnd == Desk()->m_hwndFlip3DHook && Desk()->m_pFlip3D->GetParent())
                pReference = Desk()->m_pFlip3D;
        }
        hr = Desk()->m_pSceneRootVisual->m_children.InsertRelative(pWindowData->m_pTopLevel, pReference, true, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 1560);
            return hr;
        }
        hr = pWindowData->m_p3D->OnZOrderUpdated(false);
        if (FAILED(hr))
        {
            MilTrace(hr, 1561);
            return hr;
        }
    }

    if (pWindowData->m_hwnd == Desk()->m_hwndFlip3DHook && Desk()->m_pFlip3D->GetParent())
    {
        hr = Desk()->m_pSceneRootVisual->m_children.InsertRelative(Desk()->m_pFlip3D,
                                                                   FindPrecedingVisibleWindow(pAnchor), true, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 1575);
            return hr;
        }
    }

    CWindowData *pOwner = pWindowData->m_pOwner;
    if (!pOwner || pOwner->m_ownedWindows.GetCount() <= 1)
        return hr;

    DynArray<CWindowData *> &owned = pOwner->m_ownedWindows;
    for (LIST_ENTRY *pScan = pLink->Flink; pScan != &m_listHead; pScan = pScan->Flink)
    {
        CWindowData *pAbove = RecordFromLink(pScan);
        if (pAbove->m_pOwner != pOwner)
            continue;

        // Insert right before the next sibling above.
        owned.Remove(pWindowData);
        UINT index = owned.Find(pAbove);
        if (index > owned.GetCount())
        {
            MilTrace(E_INVALIDARG, 0x1AC);
            return hr;
        }
        CWindowData **pNew = nullptr;
        HRESULT hrAdd = owned.AddMultiple(1, &pNew);
        if (FAILED(hrAdd))
        {
            MilTrace(hrAdd, 437);
            return hr;
        }
        for (UINT i = owned.GetCount() - 1; i > index; i--)
            owned[i] = owned[i - 1];
        owned[index] = pWindowData;
        return hr;
    }

    // No sibling above: it goes last.
    if (owned[owned.GetCount() - 1] == pWindowData)
        return hr;
    owned.Remove(pWindowData);
    AppendChecked(owned, pWindowData);
    return hr;
}

// 0x7FF72FA20D0 CWindowList::SetOwner
HRESULT CWindowList::SetOwner(CWindowData *pWindowData, CWindowData *pOwner)
{
    HRESULT hr = S_OK;
    CWindowData *pOldOwner = pWindowData->m_pOwner;
    if (pOldOwner == pOwner)
        return hr;

    if (pOldOwner)
        pWindowData->UpdateOwnerLists(false);
    pWindowData->m_pOwner = nullptr;
    if (pOldOwner)
    {
        pOldOwner->m_ownedWindows.Remove(pWindowData);
        for (UINT i = 0; i < pOldOwner->m_swrs.GetCount(); i++)
        {
            if (pOldOwner->m_swrs[i]->GetSourceWindowData() == pWindowData)
            {
                hr = pOldOwner->NotifyRepresentationChanged();
                if (FAILED(hr))
                {
                    MilTrace(hr, 2062);
                    return hr;
                }
                break;
            }
        }
    }

    pWindowData->m_pOwner = pOwner;
    if (pOwner)
    {
        hr = AppendChecked(pOwner->m_ownedWindows, pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x81A);
            return hr;
        }
        pWindowData->CheckOwnedWindowEligibility();
        hr = pOwner->NotifyRepresentationChanged();
        if (FAILED(hr))
        {
            MilTrace(hr, 2079);
            return hr;
        }
    }
    Desk()->m_pFlip3D->OnWindowOwnerChanged(pWindowData);
    return hr;
}

// 0x7FF72FA1FA4 CWindowList::OwnerChange
HRESULT CWindowList::OwnerChange(IDwmWindow *pWindow, IDwmWindow *pOwner)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, pOwner == nullptr, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x7CE);
        return hr;
    }
    if (!pWindowData)
        return hr;

    CWindowData *pOwnerData = nullptr;
    if (pOwner)
    {
        hr = GetSyncedWindowData(pOwner, false, &pOwnerData);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x7D6);
            return hr;
        }
    }
    hr = SetOwner(pWindowData, pOwnerData);
    if (FAILED(hr))
        MilTrace(hr, 0x7DA);
    return hr;
}

// 0x7FF72FA13B0 CWindowList::CheckForMaximizedChange
// Tracks visible, maximized, redirected windows. When the set becomes empty or non-empty, windows whose blur
// behind follows maximization are recolored and told (WM_DWMWINDOWMAXIMIZEDCHANGE).
void CWindowList::CheckForMaximizedChange(CWindowData *pWindowData)
{
    const DWORD c_visibleMaximized = WS_VISIBLE | WS_MAXIMIZE;
    bool fWasMaximized = (pWindowData->m_flags1 & WD1_MAXIMIZED) != 0;
    bool fMaximized = (pWindowData->m_dwStyle & c_visibleMaximized) == c_visibleMaximized && pWindowData->m_hSprite;
    bool fAnyBefore = !RtlIsGenericTableEmpty(&m_maximizedWindows);
    pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_MAXIMIZED) | (fMaximized ? WD1_MAXIMIZED : 0));
    if (fMaximized && !fWasMaximized)
        RtlInsertElementGenericTable(&m_maximizedWindows, &pWindowData, sizeof(pWindowData), nullptr);
    else if (!fMaximized && fWasMaximized)
        RtlDeleteElementGenericTable(&m_maximizedWindows, &pWindowData);

    bool fAny = !RtlIsGenericTableEmpty(&m_maximizedWindows);
    if (fAny == fAnyBefore)
        return;

    Desk()->m_fAnyWindowMaximized = fAny;
    for (LIST_ENTRY *pLink = m_listHead.Flink; pLink != &m_listHead; pLink = pLink->Flink)
    {
        CWindowData *pOther = RecordFromLink(pLink);
        if (pOther->m_flags1 & WD1_BLURBEHIND_MAXIMIZED)
        {
            pOther->OnColorizationUpdated();
            PostMessageW(pOther->m_hwnd, WM_DWMWINDOWMAXIMIZEDCHANGE_, fAny, 0);
        }
    }
}

// ---- Window state notifications ------------------------------------------------------------------------

// 0x7FF72FA1220 CWindowList::StyleChange
HRESULT CWindowList::StyleChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x770);
        return hr;
    }
    if (!pWindowData)
        return hr;

    DWORD oldStyle = pWindowData->m_dwStyle;
    DWORD style = pWindow->GetStyle();
    if ((oldStyle & WS_MINIMIZE) && !(style & WS_MINIMIZE))
    {
        pWindowData->ClearSnapshot(false, false);
        if (WinSqmIsOptedIn_CachedInDwm() && (pWindowData->m_flags2 & WD2_SQM_TRACKED))
            g_DwmWinSqmInstance.MinimizedWindowRestored();
    }
    pWindowData->m_dwStyle = style;
    pWindowData->m_dwExStyle = pWindow->GetExStyle();
    pWindowData->m_dwClsStyle = pWindow->GetClsStyle();
    MitHitTest::MarkDirty();    // PORT10: the window may take no input from now on, or take it again
    pWindowData->m_flags0 = (BYTE)((pWindowData->m_flags0 & ~WD0_NCRENDERING)
                                   | (pWindow->ShouldNcRender() ? WD0_NCRENDERING : 0));
    pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_RTL_NONCLIENT)
                                   | (pWindow->IsNonClientRTLLayout() ? WD1_RTL_NONCLIENT : 0));

    if (pWindowData->m_pTopLevel)
    {
        pWindowData->OnWindowStyleUpdated();
        hr = pWindowData->m_p3D->OnWindowStyleUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x78A);
            return hr;
        }
    }
    pWindowData->CheckOwnedWindowEligibility();
    CheckForMaximizedChange(pWindowData);
    if ((oldStyle ^ style) & WS_MINIMIZE)
        pWindowData->NotifyRepresentationChanged();
    return hr;
}

// 0x7FF72FA5F6C CWindowList::ActivationChange
HRESULT CWindowList::ActivationChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB10);
        return hr;
    }
    if (pWindowData)
    {
        pWindowData->m_flags0 = (BYTE)((pWindowData->m_flags0 & ~WD0_FOREGROUND)
                                       | (pWindow->IsForeground() ? WD0_FOREGROUND : 0));
        pWindowData->OnWindowStyleUpdated();
    }
    return hr;
}

// 0x7FF72FA67B0 CWindowList::MoveSize
HRESULT CWindowList::MoveSize(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x55D);
        return hr;
    }
    if (!pWindowData)
        return hr;

    RECT rc;
    pWindow->GetRect(&rc);
    RECT &rcWindow = pWindowData->m_rcWindow;
    int dx = rc.left - rcWindow.left;
    int dy = rc.top - rcWindow.top;
    if (dx || dy)
    {
        OffsetRect(&rcWindow, dx, dy);
        OnPositionChange(pWindowData);
        MitHitTest::MarkDirty();    // PORT10
    }

    int cx = rc.right - rc.left;
    if (cx < 0)
        cx = 0;
    int cy = rc.bottom - rc.top;
    if (cy < 0)
        cy = 0;
    int cxOld = rcWindow.right - rcWindow.left;
    if (cxOld < 0)
        cxOld = 0;
    int cyOld = rcWindow.bottom - rcWindow.top;
    if (cyOld < 0)
        cyOld = 0;
    if (cx != cxOld || cy != cyOld)
    {
        rcWindow.right = rcWindow.left + cx;
        rcWindow.bottom = rcWindow.top + cy;
        MitHitTest::MarkDirty();    // PORT10
        hr = OnSizeChange(pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x57D);
            return hr;
        }
    }

    pWindowData->CheckOwnedWindowEligibilityForOwner();
    RECT rcClient, rcContent;
    pWindow->GetClientRect(&rcClient);
    pWindow->GetContentRect(&rcContent);
    if (!EqualRect(&rcClient, &pWindowData->m_rcClient) || !EqualRect(&rcContent, &pWindowData->m_rcContent))
    {
        pWindowData->m_rcClient = rcClient;
        pWindowData->m_rcContent = rcContent;
        OnContentBoundsChange(pWindowData);
    }
    return hr;
}

// 0x7FF72FA70E0 CWindowList::OnPositionChange
// The visual rectangle follows the window rectangle, scaled (rounded to nearest) for DPI-scaled windows.
void CWindowList::OnPositionChange(CWindowData *pWindowData)
{
    int x = pWindowData->m_rcWindow.left;
    int y = pWindowData->m_rcWindow.top;
    // PORT10: the scale is about the origin of the window's monitor (19041 udwm 0x18002A7A0, 10240 0x18002D210
    // CWindowList::GetPhysicalPtFromLogical), which has other coordinates in the window's DPI than on the screen.
    const WINDOW_DPI &dpi = pWindowData->m_dpi;
    if (dpi.HasOrigins())
    {
        x -= dpi.ptLogical.x;
        y -= dpi.ptLogical.y;
    }
    if (pWindowData->m_scaleX != 1.0f || pWindowData->m_scaleY != 1.0f)
    {
        x = (int)floor((double)((float)x * pWindowData->m_scaleX) + 0.5);
        y = (int)floor((double)((float)y * pWindowData->m_scaleY) + 0.5);
    }
    if (dpi.HasOrigins())
    {
        x += dpi.ptPhysical.x;
        y += dpi.ptPhysical.y;
    }
    if (x != pWindowData->m_rcVisual.left || y != pWindowData->m_rcVisual.top)
        NoteTransitionChange(pWindowData);
    OffsetRect(&pWindowData->m_rcVisual, x - pWindowData->m_rcVisual.left, y - pWindowData->m_rcVisual.top);

    if (pWindowData->m_pTopLevel)
    {
        pWindowData->m_pTopLevel->OnOffsetUpdated();
        pWindowData->m_p3D->OnOffsetUpdated();
    }
    Desk()->m_pFlip3D->OnWindowMoveSize(pWindowData);
    for (UINT i = 0; i < pWindowData->m_swrs.GetCount(); i++)
    {
        CSecondaryWindowRepresentation *pSWR = pWindowData->m_swrs[i];
        if (pSWR->GetSourceWindowData() == pWindowData && pSWR->GetRepresentationType() == WindowRepresentationLive)
            pSWR->OnWindowOffsetUpdated();
    }
}

// 0x7FF72FA6E10 CWindowList::OnSizeChange
// A scale change also rescales the margins and re-places the window.
HRESULT CWindowList::OnSizeChange(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    bool fScaleChanged;
    pWindowData->EstablishPixelAlignedScale(&fScaleChanged);
    int cx = pWindowData->m_rcWindow.right - pWindowData->m_rcWindow.left;
    if (cx < 0)
        cx = 0;
    int cy = pWindowData->m_rcWindow.bottom - pWindowData->m_rcWindow.top;
    if (cy < 0)
        cy = 0;
    if (pWindowData->m_scaleX != 1.0f || pWindowData->m_scaleY != 1.0f)
    {
        cx = (int)floor((double)((float)cx * pWindowData->m_scaleX) + 0.5);
        cy = (int)floor((double)((float)cy * pWindowData->m_scaleY) + 0.5);
    }
    pWindowData->m_rcVisual.right = pWindowData->m_rcVisual.left + cx;
    pWindowData->m_rcVisual.bottom = pWindowData->m_rcVisual.top + cy;

    if (pWindowData->m_pTopLevel)
    {
        hr = pWindowData->OnWindowSizeUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x6CE);
            return hr;
        }
    }
    if (fScaleChanged)
    {
        OnClientMarginsChange(pWindowData);
        OnClientGlassChange(pWindowData);
        if (pWindowData->m_pTopLevel)
            pWindowData->m_pTopLevel->OnWindowScaleUpdated();
        OnPositionChange(pWindowData);
    }
    Desk()->m_pFlip3D->OnWindowMoveSize(pWindowData);
    return hr;
}

// 0x7FF72FA6D50 CWindowList::OnContentBoundsChange
void CWindowList::OnContentBoundsChange(CWindowData *pWindowData)
{
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnContentBoundsUpdated();
}

// The ceil(value * scale) the margin updates use (single precision).
static int ScaleCeil(int value, float scale)
{
    return (int)ceilf((float)value * scale);
}

// 0x7FF72FA669C CWindowList::OnClientMarginsChange
void CWindowList::OnClientMarginsChange(CWindowData *pWindowData)
{
    const MARGINS &raw = pWindowData->m_margClientRaw;
    int margins[4] = {
        ScaleCeil(raw.cxLeftWidth, pWindowData->m_scaleX),
        ScaleCeil(raw.cxRightWidth, pWindowData->m_scaleX),
        ScaleCeil(raw.cyTopHeight, pWindowData->m_scaleY),
        ScaleCeil(raw.cyBottomHeight, pWindowData->m_scaleY),
    };
    int border = ScaleCeil(pWindowData->m_nBorderThicknessRaw, pWindowData->m_scaleX);
    if (!memcmp(margins, pWindowData->m_margClientScaled, sizeof(margins))
        && pWindowData->m_nBorderThicknessScaled == border)
        return;

    pWindowData->m_nBorderThicknessScaled = border;
    memcpy(pWindowData->m_margClientScaled, margins, sizeof(margins));
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnClientMarginsUpdated();
    if (pWindowData->m_pIconic)
        pWindowData->m_pIconic->OnWindowSizeUpdated();
    for (UINT i = 0; i < pWindowData->m_thumbsIn.GetCount(); i++)
    {
        CThumbnailVisual *pVisual = pWindowData->m_thumbsIn[i]->m_pVisual;
        if (pVisual)
            pVisual->OnSourceWindowClientMarginsChanged();
    }
    for (UINT i = 0; i < pWindowData->m_thumbsOut.GetCount(); i++)
    {
        CThumbnailVisual *pVisual = pWindowData->m_thumbsOut[i]->m_pVisual;
        if (pVisual)
            pVisual->SetDirtyFlags(0x4000);
    }
}

// 0x7FF72FA2208 CWindowList::ClientMarginsChange
HRESULT CWindowList::ClientMarginsChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5A9);
        return hr;
    }
    if (pWindowData)
    {
        pWindow->GetClientMargins(&pWindowData->m_margClientRaw);
        pWindowData->m_nBorderThicknessRaw = pWindow->GetBorderThickness();
        OnClientMarginsChange(pWindowData);
    }
    return hr;
}

// 0x7FF72FBC79C CWindowList::OnClientGlassChange
// The "sheet of glass" margins (all 0x7FFFFFFF) pass through unscaled.
void CWindowList::OnClientGlassChange(CWindowData *pWindowData)
{
    const MARGINS &raw = pWindowData->m_margGlassRaw;
    int margins[4];
    if (raw.cxLeftWidth == 0x7FFFFFFF && raw.cxRightWidth == 0x7FFFFFFF && raw.cyTopHeight == 0x7FFFFFFF
        && raw.cyBottomHeight == 0x7FFFFFFF)
    {
        memcpy(margins, &raw, sizeof(margins));
    }
    else
    {
        margins[0] = ScaleCeil(raw.cxLeftWidth, pWindowData->m_scaleX);
        margins[1] = ScaleCeil(raw.cxRightWidth, pWindowData->m_scaleX);
        margins[2] = ScaleCeil(raw.cyTopHeight, pWindowData->m_scaleY);
        margins[3] = ScaleCeil(raw.cyBottomHeight, pWindowData->m_scaleY);
    }
    if (!memcmp(margins, pWindowData->m_margGlassScaled, sizeof(margins)))
        return;

    memcpy(pWindowData->m_margGlassScaled, margins, sizeof(margins));
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnClientGlassUpdated();
}

// 0x7FF72FBC700 CWindowList::ClientGlassChange
HRESULT CWindowList::ClientGlassChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, false, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9CB);
        return hr;
    }
    if (pWindowData)
    {
        pWindow->GetClientGlassMargins(&pWindowData->m_margGlassRaw);
        OnClientGlassChange(pWindowData);
    }
    return hr;
}

// 0x7FF72FA2298 CWindowList::ReparentingFromDesktop
HRESULT CWindowList::ReparentingFromDesktop(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x7AF);
        return hr;
    }
    if (pWindowData)
        ReleaseInterface(pWindowData->m_pGdiSurface);
    return hr;
}

// 0x7FF72FBBE54 CWindowList::AlphaChange
HRESULT CWindowList::AlphaChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB29);
        return hr;
    }
    if (!pWindowData)
        return hr;

    pWindowData->m_bSourceAlpha = pWindow->GetSourceConstantAlpha();
    if (pWindowData->m_pTopLevel)
    {
        pWindowData->m_pTopLevel->OnSourceConstantAlphaUpdated();
        Desk()->m_pLivePreview->OnAlphaChange(pWindowData, pWindowData->m_bSourceAlpha);
    }
    if (pWindowData->m_pIconic)
        pWindowData->m_pIconic->OnAlphaUpdated(true);
    for (UINT i = 0; i < pWindowData->m_swrs.GetCount(); i++)
    {
        hr = pWindowData->m_swrs[i]->OnSourceConstantAlphaUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB3D);
            return hr;
        }
    }

    bool fOpaque = pWindow->IsGDIContentOpaque();
    if (fOpaque != ((pWindowData->m_flags1 & WD1_GDI_OPAQUE) != 0))
    {
        pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_GDI_OPAQUE) | (fOpaque ? WD1_GDI_OPAQUE : 0));
        pWindowData->OnColorizationUpdated();
    }
    return hr;
}

// 0x7FF72FB404C CWindowList::BlurBehindChange
// DWM_BB_BLURREGION is not handled here; CTopLevelWindow reads the region from the IDwmWindow.
HRESULT CWindowList::BlurBehindChange(IDwmWindow *pWindow, const DWM_BLURBEHIND *pBlurBehind)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, false, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB62);
        return hr;
    }
    if (!pWindowData)
        return hr;

    if (pBlurBehind->dwFlags & DWM_BB_ENABLE)
        pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_BLURBEHIND)
                                       | (pBlurBehind->fEnable ? WD1_BLURBEHIND : 0));
    if (pBlurBehind->dwFlags & DWM_BB_TRANSITIONONMAXIMIZED)
        pWindowData->m_flags1 = (BYTE)((pWindowData->m_flags1 & ~WD1_BLURBEHIND_MAXIMIZED)
                                       | (pBlurBehind->fTransitionOnMaximized ? WD1_BLURBEHIND_MAXIMIZED : 0));
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnBlurBehindUpdated();
    return hr;
}

// 0x7FF72FAF788 CWindowList::ClipChange
// Only redirected windows have a clip. The handle from GetClipGeometry is wrapped (own reference) and released.
HRESULT CWindowList::ClipChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    UINT hClip = 0;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB86);
    }
    else if (pWindowData && pWindowData->m_hSprite)
    {
        bool fHadClip = pWindowData->m_pClipResource != nullptr;
        hr = pWindow->GetClipGeometry(Desk()->m_pChannel, &hClip);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB91);
        }
        else
        {
            ReleaseInterface(pWindowData->m_pClipResource);
            if (hClip)
                hr = CResource::WrapExistingResource(Desk()->m_pChannel, hClip, &pWindowData->m_pClipResource);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xB95);
            }
            else
            {
                if (pWindowData->m_pTopLevel)
                    pWindowData->m_pTopLevel->OnClipUpdated();
                if (fHadClip != (pWindowData->m_pClipResource != nullptr))
                {
                    hr = pWindowData->NotifyRepresentationChanged();
                    if (FAILED(hr))
                        MilTrace(hr, 0xBA8);
                }
            }
        }
    }
    if (hClip)
        MilResource_ReleaseOnChannel(Desk()->m_pChannel, hClip, nullptr);
    return hr;
}

// Reads one IDwmWindow flag into the record and reports whether it changed.
static bool UpdateFlag(BYTE &flags, BYTE bit, bool fValue)
{
    bool fOld = (flags & bit) != 0;
    flags = (BYTE)((flags & ~bit) | (fValue ? bit : 0));
    return fOld != fValue;
}

// 0x7FF72FBC9A0 CWindowList::DXContentChange
HRESULT CWindowList::DXContentChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBC0);
        return hr;
    }
    // PORT10: dwmredir took the client node (ForceDisconnectClientNode) while the window was a layered child, and it is a
    // top-level window again. A node that is still another window's comes back as 0.
    if (pWindowData && !pWindowData->m_hClientNode && pWindowData->m_hSprite)
    {
        hr = pWindow->GetClientNode(Desk()->m_pChannel, &pWindowData->m_hClientNode);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBC1);
            return hr;
        }
        // The frame makes its client area again from the node, before the GDI bitmap that dwmredir announces next.
        if (pWindowData->m_hClientNode && pWindowData->m_pTopLevel)
        {
            pWindowData->m_pTopLevel->OnWindowStyleUpdated();
            pWindowData->m_pTopLevel->OnContentBoundsUpdated();
        }
    }
    if (pWindowData && UpdateFlag(pWindowData->m_flags1, WD1_DXCONTENT, pWindow->HasDXContent()))
    {
        hr = pWindowData->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0xBCA);
    }
    return hr;
}

// 0x7FF72FDA8B0 CWindowList::ContentProtectionChange
HRESULT CWindowList::ContentProtectionChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBDD);
        return hr;
    }
    if (pWindowData && UpdateFlag(pWindowData->m_flags4, WD4_PROTECTED_CONTENT, pWindow->HasProtectedContent()))
    {
        hr = pWindowData->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0xBE7);
    }
    return hr;
}

// 0x7FF72FAFD40 CWindowList::GDISurfaceChange
// A snapshot that shows the outgoing surface gets command 90 on it first (guess: keep its contents).
HRESULT CWindowList::GDISurfaceChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    UINT hSurface = 0;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBFB);
        goto Cleanup;
    }
    if (!pWindowData)
        goto Cleanup;

    if (pWindowData->m_pSnapshot && pWindowData->m_pGdiSurface)
    {
        CWindowData *pSnapshotData = pWindowData->m_pSnapshot->m_pData;
        if (pSnapshotData && pSnapshotData->m_pGdiSurface == pWindowData->m_pGdiSurface)
        {
            UINT cmd[2] = { 90, 0 };
            hr = pWindowData->m_pGdiSurface->Send(cmd, sizeof(cmd));
            if (FAILED(hr))
            {
                MilTrace(hr, 0xC0C);
                goto Cleanup;
            }
        }
    }

    hr = pWindow->GetGDISurface(Desk()->m_pChannel, &hSurface);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC10);
        goto Cleanup;
    }
    ReleaseInterface(pWindowData->m_pGdiSurface);
    if (hSurface)
    {
        hr = CResource::WrapExistingResource(Desk()->m_pChannel, hSurface, &pWindowData->m_pGdiSurface);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xC17);
            goto Cleanup;
        }
        OnGDISurfaceChange(pWindowData);
    }

    pWindow->GetSourceModifications(&pWindowData->m_sourceModifications, (DWORD *)&pWindowData->m_crColorKey);
    UpdateFlag(pWindowData->m_flags3, WD3_DEVICE_BITMAP, pWindow->IsDeviceBitmap());
    hr = pWindowData->NotifyRepresentationChanged();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC21);
        goto Cleanup;
    }
    if (pWindowData->m_hwnd == m_hwndShell)
    {
        hr = UpdateDesktopWindowReplacement();
        if (FAILED(hr))
            MilTrace(hr, 0xC28);
    }

Cleanup:
    if (hSurface)
        MilResource_ReleaseOnChannel(Desk()->m_pChannel, hSurface, nullptr);
    return hr;
}

// 0x7FF72FAFAE0 CWindowList::OnGDISurfaceChange
void CWindowList::OnGDISurfaceChange(CWindowData *pWindowData)
{
    // PORT10: without a client node (a layered child window's hangs under its parent's) there is nothing to set it on.
    if (pWindowData->m_pTopLevel && pWindowData->m_pGdiSurface && pWindowData->m_hClientNode)
        pWindowData->m_pTopLevel->OnGDISurfaceChange();
}

// 0x7FF72FDA978 CWindowList::GhostChange
// The window became a ghost (hung). Never cleared.
HRESULT CWindowList::GhostChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, false, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xC41);
    else
        pWindowData->m_flags0 |= WD0_GHOST;
    return hr;
}

// 0x7FF72FC4B60 CWindowList::ForceIconicRepresentationChange
HRESULT CWindowList::ForceIconicRepresentationChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC6D);
        return hr;
    }
    if (pWindowData
        && UpdateFlag(pWindowData->m_flags1, WD1_FORCE_ICONIC, pWindow->ShouldForceIconicRepresentation()))
    {
        hr = pWindowData->NotifyRepresentationChanged();
        if (FAILED(hr))
            MilTrace(hr, 0xC77);
    }
    return hr;
}

// 0x7FF72FB58B8 CWindowList::Flip3DWindowPolicyChange
HRESULT CWindowList::Flip3DWindowPolicyChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xC54);
        return hr;
    }
    if (pWindowData)
    {
        pWindowData->m_flip3DPolicy = pWindow->GetFlip3DWindowPolicy();
        bool fSkip;
        hr = Desk()->m_pFlip3D->OnWindowShowHide(pWindowData, &fSkip);
        if (FAILED(hr))
            MilTrace(hr, 0xC5B);
    }
    return hr;
}

// 0x7FF72FBCA60 CWindowList::ForceDisconnectClientNode
HRESULT CWindowList::ForceDisconnectClientNode(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xD12);
        return hr;
    }
    if (pWindowData)
    {
        pWindowData->ForceDisconnectClientNode();
        hr = Desk()->UpdateSceneImpl();
        if (FAILED(hr))
            MilTrace(hr, 0xD1C);
    }
    return hr;
}

// 0x7FF72FA6AF0 CWindowList::HasIconicBitmapChange
// Also called from SyncWindowData, under the same (recursive) lock.
HRESULT CWindowList::HasIconicBitmapChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, false, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xCD6);
        return hr;
    }

    bool fHasBitmap = pWindow->HasIconicBitmap();
    if (pWindowData)
    {
        bool fHad = (pWindowData->m_flags2 & WD2_HAS_ICONIC_BITMAP) != 0;
        if (!fHad && fHasBitmap)
            AppendChecked(m_iconicBitmapWindows, pWindowData);
        else if (fHad && !fHasBitmap)
            m_iconicBitmapWindows.Remove(pWindowData);
        UpdateFlag(pWindowData->m_flags2, WD2_HAS_ICONIC_BITMAP, fHasBitmap);
        Desk()->m_pIconicRegistry->WindowCanHaveIconicBitmapChanged(pWindowData);
    }
    return hr;
}

// 0x7FF72FDAAA4 CWindowList::TransitionsForceDisabledChange
HRESULT CWindowList::TransitionsForceDisabledChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xCFA);
    else if (pWindowData)
        UpdateFlag(pWindowData->m_flags0, WD0_TRANSITIONS_DISABLED, pWindow->ShouldForceTransitionsDisabled());
    return hr;
}

// 0x7FF72FB4188 CWindowList::LivePreviewExcludeChange
HRESULT CWindowList::LivePreviewExcludeChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xC98);
    else if (pWindowData)
        UpdateFlag(pWindowData->m_flags2, WD2_EXCLUDED_FROM_PEEK, pWindow->IsExcludedFromLivePreview());
    return hr;
}

// 0x7FF72FB5828 CWindowList::ForceActiveWindowAppearanceChange
HRESULT CWindowList::ForceActiveWindowAppearanceChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xCAB);
    else if (pWindowData)
        UpdateFlag(pWindowData->m_flags3, WD3_FORCE_ACTIVE_APPEARANCE, pWindow->IsForceActiveWindowAppearance());
    return hr;
}

// 0x7FF72FDA9FC CWindowList::DisallowPeekChange
HRESULT CWindowList::DisallowPeekChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xCBE);
    else if (pWindowData)
        UpdateFlag(pWindowData->m_flags4, WD4_DISALLOW_PEEK, pWindow->IsPeekDisallowed());
    return hr;
}

// 0x7FF72FC3DF0 CWindowList::ParametrizedRenderingChange
HRESULT CWindowList::ParametrizedRenderingChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x10DD);
        return hr;
    }
    if (!pWindowData)
        return hr;

    pWindowData->m_flags4 |= WD4_PARAMETRIZED_RENDERING;
    UpdateFlag(pWindowData->m_flags4, WD4_RENDER_FOR_CAPTURE, pWindow->IsRenderForCapture());
    UpdateFlag(pWindowData->m_flags4, WD4_NEEDS_CONTEXTUAL_OPACITY, pWindow->GetNeedsContextualizedOpacity());
    double opacity = pWindow->GetContextualizedOpacity();
    pWindowData->m_contextualizedOpacity = opacity;
    if (pWindowData->m_pTopLevel)
    {
        hr = pWindowData->m_pTopLevel->OnParametrizedRenderingChange(
            (pWindowData->m_flags4 & WD4_RENDER_FOR_CAPTURE) != 0,
            (pWindowData->m_flags4 & WD4_NEEDS_CONTEXTUAL_OPACITY) != 0, opacity);
        if (FAILED(hr))
            MilTrace(hr, 0x10EA);
    }
    return hr;
}

// PORT10: not in the original (10240 udwm 0x18002AA20 CWindowList::CloakChange). OpenDWM's dwmredir calls it for a cloak
// message, never sent on Windows 7. A cloaked window keeps its visibility: ShowHide runs again, which gives a shown
// window its visual in the scene (created the first time) and hides or shows it (CTopLevelWindow3D::ShowWindow,
// CTopLevelWindow::ShowWindow); Aero Peek and Flip3D leave a cloaked window out. 10240's also tells its animation
// scheduler, and handles child layered windows; this stack has neither.
HRESULT CWindowList::CloakChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 5083);
        return hr;
    }
    if (!pWindowData)
        return hr;
    if (pWindow->IsCloaked() != pWindowData->IsCloaked())
        NoteTransitionChange(pWindowData);
    UpdateFlag(pWindowData->m_flags4, WD4_CLOAKED, pWindow->IsCloaked());
    hr = ShowHide(pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 5098);
    return hr;
}

// PORT10: not in the original (10240 udwm 0x18002B1D0 CWindowList::AccentPolicyChange). OpenDWM's dwmredir calls it for an
// accent message (c_uOpenDwmAttributeAccentPolicy), never sent on Windows 7. The record keeps the policy, and the window's
// visual draws it (CTopLevelWindow::UpdateAccent, docs/accent-plan.md decision 1). An accent that goes away takes its
// blur rectangle with it, as 10240's CAccent, which holds the clip, goes with its accent.
HRESULT CWindowList::AccentPolicyChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 40043);
        return hr;
    }
    if (!pWindowData)
        return hr;
    bool fHadAccent = pWindowData->HasAccent();
    pWindowData->m_accent = Accent::AsDrawn(pWindow->GetAccentPolicy());     // 10240's state 4 as none
    if (fHadAccent && !pWindowData->HasAccent())
        SetRectEmpty(&pWindowData->m_rcAccentBlur);
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnAccentPolicyUpdated();
    return hr;
}

// PORT10: not in the original (19041 udwm 0x18001ACD0 CWindowList::DPIChange, 10240 0x18002AC20). The window's scale, its
// place on the screen and its frame's metrics follow at once.
HRESULT CWindowList::DpiChange(IDwmWindow *pWindow)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 40110);
        return hr;
    }
    if (!pWindowData)
        return hr;
    const WINDOW_DPI dpi = pWindow->GetDpi();
    const bool fFrameChanged = dpi.dpiFrame != pWindowData->m_dpi.dpiFrame;
    pWindowData->m_dpi = dpi;

    OnPositionChange(pWindowData);
    hr = OnSizeChange(pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 40111);
        return hr;
    }
    MitHitTest::MarkDirty();
    if (!fFrameChanged)
        return hr;
    if (pWindowData->m_pTopLevel)
    {
        pWindowData->m_pTopLevel->OnSettingsUpdated(1);     // as a change of the session's metrics
        pWindowData->m_pTopLevel->OnWindowStyleUpdated();
        pWindowData->m_pTopLevel->OnClientMarginsUpdated();
    }
    if (pWindowData->m_pIconic)
    {
        pWindowData->m_pIconic->OnSettingsUpdated(1, true);
        hr = pWindowData->m_pIconic->OnWindowSizeUpdated();
        if (FAILED(hr))
            MilTrace(hr, 40112);
    }
    return hr;
}

// PROTOCOL: OpenDWM 1.3's 0x4F00001B, 10240's CWindowList::UpdateAccentBlurRect (udwm 0x1800022B0, through
// CAccent::UpdateAccentBlurRect 0x1800024C4): the rectangle, in window pixels, that the window's accent is clipped to
// unless flag 0x10 clips it to the window region; an empty one takes the clip away (docs/accent-plan.md section 3,
// flag 0x200). 10240's explorer sends it after each accent of state 3 on the taskbar thumbnails, whose window spans
// the screen's width. As 10240's: any process, and a window udwm does not know is no failure. 10240 keeps the clip in
// the accent's visual and drops a rectangle that comes before the accent; the record keeps it here, so the order in
// which the kernel's accent message and this request arrive does not matter.
HRESULT CWindowList::UpdateAccentBlurRect(const MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xF30);
        return hr;
    }
    if (!pWindowData)
        return hr;
    if (IsRectEmpty(&pMessage->rc))
        SetRectEmpty(&pWindowData->m_rcAccentBlur);
    else
        pWindowData->m_rcAccentBlur = pMessage->rc;
    if (pWindowData->m_pTopLevel && pWindowData->HasAccent())
        pWindowData->m_pTopLevel->OnAccentPolicyUpdated();
    return hr;
}

// PROTOCOL: OpenDWM 1.4's 0x4F00001C, 10240's CWindowList::StartTransition (udwm 0x18002BCF8): a storyboard begins
// (CTransitionScheduler::BeginTransition). OpenDWM has no animation clock to share: the reply's clock is GUID_NULL.
HRESULT CWindowList::BeginTransition(MILCMD_DWM_REDIRECTION_STARTTRANSITION *pMessage)
{
    CDwmLock lock;
    pMessage->guidClock = GUID_NULL;
    CTransitionScheduler *pTransitions = Desk()->m_pTransitions;
    return pTransitions ? pTransitions->BeginTransition(pMessage->storyboard, pMessage->guid) : E_INVALIDARG;
}

// PROTOCOL: OpenDWM 1.4's 0x4F00001D, 10240's CWindowList::EndTransition (udwm 0x18002BC64): the storyboard plays. -1 is
// no storyboard.
void CWindowList::EndTransition(const MILCMD_DWM_REDIRECTION_ENDTRANSITION *pMessage)
{
    CDwmLock lock;
    CTransitionScheduler *pTransitions = Desk()->m_pTransitions;
    if (pTransitions && pMessage->storyboard != -1)
        pTransitions->EndTransition(pMessage->storyboard);
}

// PROTOCOL: OpenDWM 1.5's 0x4F000020, 10240's CWindowList::TransitionBitmap (udwm 0x180079F88): a bitmap for transitions
// (CTransitionScheduler::TransitionBitmap). 10240 refuses a null window, an empty bitmap and a missing section with E_FAIL.
HRESULT CWindowList::TransitionBitmap(const MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP *pMessage, const _REMOTE_PORT_VIEW *pView)
{
    CDwmLock lock;
    const RECT &rc = pMessage->rcBitmap;
    CTransitionScheduler *pTransitions = Desk()->m_pTransitions;
    if (!pMessage->hwnd || rc.right - rc.left < 1 || rc.bottom - rc.top < 1 || !pView || !pView->ViewSize
        || !pView->ViewBase || !pTransitions)
        return E_FAIL;
    HRESULT hr = pTransitions->TransitionBitmap(pMessage->target, rc.right - rc.left, rc.bottom - rc.top, pView->ViewBase,
                                                pView->ViewSize);
    if (FAILED(hr))
        MilTrace(hr, 0xF8D);
    return hr;
}

// PROTOCOL: OpenDWM 1.5's 0x4F000021, 10240's CWindowList::SetIconicBitmapBackgroundColor (udwm 0x180079AF4): the colour
// behind an immersive window's logo in its iconic representations. 10240 keeps it for the next one; ours also redraws
// the representation the window has.
HRESULT CWindowList::SetIconicBitmapBackgroundColor(const MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xEAF);
        return hr;
    }
    if (pWindowData && pWindowData->IsImmersiveWindow())
    {
        pWindowData->m_crImmersiveIconic = pMessage->crColor;
        pWindowData->m_flags4 |= WD4_IMMERSIVE_ICONIC_COLOR;
        if (pWindowData->m_pIconic)
            hr = pWindowData->m_pIconic->OnImmersiveColorUpdated();
    }
    return hr;
}

// PORT10: OpenDWM's 0x4F00001E, 10240's CWindowList::WindowTransitionChange (udwm 0x18002A7E0): the kernel's transition
// target of a window (CTransitionScheduler::WindowTransition).
HRESULT CWindowList::WindowTransitionChange(const MILCMD_DWM_REDIRECTION_WINDOWTRANSITION *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F10);
        return hr;
    }
    CTransitionScheduler *pTransitions = Desk()->m_pTransitions;
    if (pWindowData && pTransitions)
        pTransitions->WindowTransition(pWindowData, pMessage->target, pMessage->rc);
    return hr;
}

// ---- Queries from dwmredir ------------------------------------------------------------------------------

// 0x7FF72FDAB50 CWindowList::GetWindowBounds
// The window's actual (screen) rectangle; the Flip3D input window covers the virtual screen.
HRESULT CWindowList::GetWindowBounds(HWND hwnd, RECT *prc)
{
    CDwmLock lock;
    memset(prc, 0, sizeof(*prc));
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xD35);
        return hr;
    }
    if (pWindowData && pWindowData->m_pTopLevel)
    {
        *prc = pWindowData->m_pTopLevel->GetActualWindowRect(false, true);
    }
    else if (hwnd == Desk()->m_hwndFlip3DHook)
    {
        CDesktopManager *pDesk = Desk();
        prc->left = pDesk->m_vsLeft;
        prc->top = pDesk->m_vsTop;
        prc->right = pDesk->m_vsLeft + pDesk->m_vsWidth;
        prc->bottom = pDesk->m_vsTop + pDesk->m_vsHeight;
    }
    return hr;
}

// 0x7FF72FDAC7C CWindowList::GetClientVideoMemory
// A snapshot holds a 32bpp copy of the window (computed in 32 bits, as in the binary).
HRESULT CWindowList::GetClientVideoMemory(IDwmWindow *pWindow, unsigned __int64 *pcb)
{
    CDwmLock lock;
    *pcb = 0;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowData(pWindow, true, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xD5D);
        return hr;
    }
    if (pWindowData && pWindowData->m_pSnapshot)
    {
        const RECT &rc = pWindowData->m_pSnapshot->m_pData->m_rcWindow;
        int cx = rc.right - rc.left;
        int cy = rc.bottom - rc.top;
        if (cy < 0)
            cy = 0;
        if (cx < 0)
            cx = 0;
        *pcb = (unsigned __int64)(__int64)(int)(4u * (UINT)cx * (UINT)cy);
    }
    return hr;
}

// 0x7FF72FA11D8 CWindowList::UpdateScene
HRESULT CWindowList::UpdateScene()
{
    CDwmLock lock;
    return Desk()->UpdateSceneImpl();
}

// 0x7FF72FA7C48 CWindowList::ProcessBackChannelMessage
HRESULT CWindowList::ProcessBackChannelMessage(const MIL_MESSAGE *pMessage)
{
    HRESULT hr = S_OK;
    if (pMessage->Type == MilMessageDeviceStateChange)
    {
        hr = ProcessDeviceStateChangeNotification((MilCompositionDeviceState::Enum)pMessage->Param2);
        if (FAILED(hr))
            MilTrace(hr, 513);
        return hr;
    }
    if (pMessage->Type != MilMessageRoundTripReply)
    {
        hr = E_UNEXPECTED;
        MilTrace(hr, 0x205);
        return hr;
    }
    if (!Desk()->m_pLivePreview->OnNotifyRoundTripReply(pMessage->Param1))
    {
        hr = Desk()->PostStartAnimations();
        if (FAILED(hr))
            MilTrace(hr, 508);
    }
    return hr;
}

// 0x7FF72FB3F4C CWindowList::ProcessDeviceStateChangeNotification
HRESULT CWindowList::ProcessDeviceStateChangeNotification(MilCompositionDeviceState::Enum state)
{
    CDwmLock lock;
    HRESULT hr = S_OK;
    if (state == MilCompositionDeviceState::Lost)
    {
        hr = ClearAllSnapshotRepresentations();
        if (FAILED(hr))
            MilTrace(hr, 0x223);
    }
    return hr;
}

// ---- DWM API messages -----------------------------------------------------------------------------------

// 0x7FF72FA6400 CWindowList::ProcessAsyncDwmMessage
// fPrivileged clear: only dwm.exe's own notifications (startup, mode and settings changes) are accepted. dwmredir has
// refused them from any other process by then (DwmProcessUserModeAsyncMessage).
// Unknown or malformed messages return E_NOTIMPL.
HRESULT CWindowList::ProcessAsyncDwmMessage(DWMCMD cmd, const void *pv, UINT cb, bool fPrivileged)
{
    HRESULT hr = E_NOTIMPL;
    if (cmd == DWMCMD_MOUSELEAVEWINDOW && cb == sizeof(MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW))
    {
        MouseLeaveWindow((const MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW *)pv);
        return S_OK;
    }
    // PROTOCOL: OpenDWM 1.4 (docs/CTransitionScheduler.md): not in the original. From any process, as 10240's.
    if (cmd == DWMCMD_OPENDWM_ENDTRANSITION)
    {
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_ENDTRANSITION))
            return hr;
        EndTransition((const MILCMD_DWM_REDIRECTION_ENDTRANSITION *)pv);
        return S_OK;
    }
    // PROTOCOL: OpenDWM 1.5 (docs/CIconicBitmapRegistry.md): not in the original. From any process; the registry keeps
    // a window of the shell's only, as 10240's.
    if (cmd == DWMCMD_OPENDWM_SETIMMERSIVEICONICNOTIFYWINDOW)
    {
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICNOTIFYWINDOW))
            return hr;
        CDwmLock lock;
        Desk()->m_pIconicRegistry->SetImmersiveNotifyWindow(
            ((const MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICNOTIFYWINDOW *)pv)->hwnd);
        return S_OK;
    }

    if (!fPrivileged)
    {
        switch (cmd)
        {
        case DWMCMD_STARTUPBEGIN:
            hr = StartupBegin();
            if (FAILED(hr))
                MilTrace(hr, 210);
            return hr;
        case DWMCMD_STARTUPEND:
            hr = StartupEnd();
            if (FAILED(hr))
                MilTrace(hr, 214);
            return hr;
        case DWMCMD_MODECHANGE:
            hr = ModeChange();
            if (FAILED(hr))
                MilTrace(hr, 218);
            return hr;
        case DWMCMD_NOTIFYSETTINGSCHANGE:
            if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE))
                return hr;
            hr = SettingsChange((const MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE *)pv);
            if (FAILED(hr))
                MilTrace(hr, 224);
            return hr;
        default:
            return hr;
        }
    }

    switch (cmd)
    {
    case DWMCMD_NOTIFYMINIMIZING:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING))
            return hr;
        WindowMinimizing((const MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING *)pv);
        return S_OK;
    case DWMCMD_NOTIFYICONCHANGE:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE))
            return hr;
        return IconChange((const MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE *)pv);
    case DWMCMD_NOTIFYTEXTCHANGE:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE))
            return hr;
        return TextChange((const MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE *)pv);
    case DWMCMD_NOTIFYSHELLWINDOWCHANGE:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE))
            return hr;
        ShellWindowChange((const MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE *)pv);
        return S_OK;
    case DWMCMD_WINDOWATTRIBUTE:
    {
        const MILCMD_DWM_WINDOWATTRIBUTE *pMessage = (const MILCMD_DWM_WINDOWATTRIBUTE *)pv;
        if (cb > 0x18 && pMessage->cbData < 0xFFFFFFE8 && cb >= pMessage->cbData + 0x18 && !pMessage->fGet)
            return SetWindowAttribute(pMessage);
        return hr;
    }
    case DWMCMD_NOTIFYANIMATIONCHANGE:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE))
            return hr;
        AnimationChange((const MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE *)pv);
        return S_OK;
    // PORT10: OpenDWM's form of 10240's 0x4000002B (docs/CTransitionScheduler.md), from the kernel only.
    case DWMCMD_OPENDWM_WINDOWTRANSITION:
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_WINDOWTRANSITION))
            return hr;
        return WindowTransitionChange((const MILCMD_DWM_REDIRECTION_WINDOWTRANSITION *)pv);
    // PORT10: 19041's 0x40000057 (EditionUpdateCursorAsync), from the kernel only: wakes CMouseSensor's cursor
    // update notification so cursor shape/hover updates when windows move or change under a stationary pointer.
    case DWMCMD_OPENDWM_UPDATECURSORASYNC:
        MitHitTest::RequestCursorUpdate();
        return S_OK;
    case DWMCMD_WINDOWARRANGEMENT:
        if (cb != sizeof(MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION))
            return hr;
        switch (((const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *)pv)->kind)
        {
        case 0:
            hr = OnWindowArrangementStart((const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *)pv);
            if (FAILED(hr))
                MilTrace(hr, 184);
            return hr;
        case 1:
            hr = OnWindowArrangementContinue((const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *)pv);
            if (FAILED(hr))
                MilTrace(hr, 187);
            return hr;
        case 2:
            hr = OnWindowArrangementEnd((const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *)pv);
            if (FAILED(hr))
                MilTrace(hr, 190);
            return hr;
        default:
            hr = E_INVALIDARG;
            MilTrace(hr, 0xC1);
            return hr;
        }
    default:
        // PORT10: and OpenDWM's slicer and colour filter (docs/magnifier-plan.md §8, §9), which CMagnifierControl takes
        // from the kernel only.
        if ((cmd >= DWMCMD_MAGNIFIER_FIRST && cmd <= DWMCMD_MAGNIFIER_LAST)
            || (cmd >= DWMCMD_MAGNIFIER2_FIRST && cmd <= DWMCMD_MAGNIFIER2_LAST)
            || cmd == DWMCMD_OPENDWM_MAGNIFIER_SETSLICER || cmd == DWMCMD_OPENDWM_SETDESKTOPCOLORFILTER)
        {
            hr = Desk()->m_pMagnifier->OnMagnifierApiMessage(cmd, pv, cb, fPrivileged);
            if (FAILED(hr))
                MilTrace(hr, 174);
        }
        return hr;
    }
}

// 0x7FF72FBC050 CWindowList::ProcessSyncDwmMessage
// The handler's result goes to *pResult and the call itself succeeds; E_NOTIMPL (unknown message) is returned
// instead. A wrong size reports ERROR_BAD_LENGTH, a disabled feature ERROR_NOT_SUPPORTED, and a busy Flip3D or
// live preview E_ABORT.
HRESULT CWindowList::ProcessSyncDwmMessage(DWMCMD cmd, void *pv, UINT cb, bool fPrivileged, DWORD dwProcessId,
                                           const _REMOTE_PORT_VIEW *pView, LONG *pResult, UINT *pcbReply)
{
    const HRESULT c_hrBadLength = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    const HRESULT c_hrNotSupported = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    *pcbReply = 0;
    HRESULT hrMessage = c_hrBadLength;

    switch (cmd)
    {
    case DWMCMD_HITTESTQUERY:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_HITTESTQUERY))
        {
            HitTestQuery((MILCMD_DWM_REDIRECTION_HITTESTQUERY *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_HITTESTQUERY);
            hrMessage = S_OK;
        }
        break;

    case DWMCMD_GETTITLEBARINFO:
        if (fPrivileged && cb == sizeof(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO))
        {
            GetTitleBarInfo((MILCMD_DWM_REDIRECTION_GETTITLEBARINFO *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO);
            hrMessage = S_OK;
        }
        break;

    case DWMCMD_REGISTERTHUMBNAIL:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL))
            hrMessage = RegisterThumbnail(dwProcessId, (MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL *)pv);
        break;

    case DWMCMD_UPDATETHUMBNAILPROPERTIES:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES))
            hrMessage = UpdateThumbnailProperties(dwProcessId, (MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES *)pv);
        break;

    case DWMCMD_UNREGISTERTHUMBNAIL:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL))
            hrMessage = UnregisterThumbnail(dwProcessId, (const MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL *)pv);
        break;

    case DWMCMD_QUERYTHUMBNAILSOURCESIZE:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
        {
            hrMessage = c_hrNotSupported;
        }
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE))
        {
            hrMessage = QueryThumbnailSourceSize(dwProcessId, (MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE);
        }
        break;

    // PROTOCOL: OpenDWM 1.1 (docs/dcomp-plan.md D5a): not in the original.
    case DWMCMD_OPENDWM_QUERYWINDOWTHUMBNAILSOURCESIZE:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
        {
            hrMessage = c_hrNotSupported;
        }
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE))
        {
            hrMessage = QueryWindowThumbnailSourceSize((MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE);
        }
        break;

    // PROTOCOL: OpenDWM 1.1 (docs/dcomp-plan.md D5b): not in the original.
    case DWMCMD_OPENDWM_UPDATESHAREDVIRTUALDESKTOPVISUAL:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL))
            hrMessage = UpdateSharedVirtualDesktopVisual(
                dwProcessId, (const MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL *)pv, pView);
        break;

    // PROTOCOL: OpenDWM 1.3 (docs/accent-plan.md section 3, flag 0x200): not in the original.
    case DWMCMD_OPENDWM_UPDATEACCENTBLURRECT:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE))
            hrMessage = UpdateAccentBlurRect((const MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE *)pv);
        break;

    // PROTOCOL: OpenDWM 1.4 (docs/CTransitionScheduler.md): not in the original. The reply is the request, its clock
    // filled in.
    case DWMCMD_OPENDWM_BEGINTRANSITION:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_STARTTRANSITION))
        {
            hrMessage = BeginTransition((MILCMD_DWM_REDIRECTION_STARTTRANSITION *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_STARTTRANSITION);
        }
        break;

    // PROTOCOL: OpenDWM 1.5 (docs/CTransitionScheduler.md, docs/CIconicBitmapRegistry.md): not in the original.
    case DWMCMD_OPENDWM_TRANSITIONBITMAP:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP))
            hrMessage = TransitionBitmap((const MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP *)pv, pView);
        break;

    case DWMCMD_OPENDWM_SETIMMERSIVEICONICCOLOR:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR))
            hrMessage = SetIconicBitmapBackgroundColor((const MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR *)pv);
        break;

    case DWMCMD_SETCOLORIZATIONPARAMETERS:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS))
            hrMessage = SetColorizationParameters((const MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS *)pv);
        break;

    case DWMCMD_GETCOLORIZATIONPARAMETERS:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS))
        {
            GetColorizationParameters((MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS *)pv);
            *pcbReply = cb;
            hrMessage = S_OK;
        }
        break;

    case DWMCMD_WINDOWATTRIBUTE:
    {
        MILCMD_DWM_WINDOWATTRIBUTE *pMessage = (MILCMD_DWM_WINDOWATTRIBUTE *)pv;
        if (fPrivileged && cb > 0x18 && pMessage->cbData < 0xFFFFFFE8 && cb >= pMessage->cbData + 0x18
            && pMessage->fGet)
        {
            hrMessage = GetWindowAttribute(pMessage);
            *pcbReply = pMessage->cbData + 0x18;
        }
        break;
    }

    case DWMCMD_STARTORSTOPFLIP3D:
        if ((Desk()->m_startupFlags1 & DWM_POLICY_DISALLOW_FLIP3D) || !CDesktopManager::IsFeatureEnabled(DwmFeatureFlip3D))
            hrMessage = c_hrNotSupported;
        else if (Desk()->m_pLivePreview->m_fActive)
            hrMessage = E_ABORT;
        else if (cb == 4)
            hrMessage = PostStartOrStopFlip3D(false);
        break;

    case DWMCMD_GETGLOBALSTATE:
        if (cb == sizeof(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE))
        {
            hrMessage = GetGlobalState((MILCMD_DWM_REDIRECTION_GETGLOBALSTATE *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE);
        }
        break;

    case DWMCMD_ACTIVATELIVEPREVIEW:
        if (!CDesktopManager::IsLivePreviewAllowed())
            hrMessage = c_hrNotSupported;
        else if (Desk()->m_pFlip3D->m_state)
            hrMessage = E_ABORT;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW))
            hrMessage = PostActivateLivePreview((const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW *)pv);
        break;

    case DWMCMD_SETICONICTHUMBNAIL:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL))
            hrMessage = SetIconicThumbnail(dwProcessId, (const MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL *)pv, pView);
        break;

    case DWMCMD_QUERYTHUMBNAILTYPE:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
        {
            hrMessage = c_hrNotSupported;
        }
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE))
        {
            hrMessage = QueryThumbnailType(dwProcessId, (MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE *)pv);
            *pcbReply = sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE);
        }
        break;

    case DWMCMD_SETICONICLIVEPREVIEWBITMAP:
        if (!CDesktopManager::IsLivePreviewAllowed() || !CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP))
            hrMessage = SetIconicLivePreviewBitmap(dwProcessId,
                                                   (const MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP *)pv, pView);
        break;

    case DWMCMD_INVALIDATEICONICBITMAPS:
        if (!CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails))
            hrMessage = c_hrNotSupported;
        else if (cb == sizeof(MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS))
            hrMessage = InvalidateIconicBitmaps(dwProcessId,
                                                (const MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS *)pv);
        break;

    case DWMCMD_MAGNIFIERSYNC:
    case DWMCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS:    // PORT10: OpenDWM's form (docs/magnifier-plan.md §8.3)
        hrMessage = Desk()->m_pMagnifier->OnMagnifierSyncApiMessage(cmd, pv, cb, fPrivileged, dwProcessId, pView,
                                                                   pResult, pcbReply);
        break;

    default:
        return E_NOTIMPL;
    }

    if (hrMessage == E_NOTIMPL)
        return E_NOTIMPL;
    if (pResult)
        *pResult = hrMessage;
    return S_OK;
}

// 0x7FF72FD1318.. see CDesktopManager. The message handlers:

// 0x7FF72FA3880 CWindowList::IconChange
HRESULT CWindowList::IconChange(const MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x836);
        return hr;
    }
    if (!pWindowData)
        return hr;

    bool fChanged = false;
    if (pWindowData->m_qwIconA != pMessage->iconA)
    {
        pWindowData->m_qwIconA = pMessage->iconA;
        fChanged = true;
    }
    if (pWindowData->m_qwIconB != pMessage->iconB)
    {
        pWindowData->m_qwIconB = pMessage->iconB;
        fChanged = true;
    }
    if (fChanged)
    {
        if (pWindowData->m_pTopLevel)
            pWindowData->m_pTopLevel->OnIconUpdated();
        if (pWindowData->m_pIconic)
        {
            hr = pWindowData->m_pIconic->OnIconUpdated(true);
            if (FAILED(hr))
                MilTrace(hr, 0x851);
        }
    }
    return hr;
}

// 0x7FF72FA649C CWindowList::TextChange
HRESULT CWindowList::TextChange(const MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x65F);
        return hr;
    }
    if (!pWindowData)
        return hr;

    WCHAR szTitle[256];
    int cch = InternalGetWindowText(pWindowData->m_hwnd, szTitle, ARRAYSIZE(szTitle));
    hr = pWindowData->SetTitle(szTitle, cch);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x665);
        return hr;
    }
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->OnTitleUpdated();
    if (pWindowData->m_pIconic)
    {
        hr = pWindowData->m_pIconic->OnTitleUpdated(true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x66E);
            return hr;
        }
    }
    Desk()->m_pLivePreview->OnWindowTitleChange(pWindowData);
    return hr;
}

// 0x7FF72FB5598 CWindowList::SettingsChange
HRESULT CWindowList::SettingsChange(const MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE *pMessage)
{
    CDwmLock lock;
    HRESULT hr = Desk()->UpdateSettings(pMessage->flags);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE9F);
        return hr;
    }
    for (LIST_ENTRY *pLink = m_listHead.Flink; pLink != &m_listHead; pLink = pLink->Flink)
    {
        CWindowData *pWindowData = RecordFromLink(pLink);
        if (pWindowData->m_pTopLevel)
            pWindowData->m_pTopLevel->OnSettingsUpdated(pMessage->flags);
        if (pWindowData->m_pIconic)
            pWindowData->m_pIconic->OnSettingsUpdated(pMessage->flags, true);
    }
    return hr;
}

// 0x7FF72FB56B0 CWindowList::ShellWindowChange
// Losing the shell window ends any live preview.
HRESULT CWindowList::ShellWindowChange(const MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE *pMessage)
{
    CDwmLock lock;
    HRESULT hr = S_OK;
    if (m_hwndShell == pMessage->hwnd)
        return hr;

    m_hwndShell = pMessage->hwnd;
    if (!m_hwndShell)
    {
        MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW deactivate = {};
        deactivate.Type = DWMCMD_ACTIVATELIVEPREVIEW;
        deactivate.trigger = 1;
        hr = Desk()->PostActivateLivePreview(&deactivate);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xFB0);
            return hr;
        }
    }
    hr = UpdateDesktopWindowReplacement();
    if (FAILED(hr))
        MilTrace(hr, 0xFB3);
    return hr;
}

// 0x7FF72FB5AC0 CWindowList::UpdateDesktopWindowReplacement
// udwm draws the desktop itself while the shell window shows no visible surface.
HRESULT CWindowList::UpdateDesktopWindowReplacement()
{
    HRESULT hr = S_OK;
    bool fShow = true;
    if (m_hwndShell)
    {
        CWindowData *pWindowData = nullptr;
        hr = GetSyncedWindowDataByHwnd(m_hwndShell, &pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xFD2);
            return hr;
        }
        fShow = !pWindowData || !pWindowData->IsVisible() || !pWindowData->m_pGdiSurface;
    }
    Desk()->ShowDesktopWindowReplacement(fShow);
    return hr;
}

// 0x7FF72FBF844 CWindowList::AnimationChange
// For a window: its animations are disabled when the value is 0. Without one: the minimize animation setting.
HRESULT CWindowList::AnimationChange(const MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE *pMessage)
{
    CDwmLock lock;
    HRESULT hr = S_OK;
    if (pMessage->hwnd)
    {
        CWindowData *pWindowData = nullptr;
        hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
        if (FAILED(hr))
            MilTrace(hr, 0xF64);
        else if (pWindowData)
            UpdateFlag(pWindowData->m_flags0, WD0_ANIMATIONS_DISABLED, pMessage->fEnabled == 0);
    }
    else
    {
        bool fEnabled = pMessage->fEnabled != 0;
        if (Desk()->m_startupFlags1 & DWM_POLICY_DISALLOW_ANIMATIONS)
            fEnabled = false;
        Desk()->m_bMinAnimateEnabled = fEnabled;
    }
    return hr;
}

// 0x7FF72FB42FC CWindowList::WindowMinimizing
HRESULT CWindowList::WindowMinimizing(const MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xF7F);
        return hr;
    }
    if (pWindowData && !pWindowData->IsMinimized())
        pWindowData->SnapshotWindow();
    if (WinSqmIsOptedIn_CachedInDwm() && pWindowData && (pWindowData->m_flags2 & WD2_SQM_TRACKED))
        g_DwmWinSqmInstance.WindowMinimized();
    return hr;
}

// 0x7FF72FBD1B0 CWindowList::MouseLeaveWindow
HRESULT CWindowList::MouseLeaveWindow(const MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
        MilTrace(hr, 0xE07);
    else if (pWindowData && pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->NotifyMouseLeave();
    return hr;
}

// 0x7FF72FBCEE0 CWindowList::HitTestQuery
// HITTEST_UNHANDLED means "not handled": win32k then hit-tests the window itself (resize borders, client area).
HRESULT CWindowList::HitTestQuery(MILCMD_DWM_REDIRECTION_HITTESTQUERY *pMessage)
{
    CDwmLock lock;
    UINT hitTest = HITTEST_UNHANDLED;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xDDF);
        return hr;
    }
    if (pWindowData && pWindowData->m_pTopLevel)
    {
        bool fButtonDown = (pMessage->flags & 1) || pMessage->message == WM_LBUTTONDOWN ||
                           pMessage->message == WM_NCLBUTTONDOWN;
        pWindowData->m_pTopLevel->HitTestQuery(pMessage->pt, fButtonDown, pMessage->hitTestFlags, &hitTest);
    }
    pMessage->hitTest = hitTest;
    pMessage->fHandled = hitTest != HITTEST_UNHANDLED;
    return hr;
}

// 0x7FF72FBD86C CWindowList::GetTitleBarInfo
HRESULT CWindowList::GetTitleBarInfo(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE20);
    }
    else if (pWindowData && pWindowData->m_pTopLevel)
    {
        bool fHandled = false;
        pWindowData->m_pTopLevel->GetTitleBarInfo(&pMessage->info, &fHandled);
        *(bool *)&pMessage->fHandled = fHandled;
    }
    else
    {
        pMessage->fHandled = FALSE;
    }
    return hr;
}

// 0x7FF72FC4EB0 CWindowList::GetWindowAttribute
HRESULT CWindowList::GetWindowAttribute(MILCMD_DWM_WINDOWATTRIBUTE *pMessage)
{
    CDwmLock lock;
    HRESULT hr = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    switch (pMessage->attribute)
    {
    case DWMWA_CAPTION_BUTTON_BOUNDS:
        if (pMessage->cbData == sizeof(RECT))
            hr = GetCaptionButtonBounds(pMessage->hwnd, (RECT *)pMessage->data);
        break;
    case DWMWA_EXTENDED_FRAME_BOUNDS:
        if (pMessage->cbData == sizeof(RECT))
            hr = GetExtendedFrameBounds(pMessage->hwnd, (RECT *)pMessage->data);
        break;
    case 13:    // the NC adornment info (private)
        if (pMessage->cbData == sizeof(NCADORNMENT_INFO))
            hr = GetNcAdornmentInfoAttribute(pMessage->hwnd, (NCADORNMENT_INFO *)pMessage->data);
        break;
    default:
        hr = E_INVALIDARG;
        break;
    }
    return hr;
}

// 0x7FF72FBC8C4 CWindowList::SetWindowAttribute
// Only the theme attributes (attribute 11, a DWORD) are set here.
HRESULT CWindowList::SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pMessage)
{
    CDwmLock lock;
    HRESULT hr = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    if (pMessage->attribute == 11)
    {
        if (pMessage->cbData == sizeof(DWORD))
        {
            SetThemeAttributesAttribute(pMessage->hwnd, *(const DWORD *)pMessage->data);
            hr = S_OK;
        }
    }
    else
    {
        hr = E_INVALIDARG;
    }
    return hr;
}

// 0x7FF72FBC940 CWindowList::SetThemeAttributesAttribute
HRESULT CWindowList::SetThemeAttributesAttribute(HWND hwnd, ULONG attributes)
{
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9E3);
        return hr;
    }
    if (!pWindowData)
        return E_INVALIDARG;
    if (pWindowData->m_dwThemeAttributes != attributes)
    {
        pWindowData->m_dwThemeAttributes = attributes;
        pWindowData->OnWindowStyleUpdated();
    }
    return hr;
}

// 0x7FF72FC4F20 CWindowList::GetCaptionButtonBounds
// The caption buttons' box in window coordinates, from the caption metrics and the frame style: the widths are
// multiples of the caption height (close 2.33, maximize/minimize 1.29 or 1.38, help 1.38). Mirrored for RTL
// frames of windows without WS_EX_LAYOUTRTL.
HRESULT CWindowList::GetCaptionButtonBounds(HWND hwnd, RECT *prc)
{
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xA4C);
        return hr;
    }
    UINT style = pWindowData ? CTopLevelWindow::GetCurrentStyle(pWindowData, true) : 0;
    if (!pWindowData || !(style & 6))
        return E_INVALIDARG;

    int border = pWindowData->m_nBorderThicknessScaled;
    int inset = (style & 0x20) ? border + 2 : border - 2;
    const NONCLIENTMETRICSW &metrics = FrameMetrics::NonClient(pWindowData->m_dpi.dpiFrame);
    int captionHeight = (style & 2) ? metrics.iSmCaptionHeight : metrics.iCaptionHeight;
    float height = (float)captionHeight;
    int width = 0;
    if (style & 0x400)
        width = (int)floor((double)(height * 2.3333333f) + 0.5);
    if (style & 0x200)
        width += (int)floor((double)(height * 1.2857143f) + 0.5);
    if (style & 0x100)
        width += (int)floor((double)(height * ((style & 0x800) ? 1.2857143f : 1.3809524f)) + 0.5);
    if (style & 0x800)
        width += (int)floor((double)(height * 1.3809524f) + 0.5);

    prc->top = 0;
    prc->bottom = captionHeight + pWindowData->m_nBorderThicknessScaled;
    int cxWindow = pWindowData->m_rcWindow.right - pWindowData->m_rcWindow.left;
    if (cxWindow < 0)
        cxWindow = 0;
    int right = cxWindow - inset;
    prc->right = right;
    prc->left = right - width;
    if ((style & 0x20000) && !(pWindowData->m_dwExStyle & WS_EX_LAYOUTRTL))
    {
        prc->left = cxWindow - right;
        prc->right = prc->left + (width < 0 ? 0 : width);
    }
    return hr;
}

// 0x7FF72FDA748 CWindowList::GetNcAdornmentInfoAttribute
HRESULT CWindowList::GetNcAdornmentInfoAttribute(HWND hwnd, NCADORNMENT_INFO *pInfo)
{
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xA28);
        return hr;
    }
    if (!pWindowData)
        return E_INVALIDARG;
    if (pWindowData->m_pTopLevel && (pWindowData->m_flags0 & WD0_NCRENDERING) && pWindowData->IsVisible())
        return pWindowData->m_pTopLevel->NcAdornmentInfoQuery(pInfo);
    memset(&pInfo->rcElement, 0, sizeof(pInfo->rcElement));
    return hr;
}

// 0x7FF72FDA7E8 CWindowList::GetExtendedFrameBounds
// The visual rectangle without the outside (shadow) margins.
HRESULT CWindowList::GetExtendedFrameBounds(HWND hwnd, RECT *prc)
{
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xAB2);
        return hr;
    }
    if (!pWindowData)
        return E_INVALIDARG;

    *prc = pWindowData->m_rcVisual;
    MARGINS margins;
    if (pWindowData->m_pTopLevel)
        margins = pWindowData->m_pTopLevel->m_marOutside;
    else
        CTopLevelWindow::CalculateOutsideMargins(pWindowData,
                                                 (BYTE)CTopLevelWindow::GetCurrentStyle(pWindowData, true), &margins);
    prc->left += margins.cxLeftWidth;
    prc->top += margins.cyTopHeight;
    prc->right -= margins.cxRightWidth;
    prc->bottom -= margins.cyBottomHeight;
    return hr;
}

// 0x7FF72FDAD94 CWindowList::SetColorizationParameters
HRESULT CWindowList::SetColorizationParameters(const MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS *pMessage)
{
    CDwmLock lock;
    if (Desk()->m_startupFlags1 & DWM_POLICY_DISALLOW_COLORIZATION_COLOR_CHANGES)
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);

    const DWORD c_maxBalance = 120;
    auto clamp = [](DWORD value, DWORD max) { return value > max ? max : value; };
    CGlassColorizationParameters parameters;
    parameters.m_color = pMessage->color;
    parameters.m_afterglow = pMessage->afterglow;
    parameters.m_colorBalance = clamp(pMessage->colorBalance, c_maxBalance);
    parameters.m_afterglowBalance = clamp(pMessage->afterglowBalance, c_maxBalance);
    parameters.m_blurBalance = clamp(pMessage->blurBalance, c_maxBalance);
    if (Platform::IsWin7())
    {
        parameters.m_glassReflectionIntensity = clamp(pMessage->glassReflectionIntensity, c_maxBalance);
        parameters.m_opaqueBlend = pMessage->opaqueBlend;
        Desk()->ApplyColorizationParameters(&parameters, pMessage->fPersist != 0, false);
    }
    else
    {
        // PORT10, PROTOCOL: OpenDWM 1.6. Windows 10's callers send EnableWindowColorization and
        // ColorizationGlassAttribute (1) in these two: the reflections and the transparency stay as they are. Unless the
        // flag is set, the caller's dwmapi has saved the parameters for the calling user, so the signed-in user's saved
        // ones are read again: LogonUI and winlogon, as SYSTEM, set theirs. Applied and broadcast here, never saved.
        parameters.m_glassReflectionIntensity = Desk()->m_colorization.m_glassReflectionIntensity;
        parameters.m_opaqueBlend = Desk()->m_colorization.m_opaqueBlend;
        if (!pMessage->fPersist)
        {
            parameters = Desk()->m_colorization;
            DwmpReadColorizationParameters(parameters.AsArray());   // a missing value stays as it is
        }
        Desk()->ApplyColorizationParameters(&parameters, false, true);
    }
    for (LIST_ENTRY *pLink = m_listHead.Flink; pLink != &m_listHead; pLink = pLink->Flink)
        RecordFromLink(pLink)->OnColorizationUpdated();
    // PORT10: and DirectComposition's backdrops (docs/accent-plan.md section 9). Windows 7 has no DirectComposition.
    if (!Platform::IsWin7())
        Desk()->UpdateBackdropGlass();
    return S_OK;
}

// 0x7FF72FB5970 CWindowList::GetColorizationParameters
void CWindowList::GetColorizationParameters(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS *pMessage)
{
    CDwmLock lock;
    memcpy(pMessage->parameters, &Desk()->m_colorization, sizeof(pMessage->parameters));
}

// 0x7FF72FC3C3C CWindowList::GetGlobalState
HRESULT CWindowList::GetGlobalState(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE *pMessage)
{
    CDwmLock lock;
    if (pMessage->cb != 20)
        return E_INVALIDARG;
    if (pMessage->mask & 1)
        pMessage->fTransparencyAllowed = CDesktopManager::IsFeatureEnabled(DwmFeatureTransparency);
    if (pMessage->mask & 2)
        pMessage->fColorizationAllowed = !(Desk()->m_startupFlags1 & DWM_POLICY_DISALLOW_COLORIZATION_COLOR_CHANGES);
    if (pMessage->mask & 4)
        pMessage->compositionAssessment = Desk()->m_compositionAssessmentResult;
    return S_OK;
}

// 0x7FF72FC3CF4 CWindowList::ModeChange
HRESULT CWindowList::ModeChange()
{
    CDwmLock lock;
    return Desk()->ModeChangeImpl();
}

// 0x7FF72FB9C4C CWindowList::StartupBegin
// Startup hides the desktop (preference bit 0x10) unless something else already did.
HRESULT CWindowList::StartupBegin()
{
    CDwmLock lock;
    m_fStartupOwned = !(Desk()->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS);
    Desk()->m_startupFlags0 |= DWM_PREF_STARTUP_IN_PROGRESS;
    return S_OK;
}

// 0x7FF72FB6668 CWindowList::StartupEnd
HRESULT CWindowList::StartupEnd()
{
    CDwmLock lock;
    if (m_fStartupOwned)
        Desk()->m_startupFlags0 &= ~DWM_PREF_STARTUP_IN_PROGRESS;
    HRESULT hr = Desk()->EnableRenderTargetImpl(true);
    if (FAILED(hr))
        MilTrace(hr, 0xE73);
    return hr;
}

// 0x7FF72FDAF04 CWindowList::PostStartOrStopFlip3D
// The argument is ignored (always forwards false).
HRESULT CWindowList::PostStartOrStopFlip3D(bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    CDwmLock lock;
    HRESULT hr = Desk()->PostStartOrStopFlip3D(false);
    if (FAILED(hr))
        MilTrace(hr, 0x1003);
    return hr;
}

// 0x7FF72FBF9B4 CWindowList::PostActivateLivePreview
// Deactivating marks a minimized peek window (or its MDI owner): it is about to be restored without a transition.
HRESULT CWindowList::PostActivateLivePreview(const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwndPeek, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1025);
        return hr;
    }
    if (!pMessage->fActivate && pWindowData)
    {
        if (pWindowData->m_flags1 & WD1_FORCE_ICONIC)
        {
            CWindowData *pMDIOwner = pWindowData->GetMDIOwner();
            if (pMDIOwner)
                pWindowData = pMDIOwner;
        }
        if (pWindowData->IsMinimized())
            pWindowData->m_flags3 |= WD3_SKIP_RESTORE_TRANSITION;
    }
    hr = Desk()->PostActivateLivePreview(pMessage);
    if (FAILED(hr))
        MilTrace(hr, 0x103D);
    return hr;
}

// ---- Thumbnails -----------------------------------------------------------------------------------------

CThumbnailData *CWindowList::LookupThumbnail(LONGLONG id)
{
    CThumbnailData key;
    memset(&key, 0, sizeof(key));
    key.m_id.QuadPart = id;
    return (CThumbnailData *)RtlLookupElementGenericTable(&m_thumbnails, &key);
}

// 0x7FF72FC2AD8 CWindowList::IsBaseThumbnailDestinationReachable
// Whether m_pBaseThumbDest is pWindowData or shows (through thumbnails, transitively) in it.
bool CWindowList::IsBaseThumbnailDestinationReachable(CWindowData *pWindowData)
{
    if (pWindowData == m_pBaseThumbDest)
        return true;
    bool fReachable = false;
    for (UINT i = 0; i < pWindowData->m_thumbsOut.GetCount() && !fReachable; i++)
        fReachable = IsBaseThumbnailDestinationReachable(pWindowData->m_thumbsOut[i]->m_pSourceWindow);
    return fReachable;
}

// Inlined in RegisterThumbnail. Lists a new thumbnail in its two windows, and shows it in the destination.
HRESULT CWindowList::AttachThumbnail(CThumbnailData *pThumbnail)
{
    CWindowData *pDestination = pThumbnail->m_pDestWindow;
    HRESULT hr = AppendChecked(pDestination->m_thumbsOut, pThumbnail);
    if (FAILED(hr))
    {
        MilTrace(hr, 2200);
        return hr;
    }
    hr = AppendChecked(pThumbnail->m_pSourceWindow->m_thumbsIn, pThumbnail);
    if (FAILED(hr))
    {
        MilTrace(hr, 2201);
        return hr;
    }
    if (!pDestination->m_pTopLevel)
        return hr;

    hr = pThumbnail->EnsureThumbnailVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 2210);
        return hr;
    }
    hr = pDestination->m_pTopLevel->OnThumbnailAdded(pThumbnail->m_pVisual);
    if (FAILED(hr))
        MilTrace(hr, 2212);
    return hr;
}

// 0x7FF72FC3114 CWindowList::RegisterThumbnail
// The destination must belong to the caller, a same-process flag needs the caller to be dwm.exe, and a
// thumbnail may not (indirectly) show its own destination.
HRESULT CWindowList::RegisterThumbnail(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL *pMessage)
{
    CDwmLock lock;
    CWindowData *pDestination = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwndDestination, &pDestination);
    if (FAILED(hr))
    {
        MilTrace(hr, 2155);
        return hr;
    }
    CWindowData *pSource = nullptr;
    hr = GetSyncedWindowDataByHwnd(pMessage->hwndSource, &pSource);
    if (FAILED(hr))
    {
        MilTrace(hr, 2161);
        return hr;
    }

    DWORD dwOwnerProcessId = 0;
    if (!pDestination || !pSource || !GetWindowThreadProcessId(pDestination->m_hwnd, &dwOwnerProcessId)
        || dwProcessId != dwOwnerProcessId || (pMessage->fSourceFlag && dwProcessId != GetCurrentProcessId()))
        return E_INVALIDARG;
    m_pBaseThumbDest = pDestination;
    bool fCycle = IsBaseThumbnailDestinationReachable(pSource);
    m_pBaseThumbDest = nullptr;
    if (fCycle)
        return E_INVALIDARG;

    CThumbnailData element;
    memset(&element, 0, sizeof(element));
    element.m_id = pMessage->id;
    element.m_pDestWindow = pDestination;
    element.m_pSourceWindow = pSource;
    element.m_fSourceFlag = pMessage->fSourceFlag != 0;
    element.m_fNotify = pMessage->fNotify != 0;
    BOOLEAN fNew = FALSE;
    CThumbnailData *pThumbnail =
        (CThumbnailData *)RtlInsertElementGenericTable(&m_thumbnails, &element, sizeof(element), &fNew);
    if (!pThumbnail)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 2195);
        return hr;
    }
    // BUG FIX (udwm.md §16.8): the original takes the existing element for a repeated id and lists it in both
    // windows a second time; unregistering removes one entry each, leaving pointers to the freed element.
    if (!fNew)
        return E_INVALIDARG;

    // BUG FIX (udwm.md §16.8): when a step from here on fails, the original leaves the thumbnail registered: the caller has
    // no thumbnail, but its id stays taken and the two windows keep the record.
    hr = AttachThumbnail(pThumbnail);
    if (FAILED(hr))
        UnregisterThumbnail(pThumbnail);
    return hr;
}

// PORT10: OpenDWM's slot (dwmredir.h; docs/dcomp-plan.md D5a; 10240 udwm CWindowList::RegisterSharedThumbnailVisual
// 0x18002BF40). A thumbnail of hwndSource that hwndDestination's application shows in its DirectComposition tree, through
// the visual it shares with the DWM (dwmapi's DwmpCreateSharedThumbnailVisual). It is a thumbnail like a
// DwmRegisterThumbnail one, with the same record, visual and id (the application updates and unregisters it with
// DwmUpdateThumbnailProperties and DwmUnregisterThumbnail), but its visual hangs under the shared visual instead of in
// the destination window (m_fShared). hVisual is closed here unless dwmcore took it.
HRESULT CWindowList::RegisterSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                                   const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id,
                                                   HANDLE hVisual)
{
    CDwmLock lock;
    HRESULT hr = E_NOTIMPL;     // 10240's desktop thumbnails (CDesktopThumbnail, its dwmapi's flag 1) are not kept
    if (!fDesktop)
        hr = AddSharedThumbnail(hwndDestination, hwndSource, fNotify, properties, id, &hVisual);
    if (hVisual)
        CloseHandle(hVisual);
    return hr;
}

// PORT10: as 10240's (above): the destination and the source must be windows, the thumbnail may not show its own
// destination, and the id must be new. 10240 adds no check of the process, as the kernel sends it; the destination must
// still belong to the process the id names, which the application's later messages are checked against (dwmapi gives its
// own window and its own process id). *phVisual is null once dwmcore has it.
HRESULT CWindowList::AddSharedThumbnail(HWND hwndDestination, HWND hwndSource, BOOL fNotify,
                                        const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id,
                                        HANDLE *phVisual)
{
    CWindowData *pDestination = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwndDestination, &pDestination);
    if (FAILED(hr))
    {
        MilTrace(hr, 40004);
        return hr;
    }
    CWindowData *pSource = nullptr;
    hr = GetSyncedWindowDataByHwnd(hwndSource, &pSource);
    if (FAILED(hr))
    {
        MilTrace(hr, 40005);
        return hr;
    }
    DWORD dwOwnerProcessId = 0;
    if (!pDestination || !pSource || !GetWindowThreadProcessId(pDestination->m_hwnd, &dwOwnerProcessId) ||
        dwOwnerProcessId != (DWORD)id.HighPart)
        return E_INVALIDARG;
    m_pBaseThumbDest = pDestination;
    bool fCycle = IsBaseThumbnailDestinationReachable(pSource);
    m_pBaseThumbDest = nullptr;
    if (fCycle)
        return E_INVALIDARG;

    CThumbnailData element;
    memset(&element, 0, sizeof(element));
    element.m_id = id;
    element.m_pDestWindow = pDestination;
    element.m_pSourceWindow = pSource;
    element.m_fNotify = fNotify != 0;
    element.m_fShared = 1;
    BOOLEAN fNew = FALSE;
    CThumbnailData *pThumbnail =
        (CThumbnailData *)RtlInsertElementGenericTable(&m_thumbnails, &element, sizeof(element), &fNew);
    if (!pThumbnail)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 40006);
        return hr;
    }
    if (!fNew)
        return E_INVALIDARG;

    hr = AppendChecked(pDestination->m_thumbsOut, pThumbnail);
    if (SUCCEEDED(hr))
        hr = AppendChecked(pSource->m_thumbsIn, pThumbnail);
    if (SUCCEEDED(hr))
        hr = AppendChecked(m_sharedThumbnails, pThumbnail);
    if (SUCCEEDED(hr))
        hr = pThumbnail->EnsureThumbnailVisual();
    if (SUCCEEDED(hr))
        hr = pThumbnail->UpdateProperties(&properties);
    if (SUCCEEDED(hr))
        hr = pThumbnail->AttachToSharedVisual(*phVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 40007);
        UnregisterThumbnail(pThumbnail);
        return hr;
    }
    *phVisual = nullptr;
    return hr;
}

// PORT10: not in the original (docs/dcomp-plan.md D5a). A shared thumbnail's visual has no parent in udwm's tree, so the
// scene's walk from the root does not reach it: the scene renders each as a root of its own. 10240's udwm renders them from
// the destination window's validation (CTopLevelWindow::UpdateDCompVisuals 0x18001EBA0) and routes their dirtiness there;
// ours renders them with the scene, whatever the destination window's state.
HRESULT CWindowList::RenderSharedThumbnails()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_sharedThumbnails.GetCount() && SUCCEEDED(hr); i++)
    {
        CThumbnailVisual *pVisual = m_sharedThumbnails[i]->m_pVisual;
        if (pVisual)
            hr = pVisual->RenderRecursive();
    }
    for (UINT i = 0; i < m_virtualDesktops.GetCount() && SUCCEEDED(hr); i++)
        hr = m_virtualDesktops[i]->Render();      // PORT10: D5b's, the same way
    if (FAILED(hr))
        MilTrace(hr, 40003);
    return hr;
}

// PORT10: OpenDWM's slot (dwmredir.h; docs/dcomp-plan.md D5b; 10240 udwm CWindowList::RegisterSharedVirtualDesktopVisual
// 0x180079460). A virtual desktop of the destination window's desktop, under the visual its application shares with the
// DWM (dwmapi's DwmpCreateSharedVirtualDesktopVisual): empty until the application's first update. As a shared
// thumbnail's (AddSharedThumbnail): the destination must be a window of the process the id names, and the id new.
// hVisual is closed here unless dwmcore took it.
HRESULT CWindowList::RegisterSharedVirtualDesktopVisual(HWND hwndDestination, LARGE_INTEGER id, HANDLE hVisual)
{
    CDwmLock lock;
    CWindowData *pDestination = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(hwndDestination, &pDestination);
    DWORD dwOwnerProcessId = 0;
    if (SUCCEEDED(hr) && (!pDestination || !GetWindowThreadProcessId(pDestination->m_hwnd, &dwOwnerProcessId) ||
                          dwOwnerProcessId != (DWORD)id.HighPart || LookupThumbnail(id.QuadPart) ||
                          FindVirtualDesktop(id.QuadPart)))
        hr = E_INVALIDARG;
    CVirtualDesktopThumbnail *pDesktop = nullptr;
    if (SUCCEEDED(hr))
        hr = CVirtualDesktopThumbnail::Create(id, pDestination, &pDesktop);
    if (SUCCEEDED(hr))
    {
        hr = m_virtualDesktops.Add(pDesktop);
        if (FAILED(hr))
            delete pDesktop;
    }
    if (SUCCEEDED(hr))
    {
        hr = pDesktop->AttachToSharedVisual(hVisual);
        if (SUCCEEDED(hr))
            hVisual = nullptr;
        else
            RemoveVirtualDesktop(pDesktop);
    }
    if (FAILED(hr))
        MilTrace(hr, 40030);
    if (hVisual)
        CloseHandle(hVisual);
    return hr;
}

// PROTOCOL: OpenDWM 1.1's 0x4F000016, 10240's UpdateSharedVirtualDesktopVisual (udwm 0x18007A130): which windows a virtual
// desktop thumbnail shows (the request's section: cIncluded windows, then cExcluded), the screen's part and the size. As
// 10240's: the id must be the sender's virtual desktop, the size not 0 and the section large enough. A window udwm does not
// know is left out of its list (10240 also asks win32k, DwmValidateWindow).
HRESULT CWindowList::UpdateSharedVirtualDesktopVisual(DWORD dwProcessId,
                                                      const MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL *pMessage,
                                                      const _REMOTE_PORT_VIEW *pView)
{
    CDwmLock lock;
    CVirtualDesktopThumbnail *pDesktop = FindVirtualDesktop(pMessage->id.QuadPart);
    if (!pDesktop || dwProcessId != (DWORD)pMessage->id.HighPart || pMessage->cx == 0.0 || pMessage->cy == 0.0)
        return E_INVALIDARG;
    const ULONGLONG cWindows = (ULONGLONG)pMessage->cIncluded + pMessage->cExcluded;
    if (cWindows && (!pView || !pView->ViewBase || pView->ViewSize < 8 * cWindows))
        return E_INVALIDARG;

    DynArray<CWindowData *> windows;    // the included ones udwm knows, then the excluded ones
    UINT cIncluded = 0;
    HRESULT hr = S_OK;
    const ULONGLONG *pullView = cWindows ? static_cast<const ULONGLONG *>(pView->ViewBase) : nullptr;
    for (UINT i = 0; i < cWindows && SUCCEEDED(hr); i++)
    {
        CWindowData *pWindowData = nullptr;
        hr = GetSyncedWindowDataByHwnd(reinterpret_cast<HWND>(static_cast<ULONG_PTR>(pullView[i])), &pWindowData);
        if (SUCCEEDED(hr) && pWindowData)
        {
            hr = windows.Add(pWindowData);
            if (i < pMessage->cIncluded)
                cIncluded++;
        }
    }
    if (SUCCEEDED(hr))
    {
        const SIZE size = { (int)pMessage->cx, (int)pMessage->cy };
        hr = pDesktop->Update(windows.GetData(), cIncluded, windows.GetData() + cIncluded, windows.GetCount() - cIncluded,
                              pMessage->rcSource, size, &m_listHead);
    }
    if (FAILED(hr))
        MilTrace(hr, 40031);
    return hr;
}

CVirtualDesktopThumbnail *CWindowList::FindVirtualDesktop(LONGLONG id)
{
    for (UINT i = 0; i < m_virtualDesktops.GetCount(); i++)
    {
        if (m_virtualDesktops[i]->m_id.QuadPart == id)
            return m_virtualDesktops[i];
    }
    return nullptr;
}

// Out of its shared visual, then gone.
void CWindowList::RemoveVirtualDesktop(CVirtualDesktopThumbnail *pDesktop)
{
    pDesktop->DetachFromSharedVisual();
    m_virtualDesktops.Remove(pDesktop);
    delete pDesktop;
}

// 0x7FF72FC1E2C CWindowList::UnregisterThumbnail
// The id's high DWORD is the registering process.
// PORT10: or a virtual desktop thumbnail's (docs/dcomp-plan.md D5b), which 10240 keeps with the others.
HRESULT CWindowList::UnregisterThumbnail(DWORD dwProcessId, const MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL *pMessage)
{
    CDwmLock lock;
    CThumbnailData *pThumbnail = LookupThumbnail(pMessage->id.QuadPart);
    if (!pThumbnail)
    {
        CVirtualDesktopThumbnail *pDesktop = FindVirtualDesktop(pMessage->id.QuadPart);
        if (!pDesktop || dwProcessId != (DWORD)pMessage->id.HighPart)
            return E_INVALIDARG;
        RemoveVirtualDesktop(pDesktop);
        return S_OK;
    }
    if (dwProcessId != (DWORD)pMessage->id.HighPart)
        return E_INVALIDARG;
    return UnregisterThumbnail(pThumbnail);
}

// 0x7FF72FC1EE4 CWindowList::UnregisterThumbnail
// PORT10: a shared thumbnail leaves its shared visual instead of its destination window (10240's 0x18002A574).
HRESULT CWindowList::UnregisterThumbnail(CThumbnailData *pThumbnail)
{
    HRESULT hr = S_OK;
    CTopLevelWindow *pTopLevel = pThumbnail->m_pDestWindow->m_pTopLevel;
    if (pThumbnail->m_fShared)
    {
        if (pThumbnail->m_pVisual)
            pThumbnail->DetachFromSharedVisual();
        m_sharedThumbnails.Remove(pThumbnail);
    }
    else if (pTopLevel && pThumbnail->m_pVisual)
    {
        hr = pTopLevel->OnThumbnailRemoved(pThumbnail->m_pVisual);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD77);
            return hr;
        }
    }
    pThumbnail->m_pDestWindow->m_thumbsOut.Remove(pThumbnail);
    pThumbnail->m_pSourceWindow->m_thumbsIn.Remove(pThumbnail);
    ReleaseInterface(pThumbnail->m_pVisual);
    RtlDeleteElementGenericTable(&m_thumbnails, pThumbnail);
    return hr;
}

// 0x7FF72FB3FA0 CWindowList::UpdateThumbnailProperties
HRESULT CWindowList::UpdateThumbnailProperties(DWORD dwProcessId,
                                               MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES *pMessage)
{
    CDwmLock lock;
    CThumbnailData *pThumbnail = LookupThumbnail(pMessage->id.QuadPart);
    // PORT10: a virtual desktop thumbnail's (docs/dcomp-plan.md D5b) takes its visibility and opacity.
    CVirtualDesktopThumbnail *pDesktop = pThumbnail ? nullptr : FindVirtualDesktop(pMessage->id.QuadPart);
    if ((!pThumbnail && !pDesktop) || dwProcessId != (DWORD)pMessage->id.HighPart)
        return E_INVALIDARG;

    DWM_THUMBNAIL_PROPERTIES properties;
    properties.dwFlags = pMessage->properties.dwFlags;
    properties.rcDestination = pMessage->properties.rcDestination;
    properties.rcSource = pMessage->properties.rcSource;
    properties.opacity = pMessage->properties.opacity;
    properties.fVisible = pMessage->properties.fVisible;
    properties.fSourceClientAreaOnly = pMessage->properties.fSourceClientAreaOnly;
    HRESULT hr = pThumbnail ? pThumbnail->UpdateProperties(&properties) : pDesktop->UpdateProperties(properties);
    if (FAILED(hr))
        MilTrace(hr, 0x8E3);
    return hr;
}

// 0x7FF72FC3924 CWindowList::QueryThumbnailSourceSize
HRESULT CWindowList::QueryThumbnailSourceSize(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE *pMessage)
{
    CDwmLock lock;
    CThumbnailData *pThumbnail = LookupThumbnail(pMessage->id.QuadPart);
    if (!pThumbnail || dwProcessId != (DWORD)pMessage->id.HighPart)
        return E_INVALIDARG;

    HRESULT hr = pThumbnail->EnsureThumbnailVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x8FF);
        return hr;
    }
    CSecondaryWindowRepresentation *pSWR = nullptr;
    hr = pThumbnail->m_pVisual->EnsureSecondaryWindowRepresentation(&pSWR);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x900);
        return hr;
    }
    RECT rc = pSWR->GetRelativeWindowRect();
    int cx = rc.right - rc.left;
    int cy = rc.bottom - rc.top;
    pMessage->size.cx = cx < 0 ? 0 : cx;
    pMessage->size.cy = cy < 0 ? 0 : cy;
    return hr;
}

// PROTOCOL: OpenDWM 1.1's 0x4F000014, 10240's QueryWindowThumbnailSourceSize (udwm 0x18003CF6C): the size a thumbnail of
// the window shows at scale 1, as QueryThumbnailSourceSize answers once the thumbnail exists. 10240's shell asks before it
// makes each shared thumbnail (docs/dcomp-plan.md D5a). As 10240's: a representation of the window made for the question,
// with the flags a thumbnail's would have (its client area only, or the window without its shadow), and no check of the
// asking process. A window udwm does not know is E_INVALIDARG.
HRESULT CWindowList::QueryWindowThumbnailSourceSize(MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE *pMessage)
{
    CDwmLock lock;
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE16);
        return hr;
    }
    if (!pWindowData)
        return E_INVALIDARG;

    // The representation's listener hears nothing worth acting on: it lives for this call only.
    static ISecondaryWindowRepresentationChangedListener s_listener;
    UINT flags = SWRUsage::NotifyRootVisual;
    if (pMessage->fSourceClientAreaOnly)
        flags |= SWRUsage::ClientAreaOnly;
    CSecondaryWindowRepresentation *pSWR = nullptr;
    hr = CSecondaryWindowRepresentation::Create(flags, &s_listener, pWindowData, &pSWR);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE26);
        return hr;
    }
    RECT rc = pSWR->GetRelativeWindowRect();
    int cx = rc.right - rc.left;
    int cy = rc.bottom - rc.top;
    pMessage->size.cx = cx < 0 ? 0 : cx;
    pMessage->size.cy = cy < 0 ? 0 : cy;
    pSWR->Release();
    return hr;
}

// 0x7FF72FDA324 CWindowList::QueryThumbnailType
HRESULT CWindowList::QueryThumbnailType(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE *pMessage)
{
    CDwmLock lock;
    CThumbnailData *pThumbnail = LookupThumbnail(pMessage->id.QuadPart);
    if (!pThumbnail || dwProcessId != (DWORD)pMessage->id.HighPart)
        return E_INVALIDARG;

    HRESULT hr = pThumbnail->EnsureThumbnailVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x921);
        return hr;
    }
    CSecondaryWindowRepresentation *pSWR = nullptr;
    hr = pThumbnail->m_pVisual->EnsureSecondaryWindowRepresentation(&pSWR);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x922);
        return hr;
    }
    pMessage->type = pSWR->GetThumbnailType();
    return hr;
}

// 0x7FF72FB0878 CWindowList::UpdateThumbnailsForNewWindow
// A window shown for the first time gets the visuals of the thumbnails it displays; thumbnails of it re-read
// their source (CThumbnailVisual dirty bit 0x1000).
HRESULT CWindowList::UpdateThumbnailsForNewWindow(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < pWindowData->m_thumbsOut.GetCount(); i++)
    {
        CThumbnailData *pThumbnail = pWindowData->m_thumbsOut[i];
        if (pThumbnail->m_fShared)
            continue;       // PORT10: not in the window (10240's 0x18002A424)
        hr = pThumbnail->EnsureThumbnailVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xDBA);
            return hr;
        }
        hr = pWindowData->m_pTopLevel->OnThumbnailAdded(pThumbnail->m_pVisual);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xDBC);
            return hr;
        }
    }
    for (UINT i = 0; i < pWindowData->m_thumbsIn.GetCount(); i++)
    {
        CThumbnailVisual *pVisual = pWindowData->m_thumbsIn[i]->m_pVisual;
        if (pVisual)
            pVisual->SetDirtyFlags(0x1000);
    }
    return hr;
}

// ---- Iconic bitmaps -------------------------------------------------------------------------------------

// 0x7FF72FDA440 CWindowList::SetIconicThumbnail
// The bitmap is in the client's shared section (the port view).
HRESULT CWindowList::SetIconicThumbnail(DWORD dwProcessId, const MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL *pMessage,
                                        const _REMOTE_PORT_VIEW *pView)
{
    CDwmLock lock;
    EtwHwndEvent(UdwmProcessSetIconicThumbnail_Start, pMessage->hwnd);
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x958);
        return hr;
    }
    if (pWindowData)
        hr = Desk()->m_pIconicRegistry->BitmapReceived(pWindowData, dwProcessId, pMessage->cx, pMessage->cy,
                                                       pView->ViewBase, pView->ViewSize, pMessage->flags);
    EtwHwndEvent(UdwmProcessSetIconicThumbnail_Stop, pMessage->hwnd);
    return hr;
}

// 0x7FF72FDA5BC CWindowList::SetIconicLivePreviewBitmap
HRESULT CWindowList::SetIconicLivePreviewBitmap(DWORD dwProcessId,
                                                const MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP *pMessage,
                                                const _REMOTE_PORT_VIEW *pView)
{
    CDwmLock lock;
    EtwHwndEvent(UdwmProcessSetIconicLivePreviewBitmap_Start, pMessage->hwnd);
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x982);
        return hr;
    }
    if (pWindowData)
        hr = Desk()->m_pIconicRegistry->LivePreviewBitmapReceived(pWindowData, dwProcessId, pMessage->cx,
                                                                  pMessage->cy, &pMessage->ptOffset, pView->ViewBase,
                                                                  pView->ViewSize, pMessage->flags);
    EtwHwndEvent(UdwmProcessSetIconicLivePreviewBitmap_Stop, pMessage->hwnd);
    return hr;
}

// 0x7FF72FC4A00 CWindowList::InvalidateIconicBitmaps
HRESULT CWindowList::InvalidateIconicBitmaps(DWORD dwProcessId,
                                             const MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS *pMessage)
{
    CDwmLock lock;
    EtwHwndEvent(UdwmProcessInvalidateIconicBitmaps_Start, pMessage->hwnd);
    CWindowData *pWindowData = nullptr;
    HRESULT hr = GetSyncedWindowDataByHwnd(pMessage->hwnd, &pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9AC);
        return hr;
    }
    if (pWindowData)
        hr = Desk()->m_pIconicRegistry->InvalidateBitmaps(pWindowData, dwProcessId);
    EtwHwndEvent(UdwmProcessInvalidateIconicBitmaps_Stop, pMessage->hwnd);
    return hr;
}

// ---- Window arrangement (Aero Snap) ---------------------------------------------------------------------

// 0x7FF72FDAF60 CWindowList::EnsureWindowArrangementTransition
HRESULT CWindowList::EnsureWindowArrangementTransition()
{
    if (m_pArrangement)
        return S_OK;
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CWindowArrangementTransition));
    m_pArrangement = pv ? new (pv) CWindowArrangementTransition() : nullptr;
    if (!m_pArrangement)
    {
        MilTrace(E_OUTOFMEMORY, 0x10A3);
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

// 0x7FF72FDAFD8 CWindowList::OnWindowArrangementStart
HRESULT CWindowList::OnWindowArrangementStart(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    CDwmLock lock;
    HRESULT hr = EnsureWindowArrangementTransition();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x10B0);
        return hr;
    }
    hr = m_pArrangement->OnWindowArrangementStart(pMessage);
    if (FAILED(hr))
        MilTrace(hr, 0x10B1);
    return hr;
}

// 0x7FF72FDB064 CWindowList::OnWindowArrangementContinue
HRESULT CWindowList::OnWindowArrangementContinue(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    CDwmLock lock;
    HRESULT hr = EnsureWindowArrangementTransition();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x10BD);
        return hr;
    }
    hr = m_pArrangement->OnWindowArrangementContinue(pMessage);
    if (FAILED(hr))
        MilTrace(hr, 0x10BE);
    return hr;
}

// 0x7FF72FDB0F0 CWindowList::OnWindowArrangementEnd
HRESULT CWindowList::OnWindowArrangementEnd(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage)
{
    CDwmLock lock;
    HRESULT hr = EnsureWindowArrangementTransition();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x10CA);
        return hr;
    }
    hr = m_pArrangement->OnWindowArrangementEnd(pMessage);
    if (FAILED(hr))
        MilTrace(hr, 0x10CB);
    return hr;
}

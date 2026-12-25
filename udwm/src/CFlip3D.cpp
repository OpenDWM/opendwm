#include "CFlip3D.h"
#include "CDesktopManager.h"
#include "CDrawScene3DInstruction.h"
#include "CDwmWinSqm.h"
#include "CLivePreview.h"
#include "CRectangleInstruction.h"
#include "CResource.h"
#include "CTopLevelWindow3D.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Flip3DWindow.h"
#include "Globals.h"
#include "ResourceHelper.h"
#include "UdwmEtw.h"

#include <math.h>

typedef CGenericTableMap<CWindowData *, Flip3DWindow> Flip3DWindowTable;

#pragma pack(push, 4)

struct MILCMD_SCENE3D                   // 122
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilPointAndSizeD Viewport;          // +0x08
    HMIL_RESOURCE hModel;               // +0x28
    HMIL_RESOURCE hCamera;              // +0x2C
    HMIL_RESOURCE hReserved;            // +0x30
};
static_assert(sizeof(MILCMD_SCENE3D) == 0x34, "MILCMD_SCENE3D");

struct MILCMD_MATRIXCAMERA              // 123
{
    UINT Type;
    HMIL_RESOURCE Handle;
    D2DMatrix ViewMatrix;               // +0x08
    D2DMatrix ProjectionMatrix;         // +0x48
    HMIL_RESOURCE hTransform;           // +0x88
};
static_assert(sizeof(MILCMD_MATRIXCAMERA) == 0x8C, "MILCMD_MATRIXCAMERA");

struct MILCMD_MODEL3DGROUP              // 124, followed by the children's handles
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hTransform;
    UINT cbChildren;
};
static_assert(sizeof(MILCMD_MODEL3DGROUP) == 0x10, "MILCMD_MODEL3DGROUP");

#pragma pack(pop)

// 0x7FF72FEA1F8: the enter and exit duration.
static const double c_enterExitDuration = 0.25;
// 0x7FF72FEA488: one rotation step (and the fastest repeated step).
static const double c_rotateStepDuration = 0.175;
// 0x7FF72FEA490: a repeated rotation's total duration, shared by its steps.
static const double c_rotateBudget = 0.75;
// 0x7FF72FE4550: the desktop's darkening.
static const D3DCOLORVALUE c_washColor = { 0.0f, 0.0f, 0.0f, 1.0f };

// The ETW ids of the two timelines (UdwmAnimation_Start / _Stop).
const UINT c_etwEnterExitTimeline = 5;
const UINT c_etwRotateTimeline = 6;

// Shell_TrayWnd's message to show the desktop (the desktop chosen in Flip3D).
const UINT c_msgTrayShowDesktop = 0x579;

// 0x7FF72FE46D8: failures entering the view that are not reported (as for the input hooks).
static const LONG c_rgIgnoreEnter[] = { WGXERR_WIN32ERROR, E_HANDLE };
#define TRACE_ENTER(hr, line) MilInstrumentationCheckHR(5, c_rgIgnoreEnter, ARRAYSIZE(c_rgIgnoreEnter), (hr), (line))

// ---- Creation ------------------------------------------------------------------------------------------

// 0x7FF72FB68B0 CFlip3D::CFlip3D
CFlip3D::CFlip3D()
{
    Flip3DWindowTable::Initialize(&m_windowTable);
    m_windows.Flink = &m_windows;
    m_windows.Blink = &m_windows;
    D2DMatrixIdentity(&m_matEyeToWorld);
    D2DMatrixIdentity(&m_matProjection);
    D2DMatrixIdentity(&m_matView);
    m_cMaxVisible = 10;
}

// 0x7FF72FB693C CFlip3D::Initialize
HRESULT CFlip3D::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x177);
        return hr;
    }
    DisablePrefiltering();
    DisableAnisotropicFiltering();
    DisableTrilinearFiltering();
    SetInterpolationMode(6);
    return hr;
}

// 0x7FF72FC02F0 CFlip3D::~CFlip3D
CFlip3D::~CFlip3D()
{
    ImmediateExitView();
    for (;;)
    {
        void *pRestartKey = nullptr;
        Flip3DWindow *pWindow = (Flip3DWindow *)RtlEnumerateGenericTableWithoutSplaying(&m_windowTable, &pRestartKey);
        if (!pWindow)
            break;
        pWindow->~Flip3DWindow();
        RtlDeleteElementGenericTable(&m_windowTable, pWindow);
    }
}

// The element for a window, or NULL (the inlined lookup with a temporary key).
Flip3DWindow *CFlip3D::LookupWindow(CWindowData *pWindowData)
{
    Flip3DWindow key;
    key.m_pWindowData = pWindowData;
    return (Flip3DWindow *)RtlLookupElementGenericTable(&m_windowTable, &key);
}

// ---- Entering and leaving ------------------------------------------------------------------------------

// 0x7FF72FD2634 CFlip3D::EnterView
// Not with Flip3D turned off by policy or licensing.
HRESULT CFlip3D::EnterView(bool fSticky)
{
    if ((Desk()->m_startupFlags1 & DWM_POLICY_DISALLOW_FLIP3D) || !CDesktopManager::IsFeatureEnabled(DwmFeatureFlip3D))
        return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    return EnterViewEncrypted(fSticky);
}

// 0x7FF72FD268C CFlip3D::EnterViewEncrypted
// Needs two windows. Adds every qualifying window (top to bottom, each behind the ones before), hides the
// windows, and starts the enter animation. Returns 1 (S_FALSE) after tearing the view down on a failure.
HRESULT CFlip3D::EnterViewEncrypted(bool fSticky)
{
    HRESULT hr = S_OK;
    if (m_state)
        return hr;
    CDesktopManager *pDesk = Desk();
    m_rcVirtualScreen.left = pDesk->m_vsLeft;
    m_rcVirtualScreen.right = pDesk->m_vsLeft + pDesk->m_vsWidth;
    m_rcVirtualScreen.top = pDesk->m_vsTop;
    m_rcVirtualScreen.bottom = pDesk->m_vsTop + pDesk->m_vsHeight;

    LIST_ENTRY *pHead = &pDesk->m_pWindowList->m_listHead;
    UINT cQualifying = 0;
    LIST_ENTRY *pLink = pHead->Blink;
    for (;;)
    {
        if (pLink == pHead)
            return hr;
        if (QualifiesForView((CWindowData *)pLink) && ++cQualifying >= 2)
            break;
        pLink = pLink->Blink;
    }

    if (FAILED(hr = UpdateMonitorRect()))
    {
        TRACE_ENTER(hr, 0x2D9);
        goto Cleanup;
    }
    if (!m_pParent)
    {
        if (FAILED(hr = pDesk->m_pSceneRootVisual->AddChild(this, true)))
        {
            TRACE_ENTER(hr, 0x2DD);
            goto Cleanup;
        }
        for (pLink = pHead->Blink; pLink != pHead; pLink = pLink->Blink)
        {
            CWindowData *pWindowData = (CWindowData *)pLink;
            if (QualifiesForView(pWindowData))
            {
                if (FAILED(hr = AddNewWindowToBack(pWindowData)))
                {
                    TRACE_ENTER(hr, 0x2EC);
                    goto Cleanup;
                }
            }
            else if (ShouldBeHidden(pWindowData))
            {
                if (FAILED(hr = HideWindow(pWindowData)))
                {
                    TRACE_ENTER(hr, 0x2F0);
                    goto Cleanup;
                }
            }
        }
        m_pHomeWindow = GetFrontWindow();
        SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
    }

    if (FAILED(hr = ActivateTimeline(&m_pEnterExitTimeline, c_enterExitDuration, 0.0f,
                                     CLivePreview::ms_opacityGlassSheet, 0)))
    {
        TRACE_ENTER(hr, 0x2F9);
        goto Cleanup;
    }
    SetDirtyFlags(FLIP3D_DIRTY_CAMERA | FLIP3D_DIRTY_MODELS);
    InitializeModelAndCamera();
    if (FAILED(hr = CVisual::Create(m_pVisualRes->GetChannel(), &m_pBackgroundVisual)))
    {
        TRACE_ENTER(hr, 0x303);
        goto Cleanup;
    }
    if (FAILED(hr = CVisual::Create(m_pVisualRes->GetChannel(), &m_pSceneVisual)))
    {
        TRACE_ENTER(hr, 0x304);
        goto Cleanup;
    }
    if (FAILED(hr = AddChild(m_pBackgroundVisual, true)))
    {
        TRACE_ENTER(hr, 0x306);
        goto Cleanup;
    }
    if (FAILED(hr = AddChild(m_pSceneVisual, true)))
    {
        TRACE_ENTER(hr, 0x307);
        goto Cleanup;
    }
    m_flags = (fSticky ? FLIP3D_STICKY : 0) | (m_flags & ~(FLIP3D_STICKY | FLIP3D_WINKEY_LAST));
    if (FAILED(hr = CDesktopManager::EnableGlobalInputHooks(true)))
    {
        TRACE_ENTER(hr, 0x30F);
        goto Cleanup;
    }
    {
        bool fRTL = IsBiDiLocalizedSystemEx(nullptr);
        if (!fRTL)
            fRTL = (GetWindowLongW(pDesk->m_hwndFlip3DHook, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
        SetRTLMirror(fRTL);
    }
    MoveAllEnabledWindowsAboveFlip3D();
    CTopLevelWindow3D::SetHighSchedulerPriority(true);
    if (WinSqmIsOptedIn_CachedInDwm())
        g_DwmWinSqmInstance.Flip3dInvoked();
    m_state = Flip3DEntering;

Cleanup:
    if (hr)
    {
        ImmediateExitView();
        return S_FALSE;
    }
    return hr;
}

// 0x7FF72FD29CC CFlip3D::BeginExitView
HRESULT CFlip3D::BeginExitView()
{
    HRESULT hr = S_OK;
    if (m_state && m_state != Flip3DExiting && m_state != Flip3DSelecting)
    {
        DeactivateTimeline(&m_pEnterExitTimeline);
        hr = ActivateTimeline(&m_pEnterExitTimeline, c_enterExitDuration, 1.0f, 0.0f, 0);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x346);
        }
        else
        {
            m_state = Flip3DExiting;
            SetDirtyFlags(FLIP3D_DIRTY_CAMERA | FLIP3D_DIRTY_MODELS);
            NotifyWinEvent(EVENT_SYSTEM_SWITCHEND, Desk()->m_hwndFlip3DHook, OBJID_WINDOW, CHILDID_SELF);
        }
    }
    return hr;
}

// 0x7FF72FC0354 CFlip3D::ImmediateExitView
// Switches to the selected window (or gives up the input), restores every window and releases the view.
void CFlip3D::ImmediateExitView()
{
    CDesktopManager *pDesk = Desk();
    if (m_pParent)
        m_pParent->RemoveChild(this);
    if (m_pSelectedWindow)
    {
        CWindowData *pWindowData = m_pSelectedWindow->m_pWindowData;
        if (!pWindowData->IsMinimized() && pDesk->m_hEventThread)
            PostThreadMessageW(GetThreadId(pDesk->m_hEventThread), WM_DWM_SWITCHTOWINDOW, (WPARAM)pWindowData->m_hwnd,
                               0);
    }
    else
    {
        CDesktopManager::EnableGlobalInputHooks(false);
    }
    while (m_windows.Flink != &m_windows)
        RemoveWindowFromView(Flip3DWindow::FromLink(m_windows.Flink));
    if (pDesk->m_pWindowList)
    {
        LIST_ENTRY *pHead = &pDesk->m_pWindowList->m_listHead;
        for (LIST_ENTRY *pLink = pHead->Blink; pLink != pHead; pLink = pLink->Blink)
        {
            CWindowData *pWindowData = (CWindowData *)pLink;
            if (ShouldBeHidden(pWindowData) && !QualifiesForView(pWindowData))
                RestoreWindow(pWindowData);
        }
    }
    DeactivateTimeline(&m_pEnterExitTimeline);
    DeactivateTimeline(&m_pRotateTimeline);
    m_dirtyFlags &= ~(FLIP3D_DIRTY_STRUCTURE | FLIP3D_DIRTY_CAMERA | FLIP3D_DIRTY_MODELS | FLIP3D_DIRTY_WASH);
    m_state = Flip3DIdle;
    CTopLevelWindow3D::SetHighSchedulerPriority(false);
    m_flags &= ~FLIP3D_ROTATING;
    m_pPressedWindow = nullptr;
    m_pFlipOutgoing = nullptr;
    m_pFlipIncoming = nullptr;
    m_pSelectedWindow = nullptr;
    m_cWindows = 0;
    m_wheelAccumulator = 0;
    m_vkRepeat = 0;
    RemoveAllChildren();
    ReleaseInterface(m_pBackgroundVisual);
    ReleaseInterface(m_pSceneVisual);
    ReleaseInterface(m_pScene3D);
    ReleaseInterface(m_pCamera);
    ReleaseInterface(m_pModelGroup);
    ReleaseInterface(m_pWashOpacity);
}

// 0x7FF72FD2F08 CFlip3D::OnActivate
// Losing activation ends the view. Gaining it without a Win key down (a click, not the hotkey) drops it at once,
// except in sticky mode.
HRESULT CFlip3D::OnActivate(bool fActive)
{
    HRESULT hr = S_OK;
    if (!fActive || (m_flags & FLIP3D_STICKY))
    {
        if (m_state && !fActive)
        {
            hr = BeginExitView();
            if (FAILED(hr))
                MilTrace(hr, 0x56C);
        }
        return hr;
    }
    SetLastError(0);
    SHORT right = GetAsyncKeyState(VK_RWIN);
    if (!right && GetLastError())
        return hr;
    SHORT left = GetAsyncKeyState(VK_LWIN);
    if ((left || !GetLastError()) && !(right & 0xFF80) && !(left & 0xFF80))
        ImmediateExitView();
    return hr;
}

// 0x7FF72FB638C CFlip3D::OnDisplayChange
HRESULT CFlip3D::OnDisplayChange()
{
    HRESULT hr = S_OK;
    if (m_state)
    {
        hr = UpdateMonitorRect();
        if (FAILED(hr))
            MilTrace(hr, 0x750);
    }
    return hr;
}

// ---- The window list -----------------------------------------------------------------------------------

// 0x7FF72FD23E0 CFlip3D::QualifiesForView
// Visible, framed, unowned (unless an app window) top-level windows that are not tool windows (except the shell's),
// with the default Flip3D policy. The selected window always qualifies.
// PORT10: and not cloaked: 10240 has no Flip3D, and leaves cloaked windows out of every view of the desktop (Aero
// Peek, its task switcher and virtual desktop thumbnails).
// PORT10: and not a child window. 10240 gives layered child windows sprites of their own, so they reach the window
// list beside the top-level ones: each UWP frame's Windows.UI.Core.CoreWindow and ApplicationFrameInputSinkWindow.
// Their frame's card already shows their content, and alone they were empty cards; the view hides them as it hides
// every shown window (ShouldBeHidden). Windows 7 gives no child window a sprite.
bool CFlip3D::QualifiesForView(CWindowData *pWindowData)
{
    HWND hwnd = pWindowData->m_hwnd;
    bool fRealWindow = hwnd && hwnd != GetDesktopWindow();
    DWORD dwExStyle = pWindowData->m_dwExStyle;
    bool fAppWindow = !(dwExStyle & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)) || (dwExStyle & WS_EX_APPWINDOW);
    if (m_pSelectedWindow && m_pSelectedWindow->m_pWindowData == pWindowData)
        return true;
    if (!pWindowData->m_pTopLevel || !pWindowData->m_hSprite || !(pWindowData->m_dwStyle & WS_VISIBLE)
        || pWindowData->IsCloaked() || (pWindowData->m_dwStyle & WS_CHILD)
        || pWindowData->m_flip3DPolicy != FLIP3D_POLICY_DEFAULT
        || (!fAppWindow && hwnd != Desk()->m_pWindowList->m_hwndShell) || !fRealWindow
        || (!(dwExStyle & WS_EX_APPWINDOW) && pWindowData->m_pOwner))
        return false;
    return true;
}

// 0x7FF72FD24BC CFlip3D::ShouldBeHidden
// The visible windows with the default policy disappear while the view is up.
bool CFlip3D::ShouldBeHidden(const CWindowData *pWindowData)
{
    return pWindowData->m_hwnd && (pWindowData->m_flags0 & WD0_VISIBLE)
        && pWindowData->m_flip3DPolicy == FLIP3D_POLICY_DEFAULT;
}

// 0x7FF72FD24E4 CFlip3D::IsVisibleInView
// The frontmost m_cMaxVisible windows; during the first half of a rotation step the incoming window, otherwise
// the outgoing one.
bool CFlip3D::IsVisibleInView(const Flip3DWindow *pWindow)
{
    bool fRotating = (m_flags & FLIP3D_ROTATING) != 0;
    if (pWindow->m_fInView && pWindow != m_pFlipOutgoing && pWindow != m_pFlipIncoming)
        return true;
    if (pWindow == m_pFlipOutgoing && !fRotating)
        return true;
    return pWindow == m_pFlipIncoming && fRotating;
}

// 0x7FF72FD2530 CFlip3D::AreAllQualifiedWindowsVisible
bool CFlip3D::AreAllQualifiedWindowsVisible() const
{
    return m_cWindows <= m_cMaxVisible;
}

// 0x7FF72FD2550 CFlip3D::WindowBeingFlipped
Flip3DWindow *CFlip3D::WindowBeingFlipped()
{
    return (m_flags & FLIP3D_ROTATE_BACKWARD) ? m_pFlipIncoming : m_pFlipOutgoing;
}

// 0x7FF72FD2A9C CFlip3D::AddNewWindowToBack
HRESULT CFlip3D::AddNewWindowToBack(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    Flip3DWindow key;
    key.m_pWindowData = pWindowData;
    BOOLEAN fNew = FALSE;
    Flip3DWindow *pWindow =
        (Flip3DWindow *)RtlInsertElementGenericTable(&m_windowTable, &key, sizeof(Flip3DWindow), &fNew);
    if (!pWindow)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x3BC);
        return hr;
    }
    if (fNew)
    {
        LIST_ENTRY *pLink = &pWindow->m_link;
        pLink->Flink = m_windows.Flink;
        pLink->Blink = &m_windows;
        m_windows.Flink->Blink = pLink;
        m_windows.Flink = pLink;
        m_cWindows++;
        StopRotation();
        hr = HideWindow(pWindowData);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x3CB);
        }
        else
        {
            pWindowData->SetInFlip3D(true);
            SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
        }
    }
    return hr;
}

// 0x7FF72FD2B94 CFlip3D::RemoveWindowFromView
void CFlip3D::RemoveWindowFromView(Flip3DWindow *pWindow)
{
    pWindow->m_pWindowData->SetInFlip3D(false);
    if (m_pPressedWindow == pWindow)
        m_pPressedWindow = nullptr;
    if (pWindow->m_pWindowData->m_pTopLevel)
        RestoreWindow(pWindow->m_pWindowData);
    if (m_pFlipIncoming == pWindow)
        m_pFlipIncoming = nullptr;
    if (m_pFlipOutgoing == pWindow)
        m_pFlipOutgoing = nullptr;
    if (m_pSelectedWindow == pWindow)
        m_pSelectedWindow = nullptr;
    if (m_pHomeWindow == pWindow)
    {
        // The window behind it (wrapping to the front) becomes the Home window.
        Flip3DWindow *pHome = nullptr;
        if (!IsListEmptyOrSingle(&m_windows))
        {
            LIST_ENTRY *pBehind = pWindow->m_link.Blink;
            if (pBehind == &m_windows)
                pBehind = m_windows.Blink;
            pHome = Flip3DWindow::FromLink(pBehind);
        }
        m_pHomeWindow = pHome;
    }
    if (m_pRotateTarget == pWindow)
        StopRotation();
    LIST_ENTRY *pNext = pWindow->m_link.Flink;
    LIST_ENTRY *pPrev = pWindow->m_link.Blink;
    pPrev->Flink = pNext;
    pNext->Blink = pPrev;
    m_cWindows--;
    pWindow->~Flip3DWindow();
    RtlDeleteElementGenericTable(&m_windowTable, pWindow);
    SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
}

// 0x7FF72FD2D30 CFlip3D::DestroyWindow
// Down to one window, the view picks it and closes.
void CFlip3D::DestroyWindow(Flip3DWindow *pWindow)
{
    if (!pWindow)
        return;
    StopRotation();
    RemoveWindowFromView(pWindow);
    if (IsListEmptyOrSingle(&m_windows))
        SelectFrontWindow();
}

// 0x7FF72FD2CA4 CFlip3D::MoveAllEnabledWindowsAboveFlip3D
// Windows with the "exclude below" policy stay above the view.
HRESULT CFlip3D::MoveAllEnabledWindowsAboveFlip3D()
{
    HRESULT hr = S_OK;
    LIST_ENTRY *pHead = &Desk()->m_pWindowList->m_listHead;
    for (LIST_ENTRY *pLink = pHead->Blink; pLink != pHead; pLink = pLink->Blink)
    {
        CWindowData *pWindowData = (CWindowData *)pLink;
        if (pWindowData->m_flip3DPolicy == FLIP3D_POLICY_EXCLUDEABOVE)
        {
            hr = CDesktopManager::SetForegroundWindowAsync(Desk()->m_hwndFlip3DHook, pWindowData->m_hwnd, false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x43D);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF72FA2620 CFlip3D::OnWindowShowHide
// While the view is up, a window that starts or stops qualifying joins or leaves it (and stays hidden).
HRESULT CFlip3D::OnWindowShowHide(CWindowData *pWindowData, bool *pfInView)
{
    HRESULT hr = S_OK;
    *pfInView = m_state != Flip3DIdle;
    if (!*pfInView)
        return hr;
    Flip3DWindow *pWindow = LookupWindow(pWindowData);
    bool fQualifies = QualifiesForView(pWindowData);
    bool fShouldBeHidden = ShouldBeHidden(pWindowData);
    if (fQualifies)
    {
        if (!pWindow)
        {
            hr = AddNewWindowToBack(pWindowData);
            if (FAILED(hr))
                MilTrace(hr, 0x4B9);
        }
    }
    else
    {
        if (pWindow)
            DestroyWindow(pWindow);
        if (fShouldBeHidden)
        {
            hr = HideWindow(pWindowData);
            if (FAILED(hr))
                MilTrace(hr, 0x4C7);
        }
        else
        {
            RestoreWindow(pWindowData);
        }
    }
    return hr;
}

// 0x7FF72FA2898 CFlip3D::OnWindowOwnerChanged
HRESULT CFlip3D::OnWindowOwnerChanged(CWindowData *pWindowData)
{
    bool fInView;
    return OnWindowShowHide(pWindowData, &fInView);
}

// 0x7FF72FA6D70 CFlip3D::OnWindowMoveSize
void CFlip3D::OnWindowMoveSize(CWindowData *pWindowData)
{
    if (!m_state)
        return;
    Flip3DWindow *pWindow = LookupWindow(pWindowData);
    if (pWindow)
        pWindow->OnOriginalRectUpdated(this, nullptr);
}

// 0x7FF72FAFA10 CFlip3D::OnWindowCreate
// A new topmost window that does not join the view would cover it: the view's window goes back on top.
HRESULT CFlip3D::OnWindowCreate(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    if (!m_state)
        return hr;
    CDesktopManager *pDesk = Desk();
    if (QualifiesForView(pWindowData))
    {
        hr = AddNewWindowToBack(pWindowData);
        if (FAILED(hr))
            MilTrace(hr, 0x453);
    }
    else if (pWindowData->m_flip3DPolicy != FLIP3D_POLICY_EXCLUDEABOVE && pWindowData->m_hwnd != pDesk->m_hwndFlip3DHook
             && (pWindowData->m_dwExStyle & WS_EX_TOPMOST))
    {
        hr = CDesktopManager::SetForegroundWindowAsync(pDesk->m_hwndFlip3DHook, pDesk->m_hwndFlip3DHook, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x460);
        }
        else if (FAILED(hr = MoveAllEnabledWindowsAboveFlip3D()))
        {
            MilTrace(hr, 0x464);
        }
    }
    return hr;
}

// 0x7FF72FBAAC0 CFlip3D::OnWindowDestroy
void CFlip3D::OnWindowDestroy(CWindowData *pWindowData)
{
    if (m_state)
        DestroyWindow(LookupWindow(pWindowData));
}

// 0x7FF72FD5330 CFlip3D::GetFrontWindow
Flip3DWindow *CFlip3D::GetFrontWindow()
{
    return m_windows.Flink != &m_windows ? Flip3DWindow::FromLink(m_windows.Blink) : nullptr;
}

// 0x7FF72FD5358 CFlip3D::GetBackWindow
Flip3DWindow *CFlip3D::GetBackWindow()
{
    return m_windows.Flink != &m_windows ? Flip3DWindow::FromLink(m_windows.Flink) : nullptr;
}

// 0x7FF72FD2390 CFlip3D::DistanceBetween
// Steps from one window to another, towards the front (fForward) or the back, wrapping around.
UINT CFlip3D::DistanceBetween(const Flip3DWindow *pFrom, const Flip3DWindow *pTo, bool fForward)
{
    UINT c = 0;
    const LIST_ENTRY *pLink = pFrom ? &pFrom->m_link : nullptr;
    const LIST_ENTRY *pEnd = pTo ? &pTo->m_link : nullptr;
    while (pLink != pEnd)
    {
        if (pLink != &m_windows)
            c++;
        pLink = fForward ? pLink->Flink : pLink->Blink;
    }
    return c;
}

// 0x7FF72FD55D0 CFlip3D::GetWindowByIndex
// The index-th window from the front (0 = front), or NULL.
Flip3DWindow *CFlip3D::GetWindowByIndex(int index)
{
    Flip3DWindow *pFront = GetFrontWindow();
    LIST_ENTRY *pStart = pFront ? &pFront->m_link : nullptr;
    LIST_ENTRY *pLink = pStart;
    if (pLink)
    {
        while (index > 0)
        {
            pLink = pLink->Blink;
            if (pLink == pStart)
                break;
            if (pLink != &m_windows)
                index--;
        }
        if (index)
            pLink = nullptr;
    }
    return Flip3DWindow::FromLink(pLink);
}

// ---- Timelines -----------------------------------------------------------------------------------------

// 0x7FF72FD2D80 CFlip3D::ActivateTimeline
// A running timeline is kept.
HRESULT CFlip3D::ActivateTimeline(CTimeline<float> **ppTimeline, double duration, float from, float to, int easing)
{
    if (*ppTimeline)
        return S_OK;
    if (ppTimeline == &m_pEnterExitTimeline)
        EtwAnimationStart(c_etwEnterExitTimeline);
    else if (ppTimeline == &m_pRotateTimeline)
        EtwAnimationStart(c_etwRotateTimeline);
    *ppTimeline = HeapNew<CTimeline<float>>(duration, from, to - from, easing);
    if (!*ppTimeline)
    {
        MilTrace(E_OUTOFMEMORY, 0x514);
        return E_OUTOFMEMORY;
    }
    CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
    return S_OK;
}

// 0x7FF72FC04B8 CFlip3D::DeactivateTimeline
// Each timeline holds one registration for the clock.
void CFlip3D::DeactivateTimeline(CTimeline<float> **ppTimeline)
{
    if (!*ppTimeline)
        return;
    if (ppTimeline == &m_pEnterExitTimeline)
        EtwAnimationStop(c_etwEnterExitTimeline);
    else if (ppTimeline == &m_pRotateTimeline)
        EtwAnimationStop(c_etwRotateTimeline);
    CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    ReleaseInterface(*ppTimeline);
}

// 0x7FF72FD379C CFlip3D::OnGlobalTimeUpdated
// Half way through a rotation step the outgoing window is drawn instead of the incoming one.
HRESULT CFlip3D::OnGlobalTimeUpdated()
{
    SetDirtyFlags(FLIP3D_DIRTY_MODELS);
    if (m_pEnterExitTimeline)
    {
        SetDirtyFlags(FLIP3D_DIRTY_CAMERA);
        SetDirtyFlags(FLIP3D_DIRTY_WASH);
    }
    if ((m_flags & FLIP3D_ROTATING) && m_pRotateTimeline && m_pRotateTimeline->GetCurrentValue() > 0.5f)
    {
        m_flags &= ~FLIP3D_ROTATING;
        SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
    }
    return S_OK;
}

// ---- Layout --------------------------------------------------------------------------------------------

// 0x7FF72FD2570 CFlip3D::InitializeModelAndCamera
void CFlip3D::InitializeModelAndCamera()
{
    m_curveA = D2DVector3(-2.0f, 0.5f, -2.25f);
    m_curveB = D2DVector3(-1.8f, 0.55f, -1.25f);
    m_curveC = D2DVector3(-1.45f, -0.1f, -0.3f);
    m_sizeCurve = D2DVector3(1.0f, 0.85f, 0.75f);
    m_cameraOffset = D2DVector3(-1.1f, 0.35f, 0.35f);
    m_cameraAngles = D2DVector3(0.0872664600610733f, 0.4363323152065277f, 0.06108652427792549f);   // 5, 25, 3.5 deg
    m_cameraScale = 1.15f;
}

// 0x7FF72FD3824 CFlip3D::UpdateMonitorRect
// The view covers the primary monitor's work area.
HRESULT CFlip3D::UpdateMonitorRect()
{
    HRESULT hr = S_OK;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(nullptr, MONITOR_DEFAULTTOPRIMARY), &mi))
    {
        LONG cx = mi.rcWork.right - mi.rcWork.left;
        LONG cy = mi.rcWork.bottom - mi.rcWork.top;
        m_workArea.X = (double)mi.rcWork.left;
        m_workArea.Y = (double)mi.rcWork.top;
        m_workArea.Width = (double)(cx < 0 ? 0 : cx);
        m_workArea.Height = (double)(cy < 0 ? 0 : cy);
    }
    else
    {
        memset(&m_workArea, 0, sizeof(m_workArea));
    }
    m_flags |= FLIP3D_MONITOR_DIRTY;
    SetDirtyFlags(FLIP3D_DIRTY_MODELS);
    SIZE size = { (int)m_workArea.Width, (int)m_workArea.Height };
    SetSize(&size);
    for (LIST_ENTRY *pLink = m_windows.Flink; pLink != &m_windows; pLink = pLink->Flink)
        Flip3DWindow::FromLink(pLink)->OnOriginalRectUpdated(this, nullptr);
    if (m_pBackgroundVisual)
    {
        hr = m_pBackgroundVisual->ClearInstructions();
        if (FAILED(hr))
            MilTrace(hr, 0x73E);
    }
    return hr;
}

// 0x7FF72FD5510 CFlip3D::NormalizeWindowSize
// Fits the size into the work area, then scales it by a quadratic Bezier of how much of the area it fills: small
// windows keep their size, full-screen ones shrink to 75%.
void CFlip3D::NormalizeWindowSize(D2DVector2 *pSize, const MilPointAndSizeD *pWorkArea)
{
    const CFlip3D *pThis = Desk()->m_pFlip3D;
    float width = (float)pWorkArea->Width;
    float height = (float)pWorkArea->Height;
    if (pSize->x > width || pSize->y > height)
    {
        float sx = width / pSize->x;
        float sy = height / pSize->y;
        *pSize *= sy > sx ? sx : sy;
    }
    float ux = pSize->x / width;
    float uy = pSize->y / height;
    float u = ux > uy ? ux : uy;
    float v = CLivePreview::ms_opacityGlassSheet - u;
    float scale = (pThis->m_sizeCurve.y * 2.0f * u * v + v * pThis->m_sizeCurve.x * v) + u * pThis->m_sizeCurve.z * u;
    *pSize *= scale;
}

// 0x7FF72FD4A78 CFlip3D::GetWorldFromParametric
// The window's place on the stack's quadratic Bezier, standing on it by its bottom edge.
void CFlip3D::GetWorldFromParametric(float t, Flip3DWindow *pWindow)
{
    float u = CLivePreview::ms_opacityGlassSheet - t;
    D2DVector3 c = m_curveC * t * t;
    D2DVector3 b = m_curveB * 2.0f * t * u;
    D2DVector3 a = m_curveA * u * u;
    pWindow->m_pos = (a + b) + c;
    pWindow->m_extent = pWindow->m_size;
    pWindow->m_pos.y -= pWindow->m_size.y;
}

// 0x7FF72FD4B78 CFlip3D::UpdateModels
// Each visible window's place along the curve (interpolated during a rotation step), blended with its desktop
// position while entering or leaving.
HRESULT CFlip3D::UpdateModels()
{
    HRESULT hr = S_OK;
    float progress = CLivePreview::ms_opacityGlassSheet;
    if (m_pEnterExitTimeline && !m_pEnterExitTimeline->IsFinished())
        progress = m_pEnterExitTimeline->GetCurrentValue();
    float rotation = CLivePreview::ms_opacityGlassSheet;
    if (m_pRotateTimeline && !m_pRotateTimeline->IsFinished())
        rotation = m_pRotateTimeline->GetCurrentValue();
    int cSlots = (int)m_cWindows < 5 ? 5 : (int)m_cWindows;
    if ((int)m_cMaxVisible < cSlots)
        cSlots = (int)m_cMaxVisible;

    for (LIST_ENTRY *pLink = m_windows.Flink; pLink != &m_windows; pLink = pLink->Flink)
    {
        Flip3DWindow *pWindow = Flip3DWindow::FromLink(pLink);
        if (!IsVisibleInView(pWindow))
            continue;
        int index = pWindow->m_depth;
        float position;
        if (rotation == 1.0f)
        {
            position = (float)index;
        }
        else
        {
            bool fBackward = (m_flags & FLIP3D_ROTATE_BACKWARD) != 0;
            if ((m_flags & FLIP3D_ROTATING) && pWindow == WindowBeingFlipped() && pWindow == m_pFlipIncoming)
                index = fBackward ? 1 : -(int)m_cWindows;
            position = (float)(index + (fBackward ? -1 : 1)) * (1.0f - rotation) + (float)index * rotation;
        }
        GetWorldFromParametric(1.0f - (position - 0.5f) / (float)-cSlots, pWindow);
        if (progress != CLivePreview::ms_opacityGlassSheet)
        {
            D2DVector3 pos2D(pWindow->m_rc2D.X, pWindow->m_rc2D.Y, GetZFromZIndexFor2DView(position));
            float inverse = CLivePreview::ms_opacityGlassSheet - progress;
            pWindow->m_pos = pos2D * inverse + pWindow->m_pos * progress;
            D2DVector2 size2D = { pWindow->m_rc2D.Width, pWindow->m_rc2D.Height };
            pWindow->m_extent = size2D * inverse + pWindow->m_extent * progress;
        }
        if (FAILED(hr = pWindow->UpdateTransform()))
        {
            MilTrace(hr, 0x9FD);
            return hr;
        }
        if (FAILED(hr = pWindow->UpdateAlpha(this, index)))
        {
            MilTrace(hr, 0x9FE);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FD4430 CFlip3D::UpdateStructure
// Drops the windows that no longer qualify, numbers them from the front, and sends the model group: the ambient
// light, then the visible windows back to front (the flipping window at its end of the step).
HRESULT CFlip3D::UpdateStructure()
{
    DynArray<CResource *> models;
    CResource *pModel = nullptr;
    CResource *pLight = nullptr;
    MIL_CHANNEL__ *pChannel = m_pVisualRes->GetChannel();
    Flip3DWindow *pFlipped = WindowBeingFlipped();
    HRESULT hr = S_OK;
    UINT line = 0;

    LIST_ENTRY *pPrevious = &m_windows;
    while (pPrevious->Blink != &m_windows)
    {
        Flip3DWindow *pWindow = Flip3DWindow::FromLink(pPrevious->Blink);
        if (QualifiesForView(pWindow->m_pWindowData))
            pPrevious = pPrevious->Blink;
        else
            DestroyWindow(pWindow);
    }
    int depth = 0;
    for (LIST_ENTRY *pLink = m_windows.Blink; pLink != &m_windows; pLink = pLink->Blink)
    {
        Flip3DWindow *pWindow = Flip3DWindow::FromLink(pLink);
        pWindow->m_depth = depth--;
        pWindow->m_fInView = pWindow->m_depth > -(int)m_cMaxVisible;
    }
    SetDirtyFlags(FLIP3D_DIRTY_MODELS);

    bool fRotating = (m_flags & FLIP3D_ROTATING) != 0;
    for (LIST_ENTRY *pLink = m_windows.Flink; pLink != &m_windows; pLink = pLink->Flink)
    {
        Flip3DWindow *pWindow = Flip3DWindow::FromLink(pLink);
        if (!IsVisibleInView(pWindow) || (pWindow == pFlipped && fRotating))
            continue;
        if (FAILED(hr = pWindow->EnsureResources((m_stateFlags & VISUAL_STATE_RTLMIRRORED) != 0, &pModel)))
        {
            line = 2331;
            goto Cleanup;
        }
        if (FAILED(hr = models.Add(pModel)))
        {
            MilTrace(hr, 0xBB);
            ReleaseInterface(pModel);
            line = 2332;
            goto Cleanup;
        }
        pModel = nullptr;
    }
    if (pFlipped && fRotating && pFlipped == m_pFlipIncoming)
    {
        if (FAILED(hr = pFlipped->EnsureResources((m_stateFlags & VISUAL_STATE_RTLMIRRORED) != 0, &pModel)))
        {
            line = 2349;
            goto Cleanup;
        }
        if (m_flags & FLIP3D_ROTATE_BACKWARD)
        {
            if (FAILED(hr = models.Add(pModel)))
            {
                MilTrace(hr, 0xBB);
                ReleaseInterface(pModel);
                line = 2356;
                goto Cleanup;
            }
        }
        else
        {
            CResource **ppNew = nullptr;
            if (FAILED(hr = models.AddMultiple(1, &ppNew)))
            {
                MilTrace(hr, 0x1B5);
                ReleaseInterface(pModel);
                line = 2360;
                goto Cleanup;
            }
            for (UINT i = models.GetCount() - 1; i > 0; i--)
                models[i] = models[i - 1];
            models[0] = pModel;
        }
        pModel = nullptr;
    }

    if (!m_pModelGroup && FAILED(hr = CResource::Create(TYPE_MODEL3DGROUP, pChannel, &m_pModelGroup)))
    {
        line = 0x941;
        goto Cleanup;
    }
    if (FAILED(hr = CDesktopManager::GetSharedAmbientLight(&pLight)))
    {
        line = 0x94C;
        goto Cleanup;
    }
    {
        DynArray<HMIL_RESOURCE> handles;
        HRESULT hrAdd = handles.Add(pLight->GetHandle());
        if (FAILED(hrAdd))
            MilTrace(hrAdd, 0xBB);
        for (UINT i = 0; i < models.GetCount(); i++)
        {
            if (FAILED(hr = handles.Add(GetHandle(models[i]))))
            {
                MilTrace(hr, 0xBB);
                MilTrace(hr, 0x951);
                break;
            }
        }
        if (SUCCEEDED(hr))
        {
            MILCMD_MODEL3DGROUP cmd = { MilCmdModel3DGroup, 0, 0, handles.GetCount() * (UINT)sizeof(HMIL_RESOURCE) };
            hr = m_pModelGroup->SendWithData(&cmd, sizeof(cmd), handles.GetData(), cmd.cbChildren);
            if (FAILED(hr))
                MilTrace(hr, 0x959);
        }
    }

Cleanup:
    if (line)
        MilTrace(hr, line);
    for (UINT i = 0; i < models.GetCount(); i++)
        ReleaseInterface(models[i]);
    ReleaseInterface(pLight);
    return hr;
}

// 0x7FF72FD3F48 CFlip3D::UpdateScene3D
// The scene's viewport is the work area; sent again only when it changed.
HRESULT CFlip3D::UpdateScene3D()
{
    HRESULT hr = S_OK;
    if (m_pScene3D)
    {
        if (!(m_flags & FLIP3D_MONITOR_DIRTY))
            return hr;
    }
    else if (FAILED(hr = CResource::Create(TYPE_SCENE3D, m_pVisualRes->GetChannel(), &m_pScene3D)))
    {
        MilTrace(hr, 0x823);
        return hr;
    }
    m_flags &= ~FLIP3D_MONITOR_DIRTY;
    MILCMD_SCENE3D cmd = {};
    cmd.Type = MilCmdScene3D;
    cmd.Viewport = m_workArea;
    cmd.hModel = m_pModelGroup->GetHandle();
    cmd.hCamera = m_pCamera->GetHandle();
    hr = m_pScene3D->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x831);
    return hr;
}

// 0x7FF72FD4044 CFlip3D::UpdateCamera
// From straight ahead (2D) to the Flip3D angle as the view enters: turned around a pivot one unit in front of the
// eye, moved aside and widened.
HRESULT CFlip3D::UpdateCamera()
{
    HRESULT hr;
    if (!m_pCamera && FAILED(hr = CResource::Create(TYPE_MATRIXCAMERA, m_pVisualRes->GetChannel(), &m_pCamera)))
    {
        MilTrace(hr, 0x84E);
        return hr;
    }
    MILCMD_MATRIXCAMERA cmd = {};
    cmd.Type = MilCmdMatrixCamera;
    D2DVector3 eye(0.0f, 0.0f, 1.0f);
    D2DVector3 at(0.0f, 0.0f, 0.0f);
    D2DVector3 up(0.0f, 1.0f, 0.0f);
    float progress = CLivePreview::ms_opacityGlassSheet;
    if (m_pEnterExitTimeline && !m_pEnterExitTimeline->IsFinished())
        progress = m_pEnterExitTimeline->GetCurrentValue();

    D2DMatrix view, step;
    D2DMatrixTranslation(&view, eye.x, eye.y, eye.z);
    D2DMatrixRotationYawPitchRoll(&step, progress * m_cameraAngles.y, progress * m_cameraAngles.x,
                                  progress * m_cameraAngles.z);
    D2DMatrixMultiply(&view, &view, &step);
    D2DMatrixTranslation(&step, -eye.x, -eye.y, -eye.z);
    D2DMatrixMultiply(&view, &view, &step);
    D2DMatrixTranslation(&step, -(progress * m_cameraOffset.x), -(progress * m_cameraOffset.y),
                         -(progress * m_cameraOffset.z));
    D2DMatrixMultiply(&view, &view, &step);
    D2DMatrixLookAtRH(&step, &eye, &at, &up);
    D2DMatrixMultiply(&view, &view, &step);
    float size = progress * m_cameraScale + (1.0f - progress);
    D2DMatrix projection;
    D2DMatrixPerspectiveRH(&projection, size, size, 1.0f, 50.0f);
    cmd.ViewMatrix = view;
    cmd.ProjectionMatrix = projection;
    hr = m_pCamera->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
    {
        MilTrace(hr, 0x8A6);
        return hr;
    }
    if (!D2DMatrixInverse(&m_matEyeToWorld, nullptr, &view))
        D2DMatrixIdentity(&m_matEyeToWorld);
    m_matView = view;
    m_matProjection = projection;
    return hr;
}

// 0x7FF72FD43B0 CFlip3D::UpdateDesktopWash
// The desktop darkens to half while entering, and back while leaving.
HRESULT CFlip3D::UpdateDesktopWash()
{
    double opacity = 0.5;
    if (m_pEnterExitTimeline && !m_pEnterExitTimeline->IsFinished())
        opacity = m_pEnterExitTimeline->GetCurrentValue() * 0.5;
    HRESULT hr = ResourceHelper::CreateOrUpdateDouble(opacity, &m_pWashOpacity);
    if (FAILED(hr))
        MilTrace(hr, 0x8CE);
    return hr;
}

// 0x7FF72FD3D48 CFlip3D::EnsureInstructions
// The background is a black rectangle over the virtual screen at the wash opacity; the scene visual draws the 3D
// scene.
HRESULT CFlip3D::EnsureInstructions()
{
    HRESULT hr = S_OK;
    if (!m_pBackgroundVisual->m_instructions.GetCount())
    {
        if (!m_pWashOpacity && FAILED(hr = ResourceHelper::CreateOrUpdateDouble(0.0, &m_pWashOpacity)))
        {
            MilTrace(hr, 0x7FD);
            return hr;
        }
        CDesktopManager *pDesk = Desk();
        MilPointAndSizeD rc = { (double)pDesk->m_vsLeft, (double)pDesk->m_vsTop, (double)pDesk->m_vsWidth,
                                (double)pDesk->m_vsHeight };
        CRectangleInstruction *pRectangle = nullptr;
        if (FAILED(hr = CRectangleInstruction::Create(m_pVisualRes->GetChannel(), &pRectangle)))
        {
            MilTrace(hr, 0x804);
            return hr;
        }
        if (FAILED(hr = pRectangle->SetSolidFill(c_washColor, 1.0, m_pWashOpacity)))
        {
            MilTrace(hr, 0x805);
            pRectangle->Release();
            return hr;
        }
        pRectangle->SetRect(&rc);
        hr = m_pBackgroundVisual->AddInstruction(pRectangle);
        pRectangle->Release();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x807);
            return hr;
        }
    }
    if (!m_pSceneVisual->m_instructions.GetCount())
    {
        CDrawScene3DInstruction *pScene = nullptr;
        hr = CDrawScene3DInstruction::Create(m_pScene3D, &pScene);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x80C);
        }
        else if (FAILED(hr = m_pSceneVisual->AddInstruction(pScene)))
        {
            MilTrace(hr, 0x80D);
        }
        ReleaseInterface(pScene);
    }
    return hr;
}

// 0x7FF72FD3998 CFlip3D::ValidateVisual
// One frame: the structure, camera, wash and SWRs, then the models and scene. A finished enter makes the view
// interactive, a finished exit closes it; a finished rotation step starts the next one.
HRESULT CFlip3D::ValidateVisual()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & FLIP3D_DIRTY_STRUCTURE)
    {
        if (FAILED(hr = UpdateStructure()))
        {
            MilTrace(hr, 0x764);
            return hr;
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_STRUCTURE;
    }
    if (m_dirtyFlags & FLIP3D_DIRTY_CAMERA)
    {
        if (FAILED(hr = UpdateCamera()))
        {
            MilTrace(hr, 0x76A);
            return hr;
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_CAMERA;
    }
    if (m_dirtyFlags & FLIP3D_DIRTY_WASH)
    {
        if (FAILED(hr = UpdateDesktopWash()))
        {
            MilTrace(hr, 0x770);
            return hr;
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_WASH;
    }
    if (m_dirtyFlags & FLIP3D_DIRTY_SWR)
    {
        for (LIST_ENTRY *pLink = m_windows.Flink; pLink != &m_windows; pLink = pLink->Flink)
        {
            CSecondaryWindowRepresentation *pSWR = Flip3DWindow::FromLink(pLink)->m_pSWR;
            if (pSWR && FAILED(hr = pSWR->Validate()))
            {
                MilTrace(hr, 0x782);
                return hr;
            }
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_SWR;
    }
    if (m_dirtyFlags & FLIP3D_DIRTY_MODELS)
    {
        if (FAILED(hr = UpdateModels()))
        {
            MilTrace(hr, 0x78B);
            return hr;
        }
        if (FAILED(hr = UpdateScene3D()))
        {
            MilTrace(hr, 0x78D);
            return hr;
        }
        if (FAILED(hr = EnsureInstructions()))
        {
            MilTrace(hr, 0x78E);
            return hr;
        }
        CDesktopManager *pDesk = Desk();
        if (m_pEnterExitTimeline && m_pEnterExitTimeline->IsFinished())
        {
            DeactivateTimeline(&m_pEnterExitTimeline);
            if (m_state == Flip3DEntering)
            {
                m_state = Flip3DActive;
                NotifyWinEvent(EVENT_SYSTEM_SWITCHSTART, pDesk->m_hwndFlip3DHook, OBJID_WINDOW, CHILDID_SELF);
                NotifyWinEvent(EVENT_OBJECT_FOCUS, pDesk->m_hwndFlip3DHook, OBJID_CLIENT, 1);
            }
            else if (m_state == Flip3DExiting || m_state == Flip3DSelecting)
            {
                ImmediateExitView();
            }
        }
        if (m_pRotateTimeline && m_pRotateTimeline->IsFinished())
        {
            DeactivateTimeline(&m_pRotateTimeline);
            if (m_flags & FLIP3D_ROTATING)
                SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
            m_pFlipOutgoing = nullptr;
            m_pFlipIncoming = nullptr;
            m_flags &= ~FLIP3D_ROTATING;
            if (m_state == Flip3DSelecting || m_state == Flip3DRotatingToWindow)
            {
                if (FAILED(hr = TickRepeatedRotate()))
                {
                    MilTrace(hr, 0x7B8);
                    return hr;
                }
            }
            else
            {
                if (FAILED(hr = RotateList(0)))
                {
                    MilTrace(hr, 0x7BC);
                    return hr;
                }
                NotifyWinEvent(EVENT_OBJECT_FOCUS, pDesk->m_hwndFlip3DHook, OBJID_CLIENT, 1);
            }
        }
        if (m_dirtyFlags & FLIP3D_DIRTY_CAMERA)
        {
            if (FAILED(hr = UpdateCamera()))
            {
                MilTrace(hr, 0x7C7);
                return hr;
            }
            m_dirtyFlags &= ~FLIP3D_DIRTY_CAMERA;
        }
        if (m_dirtyFlags & FLIP3D_DIRTY_STRUCTURE)
        {
            if (FAILED(hr = UpdateStructure()))
            {
                MilTrace(hr, 0x7CC);
                return hr;
            }
            if (FAILED(hr = UpdateModels()))
            {
                MilTrace(hr, 0x7CD);
                return hr;
            }
            m_dirtyFlags &= ~FLIP3D_DIRTY_STRUCTURE;
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_MODELS;
    }
    if (m_dirtyFlags & FLIP3D_DIRTY_SWR)
    {
        for (LIST_ENTRY *pLink = m_windows.Flink; pLink != &m_windows; pLink = pLink->Flink)
        {
            CSecondaryWindowRepresentation *pSWR = Flip3DWindow::FromLink(pLink)->m_pSWR;
            if (pSWR && FAILED(hr = pSWR->Validate()))
            {
                MilTrace(hr, 0x7E2);
                return hr;
            }
        }
        m_dirtyFlags &= ~FLIP3D_DIRTY_SWR;
    }
    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0x7E9);
    return hr;
}

// ---- Rotation and selection ----------------------------------------------------------------------------

// 0x7FF72FD5084 CFlip3D::StopRotation
void CFlip3D::StopRotation()
{
    if (!m_pRotateTimeline)
        return;
    DeactivateTimeline(&m_pRotateTimeline);
    m_pFlipOutgoing = nullptr;
    m_pFlipIncoming = nullptr;
    m_flags &= ~FLIP3D_ROTATING;
    m_pRotateTarget = nullptr;
    if (m_state == Flip3DRotatingToWindow)
        m_state = Flip3DActive;
    SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
}

// 0x7FF72FD50EC CFlip3D::RotateList
// Takes one step (120 wheel units) from the accumulator: backward moves the front window to the back, forward
// brings the back window to the front. Without a pending step, a held key repeats.
HRESULT CFlip3D::RotateList(int delta)
{
    HRESULT hr = S_OK;
    m_wheelAccumulator += delta;
    if (!delta && !m_wheelAccumulator && m_vkRepeat)
    {
        hr = ProcessKeyboardInput(true, m_vkRepeat, false);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xAC8);
            return hr;
        }
    }
    if (m_pRotateTimeline)
        return hr;
    int steps = m_wheelAccumulator / 120;
    int sign = steps > 0 ? 1 : (steps < 0 ? -1 : 0);
    m_wheelAccumulator -= 120 * sign;
    if (!sign || IsListEmptyOrSingle(&m_windows))
        return hr;

    bool fBackward = sign < 0;
    m_flags = (m_flags & ~FLIP3D_ROTATE_BACKWARD) | (fBackward ? FLIP3D_ROTATE_BACKWARD : 0);
    LIST_ENTRY *pMoved = fBackward ? m_windows.Blink : m_windows.Flink;
    // The other window of the step: the one entering (backward) or leaving (forward) the visible set.
    LIST_ENTRY *pOther = pMoved;
    if (!AreAllQualifiedWindowsVisible())
    {
        pOther = &m_windows;
        int first = fBackward ? -1 : 0;
        if (first < (int)m_cMaxVisible)
        {
            for (int c = (int)m_cMaxVisible - first; c; c--)
                pOther = pOther->Blink;
        }
    }
    pMoved->Blink->Flink = pMoved->Flink;
    pMoved->Flink->Blink = pMoved->Blink;
    if (fBackward)
    {
        pMoved->Blink = &m_windows;
        pMoved->Flink = m_windows.Flink;
        m_windows.Flink->Blink = pMoved;
        m_windows.Flink = pMoved;
        m_pFlipOutgoing = Flip3DWindow::FromLink(pOther);
        m_pFlipIncoming = Flip3DWindow::FromLink(pMoved);
    }
    else
    {
        pMoved->Flink = &m_windows;
        pMoved->Blink = m_windows.Blink;
        m_windows.Blink->Flink = pMoved;
        m_windows.Blink = pMoved;
        m_pFlipOutgoing = Flip3DWindow::FromLink(pMoved);
        m_pFlipIncoming = Flip3DWindow::FromLink(pOther);
    }
    m_flags |= FLIP3D_ROTATING;
    double duration = (m_state == Flip3DSelecting || m_state == Flip3DRotatingToWindow)
                          ? (double)fabsf(m_rotateStep)
                          : c_rotateStepDuration;
    hr = ActivateTimeline(&m_pRotateTimeline, duration, 0.0f, CLivePreview::ms_opacityGlassSheet, 0);
    if (FAILED(hr))
        MilTrace(hr, 0xB0C);
    else
        SetDirtyFlags(FLIP3D_DIRTY_STRUCTURE);
    return hr;
}

// 0x7FF72FD4F7C CFlip3D::TickRepeatedRotate
// The next step of a rotation towards the selected or target window, once the previous step has finished.
HRESULT CFlip3D::TickRepeatedRotate()
{
    HRESULT hr = S_OK;
    if (m_pRotateTimeline && !m_pRotateTimeline->IsFinished())
        return hr;
    if (m_state == Flip3DSelecting)
    {
        if (GetFrontWindow() != m_pSelectedWindow)
        {
            hr = RotateList(m_rotateStep <= 0.0f ? -120 : 120);
            if (FAILED(hr))
                MilTrace(hr, 0xA78);
        }
        return hr;
    }
    if (m_state == Flip3DRotatingToWindow)
    {
        if (GetFrontWindow() != m_pRotateTarget)
        {
            hr = RotateList(m_rotateStep <= 0.0f ? -120 : 120);
            if (FAILED(hr))
                MilTrace(hr, 0xA71);
            return hr;
        }
        m_pRotateTarget = nullptr;
        m_state = Flip3DActive;
    }
    hr = RotateList(0);
    if (FAILED(hr))
        MilTrace(hr, 0xA87);
    return hr;
}

// 0x7FF72FD4E34 CFlip3D::BeginRotateToWindow
// Rotates the shorter way round until the window is in front, sharing c_rotateBudget among the steps.
HRESULT CFlip3D::BeginRotateToWindow(const Flip3DWindow *pWindow)
{
    HRESULT hr = S_OK;
    Flip3DWindow *pFront = GetFrontWindow();
    m_wheelAccumulator = 0;
    if (m_state == Flip3DRotatingToWindow)
    {
        if (pWindow == m_pRotateTarget)
            StopRotation();
        if (m_state == Flip3DRotatingToWindow)
            return hr;
    }
    if (IsListEmptyOrSingle(&m_windows) || !pFront || pFront == pWindow)
        return hr;
    int direction = 1;
    int forward = (int)DistanceBetween(pFront, pWindow, true);
    int steps = (int)DistanceBetween(pFront, pWindow, false);
    if (steps > forward)
        steps = forward;
    else
        direction = -1;
    if (!steps)
        return hr;
    m_state = Flip3DRotatingToWindow;
    double rate = c_rotateBudget / (double)steps;
    if (rate > c_rotateStepDuration)
        rate = c_rotateStepDuration;
    m_pRotateTarget = const_cast<Flip3DWindow *>(pWindow);
    m_rotateStep = (float)((double)direction * rate);
    hr = TickRepeatedRotate();
    if (FAILED(hr))
        MilTrace(hr, 0xA4F);
    return hr;
}

// 0x7FF72FD537C CFlip3D::SelectWindow
// Leaves the view for this window: a minimized window is restored at once, the shell's shows the desktop, and the
// stack rotates the window to the front while the view fades out.
HRESULT CFlip3D::SelectWindow(Flip3DWindow *pWindow)
{
    HRESULT hr = BeginExitView();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB45);
        return hr;
    }
    CDesktopManager::EnableGlobalInputHooks(false);
    if (!pWindow)
        return hr;
    CDesktopManager *pDesk = Desk();
    CWindowData *pWindowData = pWindow->m_pWindowData;
    if (pWindowData->IsMinimized())
    {
        if (pDesk->m_hEventThread)
            PostThreadMessageW(GetThreadId(pDesk->m_hEventThread), WM_DWM_SWITCHTOWINDOW, (WPARAM)pWindowData->m_hwnd,
                               0);
    }
    else if (pWindowData->m_hwnd == pDesk->m_pWindowList->m_hwndShell)
    {
        HWND hwndTray = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (hwndTray)
            PostMessageW(hwndTray, c_msgTrayShowDesktop, 1, 0);
    }
    m_pSelectedWindow = pWindow;
    if (pWindow != GetFrontWindow())
    {
        UINT steps = DistanceBetween(GetFrontWindow(), pWindow, false);
        m_state = Flip3DSelecting;
        m_rotateStep = (float)(-0.25 / (double)steps);
        hr = TickRepeatedRotate();
        if (FAILED(hr))
            MilTrace(hr, 0xB71);
    }
    return hr;
}

// 0x7FF72FD54D0 CFlip3D::SelectFrontWindow
HRESULT CFlip3D::SelectFrontWindow()
{
    HRESULT hr = SelectWindow(GetFrontWindow());
    if (FAILED(hr))
        MilTrace(hr, 0xB82);
    return hr;
}

// ---- Input ---------------------------------------------------------------------------------------------

// 0x7FF72FD2FF0 CFlip3D::ProcessKeyboardInput
// Tab / arrows rotate, Enter picks the front window, Home rotates back to the first front window, Escape leaves.
// Releasing the Win key picks the front window (unless sticky).
HRESULT CFlip3D::ProcessKeyboardInput(bool fDown, ULONG vk, bool fRepeat)
{
    HRESULT hr = S_OK;
    if (!fDown)
    {
        if (m_vkRepeat == vk)
            m_vkRepeat = 0;
        if (vk == VK_LWIN || vk == VK_RWIN)
        {
            if ((m_flags & FLIP3D_STICKY) || (GetKeyState(VK_LWIN) & 0xFF80) || (GetKeyState(VK_RWIN) & 0xFF80))
            {
                // A Win key pressed and released on its own leaves a sticky view.
                if (!(m_flags & FLIP3D_WINKEY_LAST))
                    return hr;
                hr = BeginExitView();
                if (FAILED(hr))
                    MilTrace(hr, 0x5F5);
                return hr;
            }
            hr = SelectFrontWindow();
            if (FAILED(hr))
                MilTrace(hr, 0x5E4);
        }
        return hr;
    }

    bool fEscape = vk == VK_ESCAPE;
    bool fAccepting = m_state == Flip3DEntering || m_state >= Flip3DActive;
    if (fRepeat)
    {
        m_vkRepeat = vk;
        // A held key waits for the running step and the pending wheel steps.
        fAccepting = (!m_pRotateTimeline || m_pRotateTimeline->IsFinished()) && !m_wheelAccumulator;
    }
    if (fAccepting)
    {
        bool fWinKey = vk == VK_LWIN || vk == VK_RWIN;
        m_flags = (m_flags & ~FLIP3D_WINKEY_LAST) | (fWinKey ? FLIP3D_WINKEY_LAST : 0);
        bool fRTL = (m_stateFlags & VISUAL_STATE_RTLMIRRORED) != 0;
        switch (vk)
        {
        case VK_TAB:
        case VK_LEFT:
        case VK_UP:
        case VK_RIGHT:
        case VK_DOWN:
        {
            bool fForward = vk == VK_UP || (vk == VK_LEFT && !fRTL) || (vk == VK_RIGHT && fRTL)
                            || (vk == VK_TAB && (GetKeyState(VK_SHIFT) & 0xFF80));
            hr = RotateList(fForward ? 120 : -120);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x5B2);
                return hr;
            }
            break;
        }
        case VK_RETURN:
            if (m_state >= Flip3DActive)
            {
                hr = SelectFrontWindow();
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x5C1);
                    return hr;
                }
            }
            break;
        case VK_HOME:
            if (m_state >= Flip3DActive)
            {
                hr = BeginRotateToWindow(m_pHomeWindow);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x5BA);
                    return hr;
                }
            }
            break;
        }
    }
    if (fEscape)
    {
        hr = BeginExitView();
        if (FAILED(hr))
            MilTrace(hr, 0x5F5);
    }
    return hr;
}

// 0x7FF72FD3248 CFlip3D::ProcessMouseMove
// A click on a window picks it; a click elsewhere leaves.
HRESULT CFlip3D::ProcessMouseMove(const POINT &pt, ULONG fButton, ULONG keys)
{
    HRESULT hr = S_OK;
    if ((int)m_state < Flip3DActive)
        return hr;
    Flip3DWindow *pHit = HitTest3DScene(pt);
    if (!(fButton & 1))
        return hr;
    if (keys & MK_LBUTTON)
    {
        m_pPressedWindow = pHit;
        return hr;
    }
    if (m_pPressedWindow)
    {
        bool fSelected = false;
        if (pHit && pHit == m_pPressedWindow)
        {
            fSelected = true;
            hr = SelectWindow(pHit);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x620);
                return hr;
            }
        }
        m_pPressedWindow = nullptr;
        if (fSelected)
            return hr;
    }
    hr = BeginExitView();
    if (FAILED(hr))
        MilTrace(hr, 0x628);
    return hr;
}

// 0x7FF72FD3318 CFlip3D::ProcessMouseWheel
// At most five pending steps.
HRESULT CFlip3D::ProcessMouseWheel(int delta, bool fHorizontal)
{
    HRESULT hr = S_OK;
    if ((int)m_state >= Flip3DActive || m_state == Flip3DEntering)
    {
        if (fHorizontal && (m_stateFlags & VISUAL_STATE_RTLMIRRORED))
            delta = -delta;
        int pending = (delta + m_wheelAccumulator) / 120;
        if ((pending < 0 ? -pending : pending) < 5)
        {
            hr = RotateList(delta);
            if (FAILED(hr))
                MilTrace(hr, 0x643);
        }
    }
    return hr;
}

// 0x7FF72FD33A4 CFlip3D::HitTest3DScene
// The front-most visible window whose quad the ray through the point hits (inside its window region, if any).
Flip3DWindow *CFlip3D::HitTest3DScene(const POINT &pt)
{
    Flip3DWindow *pHit = nullptr;
    D2DVector3 origin(0.0f, 0.0f, 0.0f);
    float x = (float)((double)pt.x - (m_workArea.X - (double)m_rcVirtualScreen.left));
    if (m_stateFlags & VISUAL_STATE_RTLMIRRORED)
        x = (float)(m_workArea.Width - (double)x);
    float y = (float)((double)pt.y - (m_workArea.Y - (double)m_rcVirtualScreen.top));
    float nx = (float)((double)x / m_workArea.Width - 0.5);
    float ny = (float)-((double)y / m_workArea.Height - 0.5);
    D2DVector3 nearPoint(nx * m_cameraScale, ny * m_cameraScale, -1.0f);
    D3DXVec3TransformCoord(&origin, &origin, &m_matEyeToWorld);
    D3DXVec3TransformCoord(&nearPoint, &nearPoint, &m_matEyeToWorld);
    D2DVector3 direction = nearPoint - origin;
    D3DXVec3Normalize(&direction, &direction);

    HRGN hrgn = nullptr;
    for (LIST_ENTRY *pLink = m_windows.Blink; pLink != &m_windows && !pHit; pLink = pLink->Blink)
    {
        Flip3DWindow *pWindow = Flip3DWindow::FromLink(pLink);
        if (!IsVisibleInView(pWindow))
            continue;
        // The quad's two triangles: (p, p + dx, p + dy) and (p + dx, p + dx + dy, p + dy).
        const D2DVector3 &p = pWindow->m_pos;
        D2DVector3 triangle[3] = {
            p,
            D2DVector3(p.x + pWindow->m_extent.x, p.y, p.z),
            D2DVector3(p.x, p.y + pWindow->m_extent.y, p.z),
        };
        double t, u, v;
        bool fHit = false;
        for (int i = 0; i < 2; i++)
        {
            if (i == 1)
            {
                triangle[0] = triangle[1];
                triangle[1].y = pWindow->m_extent.y + p.y;
            }
            if (IntersectRayTriangle(origin, direction, triangle, &t, &u, &v))
            {
                fHit = true;
                break;
            }
        }
        if (!fHit)
            continue;
        CWindowData *pWindowData = pWindow->m_pWindowData;
        if (pWindowData->IsMinimized() || !pWindowData->m_pClipResource)
        {
            pHit = pWindow;
            continue;
        }
        if (!hrgn)
            hrgn = CreateRectRgn(0, 0, 0, 0);
        if (!GetWindowRgnEx(pWindowData->m_hwnd, hrgn, 1))
        {
            pHit = pWindow;
            continue;
        }
        // The hit point in the window's pixels, tested against its region.
        D2DVector3 hit;
        D3DXVec3BaryCentric(&hit, &triangle[0], &triangle[1], &triangle[2], (float)u, (float)v);
        float localX = hit.x + (0.0f - p.x);
        float localY = hit.y + (0.0f - p.y);
        D2DVector2 offset, scale;
        GetMonitorToWorldTransform(&offset, &scale, &m_workArea);
        localX *= CLivePreview::ms_opacityGlassSheet / scale.x;
        localY *= CLivePreview::ms_opacityGlassSheet / scale.y;
        if (PtInRegion(hrgn, (int)localX, (int)localY))
            pHit = pWindow;
    }
    if (hrgn)
        DeleteObject(hrgn);
    return pHit;
}

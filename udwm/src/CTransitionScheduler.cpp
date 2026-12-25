#include "CTransitionScheduler.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CLivePreview.h"
#include "CTopLevelWindow3D.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Globals.h"
#include "WPF.h"
#include "platform/FrameMetrics.h"

// PORT10: not in the original. docs/CTransitionScheduler.md.

namespace
{
// What a storyboard does with a window of one of its targets: the rule of 10240's CStoryboard subclass for that target
// (its _WindowEnumCallback), which gives the begin and end rectangles and opacities the theme's transforms play between.
enum Rule : BYTE
{
    RuleFadeIn,         // CFade::_FadeWindow(true): hidden at the begin, shown now; opacity 0 to 1
    RuleFadeOut,        // CFade::_FadeWindow(false): shown at the begin, hidden now; opacity 0.99 to 0
    RuleSlideHIn,       // CSlideIn 0x18, 0x2A: from beyond the nearer side of the monitor, when it was shown
    RuleSlideHOut,      // CSlideOut 0x18, 0x2A: out past the nearer side
    RuleSlideVIn,       // CSlideIn 8: from beyond the nearer edge, top or bottom, when it was shown
    RuleSlideVInAlways, // CSlideIn 0x45
    RuleSlideVOut,      // CSlideOut 8, 0x45
    RuleMove,           // CSlide::_SlideWindow: from where it was to where it is
    RuleMoveIfRects,    // CSlideOut 0x46: a move, when the target gives a rectangle
    RulePopup,          // CFlyoutPopup: from (to) a short offset, fading in (out)
    RuleCrossFadeIn,    // CCrossFade: opacity from 0
    RuleCrossFadeOut,   // CCrossFade: opacity from 1
    RuleDesktopSwitch,  // CVirtualDesktopSwitch: a desktop's windows slide out by the monitor's width, the other's in
    RuleGeneric,        // the arrangement, launch, switch, resize and panel storyboards (see the docs): a move, and a
                        // fade when the window was shown or hidden
};

// One target of a storyboard: 10240's StoryboardInfo lists the targets, GetPVLTarget gives the theme's target group.
struct TargetRow
{
    BYTE storyboard;
    BYTE target;
    BYTE group;         // the theme's target group; 0: none (the window is not animated)
    Rule rule;
};

const TargetRow c_rgTargets[] = {
    { 3, 0x2C, 1, RuleGeneric },                                    // CReposition
    { 4, 0x19, 1, RuleFadeIn },                                     // CFadeIn
    { 5, 0x1A, 1, RuleFadeOut },                                    // CFadeOut (its callback skips 0x1C)
    { 5, 0x1B, 1, RuleFadeOut },
    { 14, 0x18, 1, RuleSlideHIn },                                  // CSlideIn (CSlideOut's groups)
    { 15, 0x08, 1, RuleSlideVIn },                                  // CSlideInLong
    { 15, 0x0B, 1, RuleMove },
    { 15, 0x45, 1, RuleSlideVInAlways },
    { 15, 0x46, 1, RuleMove },
    { 15, 0x00, 1, RuleMove },
    { 16, 0x18, 1, RuleSlideHOut },                                 // CSlideOut
    { 17, 0x08, 1, RuleSlideVOut },                                 // CSlideOutLong (CSlideInLong's groups)
    { 17, 0x0B, 1, RuleMove },
    { 17, 0x45, 1, RuleSlideVOut },
    { 17, 0x46, 1, RuleMoveIfRects },
    { 17, 0x00, 1, RuleMove },
    { 18, 0x0C, 1, RulePopup },                                     // CShowPopup (CHidePopup's groups)
    { 18, 0x0D, 1, RulePopup },
    { 18, 0x0E, 1, RulePopup },
    { 18, 0x0F, 1, RulePopup },
    { 18, 0x10, 1, RulePopup },
    { 19, 0x0C, 1, RulePopup },                                     // CHidePopup
    { 19, 0x0D, 1, RulePopup },
    { 19, 0x0E, 1, RulePopup },
    { 19, 0x0F, 1, RulePopup },
    { 19, 0x10, 1, RulePopup },
    { 34, 0x12, 2, RuleCrossFadeOut },                              // CCrossFade
    { 34, 0x13, 1, RuleCrossFadeIn },
    { 56, 0x02, 1, RuleGeneric },                                   // CLauncherLaunch
    { 56, 0x16, 1, RuleGeneric },
    { 56, 0x4D, 7, RulePopup },
    { 56, 0x4E, 7, RulePopup },
    { 56, 0x4F, 7, RulePopup },
    { 56, 0x50, 7, RulePopup },
    { 56, 0x51, 7, RulePopup },
    { 56, 0x52, 8, RulePopup },
    { 57, 0x03, 1, RuleGeneric },                                   // CLauncherDismiss
    { 57, 0x09, 2, RuleGeneric },
    { 57, 0x16, 1, RuleGeneric },
    { 57, 0x2B, 1, RuleGeneric },
    { 57, 0x4D, 7, RulePopup },
    { 57, 0x4E, 7, RulePopup },
    { 57, 0x4F, 7, RulePopup },
    { 57, 0x50, 7, RulePopup },
    { 57, 0x51, 7, RulePopup },
    { 57, 0x52, 8, RulePopup },
    { 58, 0x01, 5, RuleGeneric },                                   // CAppLaunch
    { 58, 0x03, 4, RuleGeneric },
    { 58, 0x04, 7, RuleGeneric },
    { 58, 0x16, 8, RuleGeneric },
    { 58, 0x1E, 9, RuleGeneric },
    { 59, 0x02, 1, RuleGeneric },                                   // CAppSwitch
    { 59, 0x03, 2, RuleGeneric },
    { 59, 0x16, 6, RuleGeneric },
    { 59, 0x1C, 4, RuleGeneric },
    { 59, 0x2B, 6, RuleGeneric },
    { 64, 0x17, 2, RuleGeneric },                                   // CResize
    { 67, 0x1B, 1, RuleFadeIn },                                    // CTDBN
    { 68, 0x07, 7, RuleGeneric },                                   // CAppArrangementImmediate
    { 68, 0x14, 1, RuleGeneric },
    { 68, 0x16, 4, RuleGeneric },
    { 68, 0x17, 4, RuleGeneric },
    { 68, 0x1C, 3, RuleGeneric },
    { 68, 0x1D, 3, RuleGeneric },
    { 68, 0x1F, 5, RuleGeneric },
    { 68, 0x20, 3, RuleGeneric },
    { 68, 0x21, 1, RuleGeneric },
    { 68, 0x23, 2, RuleGeneric },
    { 68, 0x24, 2, RuleGeneric },
    { 68, 0x27, 4, RuleGeneric },
    { 68, 0x2B, 3, RuleGeneric },
    { 68, 0x2C, 4, RuleGeneric },
    { 68, 0x2D, 6, RuleGeneric },
    { 68, 0x2E, 6, RuleGeneric },
    { 68, 0x2F, 3, RuleGeneric },
    { 68, 0x35, 8, RuleGeneric },
    { 68, 0x36, 8, RuleGeneric },
    { 68, 0x37, 9, RuleGeneric },
    { 68, 0x42, 4, RuleGeneric },
    { 68, 0x44, 3, RuleGeneric },
    { 68, 0x46, 3, RuleGeneric },
    { 68, 0x47, 10, RuleGeneric },
    { 68, 0x48, 11, RuleGeneric },
    { 68, 0x49, 12, RuleGeneric },
    { 68, 0x4A, 13, RuleGeneric },
    { 68, 0x54, 14, RuleGeneric },
    { 69, 0x01, 8, RuleGeneric },                                   // CAppArrangementDelayed
    { 69, 0x03, 7, RuleGeneric },
    { 69, 0x06, 6, RuleGeneric },
    { 69, 0x15, 1, RuleGeneric },
    { 69, 0x16, 4, RuleGeneric },
    { 69, 0x17, 3, RuleGeneric },
    { 69, 0x1C, 4, RuleGeneric },
    { 69, 0x1D, 4, RuleGeneric },
    { 69, 0x1E, 9, RuleGeneric },
    { 69, 0x22, 1, RuleGeneric },
    { 69, 0x25, 3, RuleGeneric },
    { 69, 0x26, 3, RuleGeneric },
    { 69, 0x27, 3, RuleGeneric },
    { 69, 0x2B, 4, RuleGeneric },
    { 69, 0x2F, 4, RuleGeneric },
    { 69, 0x34, 5, RuleGeneric },
    { 69, 0x44, 4, RuleGeneric },
    { 69, 0x46, 4, RuleGeneric },
    { 69, 0x53, 10, RuleGeneric },
    { 71, 0x28, 2, RuleGeneric },                                   // CChangePanel (CShrinkPanel's groups)
    { 71, 0x29, 1, RuleGeneric },
    { 72, 0x28, 2, RuleGeneric },                                   // CGrowPanel (CShrinkPanel's groups)
    { 72, 0x29, 1, RuleGeneric },
    { 73, 0x28, 2, RuleGeneric },                                   // CShrinkPanel
    { 73, 0x29, 1, RuleGeneric },
    { 76, 0x01, 6, RuleGeneric },                                   // CAppLaunchWithTile
    { 76, 0x03, 2, RuleGeneric },
    { 76, 0x04, 3, RuleGeneric },
    { 76, 0x05, 1, RuleGeneric },
    { 76, 0x16, 4, RuleGeneric },
    { 76, 0x1E, 5, RuleGeneric },
    { 76, 0x2B, 4, RuleGeneric },
    { 77, 0x12, 2, RuleCrossFadeOut },                              // CSSCrossFade
    { 77, 0x13, 1, RuleCrossFadeIn },
    { 77, 0x3D, 1, RuleCrossFadeIn },
    { 77, 0x3E, 3, RuleCrossFadeIn },
    { 77, 0x3F, 2, RuleCrossFadeOut },
    { 77, 0x40, 5, RuleCrossFadeIn },
    { 77, 0x41, 4, RuleCrossFadeOut },
    { 79, 0x30, 1, RuleGeneric },                                   // CInplaceResize
    { 79, 0x31, 2, RuleGeneric },
    { 79, 0x32, 4, RuleGeneric },
    { 79, 0x33, 3, RuleGeneric },
    { 80, 0x3C, 1, RuleMove },                                      // CDialogSwitch
    { 84, 0x43, 1, RuleFadeOut },                                   // CScreenshotFadeOut
    { 85, 0x19, 1, RuleFadeIn },                                    // CListFadeIn
    { 86, 0x2A, 1, RuleSlideHIn },                                  // CSlideInCharm
    { 86, 0x00, 1, RuleMove },
    { 87, 0x2A, 1, RuleSlideHOut },                                 // CSlideOutCharm (its groups have no target 0)
    { 87, 0x00, 0, RuleMove },
    { 95, 0x4B, 1, RuleDesktopSwitch },                             // CVirtualDesktopSwitch
    { 95, 0x4C, 1, RuleDesktopSwitch },
};

// The storyboards 10240's CStoryboardFactory makes that have no target: CNoAnimation, and CAppLaunchSwitch, which plays
// CAppLaunch or CAppSwitch by the immersive state (0x180091660); OpenDWM's desktop has none, so it plays CAppSwitch.
const int c_storyboardNoAnimation = 65;
const int c_storyboardAppLaunchSwitch = 70;
const int c_storyboardAppSwitch = 59;
const int c_storyboardHidePopup = 19;
const int c_storyboardTDBN = 67;            // abandons CHidePopup's (CTDBN::_WindowEnumCallback 0x180097210)
const int c_storyboardDesktopSwitch = 95;   // tracks every window from its begin
const DWORD c_targetGutter = 0x16;          // TransitionBitmap's gutter (10240 twinui _TagDividerBitmap)

int PlayedStoryboard(int storyboard)
{
    return storyboard == c_storyboardAppLaunchSwitch ? c_storyboardAppSwitch : storyboard;
}

const TargetRow *FindTarget(int storyboard, DWORD target)
{
    storyboard = PlayedStoryboard(storyboard);
    target &= TRANSITION_TARGET_MASK;
    for (UINT i = 0; i < ARRAYSIZE(c_rgTargets); i++)
    {
        if (c_rgTargets[i].storyboard == storyboard && c_rgTargets[i].target == target)
            return &c_rgTargets[i];
    }
    return nullptr;
}

bool IsKnownStoryboard(int storyboard)
{
    if (storyboard == c_storyboardNoAnimation || storyboard == c_storyboardAppLaunchSwitch)
        return true;
    for (UINT i = 0; i < ARRAYSIZE(c_rgTargets); i++)
    {
        if (c_rgTargets[i].storyboard == storyboard)
            return true;
    }
    return false;
}

// Shown: visible, not cloaked and not being destroyed.
bool IsShown(const CWindowData *pWindowData)
{
    return pWindowData->IsVisible() && !pWindowData->IsCloaked() &&
           !(pWindowData->m_flags0 & WD0_SPRITE_DESTROY_PENDING);
}

bool WasShown(const CWindowData *pWindowData)
{
    if (pWindowData->m_transitionFlags & WDT_BEGIN_RECORDED)
        return (pWindowData->m_transitionFlags & WDT_BEGIN_SHOWN) != 0;
    return IsShown(pWindowData);
}

RECT BeginRect(const CWindowData *pWindowData)
{
    if (pWindowData->m_transitionFlags & WDT_BEGIN_RECORDED)
        return pWindowData->m_rcTransitionBegin;
    return pWindowData->m_rcVisual;
}

// CSlide::_SlideWindowHorizontally (0x18003C034): the distance that takes the window past the nearer side of rcMonitor.
int SlideDistanceX(const RECT &rc, const RECT &rcMonitor)
{
    if (abs(rcMonitor.right - rc.right) >= abs(rcMonitor.left - rc.left))
        return rcMonitor.left - rc.right;
    return rcMonitor.right - rc.left;
}

// CSlide::_SlideWindowVertically (0x180093AA8).
int SlideDistanceY(const RECT &rc, const RECT &rcMonitor)
{
    if (abs(rcMonitor.bottom - rc.bottom) >= abs(rcMonitor.top - rc.top))
        return rcMonitor.top - rc.bottom;
    return rcMonitor.bottom - rc.top;
}

// CFlyoutPopup::GetPopupOffsetForTarget (0x180004C10): the offset a popup comes from, in pixels at 96 DPI,
// scaled to the DPI of its monitor.
bool GetPopupOffset(DWORD target, const RECT &rc, int *pdx, int *pdy)
{
    const double scale = FrameMetrics::MonitorScale(MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST));
    *pdx = 0;
    *pdy = 0;
    switch (target)
    {
    case 0x0C: *pdx = (int)(scale * 40.0); return true;
    case 0x0D: *pdx = (int)(scale * -40.0); return true;
    case 0x0E: *pdy = (int)(scale * 40.0); return true;
    case 0x0F: *pdy = (int)(scale * -40.0); return true;
    case 0x4D: *pdx = (int)(scale * 80.0); return true;
    case 0x4E: *pdx = (int)(scale * -80.0); return true;
    case 0x4F: *pdy = (int)(scale * 80.0); return true;
    case 0x50: *pdy = (int)(scale * -80.0); return true;
    default: return false;
    }
}

// CStoryboard's begin and end rectangles from the target (10240 CSlide::_SlideWindow 0x1800938A8 and the others).
void ApplyRectOverrides(const CWindowData *pWindowData, TransitionPlay *pPlay)
{
    if (pWindowData->m_transitionTarget & TRANSITION_BEGIN_RECT)
        pPlay->rcBegin = pWindowData->m_rgTransitionRects[1];
    if (pWindowData->m_transitionTarget & TRANSITION_END_RECT)
        pPlay->rcEnd = pWindowData->m_rgTransitionRects[3];
}

// The window list, bottom to top.
CWindowData *FirstWindow()
{
    LIST_ENTRY *pHead = &Desk()->m_pWindowList->m_listHead;
    return pHead->Flink == pHead ? nullptr : CONTAINING_RECORD(pHead->Flink, CWindowData, m_link);
}

CWindowData *NextWindow(CWindowData *pWindowData)
{
    LIST_ENTRY *pHead = &Desk()->m_pWindowList->m_listHead;
    return pWindowData->m_link.Flink == pHead ? nullptr : CONTAINING_RECORD(pWindowData->m_link.Flink, CWindowData, m_link);
}

void SetLinearIfEmpty(TransitionTheme::Transform *pTransform)
{
    if (!pTransform->bezier[0] && !pTransform->bezier[1] && !pTransform->bezier[2] && !pTransform->bezier[3])
    {
        pTransform->bezier[2] = 1.0f;
        pTransform->bezier[3] = 1.0f;
    }
}
}

const double CTransitionScheduler::c_holdLimit = 1.0;

void CTransitionScheduler::ReleaseSnapshot(CWindowData *pWindowData)
{
    if (pWindowData->m_transitionFlags & WDT_SNAPSHOT)
    {
        pWindowData->m_transitionFlags &= ~WDT_SNAPSHOT;
        pWindowData->ClearSnapshot(true, false);
    }
}
DWORD(WINAPI *CTransitionScheduler::s_pfnGetTickCountForTests)() = nullptr;

CTransitionScheduler::CTransitionScheduler()
{
    memset(m_rgSlots, 0, sizeof(m_rgSlots));
    m_hAnimations = nullptr;
    m_hTiming = nullptr;
    m_fThemeRead = false;
    m_pGutterBitmap = nullptr;
}

CTransitionScheduler::~CTransitionScheduler()
{
    CloseTheme();
    ReleaseInterface(m_pGutterBitmap);
}

// PROTOCOL: OpenDWM 1.5's bitmap (CWindowList::TransitionBitmap), 10240's CTransitionVisualController::
// RegisterTransitionBitmap (udwm 0x18008CC68). Target 0x16 is the gutter, one for every window and replaced by each:
// twinui's snap divider, drawn beside a playing window whose target has a gutter flag (CTopLevelWindow3D). 10240 also
// keeps a bitmap per window and target for its own storyboards' visuals (an app launched from a tile, the arrangements),
// which these storyboards do not have here: such a bitmap is accepted and not kept.
HRESULT CTransitionScheduler::TransitionBitmap(DWORD target, UINT cx, UINT cy, const void *pvBits,
                                               unsigned __int64 cbBits)
{
    if (target != c_targetGutter)
        return S_OK;
    if (cbBits < 4 * (unsigned __int64)cx * cy)
        return E_INVALIDARG;
    CBitmapSource *pBitmap = nullptr;
    HRESULT hr = CBitmapSource::Create(cx, cy, cx, cy, pvBits, Desk()->m_pChannel, &pBitmap);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F10);
        return hr;
    }
    ReleaseInterface(m_pGutterBitmap);
    m_pGutterBitmap = pBitmap;
    return hr;
}

void __cdecl CTransitionScheduler::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

DWORD CTransitionScheduler::Now()
{
    return s_pfnGetTickCountForTests ? s_pfnGetTickCountForTests() : GetTickCount();
}

void GetTransitionMonitorRect(const RECT *prc, RECT *prcMonitor)
{
    MONITORINFO info = { sizeof(info) };
    HMONITOR hMonitor = MonitorFromRect(prc, MONITOR_DEFAULTTONEAREST);
    if (hMonitor && GetMonitorInfoW(hMonitor, &info))
    {
        *prcMonitor = info.rcMonitor;
        return;
    }
    SetRect(prcMonitor, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
}

// 10240 CStoryboard::IsEnabled (0x18000FC58): animations on (10240's flag at +0x15) and not starting up; and here, a
// uxtheme that has the theme's animations.
bool CTransitionScheduler::IsEnabled()
{
    CDesktopManager *pDesk = Desk();
    return TransitionTheme::IsSupported() && pDesk->m_bMinAnimateEnabled &&
           !(pDesk->m_startupFlags0 & DWM_PREF_STARTUP_IN_PROGRESS) &&
           CDesktopManager::IsFeatureEnabled(DwmFeatureAnimatedTransitions);
}

bool CTransitionScheduler::EnsureTheme()
{
    if (!m_fThemeRead)
    {
        m_fThemeRead = true;
        m_hAnimations = TransitionTheme::OpenAnimations();
        m_hTiming = TransitionTheme::OpenTimingFunctions();
    }
    return m_hAnimations != nullptr;
}

void CTransitionScheduler::CloseTheme()
{
    TransitionTheme::Close(m_hAnimations);
    TransitionTheme::Close(m_hTiming);
    m_hAnimations = nullptr;
    m_hTiming = nullptr;
    m_fThemeRead = false;
}

int CTransitionScheduler::FindSlot(int storyboard) const
{
    // The oldest storyboard of that id.
    int iFound = -1;
    for (int i = 0; i < (int)c_cMaxStoryboards; i++)
    {
        if (m_rgSlots[i].storyboard == storyboard &&
            (iFound < 0 || (int)(m_rgSlots[i].tickBegin - m_rgSlots[iFound].tickBegin) < 0))
            iFound = i;
    }
    return iFound;
}

bool CTransitionScheduler::AnySetup() const
{
    for (UINT i = 0; i < c_cMaxStoryboards; i++)
    {
        if (m_rgSlots[i].storyboard)
            return true;
    }
    return false;
}

void CTransitionScheduler::OnWindowChanging(CWindowData *pWindowData)
{
    CheckTimeouts();
    if (!AnySetup() || (pWindowData->m_transitionFlags & WDT_BEGIN_RECORDED))
        return;
    pWindowData->m_rcTransitionBegin = pWindowData->m_rcVisual;
    pWindowData->m_transitionFlags |= WDT_BEGIN_RECORDED;
    if (IsShown(pWindowData))
        pWindowData->m_transitionFlags |= WDT_BEGIN_SHOWN;
    else
        pWindowData->m_transitionFlags &= ~WDT_BEGIN_SHOWN;
}

bool CTransitionScheduler::IsHeld(const CWindowData *pWindowData)
{
    return pWindowData->m_transitionTracking != 0;
}

void CTransitionScheduler::GetHoldFrame(const CWindowData *pWindowData, TransitionFrame *pFrame)
{
    RECT rc = BeginRect(pWindowData);
    pFrame->x = rc.left;
    pFrame->y = rc.top;
    pFrame->scaleX = 1.0;
    pFrame->scaleY = 1.0;
    pFrame->originX = 0.5;
    pFrame->originY = 0.5;
    pFrame->alpha = WasShown(pWindowData) ? 1.0 : 0.0;
}

void CTransitionScheduler::Track(CWindowData *pWindowData, int iSlot)
{
    OnWindowChanging(pWindowData);
    pWindowData->m_transitionTracking |= (WORD)(1u << iSlot);
}

// A window leaves a storyboard. When no other storyboard holds it, a held window shows its real state (StopAnimation).
void CTransitionScheduler::Untrack(CWindowData *pWindowData, int iSlot, bool fEnded)
{
    UNREFERENCED_PARAMETER(fEnded);
    WORD bit = (WORD)(1u << iSlot);
    if (!(pWindowData->m_transitionTracking & bit))
        return;
    pWindowData->m_transitionTracking &= ~bit;
    if (pWindowData->m_transitionTracking)
        return;
    CTopLevelWindow3D *p3D = pWindowData->m_p3D;
    if (p3D && p3D->IsTransitionHeld())
        p3D->ReleaseTransition();
    else if (!p3D || !p3D->IsInTransition())
        ReleaseSnapshot(pWindowData);
}

// The begin states belong to the storyboards set up; when none is left they go.
void CTransitionScheduler::ForgetBeginStates()
{
    if (AnySetup())
        return;
    for (CWindowData *pWindowData = FirstWindow(); pWindowData; pWindowData = NextWindow(pWindowData))
        pWindowData->m_transitionFlags &= ~(WDT_BEGIN_RECORDED | WDT_BEGIN_SHOWN);
}

// 10240 CStoryboard::OnStoryboardTimeout (0x180091B14: _EnumerateWindows(2), then CStoryboard::Abandon 0x180090410):
// the windows show what they are.
void CTransitionScheduler::Abandon(int iSlot)
{
    m_rgSlots[iSlot].storyboard = 0;
    CWindowData *pWindowData = FirstWindow();
    while (pWindowData)
    {
        CWindowData *pNext = NextWindow(pWindowData);
        Untrack(pWindowData, iSlot, false);
        pWindowData = pNext;
    }
    ForgetBeginStates();
}

void CTransitionScheduler::CheckTimeouts()
{
    DWORD now = Now();
    for (int i = 0; i < (int)c_cMaxStoryboards; i++)
    {
        if (m_rgSlots[i].storyboard && now - m_rgSlots[i].tickBegin > c_setupTimeoutMs)
            Abandon(i);
    }
}

// 10240 CWindowList::StartTransition (0x18002BCF8) and CAnimationScheduler::OnBeginTransitionRequestFromStoryboard
// (0x18000C1BC): a storyboard of the same id and GUID set up already continues; at most 10; E_INVALIDARG for an id
// CStoryboardFactory::Create (0x180010EF4) does not know, and when animations are off. Every window of one of the storyboard's targets is tracked from now; the desktop switch tracks every window.
HRESULT CTransitionScheduler::BeginTransition(int storyboard, const GUID &guid)
{
    CheckTimeouts();
    if (!IsKnownStoryboard(storyboard))
        return E_INVALIDARG;
    for (int i = 0; i < (int)c_cMaxStoryboards; i++)
    {
        if (m_rgSlots[i].storyboard == storyboard && IsEqualGUID(m_rgSlots[i].guid, guid))
            return S_OK;
    }
    if (!IsEnabled() || !EnsureTheme())
        return E_INVALIDARG;
    int iSlot = -1;
    for (int i = 0; i < (int)c_cMaxStoryboards; i++)
    {
        if (!m_rgSlots[i].storyboard)
        {
            iSlot = i;
            break;
        }
    }
    if (iSlot < 0)
        return E_INVALIDARG;

    m_rgSlots[iSlot].storyboard = storyboard;
    m_rgSlots[iSlot].guid = guid;
    m_rgSlots[iSlot].tickBegin = Now();
    for (CWindowData *pWindowData = FirstWindow(); pWindowData; pWindowData = NextWindow(pWindowData))
    {
        if (storyboard == c_storyboardDesktopSwitch || FindTarget(storyboard, pWindowData->m_transitionTarget))
            Track(pWindowData, iSlot);
    }
    return S_OK;
}

// 10240 CAnimationScheduler::OnWindowTransitionTargetChanged (0x18000C710): the target replaces the window's (a kept
// one's 0x2000000 stays), with its rectangles. An exit target snapshots the window, so that it can be drawn hidden. The
// storyboards set up track a window of one of their targets from now.
void CTransitionScheduler::WindowTransition(CWindowData *pWindowData, DWORD target, const RECT *prgRects)
{
    CheckTimeouts();
    pWindowData->m_transitionTarget = (pWindowData->m_transitionTarget & TRANSITION_KEPT) | target;
    memcpy(pWindowData->m_rgTransitionRects, prgRects, sizeof(pWindowData->m_rgTransitionRects));

    if ((target & TRANSITION_EXIT) && !(target & TRANSITION_NO_SNAPSHOT) && !pWindowData->m_pSnapshot &&
        pWindowData->IsVisible() && pWindowData->m_pTopLevel && IsEnabled())
    {
        if (SUCCEEDED(pWindowData->SnapshotWindow()) && pWindowData->m_pSnapshot)
        {
            pWindowData->m_transitionFlags |= WDT_SNAPSHOT;
            pWindowData->m_transitionTarget |= TRANSITION_SNAPSHOT_TAKEN;
            // Its images are rendered now, with the content the window has at the tag.
            if (pWindowData->m_p3D)
                pWindowData->m_p3D->PrepareTransitionSnapshot();
        }
    }

    for (int i = 0; i < (int)c_cMaxStoryboards; i++)
    {
        int storyboard = m_rgSlots[i].storyboard;
        if (!storyboard || (pWindowData->m_transitionTracking & (1u << i)))
            continue;
        if (storyboard == c_storyboardDesktopSwitch || FindTarget(storyboard, target))
        {
            Track(pWindowData, i);
            // It may have changed before it was tagged: it goes back to its begin state.
            if (pWindowData->m_p3D && (IsShown(pWindowData) != WasShown(pWindowData) ||
                                       pWindowData->m_rcVisual.left != pWindowData->m_rcTransitionBegin.left ||
                                       pWindowData->m_rcVisual.top != pWindowData->m_rcTransitionBegin.top))
                pWindowData->m_p3D->HoldTransition();
        }
    }
}

// 10240 CWindowList::EndTransition (0x18002BC64), CAnimationScheduler::OnEndTransitionRequestFromStoryboard (0x18000C080)
// and CStoryboard::OnEndTransitionRequest: every window of the storyboard's targets that is visible, or not leaving,
// plays its rule; the others it held show what they are. Targets go back to none unless sticky.
void CTransitionScheduler::EndTransition(int storyboard)
{
    CheckTimeouts();
    int iSlot = FindSlot(storyboard);
    if (iSlot < 0)
        return;
    m_rgSlots[iSlot].storyboard = 0;
    WORD bit = (WORD)(1u << iSlot);

    UINT rgStagger[16] = {};
    bool fAnyMatched = false;
    CWindowData *pWindowData = FirstWindow();
    while (pWindowData)
    {
        CWindowData *pNext = NextWindow(pWindowData);
        DWORD target = pWindowData->m_transitionTarget;
        bool fMatched;
        if (storyboard == c_storyboardDesktopSwitch)
            fMatched = (pWindowData->m_transitionTracking & bit) != 0;
        else
            fMatched = FindTarget(storyboard, target) != nullptr &&
                       ((pWindowData->m_dwStyle & WS_VISIBLE) || !(target & TRANSITION_EXIT) ||
                        (pWindowData->m_transitionFlags & WDT_SNAPSHOT));
        if (fMatched)
        {
            fAnyMatched = true;
            PlayWindow(pWindowData, storyboard, rgStagger);
            if (!(target & TRANSITION_STICKY) && storyboard != c_storyboardDesktopSwitch)
                pWindowData->m_transitionTarget = (target & TRANSITION_KEPT) | TRANSITION_TARGET_NONE;
        }
        Untrack(pWindowData, iSlot, true);
        pWindowData = pNext;
    }

    // CTDBN, for a window it fades in, abandons CHidePopup's storyboard.
    if (storyboard == c_storyboardTDBN && fAnyMatched)
    {
        int iHide = FindSlot(c_storyboardHidePopup);
        if (iHide >= 0)
            Abandon(iHide);
    }
    ForgetBeginStates();
}

// The rule of the window's target, then the theme's group: the window's CTopLevelWindow3D plays it.
void CTransitionScheduler::PlayWindow(CWindowData *pWindowData, int storyboard, UINT *pStagger)
{
    CTopLevelWindow3D *p3D = pWindowData->m_p3D;
    if (!p3D || (pWindowData->m_flags0 & WD0_TRANSITIONS_DISABLED) || Desk()->m_pFlip3D->m_state)
        return;

    DWORD target = pWindowData->m_transitionTarget & TRANSITION_TARGET_MASK;
    Rule rule;
    BYTE group;
    if (storyboard == c_storyboardDesktopSwitch)
    {
        rule = RuleDesktopSwitch;
        group = 1;
    }
    else
    {
        const TargetRow *pRow = FindTarget(storyboard, target);
        rule = pRow->rule;
        group = pRow->group;
    }
    if (!group)
        return;

    bool fShown = IsShown(pWindowData);
    bool fWasShown = WasShown(pWindowData);
    bool fChanged = fShown != fWasShown;
    RECT rcNow = pWindowData->m_rcVisual;
    RECT rcMonitor;
    GetTransitionMonitorRect(&rcNow, &rcMonitor);

    TransitionPlay *pPlay = (TransitionPlay *)WPF::g_pProcessHeap->AllocClear(sizeof(TransitionPlay));
    if (!pPlay)
        return;
    pPlay->rcBegin = rcNow;
    pPlay->rcEnd = rcNow;
    pPlay->alphaBegin = 1.0f;
    pPlay->alphaEnd = 1.0f;
    pPlay->gutter = pWindowData->m_transitionTarget & (TRANSITION_GUTTER_LEFT | TRANSITION_GUTTER_RIGHT);
    bool fPlay = true;
    switch (rule)
    {
    case RuleFadeIn:
    case RuleFadeOut:
    {
        // CFade::_FadeWindow (0x1800012D4): only a window whose visibility changed that way.
        bool fIn = rule == RuleFadeIn;
        fPlay = fChanged && fShown == fIn;
        pPlay->alphaBegin = fIn ? 0.0f : 0.99f;
        pPlay->alphaEnd = 1.0f - pPlay->alphaBegin;
        break;
    }
    case RuleSlideHIn:
    case RuleSlideVIn:
    case RuleSlideVInAlways:
    {
        if (rule == RuleSlideVIn)
            fPlay = fChanged && fShown;
        else if (rule == RuleSlideHIn)
            fPlay = (fChanged && fShown) || (target == 0x2A && (pWindowData->m_dwStyle & WS_VISIBLE));
        if (rule == RuleSlideHIn)
            OffsetRect(&pPlay->rcBegin, SlideDistanceX(rcNow, rcMonitor), 0);
        else
            OffsetRect(&pPlay->rcBegin, 0, SlideDistanceY(rcNow, rcMonitor));
        ApplyRectOverrides(pWindowData, pPlay);
        break;
    }
    case RuleSlideHOut:
    case RuleSlideVOut:
        pPlay->rcBegin = BeginRect(pWindowData);
        if (rule == RuleSlideHOut)
            OffsetRect(&pPlay->rcEnd, SlideDistanceX(rcNow, rcMonitor), 0);
        else
            OffsetRect(&pPlay->rcEnd, 0, SlideDistanceY(rcNow, rcMonitor));
        ApplyRectOverrides(pWindowData, pPlay);
        break;
    case RuleMoveIfRects:
        fPlay = (pWindowData->m_transitionTarget & (TRANSITION_BEGIN_RECT | TRANSITION_END_RECT)) != 0;
        // fall through
    case RuleMove:
    case RuleGeneric:
    {
        RECT rcBegin = BeginRect(pWindowData);
        OffsetRect(&pPlay->rcBegin, rcBegin.left - rcNow.left, rcBegin.top - rcNow.top);
        ApplyRectOverrides(pWindowData, pPlay);
        if (rule == RuleGeneric)
        {
            pPlay->alphaBegin = fWasShown ? 1.0f : 0.0f;
            pPlay->alphaEnd = fShown ? 1.0f : 0.0f;
        }
        break;
    }
    case RulePopup:
    {
        // CFlyoutPopup::_WindowEnumCallback (0x1800048B0): shown, from the offset and transparent; hidden, to the
        // opposite offset, fading out.
        int dx, dy;
        bool fOffset = GetPopupOffset(target, rcNow, &dx, &dy);
        if (fShown)
        {
            if (fOffset)
                OffsetRect(&pPlay->rcBegin, dx, dy);
            pPlay->alphaBegin = 0.0f;
            pPlay->alphaEnd = 1.0f;
        }
        else
        {
            if (fOffset)
                OffsetRect(&pPlay->rcEnd, -dx, -dy);
            pPlay->alphaBegin = 1.0f;
            pPlay->alphaEnd = 0.0f;
        }
        ApplyRectOverrides(pWindowData, pPlay);
        break;
    }
    case RuleCrossFadeIn:
        pPlay->alphaBegin = 0.0f;
        break;
    case RuleCrossFadeOut:
        pPlay->alphaEnd = 0.0f;
        break;
    case RuleDesktopSwitch:
    {
        // CVirtualDesktopSwitch::_WindowEnumCallback (0x180097290): 0x4B, the old desktop leaves to the left and the new one comes from the
        // right; 0x4C, the other way. The direction is the tagged window's.
        fPlay = fChanged;
        int direction = 1;
        for (CWindowData *p = FirstWindow(); p; p = NextWindow(p))
        {
            if ((p->m_transitionTarget & TRANSITION_TARGET_MASK) == 0x4C)
            {
                direction = -1;
                break;
            }
        }
        int cx = (rcMonitor.right - rcMonitor.left) * direction;
        if (fShown)
            OffsetRect(&pPlay->rcBegin, cx, 0);
        else
            OffsetRect(&pPlay->rcEnd, -cx, 0);
        break;
    }
    }

    if (fPlay && TransitionTheme::GetGroup(m_hAnimations, m_hTiming, PlayedStoryboard(storyboard), group, &pPlay->group))
    {
        for (UINT i = 0; i < pPlay->group.cTransforms; i++)
            SetLinearIfEmpty(&pPlay->group.transforms[i]);
        UINT &index = pStagger[group & 15];
        if (pPlay->group.flags & TransitionTheme::c_groupHasStagger)
        {
            DWORD delay = index * pPlay->group.staggerMs;
            pPlay->delayMs = delay < pPlay->group.staggerCapMs ? delay : pPlay->group.staggerCapMs;
        }
        index++;
        p3D->PlayTransition(pPlay);     // takes pPlay
        return;
    }
    WPF::g_pProcessHeap->Free(pPlay);
}

double CTransitionScheduler::GetDuration(const TransitionPlay &play)
{
    DWORD end = 0;
    for (UINT i = 0; i < play.group.cTransforms; i++)
    {
        DWORD transformEnd = play.group.transforms[i].startMs + play.group.transforms[i].durationMs;
        if (transformEnd > end)
            end = transformEnd;
    }
    return (double)(end + play.delayMs) / 1000.0;
}

// The y of a cubic Bezier from (0, 0) to (1, 1) at x: t found by bisection (x(t) rises on [0, 1] for x1, x2 in [0, 1]).
double CTransitionScheduler::EvaluateBezier(const float *pBezier, double x)
{
    if (x <= 0.0)
        return 0.0;
    if (x >= 1.0)
        return 1.0;
    double x1 = pBezier[0], y1 = pBezier[1], x2 = pBezier[2], y2 = pBezier[3];
    double lo = 0.0, hi = 1.0, t = x;
    for (int i = 0; i < 40; i++)
    {
        t = (lo + hi) * 0.5;
        double u = 1.0 - t;
        double xt = 3.0 * u * u * t * x1 + 3.0 * u * t * t * x2 + t * t * t;
        if (xt < x)
            lo = t;
        else
            hi = t;
    }
    double u = 1.0 - t;
    return 3.0 * u * u * t * y1 + 3.0 * u * t * t * y2 + t * t * t;
}

// 10240 CAnimationEngine's transforms, as CAnimatedTransitionVisual applies them: each moves its property from where it
// starts (its initial value, else the window's begin value) to its target (the window's end value when it takes the
// caller's values), along its timing function, from its start for its duration, after the group's stagger. A transform
// later in the list takes over its property once it starts. Without a translation the window stays at its begin
// rectangle; without an opacity it is opaque. Clips and 10240's undocumented kinds (258, 260) are not drawn.
void CTransitionScheduler::Evaluate(const TransitionPlay &play, double elapsedMs, TransitionFrame *pFrame)
{
    pFrame->x = play.rcBegin.left;
    pFrame->y = play.rcBegin.top;
    pFrame->scaleX = 1.0;
    pFrame->scaleY = 1.0;
    pFrame->originX = 0.5;
    pFrame->originY = 0.5;
    pFrame->alpha = 1.0;

    double t = elapsedMs - (double)play.delayMs;
    bool rgSeen[3] = {};
    for (UINT i = 0; i < play.group.cTransforms; i++)
    {
        const TransitionTheme::Transform &transform = play.group.transforms[i];
        if (transform.type > TransitionTheme::TransformOpacity)
            continue;
        bool fStarted = t >= (double)transform.startMs;
        if (rgSeen[transform.type] && !fStarted)
            continue;
        rgSeen[transform.type] = true;

        double progress;
        if (!fStarted)
            progress = 0.0;
        else if (!transform.durationMs)
            progress = 1.0;
        else
            progress = (t - (double)transform.startMs) / (double)transform.durationMs;
        double eased = EvaluateBezier(transform.bezier, progress);
        bool fUser = (transform.flags & TransitionTheme::TransformUserValues) != 0;
        bool fInitial = (transform.flags & TransitionTheme::TransformHasInitial) != 0;

        switch (transform.type)
        {
        case TransitionTheme::TransformTranslate:
        {
            double fromX, fromY, toX, toY;
            if (fUser)
            {
                fromX = play.rcBegin.left;
                fromY = play.rcBegin.top;
                toX = play.rcEnd.left;
                toY = play.rcEnd.top;
            }
            else
            {
                fromX = play.rcEnd.left + (fInitial ? transform.initialX : 0.0f);
                fromY = play.rcEnd.top + (fInitial ? transform.initialY : 0.0f);
                toX = play.rcEnd.left + transform.x;
                toY = play.rcEnd.top + transform.y;
            }
            pFrame->x = fromX + (toX - fromX) * eased;
            pFrame->y = fromY + (toY - fromY) * eased;
            break;
        }
        case TransitionTheme::TransformScale:
        {
            double cxEnd = play.rcEnd.right - play.rcEnd.left;
            double cyEnd = play.rcEnd.bottom - play.rcEnd.top;
            double fromX = 1.0, fromY = 1.0, toX = transform.x, toY = transform.y;
            if (fUser)
            {
                fromX = cxEnd > 0.0 ? (play.rcBegin.right - play.rcBegin.left) / cxEnd : 1.0;
                fromY = cyEnd > 0.0 ? (play.rcBegin.bottom - play.rcBegin.top) / cyEnd : 1.0;
                toX = 1.0;
                toY = 1.0;
            }
            if (fInitial)
            {
                fromX = transform.initialX;
                fromY = transform.initialY;
            }
            pFrame->scaleX = fromX + (toX - fromX) * eased;
            pFrame->scaleY = fromY + (toY - fromY) * eased;
            if (transform.flags & TransitionTheme::TransformHasOrigin)
            {
                pFrame->originX = transform.originX;
                pFrame->originY = transform.originY;
            }
            break;
        }
        case TransitionTheme::TransformOpacity:
        {
            double from = fInitial ? transform.initialX : play.alphaBegin;
            double to = fUser ? play.alphaEnd : transform.x;
            pFrame->alpha = from + (to - from) * eased;
            break;
        }
        }
    }
    if (pFrame->alpha < 0.0)
        pFrame->alpha = 0.0;
    else if (pFrame->alpha > 1.0)
        pFrame->alpha = 1.0;
}

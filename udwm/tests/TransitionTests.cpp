// PORT10: 10240's transitions (docs/CTransitionScheduler.md): the storyboards the shell begins and ends, the windows they
// hold and play, and the theme's transforms. Windows 7 has none.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "FakeWindow.h"
#include "WindowTestHelpers.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "CTransitionScheduler.h"
#include "CBitmapSource.h"
#include "CImage.h"
#include "CSecondaryWindowRepresentation.h"
#include "CWindowSnapshot.h"
#include "platform/Platform.h"
#include "platform/TransitionTheme.h"
#include "WPF.h"

namespace
{
bool Near(double a, double b)
{
    return fabs(a - b) < 1e-4;
}

// uxtheme's TA_TRANSFORM_2D, TA_TRANSFORM_OPACITY and TA_CUBIC_BEZIER.
struct RawTransform
{
    DWORD type, timing, start, duration, flags;
    float values[6];
};
struct RawBezier
{
    DWORD type;
    float x0, y0, x1, y1;
};

// What 10240's Aero.msstyles has for the storyboards played here (shared/transitions10/animations10240.txt): 86 (the
// charm's slide in) and 87 (out), group 1: a translation by the DWM's values, 550 ms; 5 (fade out), group 1: an opacity
// to 0, 167 ms, linear.
const RawTransform c_slide = { 0, 4, 0, 550, 0x1, { 0, 0, 0, 0, 0, 0 } };
const RawTransform c_fadeOut = { 2, 1, 0, 167, 0x0, { 0, 0 } };

bool FindGroup(int iStoryboard, int iTarget, const RawTransform **ppTransform, DWORD *pFlags)
{
    if ((iStoryboard == 86 || iStoryboard == 87) && iTarget == 1)
    {
        *ppTransform = &c_slide;
        *pFlags = 0x4;
        return true;
    }
    if (iStoryboard == 5 && iTarget == 1)
    {
        *ppTransform = &c_fadeOut;
        *pFlags = 0;
        return true;
    }
    return false;
}

HRESULT WINAPI FakeGetThemeAnimationProperty(HTHEME, int iStoryboard, int iTarget, int eProperty, void *pv, DWORD cb,
                                             DWORD *pcb)
{
    const RawTransform *pTransform;
    DWORD flags;
    if (!FindGroup(iStoryboard, iTarget, &pTransform, &flags) || cb < sizeof(DWORD))
        return E_INVALIDARG;
    DWORD value = 0;
    switch (eProperty)
    {
    case 0: value = flags; break;           // TAP_FLAGS
    case 1: value = 1; break;               // TAP_TRANSFORMCOUNT
    case 2: value = 0; break;               // TAP_STAGGERDELAY
    case 3: value = 10000; break;           // TAP_STAGGERDELAYCAP
    default: return E_INVALIDARG;
    }
    *(DWORD *)pv = value;
    *pcb = sizeof(DWORD);
    return S_OK;
}

HRESULT WINAPI FakeGetThemeAnimationTransform(HTHEME, int iStoryboard, int iTarget, DWORD index, void *pv, DWORD cb,
                                              DWORD *pcb)
{
    const RawTransform *pTransform;
    DWORD flags;
    if (!FindGroup(iStoryboard, iTarget, &pTransform, &flags) || index || cb < sizeof(RawTransform))
        return E_INVALIDARG;
    memcpy(pv, pTransform, sizeof(RawTransform));
    *pcb = sizeof(RawTransform);
    return S_OK;
}

HRESULT WINAPI FakeGetThemeTimingFunction(HTHEME, int id, void *pv, DWORD cb, DWORD *pcb)
{
    const RawBezier linear = { 1, 0.0f, 0.0f, 1.0f, 1.0f };
    const RawBezier decelerate = { 1, 0.1f, 0.9f, 0.2f, 1.0f };     // 10240's timing function 4
    if (cb < sizeof(RawBezier) || (id != 1 && id != 4))
        return E_INVALIDARG;
    memcpy(pv, id == 4 ? &decelerate : &linear, sizeof(RawBezier));
    *pcb = sizeof(RawBezier);
    return S_OK;
}

DWORD s_tick;
DWORD WINAPI FakeTick()
{
    return s_tick;
}

// A 10240 desktop with animations on, the fake theme above, a scheduler and a clock the test moves.
struct TransitionFixture
{
    TransitionFixture()
    {
        Platform::SetOsBuildForTests(Platform::c_build10240);
        Bind("GetThemeAnimationProperty", (void *)FakeGetThemeAnimationProperty);
        Bind("GetThemeAnimationTransform", (void *)FakeGetThemeAnimationTransform);
        Bind("GetThemeTimingFunction", (void *)FakeGetThemeTimingFunction);
        TransitionTheme::SetThemeForTests((HTHEME)0x1111, (HTHEME)0x2222);
        s_tick = 1000;
        CTransitionScheduler::s_pfnGetTickCountForTests = FakeTick;
        pDesk = Desk();
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CTransitionScheduler));
        pDesk->m_pTransitions = new (pv) CTransitionScheduler();
        pDesk->m_bMinAnimateEnabled = 1;
        pDesk->m_dpiScaleX = 1.0;
        pDesk->m_dpiScaleY = 1.0;
        CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, true);
        SetGlobalTime(100.0);
    }

    ~TransitionFixture()
    {
        delete pDesk->m_pTransitions;
        pDesk->m_pTransitions = nullptr;
        TransitionTheme::SetThemeForTests(nullptr, nullptr);
        CTransitionScheduler::s_pfnGetTickCountForTests = nullptr;
        pDesk->m_bMinAnimateEnabled = 0;
        CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, false);
        Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
        SetGlobalTime(0.0);
    }

    static void Bind(const char *pszName, void *pfn)
    {
        void **ppSlot = Platform::SlotForTests(pszName);
        CHECK(ppSlot != nullptr);
        if (ppSlot)
            *ppSlot = pfn;
    }

    CDesktopManager *pDesk;
};

// The messages as dwmredir hands them over: the begin from a process (sync), the end from a process (async), the
// target from the kernel.
HRESULT Begin(CWindowList *pList, int storyboard, LONG *phr, const GUID &guid = GUID_NULL)
{
    MILCMD_DWM_REDIRECTION_STARTTRANSITION message;
    memset(&message, 0, sizeof(message));
    message.Type = DWMCMD_OPENDWM_BEGINTRANSITION;
    message.storyboard = storyboard;
    message.guid = guid;
    memset(&message.guidClock, 0xCC, sizeof(message.guidClock));
    UINT cbReply = 0;
    HRESULT hr = pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_BEGINTRANSITION, &message, sizeof(message), false, 1234,
                                              nullptr, phr, &cbReply);
    CHECK_EQ(cbReply, (UINT)sizeof(message));
    CHECK(IsEqualGUID(message.guidClock, GUID_NULL));
    return hr;
}

HRESULT End(CWindowList *pList, int storyboard)
{
    MILCMD_DWM_REDIRECTION_ENDTRANSITION message = { DWMCMD_OPENDWM_ENDTRANSITION, storyboard };
    return pList->ProcessAsyncDwmMessage(DWMCMD_OPENDWM_ENDTRANSITION, &message, sizeof(message), false);
}

HRESULT Tag(CWindowList *pList, HWND hwnd, DWORD target, bool fKernel = true)
{
    MILCMD_DWM_REDIRECTION_WINDOWTRANSITION message;
    memset(&message, 0, sizeof(message));
    message.Type = DWMCMD_OPENDWM_WINDOWTRANSITION;
    message.hwnd = hwnd;
    message.target = target;
    return pList->ProcessAsyncDwmMessage(DWMCMD_OPENDWM_WINDOWTRANSITION, &message, sizeof(message), fKernel);
}

bool IsOwnVisualShown(CWindowData *pData)
{
    const CTopLevelWindow *pTopLevel = pData->m_pTopLevel;
    return pTopLevel && (pTopLevel->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED);
}

// The x of the last viewport sent for the window's scene at or after `first`; -1e9 when none.
double LastViewportX(CTopLevelWindow3D *p3D, UINT first)
{
    double x = -1e9;
    if (!p3D->m_pScene)
        return x;
    UINT handle = p3D->m_pScene->GetHandle();
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        const UINT *pData = (const UINT *)call.data;
        if (call.kind == FakeCommand && pData[0] == MilCmdScene3D && pData[1] == handle)
            x = *(const double *)((const BYTE *)call.data + 8);
    }
    return x;
}

TransitionTheme::Transform MakeTransform(DWORD type, DWORD flags, DWORD start, DWORD duration)
{
    TransitionTheme::Transform transform;
    memset(&transform, 0, sizeof(transform));
    transform.type = type;
    transform.flags = flags;
    transform.startMs = start;
    transform.durationMs = duration;
    transform.bezier[2] = 1.0f;
    transform.bezier[3] = 1.0f;
    return transform;
}
}

// The timing functions: a linear one is the identity, 10240's decelerating one (4) is ahead of it, and both end where
// they start and stop.
TEST(CTransitionScheduler_Bezier)
{
    const float linear[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    const float decelerate[4] = { 0.1f, 0.9f, 0.2f, 1.0f };
    CHECK(fabs(CTransitionScheduler::EvaluateBezier(linear, 0.25) - 0.25) < 1e-6);
    CHECK(fabs(CTransitionScheduler::EvaluateBezier(linear, 0.5) - 0.5) < 1e-6);
    CHECK(Near(CTransitionScheduler::EvaluateBezier(decelerate, 0.0), 0.0));
    CHECK(Near(CTransitionScheduler::EvaluateBezier(decelerate, 1.0), 1.0));
    CHECK(CTransitionScheduler::EvaluateBezier(decelerate, 0.25) > 0.6);
    CHECK(CTransitionScheduler::EvaluateBezier(decelerate, 0.5) < 1.0);
}

// The transforms: a translation by the DWM's values goes from the begin rectangle to the end one; an opacity starts at
// its initial value or the window's begin opacity and ends at its own or the window's end one; a scale keeps its origin
// fixed; a transform waits for its start and the group's stagger; clips and 10240's undocumented kinds draw nothing;
// without an opacity the window is opaque, without a translation it stays at its begin rectangle.
TEST(CTransitionScheduler_Evaluate)
{
    TransitionPlay play;
    memset(&play, 0, sizeof(play));
    SetRect(&play.rcBegin, 1920, 0, 2320, 1040);
    SetRect(&play.rcEnd, 1520, 0, 1920, 1040);
    play.alphaBegin = 0.0f;
    play.alphaEnd = 1.0f;
    play.group.cTransforms = 3;
    play.group.transforms[0] = MakeTransform(TransitionTheme::TransformTranslate, TransitionTheme::TransformUserValues,
                                             0, 400);
    play.group.transforms[1] = MakeTransform(TransitionTheme::TransformOpacity, TransitionTheme::TransformUserValues,
                                             100, 100);
    play.group.transforms[2] = MakeTransform(TransitionTheme::TransformClip, 0, 0, 1000);
    CHECK(Near(CTransitionScheduler::GetDuration(play), 1.0));

    TransitionFrame frame;
    CTransitionScheduler::Evaluate(play, 0.0, &frame);
    CHECK(Near(frame.x, 1920.0));
    CHECK(Near(frame.alpha, 0.0));
    CTransitionScheduler::Evaluate(play, 200.0, &frame);
    CHECK(fabs(frame.x - 1720.0) < 0.01);
    CHECK(Near(frame.alpha, 1.0));
    CTransitionScheduler::Evaluate(play, 150.0, &frame);
    CHECK(fabs(frame.alpha - 0.5) < 0.01);
    CTransitionScheduler::Evaluate(play, 5000.0, &frame);
    CHECK(Near(frame.x, 1520.0));
    CHECK(Near(frame.y, 0.0));
    CHECK(Near(frame.scaleX, 1.0));

    // The stagger delays everything.
    play.delayMs = 100;
    CHECK(Near(CTransitionScheduler::GetDuration(play), 1.1));
    CTransitionScheduler::Evaluate(play, 300.0, &frame);
    CHECK(fabs(frame.x - 1720.0) < 0.01);
    play.delayMs = 0;

    // An opacity with an initial value and its own target; a scale around the middle from 0.85.
    play.group.cTransforms = 2;
    play.group.transforms[0] = MakeTransform(TransitionTheme::TransformOpacity, TransitionTheme::TransformHasInitial, 0,
                                             100);
    play.group.transforms[0].x = 0.0f;
    play.group.transforms[0].initialX = 1.0f;
    play.group.transforms[1] = MakeTransform(TransitionTheme::TransformScale,
                                             TransitionTheme::TransformHasInitial | TransitionTheme::TransformHasOrigin,
                                             0, 100);
    play.group.transforms[1].x = 1.0f;
    play.group.transforms[1].y = 1.0f;
    play.group.transforms[1].initialX = 0.85f;
    play.group.transforms[1].initialY = 0.85f;
    play.group.transforms[1].originX = 0.5f;
    play.group.transforms[1].originY = 0.5f;
    CTransitionScheduler::Evaluate(play, 0.0, &frame);
    CHECK(Near(frame.alpha, 1.0));
    CHECK(fabs(frame.scaleX - 0.85) < 1e-6);
    CHECK(Near(frame.originX, 0.5));
    CHECK(Near(frame.x, 1920.0));
    CTransitionScheduler::Evaluate(play, 100.0, &frame);
    CHECK(Near(frame.alpha, 0.0));
    CHECK(Near(frame.scaleY, 1.0));

    // Nothing that draws: opaque, at the begin rectangle.
    play.group.cTransforms = 1;
    play.group.transforms[0] = MakeTransform(260, 0x6, 0, 100);
    CTransitionScheduler::Evaluate(play, 50.0, &frame);
    CHECK(Near(frame.alpha, 1.0));
    CHECK(Near(frame.x, 1920.0));
}

// Windows 7 has no transitions: its uxtheme has no animations, so a storyboard does not begin (E_INVALIDARG, as 10240's
// with animations off), and the reply still has the request's length and no clock.
TEST(CTransitionScheduler_Windows7)
{
    WindowListFixture fixture;
    TransitionFixture transitions;
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(!TransitionTheme::IsSupported());
    LONG hr = S_OK;
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    CHECK_EQ(hr, E_INVALIDARG);
    CHECK_EQ(End(fixture.m_pList, 86), S_OK);
}

// The storyboard table: an id 10240's factory does not know is refused; one of the same id and GUID set up continues;
// at most ten are set up; one set up for longer than 200 ms is abandoned; animations off refuse them all.
TEST(CTransitionScheduler_Storyboards)
{
    WindowListFixture fixture;
    TransitionFixture transitions;
    LONG hr = S_OK;
    CHECK_EQ(Begin(fixture.m_pList, 1, &hr), S_OK);
    CHECK_EQ(hr, E_INVALIDARG);
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    CHECK_EQ(hr, S_OK);
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);     // the same: continues
    CHECK_EQ(hr, S_OK);
    const GUID guid = { 0x1234, 0, 0, { 1, 2, 3, 4, 5, 6, 7, 8 } };
    const int rgIds[] = { 87, 4, 5, 14, 15, 16, 17, 18, 19 };
    for (UINT i = 0; i < ARRAYSIZE(rgIds); i++)
    {
        CHECK_EQ(Begin(fixture.m_pList, rgIds[i], &hr, guid), S_OK);
        CHECK_EQ(hr, S_OK);
    }
    CHECK_EQ(Begin(fixture.m_pList, 95, &hr), S_OK);     // the eleventh
    CHECK_EQ(hr, E_INVALIDARG);
    s_tick += 201;
    CHECK_EQ(Begin(fixture.m_pList, 95, &hr), S_OK);     // the others timed out
    CHECK_EQ(hr, S_OK);
    CHECK_EQ(End(fixture.m_pList, 95), S_OK);

    transitions.pDesk->m_bMinAnimateEnabled = 0;
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    CHECK_EQ(hr, E_INVALIDARG);
}

// The Action Center's slide in (10240's explorer: storyboard 86, target 0x2A, entering): tagged, the storyboard begun, it
// is uncloaked and the storyboard ended. While the storyboard is set up the window is held where it was, unseen; at the
// end it slides in from beyond the monitor's nearer side to where it is, along the theme's 550 ms, then its own visual
// shows. Its target goes back to none. The target comes from the kernel only.
TEST(CTransitionScheduler_SlideIn)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TransitionFixture transitions;
    RECT rcMonitor;
    POINT pt = { 0, 0 };
    RECT rcPoint = { 0, 0, 1, 1 };
    UNREFERENCED_PARAMETER(pt);
    GetTransitionMonitorRect(&rcPoint, &rcMonitor);

    FakeWindow window((HWND)0x100, { rcMonitor.right - 400, rcMonitor.top, rcMonitor.right, rcMonitor.bottom - 40 });
    window.m_style = WS_POPUP | WS_VISIBLE;
    window.m_fCloaked = true;
    fixture.Create(window);
    CWindowData *pData = window.Data();
    CTopLevelWindow3D *p3D = pData->m_p3D;
    CHECK(p3D != nullptr);
    CHECK(!IsOwnVisualShown(pData));

    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x1000002A, false), E_NOTIMPL);
    CHECK_EQ(pData->m_transitionTarget, TRANSITION_TARGET_NONE);
    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x1000002A), S_OK);
    CHECK_EQ(pData->m_transitionTarget, 0x1000002A);
    LONG hr = E_FAIL;
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    CHECK_EQ(hr, S_OK);
    CHECK(pData->m_transitionTracking != 0);

    window.m_fCloaked = false;
    CHECK_EQ(fixture.m_pList->CloakChange(&window), S_OK);
    CHECK(p3D->IsTransitionHeld());
    CHECK(!IsOwnVisualShown(pData));

    CHECK_EQ(End(fixture.m_pList, 86), S_OK);
    CHECK(p3D->IsInTransition() && !p3D->IsTransitionHeld());
    CHECK_EQ(pData->m_transitionTarget, TRANSITION_TARGET_NONE);
    CHECK_EQ(pData->m_transitionTracking, 0);
    CHECK_EQ(p3D->m_pPlay->rcBegin.left, rcMonitor.right);
    CHECK_EQ(p3D->m_pPlay->rcEnd.left, rcMonitor.right - 400);
    CHECK_EQ(p3D->m_pPlay->group.transforms[0].durationMs, 550u);

    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    // The viewport is the window's frame at the rectangle's corner (the SWR's frame may stand out a pixel).
    double margin = LastViewportX(p3D, first) - rcMonitor.right;
    CHECK(margin <= 0.0 && margin >= -2.0);
    CHECK(!IsOwnVisualShown(pData));

    bool fDirty = false;
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    double x = LastViewportX(p3D, first) - margin;
    CHECK(x < rcMonitor.right - 200 && x > rcMonitor.right - 400);     // decelerating: past half way

    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.5, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK(!p3D->IsInTransition());
    CHECK(IsOwnVisualShown(pData));
    CHECK_EQ(fixture.m_pDesk->m_cWindowTransitions, 0);

    fixture.Destroy(window);
}

namespace
{
HRESULT SendTransitionBitmap(CWindowList *pList, HWND hwnd, DWORD target, LONG cx, LONG cy, _REMOTE_PORT_VIEW *pView,
                             LONG *phr)
{
    MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP message;
    memset(&message, 0, sizeof(message));
    message.Type = DWMCMD_OPENDWM_TRANSITIONBITMAP;
    message.hwnd = hwnd;
    message.target = target;
    message.rcBitmap.right = cx;
    message.rcBitmap.bottom = cy;
    UINT cbReply = 0;
    return pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_TRANSITIONBITMAP, &message, sizeof(message), false, 1234, pView,
                                        phr, &cbReply);
}
}

// OpenDWM 1.5: the gutter bitmap (target 0x16) is kept, one for all windows; other targets' bitmaps are accepted and not
// kept. A window whose target has a gutter flag draws it beside itself while it plays: as high as the window, as wide as
// the bitmap's aspect makes it, on the flag's side. It goes with the play.
TEST(CTransitionScheduler_Gutter)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TransitionFixture transitions;
    RECT rcMonitor;
    RECT rcPoint = { 0, 0, 1, 1 };
    GetTransitionMonitorRect(&rcPoint, &rcMonitor);
    CTransitionScheduler *pTransitions = fixture.m_pDesk->m_pTransitions;

    const LONG cxBitmap = 8, cyBitmap = 16;
    BYTE rgbPixels[4 * cxBitmap * cyBitmap] = {};
    _REMOTE_PORT_VIEW view = { sizeof(view), sizeof(rgbPixels), rgbPixels };
    LONG hr = S_OK;
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, nullptr, 0x16, cxBitmap, cyBitmap, &view, &hr), S_OK);
    CHECK_EQ(hr, E_FAIL);
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, (HWND)0x100, 0x16, cxBitmap, cyBitmap, nullptr, &hr), S_OK);
    CHECK_EQ(hr, E_FAIL);
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, (HWND)0x100, 0x16, cxBitmap, 0, &view, &hr), S_OK);
    CHECK_EQ(hr, E_FAIL);
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, (HWND)0x100, 0x16, cxBitmap, cyBitmap + 1, &view, &hr), S_OK);
    CHECK_EQ(hr, E_INVALIDARG);
    CHECK(!pTransitions->GetGutterBitmap());
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, (HWND)0x100, 0x3, cxBitmap, cyBitmap, &view, &hr), S_OK);
    CHECK_EQ(hr, S_OK);
    CHECK(!pTransitions->GetGutterBitmap());
    CHECK_EQ(SendTransitionBitmap(fixture.m_pList, (HWND)0x100, 0x16, cxBitmap, cyBitmap, &view, &hr), S_OK);
    CHECK_EQ(hr, S_OK);
    CBitmapSource *pBitmap = pTransitions->GetGutterBitmap();
    CHECK(pBitmap && pBitmap->m_cx == cxBitmap && pBitmap->m_cy == cyBitmap);

    FakeWindow window((HWND)0x100, { rcMonitor.right - 400, rcMonitor.top, rcMonitor.right, rcMonitor.top + 300 });
    window.m_style = WS_POPUP | WS_VISIBLE;
    window.m_fCloaked = true;
    fixture.Create(window);
    CTopLevelWindow3D *p3D = window.Data()->m_p3D;
    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x1000002A | TRANSITION_GUTTER_LEFT), S_OK);
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    window.m_fCloaked = false;
    CHECK_EQ(fixture.m_pList->CloakChange(&window), S_OK);
    CHECK_EQ(End(fixture.m_pList, 86), S_OK);
    CHECK(p3D->m_pPlay && p3D->m_pPlay->gutter == TRANSITION_GUTTER_LEFT);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);

    // At the start the window is at the monitor's right edge, the gutter left of it.
    CImage *pGutter = p3D->m_rgpGutters[0];
    CHECK(pGutter != nullptr);
    CHECK(!p3D->m_rgpGutters[1]);
    if (pGutter)
    {
        CHECK(pGutter->GetParent() == p3D);
        CHECK(pGutter->m_pBitmap == pBitmap);
        CHECK_EQ(pGutter->GetSize().cy, 300);
        CHECK_EQ(pGutter->GetSize().cx, 150);
        CHECK_EQ(pGutter->GetOffset().x, rcMonitor.right - 150);
        CHECK_EQ(pGutter->GetOffset().y, rcMonitor.top);
    }

    // It follows the window, and goes when the play ends.
    bool fDirty = false;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    if (p3D->m_rgpGutters[0])
    {
        LONG x = p3D->m_rgpGutters[0]->GetOffset().x + 150;
        CHECK(x < rcMonitor.right - 200 && x > rcMonitor.right - 400);
    }
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.5, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK(!p3D->IsInTransition());
    CHECK(!p3D->m_rgpGutters[0] && !p3D->m_rgpGutters[1]);
    CHECK_EQ(p3D->m_children.GetCount(), 0u);

    fixture.Destroy(window);
}

// A storyboard that never ends: the window it holds shows what it is when the storyboard times out (200 ms). A window it
// does not track changes at once.
TEST(CTransitionScheduler_Timeout)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TransitionFixture transitions;
    FakeWindow tagged((HWND)0x100, { 100, 100, 500, 500 });
    tagged.m_style = WS_POPUP | WS_VISIBLE;
    tagged.m_fCloaked = true;
    fixture.Create(tagged);
    FakeWindow other((HWND)0x200, { 600, 100, 900, 500 });
    other.m_style = WS_POPUP | WS_VISIBLE;
    other.m_fCloaked = true;
    fixture.Create(other);

    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x1000002A), S_OK);
    LONG hr = E_FAIL;
    CHECK_EQ(Begin(fixture.m_pList, 86, &hr), S_OK);
    tagged.m_fCloaked = false;
    other.m_fCloaked = false;
    CHECK_EQ(fixture.m_pList->CloakChange(&tagged), S_OK);
    CHECK_EQ(fixture.m_pList->CloakChange(&other), S_OK);
    CHECK(tagged.Data()->m_p3D->IsTransitionHeld());
    CHECK(!other.Data()->m_p3D->IsInTransition());
    CHECK(IsOwnVisualShown(other.Data()));

    s_tick += 150;
    bool fDirty = false;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.15, &fDirty), S_OK);
    CHECK(tagged.Data()->m_p3D->IsTransitionHeld());
    s_tick += 100;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.1, &fDirty), S_OK);
    CHECK(!tagged.Data()->m_p3D->IsInTransition());
    CHECK(IsOwnVisualShown(tagged.Data()));
    CHECK_EQ(tagged.Data()->m_transitionTracking, 0);

    // The end that comes too late finds nothing to play.
    CHECK_EQ(End(fixture.m_pList, 86), S_OK);
    CHECK(!tagged.Data()->m_p3D->IsInTransition());

    fixture.Destroy(other);
    fixture.Destroy(tagged);
}

// A light-dismiss fade out (storyboard 5, target 0x1A, leaving): the exit target snapshots the window; hidden during the
// storyboard it is held, visible; at the end it fades out from 0.99 and is hidden, and the snapshot goes. A destroy while
// it is held waits for the transition.
TEST(CTransitionScheduler_FadeOutAndDestroy)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TransitionFixture transitions;
    FakeWindow window((HWND)0x100, { 100, 100, 500, 500 });
    window.m_style = WS_POPUP | WS_VISIBLE;
    fixture.Create(window);
    CWindowData *pData = window.Data();
    CTopLevelWindow3D *p3D = pData->m_p3D;
    CHECK(IsOwnVisualShown(pData));

    pData->m_flags1 |= WD1_DXCONTENT;      // content to snapshot (as ThumbnailTests' live records)
    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x2010001A), S_OK);
    CHECK(pData->m_pSnapshot != nullptr);
    CHECK(pData->m_transitionFlags & WDT_SNAPSHOT);
    LONG hr = E_FAIL;
    CHECK_EQ(Begin(fixture.m_pList, 5, &hr), S_OK);
    CHECK_EQ(hr, S_OK);

    // Destroyed while set up: held, its sprite waits.
    CHECK_EQ(fixture.m_pList->DestroySprite(&window), S_OK);
    CHECK(pData->m_flags0 & WD0_SPRITE_DESTROY_PENDING);
    CHECK(p3D->IsTransitionHeld());
    CHECK_EQ(fixture.ListCount(), 1u);

    CHECK_EQ(End(fixture.m_pList, 5), S_OK);
    CHECK(p3D->IsInTransition() && !p3D->IsTransitionHeld());
    CHECK(fabs(p3D->m_pPlay->alphaBegin - 0.99f) < 1e-6);
    CHECK(Near(p3D->m_pPlay->alphaEnd, 0.01f));     // 1 - begin, as 10240's; the theme's opacity ends at its own 0

    bool fDirty = false;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.2, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    fixture.m_pList->DestroyPendingSprites();
    CHECK_EQ(fixture.ListCount(), 0u);
    CHECK_EQ(fixture.m_pList->DestroyWindow(&window), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_cWindowTransitions, 0);
}

namespace
{
UINT CountSnapshotCommands(UINT first)
{
    UINT c = 0;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        if (call.kind == FakeCommand && ((const UINT *)call.data)[0] == MilCmdCachedVisualImageSnapshot)
            c++;
    }
    return c;
}
}

// An exit's snapshot is drawn as it was when the window was tagged: the 3D window's images of the snapshot get OpenDWM's
// snapshot command (dwmcore renders them at once and keeps them), after their size, in the tag's own batch: before the
// window hides, which is when the hold would build them. Once each; the window's own images before the tag get none.
// Fails without the command, or with it sent at the hold (the Action Center slid out empty, 2026-12-11).
TEST(CTransitionScheduler_SnapshotKept)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    TransitionFixture transitions;
    FakeWindow window((HWND)0x100, { 100, 100, 500, 500 });
    window.m_style = WS_POPUP | WS_VISIBLE;
    fixture.Create(window);
    CWindowData *pData = window.Data();
    CTopLevelWindow3D *p3D = pData->m_p3D;
    pData->m_flags1 |= WD1_DXCONTENT;
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK_EQ(CountSnapshotCommands(0), 0u);

    LONG hr = E_FAIL;
    CHECK_EQ(Begin(fixture.m_pList, 5, &hr), S_OK);
    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(Tag(fixture.m_pList, (HWND)0x100, 0x2010001A), S_OK);
    CHECK(pData->m_pSnapshot != nullptr);
    CHECK(!p3D->IsInTransition());
    CHECK(CountSnapshotCommands(first) >= 1u);
    if (!pData->m_pSnapshot)
        return;

    // Each one goes to an image of the snapshot's clone whose size was sent before it.
    const UINT hClone = pData->m_pSnapshot->m_pWindow->m_pContentVisual->GetVisualResource()->GetHandle();
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        const UINT *pCmd = (const UINT *)call.data;
        if (call.kind != FakeCommand || pCmd[0] != MilCmdCachedVisualImageSnapshot)
            continue;
        CHECK_EQ(call.cb, 8u);
        int iUpdate = -1;
        for (UINT j = first; j < i; j++)
        {
            const FakeCall &prior = FakeDwmcore::GetCall(j);
            if (prior.kind == FakeCommand && ((const UINT *)prior.data)[0] == MilCmdCachedVisualImage &&
                ((const UINT *)prior.data)[1] == pCmd[1])
                iUpdate = (int)j;
        }
        CHECK(iUpdate >= 0);
        if (iUpdate < 0)
            continue;
        const MILCMD_CACHEDVISUALIMAGE *pImage = (const MILCMD_CACHEDVISUALIMAGE *)FakeDwmcore::GetCall(iUpdate).data;
        CHECK_EQ(pImage->hVisual, hClone);
        bool fSized = false;
        for (UINT j = iUpdate + 1; j < i; j++)
        {
            const FakeCall &prior = FakeDwmcore::GetCall(j);
            if (prior.kind == FakeCommand && ((const UINT *)prior.data)[0] == MilCmdSizeResource &&
                ((const UINT *)prior.data)[1] == pImage->hRenderSizeAnimations)
                fSized = true;
        }
        CHECK(fSized);
    }

    // Once: the hold and its frames draw those images and send none.
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->DestroySprite(&window), S_OK);
    CHECK(p3D->IsTransitionHeld());
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    p3D->SetDirtyFlags(TLW3D_DIRTY_ANIMATION);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK_EQ(CountSnapshotCommands(first), 0u);

    CHECK_EQ(End(fixture.m_pList, 5), S_OK);
    bool fDirty = false;
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.2, &fDirty), S_OK);
    CHECK_EQ(fixture.m_pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    fixture.m_pList->DestroyPendingSprites();
    CHECK_EQ(fixture.m_pList->DestroyWindow(&window), S_OK);
}

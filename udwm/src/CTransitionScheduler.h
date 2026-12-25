#pragma once

// PORT10: not in the original. docs/CTransitionScheduler.md: Windows 10 240's transitions, which Windows 7 lacks. The
// shell begins a storyboard (dwmapi's DwmpBeginTransitionRequest, OpenDWM's 0x4F00001C), tags windows with transition
// targets (SetWindowCompositionTransition: the kernel's 0x4000002B, OpenDWM's 0x4F00001E), changes them (shows, hides,
// cloaks, moves) and ends the storyboard (DwmpEndTransitionRequest, 0x4F00001D). The DWM then animates each tagged window
// from where and how it was when the storyboard began to where and how it is now, with the theme's transforms for that
// storyboard and target (platform/TransitionTheme.h).
//
// 10240 (udwm CAnimationScheduler 0x18000C1BC/0x18000C080/0x18000C710, a CStoryboard subclass for each storyboard, a
// CWindowPropertyTracker, CAnimatedTransitionVisual) keeps the windows' changes from the screen until the storyboard
// ends, then plays the theme's transforms on a visual per window. Ours is made of Windows 7's parts: the scheduler holds
// the windows a storyboard tracks at their begin state while it is set up, and each window's CTopLevelWindow3D draws it,
// held or animated, as it draws Windows 7's show and close transitions (CTopLevelWindow3D::AnimationTransition).

#include "udwm.h"
#include "platform/TransitionTheme.h"

class CBitmapSource;
class CWindowData;

// How one window animates: its rectangles (m_rcVisual's coordinates) and opacity at the start and the end, and the
// theme's transforms.
struct TransitionPlay
{
    RECT rcBegin;
    RECT rcEnd;
    float alphaBegin;
    float alphaEnd;
    DWORD delayMs;                      // the group's stagger
    DWORD gutter;                       // TRANSITION_GUTTER_LEFT and _RIGHT of the window's target: the gutter's sides
    TransitionTheme::Group group;
};

// Where and how a window is drawn at a moment of its transition.
struct TransitionFrame
{
    double x, y;                        // the top-left corner of the window's rectangle
    double scaleX, scaleY;
    double originX, originY;            // the fixed point of the scale, as a fraction of the window
    double alpha;
};

class CTransitionScheduler
{
public:
    static const UINT c_cMaxStoryboards = 10;       // 10240's CAnimationScheduler limit
    static const DWORD c_setupTimeoutMs = 200;      // 10240's CStoryboard::GetTimeout
    static const double c_holdLimit;                // seconds a held window stays held without an end

    CTransitionScheduler();
    ~CTransitionScheduler();
    static void __cdecl operator delete(void *pv);

    // The messages (CWindowList).
    HRESULT BeginTransition(int storyboard, const GUID &guid);
    void EndTransition(int storyboard);
    void WindowTransition(CWindowData *pWindowData, DWORD target, const RECT *prgRects);
    HRESULT TransitionBitmap(DWORD target, UINT cx, UINT cy, const void *pvBits, unsigned __int64 cbBits);
    // The gutter drawn beside a window whose target asks for it (CTopLevelWindow3D); null without one.
    CBitmapSource *GetGutterBitmap() const { return m_pGutterBitmap; }

    // A window is about to be shown, hidden, cloaked, uncloaked, moved or destroyed: while a storyboard is set up, its
    // state before the change is the begin state (CWindowList).
    void OnWindowChanging(CWindowData *pWindowData);
    // Whether a storyboard that is set up tracks the window: it is held at its begin state (CTopLevelWindow3D).
    static bool IsHeld(const CWindowData *pWindowData);
    // The held state: the begin rectangle and opacity.
    static void GetHoldFrame(const CWindowData *pWindowData, TransitionFrame *pFrame);
    // Storyboards set up for longer than the timeout are abandoned (the clock and every message).
    void CheckTimeouts();
    // The theme changed (CDesktopManager::UnloadTheme): the animations are read again.
    void CloseTheme();
    // The snapshot an exit target took goes (the transition ended, or never played).
    static void ReleaseSnapshot(CWindowData *pWindowData);

    // The total length of a play, its stagger included (seconds).
    static double GetDuration(const TransitionPlay &play);
    // The frame at elapsedMs after the end of the storyboard.
    static void Evaluate(const TransitionPlay &play, double elapsedMs, TransitionFrame *pFrame);
    // A cubic Bezier timing function (x1, y1, x2, y2) at progress x.
    static double EvaluateBezier(const float *pBezier, double x);

    // Tests: the clock the timeout reads (GetTickCount when null).
    static DWORD(WINAPI *s_pfnGetTickCountForTests)();

private:
    struct Slot
    {
        int storyboard;                 // 0: free
        GUID guid;
        DWORD tickBegin;
    };

    bool IsEnabled();
    bool EnsureTheme();
    int FindSlot(int storyboard) const;
    bool AnySetup() const;
    void Track(CWindowData *pWindowData, int iSlot);
    void Untrack(CWindowData *pWindowData, int iSlot, bool fEnded);
    void Abandon(int iSlot);
    void PlayWindow(CWindowData *pWindowData, int storyboard, UINT *pStagger);
    void ForgetBeginStates();
    static DWORD Now();

    Slot m_rgSlots[c_cMaxStoryboards];
    HTHEME m_hAnimations;
    HTHEME m_hTiming;
    bool m_fThemeRead;
    CBitmapSource *m_pGutterBitmap;
};

// The window's monitor rectangle (rcMonitor of the monitor nearest to prc).
void GetTransitionMonitorRect(const RECT *prc, RECT *prcMonitor);

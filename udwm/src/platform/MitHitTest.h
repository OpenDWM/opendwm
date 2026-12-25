#pragma once

// PORT10: extended Aero frame hit-testing on Windows 10 build 15063 and later through win32kbase's Master Input Thread
// (MIT) hit-test callback, which dwmcore's MIT calls (dwmcore's platform/MitInput.h: MilInput_Start / MilInput_Stop),
// and implicit composition input sinks (NtCreateImplicitCompositionInputSink).
//
// On Windows 7 through 15062, CTopLevelWindow::UpdateWindowRegion uses user32!SetWindowRgnEx(..., TRUE) to
// populate tagWND::hrgnNewFrame so clicks in the 4-5 px Aero glass strip outside rcWindow reach the window.
// Build 19041 removed tagWND::hrgnNewFrame, making SetWindowRgnEx(..., TRUE) fall through to xxxSetWindowRgn
// and corrupt hrgnClip (double-offset screen coords -> empty client area and broken hit-testing).
//
// From build 15063 onward we never call SetWindowRgnEx; instead dwmcore's MIT calls our hit test:
//   - Points inside any front-most visible window's rcWindow return FALSE (native win32k hit-testing); touch and pen
//     name that window (19041 and later: win32k finds none itself). A window with a hole there (its region, colour
//     key or alpha) is passed over.
//   - Points in an inflated window's outer glass ring (rcInflated \ rcWindow) return TRUE with an implicit
//     CompositionInputSink and routingMode = 0 (normal Win32 delivery). The sink is for dwm.exe's own hidden window, the
//     same for all frames, so that nothing behind a ring hears the pointer on it.
//   - A left press on the top strip or a caption button is the exception: the window itself hears it, after the message
//     that starts win32k's loop for it (SC_SIZE | WMSZ_MOVE, or WM_NCLBUTTONDOWN with HTMINBUTTON/HTMAXBUTTON/HTCLOSE/
//     HTHELP), and the loop has the capture until the button is released.
//   - Any outer-ring button-down activates the window (SwitchToThisWindow): before the loop's message, else on the DWM
//     event thread. That thread also passes on what needs no loop: the caption buttons' hover, the system icon
//     (HTSYSMENU), a double-click and right-up on the top strip (WM_NCLBUTTONDBLCLK / WM_NCRBUTTONUP(HTCAPTION), clamped
//     to rcWindow's top caption row).
//
// What runs the MIT (on 19041-19045 the system input service too, for the process) is dwmcore's; this file keeps the
// frames: their table, the hit test of their rings and the actions it posts to the event thread.

#include <windows.h>

class CWindowList;

namespace MitHitTest
{
// Verified 19041 win32kbase layouts (CSpatialProcessor::HitTest 0x1C001ED18,
// ResolveDcompHitTestResultToInputDest 0x1C001E0E0).
struct InputHitTestRequest
{
    DWORD pointerType;      // +0x00: 2 = touch, 3 = pen, 4 = mouse, 5 = touchpad
    DWORD pointerFlags;     // +0x04: POINTER_FLAG_* (MouseButtonToPointerFlags 0x1C009D470)
    BYTE reserved08[12];    // +0x08
    POINT pt;               // +0x14: screen coordinates, magnified by a full-screen magnifier's input transform
    BYTE reserved1C[100];   // +0x1C
    DWORD attributes;       // +0x80: bit 0x01 = MouseWheel, 0x08 = ButtonDown
    DWORD flags;            // +0x84
    LUID inputSpaceId;      // +0x88
};
static_assert(sizeof(InputHitTestRequest) == 144, "InputHitTestRequest");

struct InputHitTestResult
{
    UINT64 reserved0;       // +0x00
    HWND hwnd;              // +0x08
    HANDLE hInputSink;      // +0x10: kernel calls NtClose on this handle (DuplicateHandle copy); nullptr: hwnd is a
                            // top-level window, and win32k finds the target in it
    float transform[16];    // +0x18: 4x4, the target's space to the magnified screen's
    DWORD interactionId;    // +0x58: the DirectComposition interaction that takes the input
    DWORD pad;              // +0x5C
    UINT64 inputSinkLuid;   // +0x60
    DWORD hitFlags;         // +0x68
    DWORD routingMode;      // +0x6C: 0 = normal Win32 delivery (updates VK_LBUTTON; HTNOWHERE dropped outside rcWindow),
                            // 3 = dwmcore's manipulation callback gets the frames (interactionId)
    UINT64 containerId;     // +0x70
};
static_assert(sizeof(InputHitTestResult) == 120, "InputHitTestResult");

// Hands the hit test to dwmcore's MIT on build 15063+ (unless hosted): MilInput_Start, which starts the thread or, on
// 19041-19045 after the first desktop manager, attaches to the one that runs on. Actions go to idEventThread, and
// the rings' input to hwndNotify (without a sink for it, to the frame's own window).
void Start(DWORD idEventThread, HWND hwndNotify);

// Detaches from dwmcore's MIT (MilInput_Stop: no hit test runs or follows once it returns) and closes all cached input
// sinks. Must be called BEFORE posting WM_QUIT to the DWM event thread, without holding s_csDwmInstance.
void Stop();

// Marks the hit-test table dirty so the next SyncFromWindowList rebuilds it (cheap atomic store).
void MarkDirty();

// The full-screen magnifier's transform, desktop pixels to the screen's (CFullScreenMagnifier::UpdateSettings).
void SetMagnification(double factor, double dx, double dy);

// Rebuilds the front-to-back Z-order snapshot and implicit input sinks from CWindowList (called under
// s_csDwmInstance after scene render). No-op when the MIT thread is not active or nothing changed.
void SyncFromWindowList(CWindowList *pList);

// Handles WM_DWM_MITNCACTION on the DWM event thread: routes outer-ring NC click messages / activation and
// outer-strip caption-button hover updates, then frees the heap-allocated action block.
void HandleEventThreadAction(WPARAM wParam);

// Signals the kernel MIT cursor-update event (dwmcore's MilInput_RequestCursorUpdate) in response to
// EditionUpdateCursorAsync (19041 0x40000057 -> DWMCMD_OPENDWM_UPDATECURSORASYNC) so cursor shape/hover updates when
// windows change under a stationary pointer. No-op when MIT is inactive or the handle was not available.
void RequestCursorUpdate();

// ---- Host unit-test entry points ------------------------------------------------------------------------

const UINT c_maxNcButtons = 5; // ButtonHelp, ButtonMinimize, ButtonMaximize, ButtonClose, system icon

struct NcButtonRect
{
    RECT rc;
    UINT hitTest;
};

struct TestWindowEntry
{
    HWND hwnd;
    HWND hwndRoot;          // its top-level window; nullptr: hwnd itself
    RECT rcWindow;
    RECT rcInflated;
    HANDLE hInputSink;
    bool fHasInflation;
    bool fHasCaption;
    UINT cButtons;
    NcButtonRect buttons[c_maxNcButtons];
};

enum TestActionKind
{
    TestActionNone = 0,
    TestActionNcMessage = 1,
    TestActionHoverUpdate = 2,
    TestActionHoverLeave = 3,
    TestActionSync = 4,
};

struct TestAction
{
    TestActionKind kind;
    HWND hwnd;
    UINT msg;
    WPARAM wParam;
    LPARAM lParam;
    POINT pt;
    bool fActivate;
    bool fPosted;
};

void SetEntriesForTests(const TestWindowEntry *pEntries, UINT cEntries);
void SetRingTargetForTests(HWND hwnd, HANDLE hSink);
void ResetForTests();       // everything but the magnification
BOOL EvaluateHitTestForTests(const InputHitTestRequest *pReq, InputHitTestResult *pRes, DWORD dwTickCount,
                             TestAction *pAction);
}

// PORT10: native MIT hit-testing for extended Aero frames on Windows 10 build 15063+ (MitHitTest.h).
// All win32kbase contracts verified against 19041 binaries (shared/dll/win10_19041/win32kbase).

#include "platform/MitHitTest.h"

#include <stddef.h>
#include <string.h>

#include "CButton.h"
#include "CDesktopManager.h"
#include "CImage.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Globals.h"
#include "WPF.h"
#include "milcore.h"
#include "platform/FrameMetrics.h"
#include "platform/Hosted.h"
#include "platform/Platform.h"

namespace
{
// Verified 19041 win32kbase struct layouts:
//   _CreateCompositionInputSink (0x1C001AC38): cbSize == 296 (0x128)
//   CInputSink::Initialize (0x1C006FA70): copies 5 CompositionInputQueue slots (5 * 56 = 280 bytes) at +0x08
//   CInputQueue::GetInputFlags (0x1C00BEFA0) & IsCompositionInputWindowForHitTest (0x1C00D88F0):
//     flags (+0x120) MUST have bit 1 (0x02) set so NtCreateImplicitCompositionInputSink stores 0x03 in
//     CInputQueueProp+44 and IsCompositionInputWindowForHitTest stays 0 for normal Win32 windows inside rcWindow.
struct CompositionInputQueue
{
    DWORD type;         // +0x00: 0 = NONE, 2 = MOUSE/TOUCH/PEN (legacy Win32 HWND target)
    DWORD pad;          // +0x04
    HWND hwnd;          // +0x08
    BYTE routing[40];   // +0x10
};
static_assert(sizeof(CompositionInputQueue) == 56, "CompositionInputQueue");

struct CompositionInputSinkV2
{
    DWORD cbSize;                       // +0x00: 296 (0x128)
    DWORD reserved;                     // +0x04
    CompositionInputQueue queues[5];    // +0x08: 280 bytes
    DWORD flags;                        // +0x120: 0x02 (kernel ORs 0x01 -> 0x03)
    DWORD pad;                          // +0x124
};
static_assert(sizeof(CompositionInputSinkV2) == 296, "CompositionInputSinkV2");
static_assert(offsetof(CompositionInputSinkV2, flags) == 0x120, "CompositionInputSinkV2::flags");

static_assert(offsetof(MitHitTest::InputHitTestRequest, pt) == 0x14, "InputHitTestRequest::pt");
static_assert(offsetof(MitHitTest::InputHitTestRequest, attributes) == 0x80, "InputHitTestRequest::attributes");
static_assert(offsetof(MitHitTest::InputHitTestResult, hwnd) == 0x08, "InputHitTestResult::hwnd");
static_assert(offsetof(MitHitTest::InputHitTestResult, hInputSink) == 0x10, "InputHitTestResult::hInputSink");
static_assert(offsetof(MitHitTest::InputHitTestResult, transform) == 0x18, "InputHitTestResult::transform");
static_assert(offsetof(MitHitTest::InputHitTestResult, routingMode) == 0x6C, "InputHitTestResult::routingMode");

// The pen's queue (CInputSink::QueryInputQueueForInputType 0x1C007377C, input type 4). Without one, a pen goes to the
// window win32k finds under it. Touch needs none: win32k finds no window for it here and makes it a mouse.
const UINT c_queuePen = 3;

typedef LONG(WINAPI *PFN_NtCreateImplicitCompositionInputSink)(const CompositionInputSinkV2 *pSink, HANDLE *phSink);

// The magnifier's input transform (MagSetInputTransform), as NtUserMagGetContextInformation's class 4 gives it (19041
// win32kfull _GetMagnificationInputTransform 0x1C0210A38; user32 GetMagnificationInputTransform 0x180073C50).
struct MagnificationInputTransform
{
    RECT rcSource;      // +0x00: the part of the desktop that is shown
    RECT rcDest;        // +0x10: where on the screen
    DWORD command;      // +0x20: only for setting it
};
static_assert(sizeof(MagnificationInputTransform) == 36, "MagnificationInputTransform");

const int c_magControlInitialize   = 0;
const int c_magControlUninitialize = 1;
const int c_magInputTransform      = 4;

typedef BOOL(WINAPI *PFN_NtUserMagControl)(int control, HWND hwnd);
typedef BOOL(WINAPI *PFN_NtUserMagGetContextInformation)(HWND hwnd, int infoClass, void *pInfo, UINT *pcbInfo);

// Pointer flags produced by win32kbase!MouseButtonToPointerFlags (0x1C009D470).
const DWORD c_pointerTypeMouse      = 4;
const DWORD c_pointerFlagFirstBtn   = 0x00000010;
const DWORD c_pointerFlagSecondBtn  = 0x00000020;
const DWORD c_pointerFlagDown       = 0x00010000;
const DWORD c_pointerFlagUp         = 0x00040000;
const DWORD c_routingModeWin32      = 0;
const DWORD c_hitFlagKeepForeground = 0x01;     // CInputDest::ShouldSkipForegroundActivation 0x1C001A3CC
const DWORD c_attributeMouseWheel   = 0x01;
const DWORD c_attributeButtonDown   = 0x08;
const DWORD c_routingModeManipulation = 3;

struct WindowEntry
{
    HWND hwnd;
    HWND hwndRoot;          // its top-level window: itself, or a child window's (HitTestMouse, HitTestInteraction)
    RECT rcWindow;
    RECT rcInflated;
    HANDLE hInputSink;
    bool fHasInflation;
    bool fHasCaption;
    bool fSinkAttempted;
    bool fIsChild;
    DWORD dwTopStyle;
    UINT buttonMask;
    UINT cButtons;
    MitHitTest::NcButtonRect buttons[MitHitTest::c_maxNcButtons];
};

struct MitNcAction
{
    MitHitTest::TestActionKind kind;
    HWND hwnd;
    UINT msg;
    WPARAM wParam;
    LPARAM lParam;
    POINT pt;
    bool fActivate;
};

// Leaf lock protecting s_pEntries / s_cEntries / s_fOwnsHandles. Never acquire s_csDwmInstance while holding this.
SRWLOCK s_lock = SRWLOCK_INIT;
WindowEntry *s_pEntries = nullptr;
UINT s_cEntries = 0;
bool s_fOwnsHandles = true;

// Writer-side double buffers (only grown/reused on the composition thread in SyncFromWindowList -> zero alloc/free
// per frame during drags). s_rgBuf[s_iActive] is what readers see when s_fOwnsHandles is true.
WindowEntry *s_rgBuf[2] = {};
UINT s_rgCap[2] = {};
int s_iActive = 0;
volatile LONG s_fDirty = 1;
HWND s_hwndDesktop = nullptr;
HWND s_hwndShell = nullptr;         // the desktop's own window, which the table leaves out

// The full-screen magnifier's transform, desktop pixels to the screen's: scaled, then moved (SetMagnification). With s_lock.
struct Magnification
{
    double factor;
    double dx;
    double dy;
};
const Magnification c_magnificationNone = { 1.0, 0.0, 0.0 };
Magnification s_magnification = c_magnificationNone;

// Between Start and Stop: the desktop manager's event thread, which the actions go to, and whether dwmcore's input
// thread is active (OnInputActive). dwmcore calls in only between MilInput_Start and the end of MilInput_Stop.
volatile LONG s_fRunning = 0;
DWORD s_idEventThread = 0;

// The rings' target: dwm.exe's own hidden window (StartupInfo::hwndNotify), and an input sink for it. Set before
// MilInput_Start and until after MilInput_Stop, so the MIT thread reads them without a lock.
HWND s_hwndRingTarget = nullptr;
HANDLE s_hRingSink = nullptr;

// Click- and hover-tracking state accessed only on the MIT thread (or synchronously in unit tests).
HWND s_hwndLastLeftDown = nullptr;
DWORD s_dwLastLeftDownTick = 0;
POINT s_ptLastLeftDown = {};
HWND s_hwndRightDown = nullptr;
HWND s_hwndHover = nullptr;
UINT s_hitTestHover = 0;

void ResetInteractionState()
{
    s_hwndLastLeftDown = nullptr;
    s_dwLastLeftDownTick = 0;
    s_ptLastLeftDown.x = 0;
    s_ptLastLeftDown.y = 0;
    s_hwndRightDown = nullptr;
    s_hwndHover = nullptr;
    s_hitTestHover = 0;
}

inline bool IsCaptionButtonHitTest(UINT ht)
{
    return ht == HTMINBUTTON || ht == HTMAXBUTTON || ht == HTCLOSE || ht == HTHELP;
}

inline int ClampInt(int v, int lo, int hi)
{
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

inline int AbsInt(int v)
{
    return v < 0 ? -v : v;
}

HANDLE CreateImplicitSinkForHwnd(HWND hwnd)
{
    PFN_NtCreateImplicitCompositionInputSink pfnCreate =
        PLATFORM_CALL(NtCreateImplicitCompositionInputSink, PFN_NtCreateImplicitCompositionInputSink);
    if (!pfnCreate)
        return nullptr;

    CompositionInputSinkV2 desc;
    ZeroMemory(&desc, sizeof(desc));
    desc.cbSize = sizeof(desc);
    desc.queues[0].type = 2; // MOUSE / TOUCH / PEN -> legacy Win32 HWND target
    desc.queues[0].hwnd = hwnd;
    desc.queues[c_queuePen] = desc.queues[0];
    desc.flags = 0x02; // Keep IsCompositionInputWindowForHitTest == 0 for normal Win32 hit-testing inside rcWindow.

    HANDLE hSink = nullptr;
    LONG status = pfnCreate(&desc, &hSink);
    if (status < 0)
        return nullptr;
    return hSink;
}

const WindowEntry *FindExistingEntry(const WindowEntry *pEntries, UINT cEntries, HWND hwnd)
{
    for (UINT i = 0; i < cEntries; ++i)
    {
        if (pEntries[i].hwnd == hwnd)
            return &pEntries[i];
    }
    return nullptr;
}

bool ContainsHandle(const WindowEntry *pEntries, UINT cEntries, HANDLE h)
{
    for (UINT i = 0; i < cEntries; ++i)
    {
        if (pEntries[i].hInputSink == h)
            return true;
    }
    return false;
}

bool EntriesEqual(const WindowEntry *a, UINT ca, const WindowEntry *b, UINT cb)
{
    if (ca != cb)
        return false;
    for (UINT i = 0; i < ca; ++i)
    {
        if (a[i].hwnd != b[i].hwnd || a[i].hwndRoot != b[i].hwndRoot || a[i].fHasInflation != b[i].fHasInflation ||
            a[i].fHasCaption != b[i].fHasCaption || a[i].hInputSink != b[i].hInputSink ||
            a[i].fSinkAttempted != b[i].fSinkAttempted ||
            a[i].cButtons != b[i].cButtons || !EqualRect(&a[i].rcWindow, &b[i].rcWindow) ||
            !EqualRect(&a[i].rcInflated, &b[i].rcInflated))
        {
            return false;
        }
        for (UINT j = 0; j < a[i].cButtons; ++j)
        {
            if (a[i].buttons[j].hitTest != b[i].buttons[j].hitTest ||
                !EqualRect(&a[i].buttons[j].rc, &b[i].buttons[j].rc))
            {
                return false;
            }
        }
    }
    return true;
}

void PostEventAction(MitHitTest::TestActionKind kind, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, POINT pt,
                     bool fActivate, MitHitTest::TestAction *pTestAction)
{
    if (pTestAction)
    {
        pTestAction->kind = kind;
        pTestAction->hwnd = hwnd;
        pTestAction->msg = msg;
        pTestAction->wParam = wParam;
        pTestAction->lParam = lParam;
        pTestAction->pt = pt;
        pTestAction->fActivate = fActivate;
        pTestAction->fPosted = true;
        return;
    }

    MitNcAction *pAction =
        static_cast<MitNcAction *>(WPF::g_pProcessHeap->Alloc(sizeof(MitNcAction)));
    if (!pAction)
        return;
    pAction->kind = kind;
    pAction->hwnd = hwnd;
    pAction->msg = msg;
    pAction->wParam = wParam;
    pAction->lParam = lParam;
    pAction->pt = pt;
    pAction->fActivate = fActivate;

    if (!PostThreadMessageW(s_idEventThread, WM_DWM_MITNCACTION, reinterpret_cast<WPARAM>(pAction), 0))
        WPF::g_pProcessHeap->Free(pAction);
}

void ClearHoverIfNeeded(HWND hwndSkipLeave, MitHitTest::TestAction *pTestAction)
{
    if (s_hwndHover && IsCaptionButtonHitTest(s_hitTestHover) && s_hwndHover != hwndSkipLeave)
    {
        POINT ptZero = {};
        PostEventAction(MitHitTest::TestActionHoverLeave, s_hwndHover, 0, 0, 0, ptZero, false, pTestAction);
    }
    s_hwndHover = nullptr;
    s_hitTestHover = 0;
}

struct OuterHit
{
    HWND hwnd;
    HWND occludedByHwnd;
    HWND occludedByRoot;    // occludedByHwnd's top-level window
    RECT rcWindow;
    HANDLE hDup;
    UINT hitCode;
};

Magnification GetMagnification()
{
    AcquireSRWLockShared(&s_lock);
    const Magnification magnification = s_magnification;
    ReleaseSRWLockShared(&s_lock);
    return magnification;
}

bool GetInputTransform(MagnificationInputTransform *pTransform)
{
    PFN_NtUserMagControl pfnControl = PLATFORM_CALL(NtUserMagControl, PFN_NtUserMagControl);
    PFN_NtUserMagGetContextInformation pfnGet =
        PLATFORM_CALL(NtUserMagGetContextInformation, PFN_NtUserMagGetContextInformation);
    // Only a thread with a magnification context may ask.
    if (!pfnControl || !pfnGet || !pfnControl(c_magControlInitialize, nullptr))
        return false;
    UINT cb = sizeof(*pTransform);
    const BOOL fSet = pfnGet(nullptr, c_magInputTransform, pTransform, &cb);
    pfnControl(c_magControlUninitialize, nullptr);
    return fSet && !IsRectEmpty(&pTransform->rcSource) && !IsRectEmpty(&pTransform->rcDest);
}

// win32kfull MagnificationTransformPoint (0x1C0210984), one coordinate: from the screen's pixels to the desktop's.
LONG UnmagnifyCoordinate(LONG value, LONG sourceMin, LONG sourceMax, LONG destMin, LONG destMax)
{
    const LONG factor = ((destMax - destMin) << 8) / (sourceMax - sourceMin);
    if (!factor)
        return value;
    return ClampInt((((value - destMin) << 8) + factor / 2) / factor + sourceMin, sourceMin, sourceMax - 1);
}

// The desktop pixel, which the table's rectangles are in, of a point win32k asks about. While the screen is magnified it
// asks with the magnified point (win32kbase CSpatialProcessor::HitTest 0x1C001ED18, ApiSetAddMagnificationOutputTransform),
// but only by a magnifier's input transform (win32kfull AddMagnificationOutputTransform 0x1C010D780). An application
// without UIAccess cannot set one, and then the point is the desktop's as it is.
POINT GetDesktopPoint(POINT pt)
{
    const Magnification magnification = GetMagnification();
    if (magnification.factor == 1.0 && magnification.dx == 0.0 && magnification.dy == 0.0)
        return pt;
    MagnificationInputTransform transform = {};
    if (!GetInputTransform(&transform) || !PtInRect(&transform.rcDest, pt))
        return pt;
    const RECT &rcSource = transform.rcSource;
    const RECT &rcDest = transform.rcDest;
    pt.x = UnmagnifyCoordinate(pt.x, rcSource.left, rcSource.right, rcDest.left, rcDest.right);
    pt.y = UnmagnifyCoordinate(pt.y, rcSource.top, rcSource.bottom, rcDest.top, rcDest.bottom);
    return pt;
}

// The input goes to hwnd, untransformed, through hSink: a duplicate, which the kernel closes (NtClose in
// CSpatialProcessor::HitTest). The transform holds the desktop's magnification, as DirectComposition's targets' do: win32k
// takes it out of every answer (win32kfull MagpRemoveTransformOutputMagFac 0x1C000C578).
void SetWin32Result(MitHitTest::InputHitTestResult *pRes, HWND hwnd, HANDLE hSink)
{
    ZeroMemory(pRes, sizeof(*pRes));
    pRes->hwnd = hwnd;
    pRes->hInputSink = hSink;
    const Magnification magnification = GetMagnification();
    pRes->transform[0] = static_cast<float>(magnification.factor);
    pRes->transform[5] = static_cast<float>(magnification.factor);
    pRes->transform[10] = 1.0f;
    pRes->transform[12] = static_cast<float>(magnification.dx);
    pRes->transform[13] = static_cast<float>(magnification.dy);
    pRes->transform[15] = 1.0f;
    pRes->routingMode = c_routingModeWin32;
}

// ... where DirectComposition content takes it: win32k gives the sink's window the pointer's position by the transform
// (win32kfull InputTransform::StoreTransform 0x1C0003194), and keeps hwnd as the window it stands for
// (SetCompositionInputWindowUIOwner 0x1C01D5A7C).
void SetTargetResult(MitHitTest::InputHitTestResult *pRes, const MilInputTarget &target)
{
    SetWin32Result(pRes, target.hwnd, target.hSink);
    memcpy(pRes->transform, target.rgTransform, sizeof(pRes->transform));
}

// PORT10: the mouse at pt over DirectComposition content of hwndTop's tree with an input sink of its own goes to the sink's
// window, as 19041's own hit test routes it (dwmcore CInputManager::s_HitTestRequest 0x18004E420: the hit visual's
// interaction; win32kbase CSpatialProcessor::ResolveDcompHitTestResultToInputDest 0x1C001E0E0 gives the input to the
// sink's window). Two kinds:
// - A drag region (DCompositionAttachMouseDragToHwnd: XAML's title bar in a UWP application's CoreWindow, under
//   ApplicationFrameHost's own at opacity 0) takes buttons going down only: ApplicationFrameInputSinkWindow starts the
//   frame's move; without it win32k finds the CoreWindow, which answers HTCLIENT.
// - An input window (the page in Search's CoreWindow) takes moves too. It is hidden from win32k's own hit test.
// dwmcore keeps the regions (its platform/DragRegions.h), magnified: pt is win32k's own. hwndTop is the top-level window of the front-most window at pt in
// the table (which has the CoreWindow, a child window with a node).
bool HitTestMouse(HWND hwndTop, POINT pt, bool fButtonDown, MitHitTest::InputHitTestResult *pRes)
{
    MilInputTarget target;
    if (!hwndTop || !MilInput_HitTestMouse(hwndTop, pt, fButtonDown, &target))
        return false;
    SetTargetResult(pRes, target);
    return true;
}

// PORT10: the wheel, touch or pen over a visual that moves an interaction tracker (dwmcore's platform/InteractionInput.h):
// win32k gives it to dwmcore's input thread, which says what the window hears of it. The wheel, touch
// or pen over an input window goes there like the mouse's moves (HitTestMouse).
bool HitTestInteraction(HWND hwndTop, const MitHitTest::InputHitTestRequest *pReq, MitHitTest::InputHitTestResult *pRes)
{
    MilInputTarget target;
    if (!hwndTop || !MilInput_HitTestInteraction(hwndTop, pReq->pt, pReq->pointerType, pReq->attributes, &target))
        return false;
    SetTargetResult(pRes, target);
    if (target.id)
    {
        pRes->interactionId = target.id;
        pRes->routingMode = c_routingModeManipulation;
    }
    return true;
}

// Whether pt, in the window's rectangle, is the window's own: in its region and, in its client area, not on a pixel its
// colour key or alpha leaves out. win32k's own test of a window (win32kfull _ChildWindowFromPointEx 0x1C0159D80,
// LayerHitTest 0x1C0006D34), which sends the window nothing.
// The DWM's threads get every window's coordinates as the window itself has them, never converted to the thread's DPI
// (win32kbase InitClientInfo 0x1C002315C: bit 0 of the client info's flags, which user32 and win32k test). A window the
// DWM scales has its own rectangle, smaller than rcWindow (screen pixels), and the point is taken into it.
bool IsWindowAt(HWND hwnd, const RECT &rcWindow, POINT pt)
{
    RECT rcOwn, rcClient;
    if (!GetWindowRect(hwnd, &rcOwn) || !GetClientRect(hwnd, &rcClient) || IsRectEmpty(&rcWindow))
        return true;
    const POINT ptOwn = { MulDiv(pt.x - rcWindow.left, rcOwn.right - rcOwn.left, rcWindow.right - rcWindow.left),
                          MulDiv(pt.y - rcWindow.top, rcOwn.bottom - rcOwn.top, rcWindow.bottom - rcWindow.top) };
    POINT ptClient = { rcOwn.left + ptOwn.x, rcOwn.top + ptOwn.y };
    if (!ScreenToClient(hwnd, &ptClient))
        return true;
    if (PtInRect(&rcClient, ptClient))
        return ChildWindowFromPointEx(hwnd, ptClient, CWP_ALL) != nullptr;
    HRGN hrgn = CreateRectRgn(0, 0, 0, 0);
    const bool fHit = !hrgn || GetWindowRgnEx(hwnd, hrgn, 1) == ERROR ||    // 1: a right-to-left window's as it is shown
                      PtInRegion(hrgn, ptOwn.x, ptOwn.y);
    if (hrgn)
        DeleteObject(hrgn);
    return fHit;
}

// The windows over the front-most one at pt that have a hole there: the input goes through them. 19041's DWM hit-tests a
// window's content the same way (dwmcore CWindowNode::HitTestContent 0x1800C77F0). Asks win32k, so without s_lock.
struct Holes
{
    HWND rg[16];
    UINT c;

    bool Contains(HWND hwnd) const
    {
        for (UINT i = 0; i < c; ++i)
        {
            if (rg[i] == hwnd)
                return true;
        }
        return false;
    }
};

void FindHoles(POINT pt, Holes *pHoles)
{
    RECT rgrc[ARRAYSIZE(pHoles->rg)];
    UINT c = 0;
    AcquireSRWLockShared(&s_lock);
    for (UINT i = 0; i < s_cEntries && c < ARRAYSIZE(rgrc); ++i)
    {
        if (PtInRect(&s_pEntries[i].rcWindow, pt))
        {
            pHoles->rg[c] = s_pEntries[i].hwnd;
            rgrc[c++] = s_pEntries[i].rcWindow;
        }
    }
    ReleaseSRWLockShared(&s_lock);
    pHoles->c = 0;
    while (pHoles->c < c && !IsWindowAt(pHoles->rg[pHoles->c], rgrc[pHoles->c], pt))
        ++pHoles->c;
}

bool FindOuterRingHit(POINT pt, OuterHit *pHit)
{
    ZeroMemory(pHit, sizeof(*pHit));
    Holes holes;
    FindHoles(pt, &holes);
    bool fHasCaption = false;
    UINT hitButtonCode = 0;

    AcquireSRWLockShared(&s_lock);
    for (UINT i = 0; i < s_cEntries; ++i)
    {
        const WindowEntry &e = s_pEntries[i];
        // Front-to-back occlusion: any visible window covering pt inside its real rcWindow wins and lets native
        // win32k hit-testing handle it unchanged.
        if (PtInRect(&e.rcWindow, pt))
        {
            if (holes.Contains(e.hwnd))
                continue;
            pHit->occludedByHwnd = e.hwnd;
            pHit->occludedByRoot = e.hwndRoot;
            break;
        }

        if (e.fHasInflation && e.hInputSink && PtInRect(&e.rcInflated, pt))
        {
            if (DuplicateHandle(GetCurrentProcess(), e.hInputSink, GetCurrentProcess(), &pHit->hDup, 0, FALSE,
                                DUPLICATE_SAME_ACCESS))
            {
                pHit->hwnd = e.hwnd;
                pHit->rcWindow = e.rcWindow;
                fHasCaption = e.fHasCaption;
                for (UINT j = 0; j < e.cButtons; ++j)
                {
                    if (PtInRect(&e.buttons[j].rc, pt))
                    {
                        hitButtonCode = e.buttons[j].hitTest;
                        break;
                    }
                }
            }
            break;
        }
    }
    ReleaseSRWLockShared(&s_lock);

    if (!pHit->hwnd || !pHit->hDup)
        return false;

    // Classify the outer-ring hit: caption buttons / system icon first (matching CTopLevelWindow::DoHitTest),
    // then top caption strip, then side/bottom glass border.
    if (hitButtonCode)
        pHit->hitCode = hitButtonCode;
    else if ((pt.y < pHit->rcWindow.top) && fHasCaption && (pHit->rcWindow.right > pHit->rcWindow.left))
        pHit->hitCode = HTCAPTION;
    else
        pHit->hitCode = HTBORDER;
    return true;
}

// The answer for a point on a ring. win32k looks for the window under a mouse message again when the message is read
// (xxxScanSysQueue 0x1C00DB9D0), by rcWindow alone, and finds the window behind the ring. The frame's owner, on the same
// thread, would hear it; for a window of another input queue win32k sets the arrow and drops the message. So the input
// goes to a window of the DWM's, except a press that starts a loop of win32k's in the frame's window (StartFrameLoop).
void SetRingResult(MitHitTest::InputHitTestResult *pRes, const OuterHit &hit, bool fFrameHears)
{
    HANDLE hDup = nullptr;
    if (!fFrameHears && s_hRingSink &&
        DuplicateHandle(GetCurrentProcess(), s_hRingSink, GetCurrentProcess(), &hDup, 0, FALSE, DUPLICATE_SAME_ACCESS))
    {
        CloseHandle(hit.hDup);
        SetWin32Result(pRes, s_hwndRingTarget, hDup);
    }
    else
    {
        SetWin32Result(pRes, hit.hwnd, hit.hDup);
    }
    // We bring the frame's window to the front. When win32k does it for a press, it names no window, and that ends the loop
    // just started (xxxProcessActivationEvent 0x1C011AAC4: xxxCancelTracking).
    pRes->hitFlags = c_hitFlagKeepForeground;
}

// Starts win32k's loop for a press on the frame, before win32k posts the press itself: posted messages are read before
// input, so the loop has the capture by then, and a captured queue looks for no other window. The window comes to the
// front first: a loop of a thread in the background ends at once. False: the window is disabled and hears nothing.
bool StartFrameLoop(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, POINT pt, MitHitTest::TestAction *pTestAction)
{
    if (pTestAction || !IsWindowEnabled(hwnd))
    {
        PostEventAction(MitHitTest::TestActionNcMessage, hwnd, msg, wParam, lParam, pt, true, pTestAction);
        return pTestAction != nullptr;
    }
    SwitchToThisWindow(hwnd, TRUE);
    return PostMessageW(hwnd, msg, wParam, lParam) != FALSE;
}

// True: the frame's window hears the press.
bool DispatchOuterLeftDown(const OuterHit &hit, POINT pt, LPARAM lParamReal, LPARAM lParamClamped, DWORD dwTickCount,
                           MitHitTest::TestAction *pTestAction)
{
    if (IsCaptionButtonHitTest(hit.hitCode))
    {
        // Caption buttons (HTCLOSE / HTMAXBUTTON / HTMINBUTTON / HTHELP): route with the exact button hit-test
        // code and screen coordinates so win32k's xxxDCETrackCaptionButton tracks press/release natively.
        s_hwndLastLeftDown = nullptr;
        s_hwndHover = hit.hwnd;
        s_hitTestHover = hit.hitCode;
        return StartFrameLoop(hit.hwnd, WM_NCLBUTTONDOWN, hit.hitCode, lParamReal, pt, pTestAction);
    }

    if (s_hwndHover && IsCaptionButtonHitTest(s_hitTestHover))
        ClearHoverIfNeeded(nullptr, nullptr);

    if (hit.hitCode != HTCAPTION && hit.hitCode != HTSYSMENU)
    {
        PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, 0, 0, 0, pt, true, pTestAction);
        return false;
    }

    LPARAM lp = (hit.hitCode == HTSYSMENU) ? lParamReal : lParamClamped;
    UINT dblTime = GetDoubleClickTime();
    int cxDbl = GetSystemMetrics(SM_CXDOUBLECLK);
    int cyDbl = GetSystemMetrics(SM_CYDOUBLECLK);
    bool fDoubleClick = (s_hwndLastLeftDown == hit.hwnd) && ((dwTickCount - s_dwLastLeftDownTick) <= dblTime) &&
                        (AbsInt(pt.x - s_ptLastLeftDown.x) <= cxDbl / 2) &&
                        (AbsInt(pt.y - s_ptLastLeftDown.y) <= cyDbl / 2);
    if (fDoubleClick)
    {
        s_hwndLastLeftDown = nullptr;
        PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, WM_NCLBUTTONDBLCLK, hit.hitCode, lp, pt, true,
                        pTestAction);
    }
    else
    {
        s_hwndLastLeftDown = hit.hwnd;
        s_dwLastLeftDownTick = dwTickCount;
        s_ptLastLeftDown = pt;
        // WM_NCLBUTTONDOWN would wait for the press to be read before it moves the window (xxxIsDragging 0x1C0245598);
        // SC_SIZE with WMSZ_MOVE (9) goes into xxxMoveSize at once.
        if (hit.hitCode == HTCAPTION)
            return StartFrameLoop(hit.hwnd, WM_SYSCOMMAND, SC_SIZE | 9, lParamReal, pt, pTestAction);
        PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, WM_NCLBUTTONDOWN, hit.hitCode, lp, pt, true,
                        pTestAction);
    }
    return false;
}

void UpdateOuterHover(const OuterHit &hit, POINT pt, LPARAM lParamReal, MitHitTest::TestAction *pTestAction)
{
    if (IsCaptionButtonHitTest(hit.hitCode))
    {
        if (s_hwndHover != hit.hwnd || s_hitTestHover != hit.hitCode)
        {
            if (s_hwndHover && s_hwndHover != hit.hwnd && IsCaptionButtonHitTest(s_hitTestHover))
            {
                POINT ptZero = {};
                PostEventAction(MitHitTest::TestActionHoverLeave, s_hwndHover, 0, 0, 0, ptZero, false, nullptr);
            }
            s_hwndHover = hit.hwnd;
            s_hitTestHover = hit.hitCode;
            PostEventAction(MitHitTest::TestActionHoverUpdate, hit.hwnd, 0, hit.hitCode, lParamReal, pt, false,
                            pTestAction);
        }
    }
    else if (s_hwndHover)
    {
        ClearHoverIfNeeded(nullptr, pTestAction);
    }
}

BOOL EvaluateHitTestCore(const MitHitTest::InputHitTestRequest *pReq, MitHitTest::InputHitTestResult *pRes,
                         DWORD dwTickCount, MitHitTest::TestAction *pTestAction)
{
    if (pTestAction)
        ZeroMemory(pTestAction, sizeof(*pTestAction));

    if (!pReq || !pRes)
        return FALSE;

    const POINT pt = GetDesktopPoint(pReq->pt);

    // PORT10: touch and pen. On 19041 win32k's targeting of a contact starts from the top-level window the DWM names, and
    // without one gives it to the desktop window, where nobody hears it (win32kfull xxxDCompSpeedHitTest 0x1C00CA48C;
    // win32kbase CSpatialProcessor::ResolveDcompHitTestResultToInputDest 0x1C001E0E0: a window without an input sink).
    if (pReq->pointerType != c_pointerTypeMouse)
    {
        OuterHit hit;
        if (FindOuterRingHit(pt, &hit))
        {
            // The target takes a pen. win32k makes a touch the mouse's, and asks again.
            SetRingResult(pRes, hit, false);
            return TRUE;
        }
        if (HitTestInteraction(hit.occludedByRoot, pReq, pRes))
            return TRUE;
        const HWND hwnd = hit.occludedByHwnd ? hit.occludedByHwnd : s_hwndShell;
        if (!hwnd || Platform::GetOsBuild() < Platform::c_build19041)
            return FALSE;
        SetWin32Result(pRes, hwnd, nullptr);
        return TRUE;
    }

    DWORD flags = pReq->pointerFlags;
    bool fButtonDown = (pReq->attributes & c_attributeButtonDown) != 0;
    bool fWheel = (pReq->attributes & c_attributeMouseWheel) != 0;

    OuterHit hit;
    if (!FindOuterRingHit(pt, &hit))
    {
        if (flags & c_pointerFlagUp)
            s_hwndRightDown = nullptr;
        else if (!(flags & c_pointerFlagFirstBtn) && s_hwndHover)
            ClearHoverIfNeeded(hit.occludedByHwnd, pTestAction);
        if (fWheel)
            return HitTestInteraction(hit.occludedByRoot, pReq, pRes);
        return HitTestMouse(hit.occludedByRoot, pReq->pt, fButtonDown, pRes);
    }

    bool fFrameHears = false;
    bool fCaptionBand = IsCaptionButtonHitTest(hit.hitCode) || hit.hitCode == HTCAPTION || hit.hitCode == HTSYSMENU;
    int clampedX = ClampInt(pt.x, hit.rcWindow.left, hit.rcWindow.right - 1);
    LPARAM lParamClamped = MAKELPARAM(static_cast<SHORT>(clampedX), static_cast<SHORT>(hit.rcWindow.top));
    LPARAM lParamReal = MAKELPARAM(static_cast<SHORT>(pt.x), static_cast<SHORT>(pt.y));

    if ((flags & (c_pointerFlagDown | c_pointerFlagFirstBtn)) == (c_pointerFlagDown | c_pointerFlagFirstBtn))
    {
        fFrameHears = DispatchOuterLeftDown(hit, pt, lParamReal, lParamClamped, dwTickCount, pTestAction);
    }
    else if ((flags & (c_pointerFlagDown | c_pointerFlagSecondBtn)) == (c_pointerFlagDown | c_pointerFlagSecondBtn))
    {
        if (fCaptionBand)
            s_hwndRightDown = hit.hwnd;
        PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, 0, 0, 0, pt, true, pTestAction);
    }
    else if (flags & c_pointerFlagDown)
    {
        PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, 0, 0, 0, pt, true, pTestAction);
    }
    else if (flags & c_pointerFlagUp)
    {
        // MouseButtonToPointerFlags sets POINTER_FLAG_UP without per-button bits, so match against tracked state.
        if (s_hwndRightDown == hit.hwnd && fCaptionBand)
        {
            WPARAM wp = (hit.hitCode == HTSYSMENU) ? HTSYSMENU : HTCAPTION;
            LPARAM lp = (hit.hitCode == HTSYSMENU) ? lParamReal : lParamClamped;
            PostEventAction(MitHitTest::TestActionNcMessage, hit.hwnd, WM_NCRBUTTONUP, wp, lp, pt, false, pTestAction);
        }
        s_hwndRightDown = nullptr;
    }
    else if (!(flags & c_pointerFlagFirstBtn))
    {
        // Update button hover glow only when no left button is held; during caption-button tracking or drags,
        // win32k owns capture and drives HitTestQuery via DwmSyncHitTestQuery.
        UpdateOuterHover(hit, pt, lParamReal, pTestAction);
    }

    SetRingResult(pRes, hit, fFrameHears);
    return TRUE;
}

// PORT10: win32k's hit tests, from dwmcore's Master Input Thread (dwmcore's platform/MitInput.h, MilInput_Start).
BOOL WINAPI s_HitTestCallback(const void *pRequest, void *pResult)
{
    return EvaluateHitTestCore(static_cast<const MitHitTest::InputHitTestRequest *>(pRequest),
                               static_cast<MitHitTest::InputHitTestResult *>(pResult), GetTickCount(), nullptr);
}

// PORT10: the window DirectComposition content hears the hovering pointer over (dwmcore's platform/DragRegions.h). win32k
// magnifies this point too; dwmcore's content is magnified as well, and gets it as it is.
HWND WINAPI s_TopWindowCallback(POINT ptScreen, PFN_MilInputShownAt pfnShownAt)
{
    const POINT pt = GetDesktopPoint(ptScreen);
    HWND hwnd = s_hwndShell;
    Holes holes;
    FindHoles(pt, &holes);
    AcquireSRWLockShared(&s_lock);
    for (UINT i = 0; i < s_cEntries; ++i)
    {
        const WindowEntry &e = s_pEntries[i];
        if (PtInRect(&e.rcWindow, pt))
        {
            if (holes.Contains(e.hwnd) || !pfnShownAt(e.hwndRoot, ptScreen))
                continue;
            hwnd = e.hwndRoot;
            break;
        }
        // The ring of its frame is no content.
        if (e.fHasInflation && PtInRect(&e.rcInflated, pt))
        {
            hwnd = nullptr;
            break;
        }
    }
    ReleaseSRWLockShared(&s_lock);
    return hwnd;
}

// dwmcore's input thread takes win32k's input from now on: the table is built at once, with the windows created while
// it started (it waits for CoreMessagingRegistrar at boot), not at the next frame.
void WINAPI OnInputActive()
{
    InterlockedExchange(&s_fRunning, 1);
    InterlockedExchange(&s_fDirty, 1);
    POINT ptZero = {};
    PostEventAction(MitHitTest::TestActionSync, nullptr, 0, 0, 0, ptZero, false, nullptr);
}

void ClearEntriesLocked(WindowEntry **ppOld, UINT *pcOld, bool *pfOwned)
{
    *ppOld = s_pEntries;
    *pcOld = s_cEntries;
    *pfOwned = s_fOwnsHandles;
    s_pEntries = nullptr;
    s_cEntries = 0;
    s_fOwnsHandles = true;
}

// Closes the sinks of a table that owns them, and frees its memory unless it is one of the writer's buffers.
void FreeEntries(WindowEntry *pOld, UINT cOld, bool fOwned)
{
    if (!pOld)
        return;
    if (fOwned)
    {
        for (UINT i = 0; i < cOld; ++i)
        {
            if (pOld[i].hInputSink)
                CloseHandle(pOld[i].hInputSink);
        }
    }
    if (pOld != s_rgBuf[0] && pOld != s_rgBuf[1])
        WPF::g_pProcessHeap->Free(pOld);
}

void SnapshotNcAdornments(CTopLevelWindow *pTop, const RECT &rcInflated, WindowEntry *pDst)
{
    // Snapshot exact caption button and system icon screen rectangles (matching CTopLevelWindow::DoHitTest /
    // NcAdornmentInfoQuery) so clicks and hover in the top outer glass strip hit them instead of HTCAPTION.
    bool fMaximized = (pTop->m_dwStyle & CTLW_STYLE_MAXIMIZED) != 0;
    bool fRtl = (pTop->m_dwStyle & CTLW_STYLE_RTL) != 0;
    for (UINT elem = 0; elem < MitHitTest::c_maxNcButtons; ++elem)
    {
        UINT tag = 0;
        if (elem < CTopLevelWindow::ButtonCount)
        {
            if (!pTop->m_rgpButtons[elem])
                continue;
            tag = pTop->m_rgpButtons[elem]->m_hitTestTag;
        }
        else
        {
            if (!pTop->m_pIconImage || !(pTop->m_dwStyle & CTLW_STYLE_ICON))
                continue;
            tag = pTop->m_pIconImage->m_hitTestTag;
            if (tag != HTSYSMENU)
                continue;
        }

        NCADORNMENT_INFO info = {};
        info.element = elem;
        if (FAILED(pTop->NcAdornmentInfoQuery(&info)) || IsRectEmpty(&info.rcElement))
            continue;

        if (fMaximized)
        {
            info.rcElement.top = rcInflated.top;
            if (elem == CTopLevelWindow::ButtonClose)
            {
                if (fRtl)
                    info.rcElement.left = rcInflated.left;
                else
                    info.rcElement.right = rcInflated.right;
            }
            else if (elem == 4)
            {
                if (fRtl)
                    info.rcElement.right = rcInflated.right;
                else
                    info.rcElement.left = rcInflated.left;
            }
        }
        else if (elem == 4)
        {
            // Match CTopLevelWindow::DoHitTest's vertical icon padding on non-maximized windows.
            const UINT dpiFrame = pTop->m_pWindowData->m_dpi.dpiFrame;
            int cyCaption = FrameMetrics::SystemMetric(SM_CYSIZE, dpiFrame) - GetSystemMetrics(SM_CYEDGE);
            int cyExtra = (cyCaption - FrameMetrics::SystemMetric(SM_CYSMICON, dpiFrame)) / 2;
            if (cyExtra > 0)
            {
                info.rcElement.top -= cyExtra;
                info.rcElement.bottom += cyExtra;
                IntersectRect(&info.rcElement, &info.rcElement, &rcInflated);
            }
        }

        pDst->buttons[pDst->cButtons].rc = info.rcElement;
        pDst->buttons[pDst->cButtons].hitTest = tag;
        ++pDst->cButtons;
    }
}
} // namespace

void MitHitTest::Start(DWORD idEventThread, HWND hwndNotify)
{
    if (Platform::GetOsBuild() < Platform::c_build15063 || Hosted::IsHosted())
        return;
    if (!Platform::Resolve(Platform::Bind_NtCreateImplicitCompositionInputSink))
        return;

    // Before MilInput_Start, which says at once when dwmcore's input thread is already active (19041-19045: it runs
    // on from the desktop manager before this one).
    s_idEventThread = idEventThread;
    s_hwndRingTarget = hwndNotify;
    s_hRingSink = CreateImplicitSinkForHwnd(hwndNotify);
    InterlockedExchange(&s_fDirty, 1);
    ResetInteractionState();
    if (!MilInput_Start(s_HitTestCallback, s_TopWindowCallback, OnInputActive))
        s_idEventThread = 0;
}

void MitHitTest::Stop()
{
    // Once MilInput_Stop returns, dwmcore's input thread no longer calls in: the entries, the interaction state and
    // the event thread are this thread's alone.
    MilInput_Stop();
    InterlockedExchange(&s_fRunning, 0);
    s_idEventThread = 0;
    if (s_hRingSink)
        CloseHandle(s_hRingSink);
    s_hRingSink = nullptr;

    WindowEntry *pOld = nullptr;
    UINT cOld = 0;
    bool fOwned = true;
    AcquireSRWLockExclusive(&s_lock);
    ClearEntriesLocked(&pOld, &cOld, &fOwned);
    ReleaseSRWLockExclusive(&s_lock);
    FreeEntries(pOld, cOld, fOwned);

    for (int b = 0; b < 2; ++b)
    {
        if (s_rgBuf[b])
        {
            WPF::g_pProcessHeap->Free(s_rgBuf[b]);
            s_rgBuf[b] = nullptr;
            s_rgCap[b] = 0;
        }
    }
    s_iActive = 0;
    s_hwndDesktop = nullptr;
    s_hwndShell = nullptr;
    InterlockedExchange(&s_fDirty, 1);
    ResetInteractionState();
}

void MitHitTest::MarkDirty()
{
    InterlockedExchange(&s_fDirty, 1);
}

void MitHitTest::SetMagnification(double factor, double dx, double dy)
{
    const Magnification magnification = { factor, dx, dy };
    AcquireSRWLockExclusive(&s_lock);
    s_magnification = magnification;
    ReleaseSRWLockExclusive(&s_lock);
}

static bool IsDesktopContainerHwnd(HWND hwnd, const CWindowData *pwd, const WindowEntry *pPrev)
{
    if (!s_hwndDesktop)
        s_hwndDesktop = GetDesktopWindow();
    if (hwnd == s_hwndDesktop)
        return true;
    // Fast path: desktop container (#32769) is always a captionless WS_POPUP with no client/glass margins.
    if ((pwd->m_dwStyle & (WS_CAPTION | WS_THICKFRAME | WS_BORDER | WS_CHILD)) != 0)
        return false;
    // If we already accepted this HWND on the previous frame, it is not #32769 (avoid GetClassNameW syscall).
    if (pPrev)
        return false;
    WCHAR szClass[16];
    if (GetClassNameW(hwnd, szClass, ARRAYSIZE(szClass)) == 6 && wcscmp(szClass, L"#32769") == 0)
    {
        s_hwndDesktop = hwnd;
        return true;
    }
    return false;
}

void MitHitTest::SyncFromWindowList(CWindowList *pList)
{
    if (!s_fRunning || !pList)
        return;
    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (!pDesk || !pDesk->m_pSceneRootVisual)
        return;
    if (!InterlockedExchange(&s_fDirty, 0))
        return;

    VisualCollection &children = pDesk->m_pSceneRootVisual->m_children;
    UINT cChildren = children.GetCount();

    int iBack = 1 - s_iActive;
    if (cChildren > s_rgCap[iBack])
    {
        UINT newCap = cChildren + 16;
        WindowEntry *pBuf =
            static_cast<WindowEntry *>(WPF::g_pProcessHeap->Alloc(newCap * sizeof(WindowEntry)));
        if (!pBuf)
        {
            MarkDirty();    // the next frame tries again
            return;
        }
        if (s_rgBuf[iBack])
            WPF::g_pProcessHeap->Free(s_rgBuf[iBack]);
        s_rgBuf[iBack] = pBuf;
        s_rgCap[iBack] = newCap;
    }

    WindowEntry *pBack = s_rgBuf[iBack];
    HWND hwndFlip3D = pDesk->m_hwndFlip3DHook;
    HWND hwndPeek = pDesk->m_hwndLivePreviewHook;
    HWND hwndShell = pList->m_hwndShell;
    s_hwndShell = hwndShell;

    UINT cBuilt = 0;

    // Walk m_pSceneRootVisual->m_children back-to-front in reverse (front-most painted window first).
    // This gives exact visual Z-order and excludes non-scene windows (like #32769 stuck at m_listHead.Blink).
    for (UINT rev = cChildren; rev > 0; --rev)
    {
        CVisual *pVis = children.GetAt(rev - 1);
        if (!pVis || !(pVis->m_stateFlags & VISUAL_STATE_TOPLEVEL))
            continue;

        CTopLevelWindow *pTop = static_cast<CTopLevelWindow *>(pVis);
        // Never include animation/Peek/Flip3D clones or iconic visuals in occlusion or hit-testing.
        if (pTop->m_flags & (CTLW_CLONE | CTLW_ICONIC))
            continue;
        CWindowData *pwd = pTop->m_pWindowData;
        if (!pwd || pwd->m_pTopLevel != pTop)
            continue;

        HWND hwnd = pwd->m_hwnd;
        if (!hwnd)
            continue;
        if (!pwd->IsVisible() || pwd->IsMinimized() || pwd->IsCloaked() ||
            (pwd->m_flags0 & WD0_SPRITE_DESTROY_PENDING) != 0)
            continue;
        if (hwnd == hwndFlip3D || hwnd == hwndPeek || hwnd == hwndShell)
            continue;
        // Click-through layered windows do not occlude or receive hits. win32k's messages say WS_EX_LAYERED of every window
        // it redirects; user32 takes that one out (GetWindowInfo's, 19041 tagWND+0xE8 bit 0x20).
        if ((pwd->m_dwExStyle & (WS_EX_LAYERED | WS_EX_TRANSPARENT)) == (WS_EX_LAYERED | WS_EX_TRANSPARENT) &&
            (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED))
            continue;
        if (IsRectEmpty(&pwd->m_rcVisual))
            continue;

        const WindowEntry *pPrev = FindExistingEntry(s_pEntries, s_cEntries, hwnd);
        if (IsDesktopContainerHwnd(hwnd, pwd, pPrev))
            continue;

        WindowEntry &dst = pBack[cBuilt];
        dst.hwnd = hwnd;
        const bool fIsChild = (pwd->m_dwStyle & WS_CHILD) != 0;
        dst.fIsChild = fIsChild;
        if (!fIsChild)
            dst.hwndRoot = hwnd;
        else if (pPrev && pPrev->fIsChild && pPrev->hwndRoot)
            dst.hwndRoot = pPrev->hwndRoot;
        else
            dst.hwndRoot = GetAncestor(hwnd, GA_ROOT);
        if (!dst.hwndRoot)
            dst.hwndRoot = hwnd;
        dst.rcWindow = pwd->m_rcVisual;     // the input is in screen pixels
        dst.rcInflated = pwd->m_rcVisual;
        dst.hInputSink = nullptr;
        dst.fHasInflation = false;
        dst.fHasCaption = ((pwd->m_dwStyle & WS_CAPTION) == WS_CAPTION) && !fIsChild;
        dst.fSinkAttempted = pPrev ? pPrev->fSinkAttempted : false;
        dst.dwTopStyle = pTop->m_dwStyle;
        dst.buttonMask = 0;
        dst.cButtons = 0;

        RECT rcInflated = {};
        if (pTop->ComputeInflatedWindowRect(true, &rcInflated))
        {
            // Reuse existing sink handle for this HWND if already created; else attempt implicit sink creation
            // once (outside the SRWLOCK) and remember failures so we never retry the syscall every frame.
            HANDLE hSink = pPrev ? pPrev->hInputSink : nullptr;
            if (!hSink && !dst.fSinkAttempted)
            {
                dst.fSinkAttempted = true;
                hSink = CreateImplicitSinkForHwnd(hwnd);
            }
            if (hSink)
            {
                dst.rcInflated = rcInflated;
                dst.hInputSink = hSink;
                dst.fHasInflation = true;
                UINT buttonMask = 0;
                for (UINT b = 0; b < CTopLevelWindow::ButtonCount; ++b)
                {
                    if (pTop->m_rgpButtons[b])
                        buttonMask |= (1u << b);
                }
                if (pTop->m_pIconImage && (pTop->m_dwStyle & CTLW_STYLE_ICON))
                    buttonMask |= (1u << CTopLevelWindow::ButtonCount);
                dst.buttonMask = buttonMask;

                const bool fPureMove = pPrev && pPrev->fHasInflation &&
                    pPrev->dwTopStyle == dst.dwTopStyle && pPrev->buttonMask == buttonMask &&
                    (rcInflated.right - rcInflated.left) == (pPrev->rcInflated.right - pPrev->rcInflated.left) &&
                    (rcInflated.bottom - rcInflated.top) == (pPrev->rcInflated.bottom - pPrev->rcInflated.top) &&
                    (dst.rcWindow.right - dst.rcWindow.left) == (pPrev->rcWindow.right - pPrev->rcWindow.left) &&
                    (dst.rcWindow.bottom - dst.rcWindow.top) == (pPrev->rcWindow.bottom - pPrev->rcWindow.top) &&
                    (rcInflated.left - dst.rcWindow.left) == (pPrev->rcInflated.left - pPrev->rcWindow.left) &&
                    (rcInflated.top - dst.rcWindow.top) == (pPrev->rcInflated.top - pPrev->rcWindow.top);
                if (fPureMove)
                {
                    const int dx = rcInflated.left - pPrev->rcInflated.left;
                    const int dy = rcInflated.top - pPrev->rcInflated.top;
                    dst.cButtons = pPrev->cButtons;
                    for (UINT b = 0; b < dst.cButtons; ++b)
                    {
                        dst.buttons[b] = pPrev->buttons[b];
                        if (dx || dy)
                            OffsetRect(&dst.buttons[b].rc, dx, dy);
                    }
                }
                else
                {
                    SnapshotNcAdornments(pTop, rcInflated, &dst);
                }
            }
        }
        ++cBuilt;
    }

    // The table is published with or without inflated windows: the mouse looks up the front-most window in it
    // (HitTestMouse).
    // Fast path: nothing changed since the last frame -> no exclusive SRWLOCK.
    if (EntriesEqual(pBack, cBuilt, s_pEntries, s_cEntries))
        return;

    WindowEntry *pOld = nullptr;
    UINT cOld = 0;
    bool fOldOwned = true;
    AcquireSRWLockExclusive(&s_lock);
    pOld = s_pEntries;
    cOld = s_cEntries;
    fOldOwned = s_fOwnsHandles;
    s_pEntries = cBuilt > 0 ? pBack : nullptr;
    s_cEntries = cBuilt;
    s_fOwnsHandles = true;
    s_iActive = iBack;
    ReleaseSRWLockExclusive(&s_lock);

    // Close handles no longer referenced by s_pEntries (buffer memory itself stays pooled in s_rgBuf).
    if (pOld && fOldOwned)
    {
        for (UINT i = 0; i < cOld; ++i)
        {
            HANDLE h = pOld[i].hInputSink;
            if (h && !ContainsHandle(s_pEntries, s_cEntries, h))
                CloseHandle(h);
        }
    }
}

void MitHitTest::HandleEventThreadAction(WPARAM wParam)
{
    MitNcAction *pAction = reinterpret_cast<MitNcAction *>(wParam);
    if (!pAction)
        return;

    HWND hwnd = pAction->hwnd;
    if (pAction->kind == TestActionSync)
    {
        CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
        if (pDesk && pDesk->m_pWindowList)
        {
            CDwmLock lock;
            MitHitTest::SyncFromWindowList(pDesk->m_pWindowList);
        }
    }
    else if (pAction->kind == TestActionHoverUpdate || pAction->kind == TestActionHoverLeave)
    {
        CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
        if (pDesk && pDesk->m_pWindowList)
        {
            CDwmLock lock;
            CWindowData *pwd = pDesk->m_pWindowList->FindWindowDataByHwnd(hwnd);
            if (pwd && pwd->m_pTopLevel)
            {
                if (pAction->kind == TestActionHoverUpdate)
                {
                    UINT ht = HITTEST_UNHANDLED;
                    pwd->m_pTopLevel->HitTestQuery(pAction->pt, false, 0, &ht);
                }
                else
                {
                    pwd->m_pTopLevel->NotifyMouseLeave();
                }
                pDesk->UpdateSceneImpl();
            }
        }
    }
    else if (IsWindow(hwnd))
    {
        if (pAction->fActivate)
        {
            HWND hwndActivate = hwnd;
            if (!IsWindowEnabled(hwndActivate))
                hwndActivate = GetLastActivePopup(GetAncestor(hwndActivate, GA_ROOTOWNER));
            if (hwndActivate)
                SwitchToThisWindow(hwndActivate, TRUE);
        }
        if (pAction->msg && IsWindowEnabled(hwnd))
            PostMessageW(hwnd, pAction->msg, pAction->wParam, pAction->lParam);
    }

    WPF::g_pProcessHeap->Free(pAction);
}

void MitHitTest::RequestCursorUpdate()
{
    MilInput_RequestCursorUpdate();
}

void MitHitTest::SetEntriesForTests(const TestWindowEntry *pEntries, UINT cEntries)
{
    WindowEntry *pNew = nullptr;
    if (cEntries > 0)
    {
        pNew = static_cast<WindowEntry *>(WPF::g_pProcessHeap->Alloc(cEntries * sizeof(WindowEntry)));
        if (!pNew)
            return;
        for (UINT i = 0; i < cEntries; ++i)
        {
            pNew[i].hwnd = pEntries[i].hwnd;
            pNew[i].hwndRoot = pEntries[i].hwndRoot ? pEntries[i].hwndRoot : pEntries[i].hwnd;
            pNew[i].rcWindow = pEntries[i].rcWindow;
            pNew[i].rcInflated = pEntries[i].rcInflated;
            pNew[i].hInputSink = pEntries[i].hInputSink;
            pNew[i].fHasInflation = pEntries[i].fHasInflation;
            pNew[i].fHasCaption = pEntries[i].fHasCaption;
            pNew[i].fSinkAttempted = pEntries[i].hInputSink != nullptr;
            pNew[i].cButtons = pEntries[i].cButtons <= c_maxNcButtons ? pEntries[i].cButtons : c_maxNcButtons;
            for (UINT j = 0; j < pNew[i].cButtons; ++j)
                pNew[i].buttons[j] = pEntries[i].buttons[j];
        }
    }

    WindowEntry *pOld = nullptr;
    UINT cOld = 0;
    bool fOldOwned = true;
    AcquireSRWLockExclusive(&s_lock);
    pOld = s_pEntries;
    cOld = s_cEntries;
    fOldOwned = s_fOwnsHandles;
    s_pEntries = pNew;
    s_cEntries = cEntries;
    s_fOwnsHandles = false; // Caller owns test handles.
    ReleaseSRWLockExclusive(&s_lock);

    FreeEntries(pOld, cOld, fOldOwned);
}

void MitHitTest::ResetForTests()
{
    WindowEntry *pOld = nullptr;
    UINT cOld = 0;
    bool fOldOwned = true;
    AcquireSRWLockExclusive(&s_lock);
    ClearEntriesLocked(&pOld, &cOld, &fOldOwned);
    ReleaseSRWLockExclusive(&s_lock);

    FreeEntries(pOld, cOld, fOldOwned);
    ResetInteractionState();
    SetRingTargetForTests(nullptr, nullptr);
}

void MitHitTest::SetRingTargetForTests(HWND hwnd, HANDLE hSink)
{
    s_hwndRingTarget = hwnd;
    s_hRingSink = hSink;
}

BOOL MitHitTest::EvaluateHitTestForTests(const InputHitTestRequest *pReq, InputHitTestResult *pRes, DWORD dwTickCount,
                                         TestAction *pAction)
{
    return EvaluateHitTestCore(pReq, pRes, dwTickCount, pAction);
}

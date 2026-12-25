#pragma once

// PORT10: the Master Input Thread (docs/win10-19041-plan.md §8.4, §8.5). Not in Windows 7's dwmcore.
//
// From build 15063 win32k sends the DWM's hit tests to one thread of its process, the Master Input Thread (MIT): the
// thread calls NtMITSetInputCallbacks (or has the system input service call it), NtMITActivateInputProcessing with
// its hit-test callback, and dispatches the completions of the I/O completion port win32k gives it
// (NtMITDispatchCompletion); win32k calls the hit-test callback from inside that dispatch. 19041's dwmcore runs it
// (CGlobalMit::Run 0x1800AD780); so does ours, for udwm, whose extended Aero frames need it: udwm hands it the hit test
// of the ring a frame draws outside its window (udwm's platform/MitHitTest.h), and dwmcore calls it for each of win32k's.
//
// - 19041-19045, in the session DWM: the thread also hosts the system input service (ISM.dll), as 19041's does;
//   without it ctfmon waits for the service's input-focus endpoint and every closing window waits for ctfmon. ISM
//   allows one service per process, so this thread runs until the process ends, across desktop managers: the first
//   MilInput_Start starts it, MilInput_Stop detaches the caller, the next MilInput_Start attaches a new one.
// - Elsewhere from 15063 (a process that is not the session DWM, a build without the service's bindings): the MIT of
//   15063's design, which MilInput_Start starts and MilInput_Stop ends. win32k refuses it outside the session DWM.
// - Windows 7 and 10240: none (udwm shapes the frames' input with SetWindowRgnEx there).
//
// Five exports the original does not have (dwmcore.def), plain C names, which udwm imports.

#include <windows.h>

extern "C" {
// win32k's hit-test callback (19041 user32!__xxxClientCallDitThread 0x180026F00): its request and result are
// win32kbase's (udwm's MitHitTest.h has their layouts). TRUE: the result says where the input goes; FALSE: win32k
// hit-tests the point itself.
typedef BOOL(WINAPI *PFN_MilInputHitTest)(const void *pRequest, void *pResult);
// The front-most top-level window at pt of those pfnShownAt says show something there, or nullptr.
typedef bool(WINAPI *PFN_MilInputShownAt)(HWND hwndTop, POINT pt);
typedef HWND(WINAPI *PFN_MilInputTopWindow)(POINT pt, PFN_MilInputShownAt pfnShownAt);
// Input processing is active: called on the input thread when it becomes so, or by MilInput_Start when it already is.
typedef void(WINAPI *PFN_MilInputActive)(void);

// The input thread calls pfnHitTest for win32k's hit tests, pfnTopWindow where the pointer hovers and pfnActive once input
// processing is active, until MilInput_Stop. FALSE, and none is ever called, where there is no input thread for them:
// Windows 7, 10240, a missing binding, or a caller already attached.
BOOL MilInput_Start(PFN_MilInputHitTest pfnHitTest, PFN_MilInputTopWindow pfnTopWindow, PFN_MilInputActive pfnActive);

// Once it returns, the input thread calls no function MilInput_Start was given, and none of their calls is still
// running. 15063's thread has ended; the system input thread runs on, and win32k hit-tests every point itself.
void MilInput_Stop(void);

// Signals win32k's cursor-update event (NtMITGetCursorUpdateHandle), so that the cursor's shape follows a window that
// changed under a pointer that did not move (19041's 0x40000057, EditionUpdateCursorAsync). Nothing without one.
void MilInput_RequestCursorUpdate(void);

// Where DirectComposition content's input goes, for win32k's hit-test result.
struct MilInputTarget
{
    HWND hwnd;              // the top-level window the content is in: win32k activates it for the sink's window
    HANDLE hSink;           // a duplicate of the content's input sink, for the result (win32k closes it)
    float rgTransform[16];  // the space of the visual with the sink to the screen, for the pointer's position there
    UINT id;                // MilInput_HitTestInteraction: the interaction's name
};

// udwm's hit test, for the mouse at pt over hwndTop, the front-most top-level window there: TRUE when it goes to
// DirectComposition content of that window with an input sink of its own (DragRegions.h): a drag region
// (DCompositionAttachMouseDragToHwnd) for a button going down, an input window (Search's page) for moves too.
// FALSE elsewhere, and on every build without DirectComposition interactions (Windows 7, 10240).
BOOL MilInput_HitTestMouse(HWND hwndTop, POINT pt, BOOL fButtonDown, MilInputTarget *pTarget);

// ..., for the wheel, touch and pen (pointerType and attributes are win32k's request's): TRUE when a DirectComposition
// interaction there takes the input (DragRegions.h). Then *pTarget is where it is heard, as above, with the interaction's
// name when it moves an interaction tracker, for win32k to send the input to the input thread too; else the name is 0.
BOOL MilInput_HitTestInteraction(HWND hwndTop, POINT pt, DWORD pointerType, DWORD attributes, MilInputTarget *pTarget);
}

namespace MitInput
{
// Tests. The wait for CoreMessagingRegistrar before NtMITSetInputCallbacks (a missing registrar is a bugcheck at
// boot), with the service's state from pfnQuery; true once it runs, false if it never will or hStopEvent is set.
enum RegistrarWaitState
{
    RegistrarNotReady = 0,
    RegistrarRunning = 1,
    RegistrarUnavailable = 2,
};
typedef RegistrarWaitState (*PFN_QueryRegistrarState)(void *pvCtx);
bool WaitForRegistrarForTests(PFN_QueryRegistrarState pfnQuery, void *pvCtx, HANDLE hStopEvent, DWORD dwPollMs);

// Tests: the registrar's state from pfnQuery instead of the service manager (nullptr: the service manager again).
void SetRegistrarQueryForTests(PFN_QueryRegistrarState pfnQuery, void *pvCtx);
}

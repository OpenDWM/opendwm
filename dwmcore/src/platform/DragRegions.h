#pragma once

// PORT10: DirectComposition's drag regions, and its other content the mouse goes to, for the Master Input Thread's hit test
// (docs/dcomp-plan.md D6-input step 5, docs/win10-19041-plan.md §6 2026-12-19, 2026-12-23). Not in Windows 7's dwmcore.
//
// DCompositionAttachMouseDragToHwnd routes the buttons going down on a visual to a window, through an input sink
// (CMilInteractionDuce.h). ApplicationFrameHost puts one on the title bar it draws into a UWP application's frame
// (Settings, Store), which lies over the application's CoreWindow: the press goes to its ApplicationFrameInputSinkWindow,
// which starts the frame's move (WM_SYSCOMMAND SC_MOVE). Without it win32k finds the CoreWindow there, which answers
// HTCLIENT, and only the part of the bar over ApplicationFrameHost's own child window moves the frame. 19041's dwmcore
// hit-tests its visual trees for every input (CInputManager::s_HitTestRequest 0x18004E420, CHitTestContext::HitTestPoint
// 0x18004E624: the topmost visual under the point, then the nearest of its ancestors with an interaction that takes it).
// Ours hit-tests only over a window whose tree has such a visual: udwm's hit test (udwm's platform/MitHitTest.h) knows the
// front-most top-level window at the point and asks MilInput_HitTestMouse (MitInput.h).
//
// A drag region takes only buttons going down. Content that is an input window of its own takes the whole mouse, moves
// too: Search's page (EdgeHTML), whose sink routes to a hidden child window of its CoreWindow. win32k gives such a window
// the pointer in its visual's space, by the transform the sink holds: Update tells win32k each one that changed
// (NtUpdateInputSinkTransforms).
//
// The visual tree is the composition thread's; the input thread reads a snapshot of it. After each composition pass
// that presented, or after an interaction changed, Update walks the tree of each top-level window node (the outermost
// CWindowNode) that holds such an interaction's visual, front to back: every visual with content becomes an entry (its
// content's bounds, the inverse of its transform to the screen, its clips' bounds on screen), tagged with its nearest
// interaction, if any. Visuals are passed over with their children as 19041's hit test passes them
// (CHitTestContext::PreSubgraph 0x18009E3B0): hidden, transparent for input, or at opacity 0. 19041 tests no opacity
// there, but gives a visual whose opacity (its own, or its opacity effect's) is below 1.19e-6 empty bounds
// (CVisual::ConvertInnerToOuterBounds 0x18008C410), and passes over one with empty bounds. ApplicationFrameHost draws its
// title bar at opacity 0 over its application's, which holds XAML's drag region (a visual with a transparent brush at
// opacity 1). Content is hit where it lies (CVisual::HitTestContent 0x1800C7B90), a primitive group only where its
// hit-test shapes lie (CMilPrimitiveGroupDuce::GetHitShapes). HitTestMouse takes the first entry under the point: one in
// an interaction the mouse goes to gives a duplicate of its sink and its visual's transform; any other content, or none,
// gives nothing, and win32k hit-tests the point itself.
//
// The visuals of interaction trackers are in the snapshot too (InteractionInput.h): the wheel, touch and pen over one go
// to the nearest interaction that takes them, and are heard through the nearest sink, which 19041 sets on the root of a
// child window's target. The wheel also goes to the window of a sink that takes it with the mouse (Search's page), as the
// moves do, and touch and pen to that of a sink with a queue for them.
//
// So are the visuals with a hover pointer source (CMilHoverPointerSourceDuce.h), whose point the pointer moves
// (HitTestHover). 19041's walk for it (CInputManager::s_HoverHittestRequest 0x18001C338) goes from the front to the first
// content under the point and gives the point to every such visual on its way whose bounds have it: the content's own
// visual and those around it, and visuals in front of it that the point falls through.

#include <windows.h>

#include "platform/InteractionInput.h"
#include "platform/MitInput.h"

class CComposition;
class CMilVisual;

namespace DragRegions
{
// The end of a composition pass of pComposition, on its thread (CComposition::ProcessComposition): fPresented when
// the pass presented a frame.
void Update(CComposition *pComposition, bool fPresented);

// Any thread: whether the mouse at pt, over the top-level window hwndTop, goes to an interaction of its tree: a button
// going down, or anything else. Then *pTarget says how; its sink is the caller's.
bool HitTestMouse(HWND hwndTop, POINT pt, bool fButtonDown, MilInputTarget *pTarget);

// ... whether an interaction that a tracker listens to takes the input there (pointerType and attributes: win32k's
// request, udwm's platform/MitHitTest.h); then *pTarget is where it is heard, with the interaction's id. Without one, a
// sink's window may take it: the id is 0.
bool HitTestInteraction(HWND hwndTop, POINT pt, DWORD pointerType, DWORD attributes, MilInputTarget *pTarget);
// The screen, about pt, to such an interaction's visual; false, and *pTransform stays: it is not on screen.
bool GetInteractionTransform(UINT id, POINT pt, InteractionInput::Transform *pTransform);
// The mouse, or the first finger, is at pt over the top-level window hwndTop: the hover pointer sources there hear it.
void HitTestHover(HWND hwndTop, POINT pt);
// Whether the top-level window hwndTop shows something about pt; one the snapshot does not know does. While Start is open,
// Search's window lies over it and shows its box in the taskbar only: 19041's walk goes on behind it.
bool WINAPI IsShownAt(HWND hwndTop, POINT pt);
// A duplicate of the sink it is heard through, the caller's, or nullptr.
HANDLE DuplicateInteractionSink(UINT id);

// An interaction closes its sink: the snapshot that names it goes first (the composition thread's, or one with no
// composition pass running).
void CloseSink(HANDLE hSink);

// The snapshot goes (the engine ends: KernelFrame::Stop).
void Reset();

// PORT10: called from CMilVisual::PropagateFlags when a CWindowNode or a descendant of one changes, so Update knows
// whether a full visual-tree walk is needed or only the top-level window transforms above the roots moved.
void NoteVisualChanged(CMilVisual *pVisual);

// Tests: how many windows the snapshot has drag regions in.
UINT GetGroupCountForTests();
}

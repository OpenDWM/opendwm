# CMilInteractionDuce

**OpenDWM** (not in the original; PORT10, `../../docs/win10-19041-plan.md` §6, 2026-12-19). **Base:**
`CMilSlaveResource` · **Type:** 0x4F34 `TYPE_INTERACTION` · **Commands:** 0x4F7A `INTERACTION_SETINPUTSINK` (32
bytes), 0x4F7B `INTERACTION_SETMOUSECONFIGURATION` (12), 0x4F7C `VISUAL_SETINTERACTION` (12), 0x4F9F
`INTERACTION_SETPROCESS` (12), 0x4FA0 `INTERACTION_SETPOINTERCONFIGURATION` (20), 0x4FA1 `INTERACTION_SETRAILS` (16),
0x4FA2 `INTERACTION_CAPTURE` (24), 0x4FA6 `INTERACTION_SETHOVERSOURCE` (12). `CMilHoverPointerSourceDuce` (0x4F50, below)
has none.

## Purpose
19041's `CInteraction` (dwmcore 19041, type 87): what a visual does with the user's input. It serves three things: drag
regions, interaction trackers (the wheel, touch and pen; `CMilInteractionTrackerDuce.md`) and hover points. `DCompositionAttachMouseDragToHwnd`
makes one (19041 win32kbase `CVisualMarshaler::RedirectMouseToHwnd` 0x1C009B7A8): an interaction on a visual with an
input sink whose mouse queue routes to a window, and button presses (0x100) in its mouse configuration. A button going down on
the visual then goes to that window, which answers it (XAML's title bar in Settings: `ApplicationFrameInputSinkWindow`,
which posts `SC_MOVE | HTCAPTION` to the frame). An application that sets the whole mouse configuration (EdgeHTML's page in
Search: 0xCFFFFFFF, a hidden child window of its CoreWindow) gets the moves (0x400) too. `platform/DragRegions.h` gives the interactions' visuals to the
Master Input Thread's hit test (`MilInput_HitTestMouse`, `dwmcore.md` §9), and tells win32k where each sink's visual is
(`NtUpdateInputSinkTransforms`).

Touch and pen that no tracker takes go to the window of the nearest sink with a queue for them, if an interaction there or
around it is configured for the input, as in 19041's `CHitTestContext::HitTestPoint` (0x18004E624): Search's page again. A
drag region's sink has a queue for the mouse only.

One that an interaction tracker listens to (`IsTracked`) takes its inputs too: the hit test names it by an id of ours
(`MilInput_HitTestInteraction`), and its `InteractionInput` turns its contacts and wheel into movements.

The DComp decoder sends the commands on 19041-19045 (`platform/DComp19041.inl`): 0xC9 `INTERACTION_SETINPUTSINK`,
with the sink's window read from the sink (`NtQueryCompositionInputQueueAndTransform`, input type 1, the window at
+8 of the queue) and whether it has queues for touch (type 3) and pen (4), 0xCC `INTERACTION_UPDATECONFIGURATION` (the mouse's as 0x4F7B, any other input's as 0x4FA0), 0x1A3
`VISUAL_SETINTERACTION`, 0xCB `INTERACTION_CREATIONCOMMAND` (the application's process id), 0xCE
`INTERACTION_UPDATERAILS`, 0xC5 `INTERACTION_CAPTUREMANIPULATIONINCOMPOSITOR` and 0xC8 `INTERACTION_SETHOVERSOURCE`. It
ignores 0xC7 (output prediction) and 0xCD (flags).

## State
- `m_pComposition`: the composition that made it.
- `m_pVisual`: the visual it is set on, a reference; one at most, as a visual has one interaction at most.
- `m_hSink`: a duplicate of the command's sink (the decoder closes the kernel's handle after the command).
- `m_hwnd`, `m_hwndRoot`: the window the sink's mouse queue routes to, and its top-level window (`GA_ROOT`).
- `m_pointerQueues`: which of touch and pen the sink has a queue for (`1 << MilInteractionInput`).
- `m_mouseFlags`: `MilInteractionMouse` (0x100 `ButtonDown`, 0x400 `Move`, 0x3F `Wheel` by direction, which counts
  only with 0x8000 `WheelToo`: `GetMouseFlags`).
- `m_id`: ours, never 0, what the hit test gives win32k (19041's `s_InteractionHandleTable`). `m_cTrackers`: the trackers
  that listen to it.
- `m_rgrgInputFlags[group][input]` (`MilInteractionInput`): each configuration group's flags for an input; `GetInputFlags`
  is both groups' together.
- `m_rgfRails[2]`: whether a movement along x or y stays on it.
- `m_pInput`: its `InteractionInput`, a reference; the manipulation thread holds others.
- `m_rgContactOf`: the ids of the interactions its contact was given to (`TryRedirectForManipulation`).
- `m_pHoverSource`: where the pointer over its visual goes, a reference.
- `m_pPrev`, `m_pNext`, `s_pFirst`, `s_pLast`: every interaction, oldest first, for `DragRegions::Update`. Only the
  composition thread uses them.
- `s_generation`: raised by every change of a sink, a configuration, a visual, a hover source or its first and last tracker,
  and by a deletion; `DragRegions`
  rebuilds its snapshot when it changes, without waiting for a presented frame.

## Methods
- `ProcessSetInputSink` (19041's `CInteraction::ProcessSetInputSink` 0x1800E0E68): closes the old sink, duplicates the
  new one and keeps its window; logs `interaction %p: sink %p, window %p (top-level %p)`.
- `ProcessSetMouseConfiguration` (19041's `CInteraction::ProcessUpdateConfiguration` 0x180062088, its mouse
  configuration, input type 4, of the first group): the flags; logs a change.
- `ProcessVisualSetInteraction` (static; 19041's `CVisual::ProcessSetInteraction` 0x1800E1248 and
  `CInteraction::SetVisual` 0x1800E13DC): the visual's interaction, or none for handle 0. The interaction the visual
  had lets go of it. Another type fails with `0x88980403` (OpenDWM's line 44620; the dispatcher checks the type
  first, 44616-44619).
- `ProcessSetProcess`: whose it is; win32k's capture call takes that id.
- `ProcessSetPointerConfiguration` (`CInteraction::ProcessUpdateConfiguration` 0x180062088, an input type other than the
  mouse): a group's flags; a group or input there is not fails (45057).
- `ProcessSetRails` (`CInteraction::ProcessUpdateRails` 0x1800CFF90).
- `ProcessCapture`: a contact the application gives it: the interaction of the composition that has the contact captures it
  for both (`InteractionInput::Capture`) and notes this one in `m_rgContactOf`.
- `ProcessSetHoverSource` (`CInteraction::ProcessSetHoverSource` 0x1800DE288): a hover pointer source, or none; another type
  fails (45069).
- `GetOuter(input)`: the nearest tracked interaction around it that does something with the input (chaining).
- `TakesMouse`: button presses, moves or the wheel set, with a sink, a window and a visual. `GetMouseFlags`: which.
- `CloseSink`: `DragRegions::CloseSink` removes a snapshot that names the sink before the handle closes.
- The destructor lets go of the visual, closes the sink and leaves the list.

## CMilHoverPointerSourceDuce (type 0x4F50) and HoverPoint
19041's `CHoverPointerSource` (type 79): where the pointer is over a visual, in the visual's space. XAML makes one for
`ElementCompositionPreview.GetPointerPositionPropertySet` and for its Reveal light, whose expressions read its only
property, `HoverPoint` (0, a vector2; `CHoverPointerSource::GetProperty` 0x1800D3180). Source:
`src/CMilHoverPointerSourceDuce.{h,cpp}`.

- `HoverPoint` is the point the two threads share: a reference count, a lock, the point, and the composition it wakes. `Set`
  (any thread) asks for a composition pass, and for the expressions to be computed, when the point changed; `Close` (the source goes) stops that; `Get` reads it.
- The manipulation thread sets it (`DragRegions::HitTestHover`, over the snapshot of the last frame) with each hit test of
  win32k's, unless the request's attribute 0x20 is set (`CHitTestContext::EvaluateHitTestAttributesAndInputType`
  0x18004ED64, `PushHoverPointer` 0x1800AA1D0), and for win32k's hover message (type 1), which comes only while a mouse or
  finger is captured (`CInputManager::s_HoverHittestRequest` 0x18001C338).
- Which visuals get it: from the front to the first content under the point, every visual with a source whose bounds have the
  point: the content's own, those around it, and those in front that the point falls through.
- The window is the front-most one at the point that shows something there: udwm walks its windows from the front and asks
  `DragRegions::IsShownAt` about each. Search's window lies over Start with only its search box shown, and took the hover
  point from Start's Reveal light before (2026-12-23).
- A tree needs no input sink for a hover source: its top-level window is then its window node's host's. Start has none.
- `tools/win10/hoverprobe` shows it; Windows' DWM and ours agree at all seven of its positions (2026-12-23).

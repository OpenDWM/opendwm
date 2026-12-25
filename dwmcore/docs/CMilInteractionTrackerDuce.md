# CMilInteractionTrackerDuce, TrackerMotion, CMilInteractionSourceDuce, InteractionInput

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). **Base:** `CMilSlaveResource` · **Types:** 0x4F4E
`TYPE_INTERACTIONTRACKER` (19041's `CInteractionTracker`, 88), 0x4F4F `TYPE_INTERACTIONSOURCE` (`CManipulation`, 103) ·
**Commands:** 0x4F8C-0x4F9A, 0x4F9E, 0x4FA5 (the tracker's), 0x4FA3, 0x4FA4 (the source's); the interaction's 0x4F9F-0x4FA2
are in `CMilInteractionDuce.md`.

## Purpose
A tracker is a position and a scale with limits, which expressions read: a scrollable, zoomable area. Its application's
requests, impulses and animations move it, and so do the wheel and the contacts over the visuals of its sources. It has
inertia, and tells its application of its states and values. 19041's addresses are at each function in the source.

## States
`MilInteractionTrackerState`: idle, a custom animation, interacting (a contact), inertia.

- `SetState`, `AddStateChange`: a change is queued with the values it began at and sent in `UpdateAll`. The idle state is
  told of after the last values, a frame later.
- `TransitionToInertia`: only for what moves it: an impulse, a contact's velocity, or a way back to the limits. An inertia
  that runs begins anew where it is.
- `CheckForIdle`: inertia ends when no axis moves.

## A frame
1. `TakeAllInput` (static, before the expressions): what the user did since the last frame moves the trackers.
2. `CalculateInertia`: the inertia's values, once a frame: when an expression first reads the tracker, else in `UpdateAll`.
   The scale comes first, because the position follows it.
3. `UpdateAll` (static, after the expressions): the end of an inertia, the limits, the messages.

`TakeAllInput` says whether anything moved; `UpdateAll` compares each tracker with its last settled values (`TakeChange`)
and tells the expression manager of a change, so that frames without one compute no expressions
(`CMilExpressionManager.md`).

What an expression reads (`m_rgShownPosition`, `m_shownScale`) is not touched by the limits applied at the frame's end
until the next change.

## Limits and scale
- A minimum past the maximum moves the maximum, and the other way round.
- Outside an inertia the values are cut to the limits; an inertia comes back to them by itself.
- `SetScale`: a change of the scale moves the position, so that the point it is about stays where it is. A request that sets
  the position too, or an animation of it, prevents that.

## Inertia (`TrackerMotion`)
One object an axis: x, y, the scale. It slows down by the axis's decay rate (19041's `CPositionMotion`, `CScaleMotion`), or a
modifier moves it:

- `Boundary`: a spring to the limit it went past;
- `RestingValue`: a spring to the application's value (a snap point);
- `Acceleration`: the application's force;
- `External`: a natural animation gives the state;
- `Scroll`: the wheel's animation.

Springs and forces are integrated by Runge-Kutta in steps of 10 ms (`CScalarForceEvaluator::AdvanceToTime` 0x1802150F4).
`SelectModifier` chooses a modifier when the inertia begins: the axis's first whose condition holds, else the position's
(`CMilConditionalExpressionDuce.md`). `// BUG FIX`: 19041 reads the kind before the first one for a default value; ours takes
no modifier then.

## The user's input
**`InteractionInput`** (`platform/InteractionInput.h`), one for each interaction, is used by two threads. The Master Input
Thread (`platform/MitInput.cpp`) gives it the wheel and the contacts that win32k's hit test named it for
(`MilInput_HitTestInteraction`). It has Windows' recognizer (ninput's `InteractionContext`) turn them into movements and
adds these up; the composition thread takes the sum once a frame (`Take`), in screen pixels.

- The wheel moves the tracker at once.
- A contact is the application's until it gives it away (`TryRedirectForManipulation`, `Capture`). Its movements since the
  time the application names then count. The window hears no more of it once it moves something; a contact that moves along no
  axis that is looked for stays the window's (`OnRefused`).
- The application may give one contact to several nested interactions. The recognizer then looks for what any of them does.
  It refuses another configuration while a contact is down (`E_ILLEGAL_METHOD_CALL`), so `Reconfigure` starts it anew from the
  frames in which the contacts came down; `ResetInteractionContext` also drops the callback and the properties.

**`CMilInteractionSourceDuce`** is a tracker's side of an interaction: the application's modifiers of a movement and of its
center point, which axes have inertia, and the chaining modes. Its expressions read the frame's movement
(`CManipulation::GetProperty` 0x1801D3D60).

**A contact** (`ShareContact`, `MoveByContact`) moves the content with it, so the position goes the other way. Past a limit
the content follows a quarter of the movement. When the contact goes up, its velocity starts an inertia. A contact that
comes down stops one.

**The wheel** (`ShareWheel`, `ScrollBy`) animates to a place, from the one it was on its way to. `// BUG FIX`: 19041 shortens
the animation near a limit as if an axis the wheel does not move went to 0; ours leaves that axis out.

## Chaining
Nested visuals with a tracker each (measured with `tools/win10/wucsuite/wucinput.cpp`, whose cases are named here):

- Wheel (`nest.wheel.*`): the innermost tracker that is not at its limit takes a notch. One at its limit hands it on, unless
  its source says never.
- Contact (`nest.both.*`): the innermost tracker moves to its limit without resistance, and the next takes the rest. On the
  way back the outer one goes back first (`m_rgChained`). The last one that moved on an axis has the velocity. With rails, an
  axis chains only when the contact moves along it.

## Bindings
19041's `CInteractionTrackerBindingManager`; command 0x4F9E. Of trackers bound to each other, directly or through others,
one leads while it moves (`m_fLeads`): the others take its state, and on the axes that bind them its values. A tracker that
changes its own state leads until it is idle; what moved the last leader stops (`Demote`). A new binding brings both groups'
states and values together (`TakeStateOf`, `SynchronizeBound`). `// BUG FIX`: when a binding ends, 19041 leaves the inertia
of a leader without its values (the position 0, the scale its least); ours stops where it is.

## Messages
`Send`, through the notifier (`CMilNotifier`), for the callbacks the application asked for (`m_callbackMask`): each state
with the values it began at, the values when they changed, a request that was not taken, and an inertia's natural and
modified resting place. `ProcessDwmStarted`, `ProcessDwmRestartCompleted`: after a restart of the DWM a tracker takes the
last one's values, and has no limits until the application has given its own again.

## Kept different from Windows
- No prediction: 19041 moves a contact's content ahead to where the finger will be when the frame is shown. Its content ends
  4 to 5 pixels further on a flick.
- A contact that comes down during an inertia drags on. In 19041 it stops the inertia and the rest of the drag is lost
  (`touch.again`).
- `nest.both.pinch`: with the inner tracker at its scale limit, ours gives the outer one the fingers' whole ratio; 19041
  loses part of it.
- An animation past a limit (`tracker.animation.past`) and a second binding's end (`bind.ends.second`): the bug fixes above.

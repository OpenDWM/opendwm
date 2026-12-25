# CMilExpressionManager

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e2-D7e4). A member of `CComposition` (+0x348).

## Purpose
10240's `CExpressionManager`: the expressions and keyframe animations with a target, computed each frame after the
animations (`CComposition::UpdateAnimateResources`; 10240's `CCrossThreadComposition::PreRender` 0x1800212F0); the
applications' state changes, sent after them; the count of keyframe animations that play, which keeps frames coming
(`CComposition::AreAnimateUpdatesRequired`; 10240's +0x60).

## State
- `m_registered`: the base expressions with a target, no references (each unregisters as it goes).
- `m_queue`: `{event, expression}` state changes, a reference on each until it is sent.
- `m_stack`: the value stack (`CMilExpressionValueStack.md`).
- `m_rgpTargets`: the same expressions hashed by target handle and property, the last registered first (chained through
  `CMilBaseExpressionDuce::m_pNextOfTarget`); `m_targetsVersion` is raised when one goes.
- `m_frame`: the number of the last pass that computed (10240 uses the composition's frame number).
- `m_fChanged`: something an expression may read changed (`SetChanged`); `m_fAgain`: the last pass followed a change.
- `m_skippedAfter`, `m_qpcSkipped`: the pass the last skipped frames came after, and the time of the last of them.
- `m_cPlaying`.
- `m_fUpdating`: the pass runs. A tracker's limit that changes then moves the trackers bound to it; one the application
  sets does not.

## Frames that compute nothing
10240 computes every expression on every frame. Ours does only when something they may read changed, and once more after
that (an expression can read a value that another sets later in the same pass). Otherwise the values are the ones the
targets already have. Expressions have no time of their own, so what changes them is:

- a command: `CComposition::ProcessCommandBatch` for a channel with expressions (`CMilSlaveHandleTable::m_fHasExpressions`),
  `ProcessDecodedCommand` for every DirectComposition command;
- an animation: `CComposition::UpdateAnimations`; a keyframe animation that plays (`IsPlaying`);
- the pointer: `HoverPoint::Set`; the interaction trackers' input (`TakeAllInput`) and what `UpdateAll` changed;
- another expression: `CalculateValue`, when the value differs from the last one.

**A new source of values must call `SetChanged`.** A paused keyframe animation catches up with the skipped frames' time
through `GetSkippedTime`. Test: `Expression_UnchangedFrames`.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| destructor | 0x180100B2C | the state changes not sent are dropped |
| `RegisterExpression` | 0x1801024FC | appended (44601); 10240 also keys it by its target, which ours finds in `m_rgpTargets` |
| `UnregisterExpression` | 0x180103250 | removed; one that is not registered (its binding broken) loses its target flag |
| `QueueAnimationStateChange` | 0x180102414 | appended with a reference (44602) |
| `Update` | the pass in `PreRender` | the interaction trackers take their input (`TakeAllInput`); if something changed (above), the next number and each registered expression computed (failures dropped); the trackers completed (`UpdateAll`, `CMilInteractionTrackerDuce.md`); then the queue, in order: each sent (`NotifyAnimationStateChanged`) and released |
| `CalculateTargetsOf(channel, h, property, stack, frame)` | part of `CExpressionValueStack::QueryObjectPropertyValue` 0x1801022D0 | the expressions whose target that is, the last registered first (44603) |
| `AddPlaying`, `RemovePlaying`, `IsPlaying` | | |

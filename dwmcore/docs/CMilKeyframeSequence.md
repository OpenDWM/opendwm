# CMilKeyframeSequence

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e3). A plain class (process heap), owned by a
`CMilKeyframeAnimationDuce`.

## Purpose
The keyframe engine, 10240's `Components::Animations`, with what 19041's `CKeyframeAnimation` and `KeyframeSequence` add
(directions, a part of an iteration, backward playback, seeks, more interpolations: `KeyframeInterpolation.md`): an `Animation` (its delay, iterations, playback and stop behavior),
its `Sequence` of keyframes, the `Sequence`'s `Timer`, and the linear and cubic Bezier interpolations, merged into one
class. Times are whole milliseconds, values four doubles, converted from and to the owner's floats. What 10240's library
has for its other owners (listeners, events, targets, multipliers, spherical interpolation) is not here: a keyframe
animation uses none of it.

## State
- `m_pOwner`, `m_valueType` (a scalar or vector).
- `m_keyframes`: `Keyframe {time (ms), fExpression, fStartingValue, iExpression, rgValue[4], interpolation, rgParameters[4]}`;
  the interpolation is into the keyframe from the one before. A starting value is the target's, sampled when it starts.
- The animation: `m_flags` (10240's +252: 0x02 playing, 0x04 started, 0x10 completed, 0x20 time initialized),
  `m_delay`, `m_delayElapsed`, `m_iterations` (repeats after the first run; negative: for ever), `m_remaining`,
  `m_stopBehavior`, `m_rgOutput[4]`; 19041's: `m_iteration` (the running one's index), `m_lastFraction` (how much of the
  last one runs), `m_direction` (`MilKeyframeDirection`; `Driven`: `SetDrivenProgress` gives the time, and the end does not
  complete it), `m_space` (`KeyframeInterpolation::Space`), `m_fBackward` (a negative playback rate).
- The sequence: `m_sequenceFlags` (1 started, 2 running, 4 unsorted), `m_duration` (the last keyframe's time after the
  first's), the segment (`m_segment`, `m_segmentStart`, `m_segmentLength`).
- The timer: `m_position` (ms since the first keyframe's time), `m_end` (where the iteration ends, `m_duration` or less),
  `m_fReversed` (from the last keyframe to the first), `m_fNewSegment` (the segment is of an earlier position).

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `SetKeyframeCount` | `Animation::ApiSetKeyframeCount` 0x18015486C, `Sequence::SetKeyframeCount` 0x180157084 | zeroed keyframes (44501) |
| `SetKeyframeTime` | | seconds to ms (`Round`); the keyframes need sorting |
| `SetConstant`, `SetExpression` | `ApiSetFloat` 0x1801547D0 .. `ApiSetVector4` 0x180154A88, `ApiSetExpression` 0x180154704 | |
| `SetInterpolation`, `SetStartingValue`, `SetSpace` | `ApiSetLinear` 0x1801548A4, `ApiSetCubicBezier` 0x180154678 | false: no such interpolation |
| `SetIterationCount`, `SetDirection`, `SetBackward` | 19041 `CKeyframeAnimation::SetIterationInfo` 0x1800ACA40 | a count of n: `ceil(n)` iterations, the last one a part; below 0: for ever |
| `SetInitialDelay` | `ApiSetInitialDelay` 0x1801108E8 | seconds to ms; negative: `E_INVALIDARG` (44502) |
| `SetIterations`, `SetStopBehavior` | | |
| `Play` | `Animation::ApiPlay` 0x180154248 | from the start: the sequence plays, the owner hears 4 (started); a paused one plays on |
| `Pause` | `ApiPause` 0x1801541DC | the sequence stops running |
| `Reset(fApply)` | `ApiReset` 0x180154394 | one that started, applied, commits its value at the stop behavior's time (0 for the initial value; the delay and the last keyframe's time, through a float in seconds as 10240's `GetTimeLength` 0x18015526C, for the final one; the current one's otherwise), then stops the sequence if the commit succeeded. The flags are cleared, and the owner hears 2 (stopped) when it succeeded |
| `UpdateTime(ms)` | `Animation::UpdateTime` 0x180155A94 | while it plays: the first update after a play counts no time; the delay runs first, then the timer |
| `Calculate` | `Animation::Calculate` 0x180154BAC | while it plays, the sequence's value; at its end, another iteration (iterations left, or for ever; a long frame may pass several), else completed, the owner hearing 1; a driven one just goes on |
| `Commit` | `Animation::Commit` 0x180154E4C | the value as floats, to the owner's `PushValue` |
| `SequencePlay` | `Sequence::Play` 0x180156BBC | the first play sorts the keyframes by time (`qsort`, `CompareItems` 0x180156A00) and makes the timer |
| `PrepareIteration`, `ConfigureTimer`, `IsTimerEnded` | 19041 0x1800ACC1C, 0x1800AC81C, 0x1800AC414 | which way the iteration goes, and where it starts and ends |
| `SeekTime`, `SeekProgress` | 19041 `TimeSeek` 0x1800A9BD8, `ProgressSeek` 0x1801D167C | one that started: to a time (the delay first), or to a progress over the keyframes, with the delay or without |
| `SetDrivenProgress` | | a driven one's time from its driver |
| `SequenceStop` | `Sequence::Stop` 0x1801572B0 | |
| `SequenceCalculate` | `Sequence::Calculate` 0x1801565C4 | the segment the timer is in (the first keyframe's value before the begin, the last one's after the end), then between its keyframes by the later one's interpolation. A keyframe whose value cannot be had leaves the output as it was; where the segment has no length (before the begin, from the end on, a lone keyframe), it gives 0 |
| `GetValue` | | a constant, or the owner's `ProcessInnerExpression` |
| `Round` | `Math::Round` 0x180153AC0 | half away from zero; a NaN goes the negative way |
| `CubicBezierY` | `CubicBezierInterpolation::Compute` 0x1801579D0 | t for x by Newton's method (at most 30 steps, until the slope or the step is within 1e-6, `Math::IsWithinDelta` 0x180157D9C), then y at t (`EvaluateCurve` 0x180157C30, `EvaluateCurveDerivative` 0x180157CF0) |
| (combining) | | `KeyframeInterpolation::Ease` and `Combine` |

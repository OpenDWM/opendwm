# CMilKeyframeAnimationDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e3). **Base:** `CMilBaseExpressionDuce` · **Type:** 0x4F28
`TYPE_KEYFRAMEANIMATION` (10240's 91, `CKeyframeAnimation`) · **Commands:** 0x4F54 `KEYFRAMEANIMATION_SETKEYFRAMEDATA`,
0x4F55 `KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES`, 0x4F56 `KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE` (10240's 0xAD-0xAF);
19041's: 0x4F76 `KEYFRAMEANIMATION_SETKEYFRAMEDATA19041` (0xE6), 0x4F77 `..._SETPLAYBACKRATE` (0xE8), 0x4F78 `..._SETPROGRESS`
(0xE9), 0x4F84 `..._SETPATHDATA` (0xE7), 0x4F85 `..._SETPROGRESSBEHAVIOR` (0xEA), 0x4F86 `..._SETSEEKSTATE` (0xEB).

## Purpose
Windows.UI.Composition's `KeyFrameAnimation` (scalar and vector2-4): keyframes over time from a begin the application
gives, played, paused and stopped by it. Its engine is `CMilKeyframeSequence` (10240's `Components::Animations`); this
class feeds it the frames' times, and its values reach the target through the base's `CalculateValue`. While one plays,
the composition asks for frames (`CMilExpressionManager::IsPlaying`).

## State
| Field | 10240 | Meaning |
|---|---|---|
| `m_pAnimation` | +0xD8 | the engine, from SETKEYFRAMEDATA (10240 also keeps its section, +0x90) |
| `m_expressions` | +0xA8 | references: the base expressions keyframes take their values from |
| `m_qpcBegin`, `m_qpcLast` | +0xE0, +0xE8 | the begin; the frame time the engine has had. `m_lastFrame`: the pass that gave it; frames that computed nothing since then move a paused animation's `m_qpcLast` on (`CMilExpressionManager::GetSkippedTime`) |
| `m_pStack` | +0xF0 | the stack, during a computation |
| `m_playback`, `m_pendingPlayback` | +0xFC, +0x100 | `MilKeyframePlayback` applied; the application's, applied at the next computation |
| `m_fExpressionKeyframesPending` | +0x104 bit 1 | its expressions to compute once it starts |
| `m_hDriver` | 19041 +0x1A0 | the DComp animation that drives it, or 0 (below). By handle: that animation's binding holds a reference to this one |
| `m_driverProgress` | 19041 +0x20C | the driver's last value, 0 to 1 |
| `m_rgStartingValue` | 19041 | the target's value when it started, for keyframes that take it; of a path animation, a path's index |
| `m_playbackRate` | 19041 | 1 at first; below 0: backward |
| `m_paths`, `m_iStartingPath` | 19041 +0x1B0 | the paths a path animation's keyframes name, then its start's |
| `m_delayBehavior` | 19041 +0x218 | `MilKeyframeDelayBehavior`: what shows in the delay |
| `m_progress`, `m_fSeekProgress`, `m_fProgressWithDelay` | 19041 +0x1F4, +0x1F8 | the controller's progress, sought at the next computation |
| `m_seekPosition`, `m_qpcSeek`, `m_fSeekTime` | 19041 +0x1E8, +0x1E0 | the position (100 ns) it has at a time |
| `m_fShowNow`, `m_fQuiet` | | a seek's value shows even in the delay; a paused one played for a sought value: its application is not told |

## Commands
- `MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA {valueType, cKeyframes, hSection, ibKeyframes, cbKeyframes, delay,
  iterations, stopBehavior}` (40 bytes), once: a section with 48 bytes for each of at least one keyframe (44521, 44522), a
  scalar or vector type (44523). Each `MilKeyframe {time, interpolation, rgBezier[4], valueKind, reserved, rgf[4]}`: a
  constant (kinds 1-4) or an expression's value (5, its index in `rgf[0]`), else 44527; linear (interpolation 0, compared
  as a float as 10240 does, so -0.0 too) or a cubic Bezier (1, its x values clamped to [0, 1]), else 44528. The delay
  when above 0, the iterations, the stop behavior (above 2: 44529). Any failure frees the engine.
- `MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041` (52 bytes): the same for 19041, with a float iteration count, a
  `direction` (`MilKeyframeDirection`), a colour space, a delay behavior and `hDriver`, a `TYPE_ANIMATION` that only the
  direction 4 (`Driven`) may have (44558).
- 19041's others: the playback rate, the progress, whether a progress counts the delay, a seek to a time, and the paths of
  a path animation (`KeyframeInterpolation.md`, "Playback").
- `MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES {cExpressions}` + handles (12 bytes and more): appended, each a base
  expression of the channel (44530-44532); those before a bad one stay.
- `MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE {state, qpcBegin (8), fNow}` (24 bytes): with keyframes, a state of
  three (44533). A play or pause of a stopped animation begins it at `qpcBegin` (or the frame's time). **BUG FIX:** 10240
  counts each play of a stopped animation, so two before a frame keep frames coming for ever; ours counts it once.

## Driven by an animation (19041's direction 4)
19041's XAML runs its storyboards (`ProgressRing`'s dots, say) as keyframe animations without a time of their own. Each has
a DComp animation (`CMilAnimationDuce`) bound to its property 24, `KeyframeProgress`, whose value, 0 to 1, is the place
over all the keyframes. The begin time, the waits and the repeats are in that driver's primitives; the keyframe animation's
own delay is 0 and its iteration count 1. So:
- `SetProperty(KeyframeProgress, value)` (19041's `CKeyframeAnimation::SetProperty` 0x1800C3AB0) keeps the progress, and
  asks for a stop when the driver is at its end. The playback rate (31) and the sought progress (33) are its controller's; any other
  property: `E_INVALIDARG` (44559).
- A computation sets the engine's time from the progress (`SetDrivenProgress`) instead of adding the frame's, and the engine
  never completes by itself: a driver at 1 may repeat.
- The stop then tells the application stopped and completed (`ApplyPlaybackStateChanges` 0x1800AB9B8; 44560).

The drivers run before the expressions in a frame (`CComposition::UpdateAnimateResources`), so the progress is the frame's.

## A computation (`CalculateValueWorker`, 10240's 0x180110B20)
1. Without keyframes: `S_FALSE` (the target's own value).
2. The playback change (`ApplyPlaybackStateChanges` 0x180110924): to stop, the engine's reset gives the stop behavior's
   value, set at once; to pause, its pause; from stopped, its play, and a first `UpdateTime(0)` when the frame is past the
   begin.
3. A frame before the last one's time: nothing pushed, which fails the computation (no value).
4. Its expressions computed once it starts (and its delay ran out).
5. Started: the time since the last frame (in whole ms, rounded half away), the engine's value pushed; at its end, that
   value goes, the engine resets (the stop behavior's value) and it is stopped, uncounted. Not started: its last value,
   or `S_FALSE`.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| constructor, destructor | 0x180110714, 0x18011079C | the destructor uncounts, releases the expressions and frees the engine (10240's resets it, a stop no one hears) |
| `IsOfType` | 0x180110D90 | 0x4F28, or the base's |
| `ProcessSetKeyframeData` | 0x180111270 | above |
| `ProcessAddExpressionResources` | 0x180110EF0 | above |
| `ProcessUpdatePlaybackState` | 0x1801117DC | above |
| `ApplyPlaybackStateChanges` | 0x180110924 | above (44534-44537) |
| `ProcessExpressionKeyFrames` | 0x180111090 | each expression computed for the frame (44538) |
| `CalculateValueWorker` | 0x180110B20 | above (44539-44542) |
| `OnAnimationEvent` | 0x180110DB0 | the engine's: completed (1), queued for the application (44543); stopped (2), queued only when it had started and has a target (44544); started (4), the state, and its expressions to compute; another: `E_INVALIDARG` (44545) |
| `ProcessInnerExpression(i, pValue)` | 0x180111120 | expression i computed for the frame; its scalar or vector floats, else zeros and `E_FAIL` (44546-44548) |
| `PushValue` | `SetScalarValue` 0x1801118A0 .. `SetVector4Value` 0x180111920 | pushed during a computation (44549); a failure shows as the stack's depth |
| `ToMilliseconds` | | QPC ticks to ms, rounded half away from zero; the maximum stays the maximum |
| `SampleStartingValue` | 19041 0x1800AD0A8 | the target's value when it starts |
| `ProcessSetBindingBroken` | 19041 0x1800AD200 | the application that stops a playing one gets the stop behavior's value |
| `GetSourcePropertyValue` | 19041 0x1801D10C0 | its rate and progress |
| `GetFinalValue` | 19041 `GetLastKeyframeValue` | the last keyframe's value, when it is a constant (an interaction tracker's) |

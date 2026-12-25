# CMilAnimationDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D3, D7e1). **Base:** `CMilBaseAnimationDuce` · **Type:**
0x4F08 `TYPE_ANIMATION` (and 0x4F21 `TYPE_BASEANIMATION`) · **Commands:** 0x4F12-0x4F19, 0x4F1B-0x4F1D, 0x4F47
(`milcore.h`).

## Purpose
10240's `CAnimation` (type 75), with its `CAnimationInterpolator` (CAnimation +248) and
`CSharedSectionAnimationPrimitiveBuffer`: a value over time, made of primitives a shared section holds, set every
frame into the properties of the resources it is bound to. DirectComposition's animations (`IDCompositionAnimation`,
XAML's independent animations) are these. The composition evaluates the animations that run in its frame
(`CComposition::UpdateAnimations`), at the frame's time.

## Primitives (`MilAnimationPrimitive`, 10240's `DwmAnimationPrimitive`, 32 bytes)
`{UINT type; UINT reserved; INT64 time; 16 bytes}`. `time` is in QPC ticks of the animation's time; dcomp.dll quantizes
every time it converts to 1/1024 s (`CAnimationBuilder::ConvertDoubleToQPC` dcomp 0x18002A40C). In seconds t since
the primitive's own time, as 10240 computes it (doubles, then a float):

| Type | dcomp | Value |
|---|---|---|
| 1 cubic | `AddCubic` | `c3 t^3 + c2 t^2 + c1 t + c0`, `{c3, c2, c1, c0}` floats at +0x10 (`InterpolateCubic` 0x180007EF8) |
| 2 sinusoidal | `AddSinusoidal` | `sin(frequency t + phase) * amplitude + bias`, `{bias, amplitude, frequency, phase}` (`InterpolateSinusoidal` 0x18014A324) |
| 3 repeat | `AddRepeat` | time goes back by the `duration` (UINT64 at +0x10) before this primitive, again and again; never before the first primitive's time |
| 4 end | `End` | the float at +0x10; the animation is at its end |
| 5 reverse | `AddReverse` | time runs back from here towards the first primitive's |
| 6 hold | `AddFreeze` | time stops at this primitive's; the last one is the animation's end |

**The value at time t** (`CAnimationInterpolator::GetInterpolatedValue` 0x1800081F0, and the same inline in
`CAnimation::UpdateAnimateValues` 0x1800228A0): the current primitive is the last one whose time is at most t (the
search starts at the last value's, `FindCurrentPrimitive` 0x180007FB0). "At its end" when that primitive is an end, or
a hold and the last one. A repeat, reverse or hold sends t elsewhere (`TransformTime` 0x180007EA0) and the search steps
back to the primitive whose time is at most the new t; the first primitive cannot be one of these. A result that is not
finite is no value. Every comparison of times is signed; the repeat's modulo is unsigned.

## State
- The base animation's (`CMilBaseAnimationDuce.md`): `m_pComposition` (its frame time and QPC frequency), `m_bindings`,
  `m_fRegistered`.
- `m_flags` (10240 CAnimation +96): `Evaluated` 0x01, `Ended` 0x02, `AtEnd` 0x04, `Instance` 0x08, `Paused` 0x10,
  `SourcePaused` 0x20, `HandoffSent` 0x40 (the handoff value went to the application).
- `m_pTrigger` (10240 +128, a reference): the trigger it waits for (`CMilAnimationTriggerDuce.md`), or none; the
  animation is in its list.
- `m_pSection`, `m_cbPrimitives`, `m_ibPrimitives` (the buffer's +16, +24, +28): read from the section's view every
  frame, as 10240 does; a range the view does not hold gives no primitives. `m_fHasPrimitives`: SETPRIMITIVES came.
- Time (10240 +120, +184, +192): `m_qpcBegin`, `m_offset`, `m_qpcReference`. The animation's time is
  `m_offset + (frame time - m_qpcReference)`, or `m_offset` while paused. Created at the frame's time (begin and
  reference).
- Handoff (10240 +200 .. +240): `m_handoffType`, `m_handoffDuration`, `m_pHandoffSource` (a reference), `m_handoffValue`,
  `m_sourceOffset`, `m_qpcSourceReference`. Interpolator (+256 .. +272): `m_iCurrent`, `m_handoffDelta`,
  `m_handoffEnd`, `m_handoffRatio`, `m_handoffFlags` (1 ratio valid, 2 cached).
- The application's notifications (10240 +136 .. +168, +280): `m_pChannel` (a reference: the channel
  `SETCALLBACKID` came on), `m_callbackId`, `m_timeEvents` (`MilAnimationTimeEvent`s), `m_iNextTimeEvent`. 10240 keeps
  the conversation the channel had then (+284); ours posts to the channel, which sends to the one it has.

## Commands
| Opcode | Command | 10240 | Layout |
|---|---|---|---|
| 0x4F12 | ADDBINDING | 0x76 `CBaseAnimation::ProcessAddBinding` 0x180082FBC | the base animation's (`CMilBaseAnimationDuce.md`) |
| 0x4F13 | REMOVEBINDING | 0x77 `ProcessRemoveBinding` 0x1800830CC | the base animation's; a running animation sets the property once more |
| 0x4F14 | SETBEGINTIME | 0x78, inline in the dispatcher | `{qpcBegin}`: begin and reference. 10240's carries a second QWORD, always 0 (win32kbase `EmitBeginTime` 0x1C0025230), which OpenDWM's leaves out |
| 0x4F15 | SETPRIMITIVES | 0x7A `ProcessSetPrimitives` 0x180022344 | `{hSection, cb, ib}`; registers the animation, unless its trigger has not fired |
| 0x4F47 | SETTRIGGER | 0x7C `ProcessSetTrigger` 0x180007350 | `{hTrigger}` (below) |
| 0x4F16 | SETHANDOFF | 0x7D `ProcessSetHandoff` 0x180007520 | `{type, duration (unaligned), hSource, value, fSourcePaused, sourceOffset, qpcSourceReference}` |
| 0x4F17 | SETPAUSED | 0x7E `ProcessSetPaused` 0x180007584 | `{BOOL}`; once begun, pausing adds the time run to the offset, resuming takes the frame's time as the reference |
| 0x4F18 | SETSEEK | 0x7F `ProcessSetSeek` 0x1800223EC | `{offset, qpcReference}`: the reference is the given one, or the frame's once begun |
| 0x4F19 | SETINSTANCE | 0x80, inline | `{}`: `Instance` |
| 0x4F1B | SETCALLBACKID | 0x83 `ProcessSetCallbackId` 0x180022494 | `{callbackId}`, and the command's channel |
| 0x4F1C | ADDTIMEEVENTS | 0x82 `ProcessAddTimeEvents` 0x18002242C | `{}` + `MilAnimationTimeEvent`s `{INT64 time, UINT[2]}`, appended (a partial one left out) |
| 0x4F1D | CLEARTIMEEVENTS | 0x81, inline | `{}`: none left, from the first again |

## The frame
- `UpdateAnimateValues` (0x1800228A0): nothing before the begin time or without a binding. `Evaluated`; the value at the
  animation's time with its handoff (`GetAnimationValue`); `AtEnd` from the interpolation alone; with a value, every
  binding's property is set (one that refuses does not stop the others); then the time events (below). At its end an
  animation ends
  (`EndAnimation` 0x180022788: its bindings let go, unregistered, `Ended`), unless it is an instance: then it stays, and
  sets its last value every frame.
- `IsAnimate` (0x180022820): not ended, bound, not at its end, and not paused once evaluated. The composition composes
  another frame while one animates (`CComposition::AreAnimateUpdatesRequired`).
- `HasEnded` (0x180022510): `Ended`, or no primitives yet.
- The destructor (0x180023464): a running animation sets its properties at this frame's time first, and leaves its
  trigger's list. It always unregisters (10240 only when it had not ended, which leaves a pointer behind for an ended
  animation given primitives again).

## The trigger (D7e1)
Windows.UI.Composition starts animations together through a trigger (10240's `CAnimationTrigger`, type 83). The kernel
sends `SETTRIGGER` once per animation, before its primitives (win32kbase `CAnimationMarshaler::SetReferenceProperty`
0x1C0025830, `EmitUpdateCommands` 0x1C0025400).
- `ProcessSetTrigger` (0x180007350): the animation joins the trigger's list and holds a reference to it; a trigger that
  has fired gives it its begin time (begin and reference) at once. **BUG FIX:** 10240 dereferences an unknown trigger
  (a crash); ours fails with `UCEERR_MALFORMEDPACKET` (44041). A second trigger replaces the first (10240 leaves the
  animation in both lists and leaks the first's reference); the same one again: nothing.
- `OnTrigger(t)` (the loop of `CAnimationTrigger::ProcessTrigger` 0x180008840): an animation with primitives begins at t
  (begin and reference) and registers; one without waits for them, and `SETPRIMITIVES` then registers it (the trigger
  has fired).

## The handoff
- `GetHandoffData` (0x180022610): a source that began no later than this animation gives the handoff value once: its
  value (with its own handoff) at its time `sourceOffset + (begin - qpcSourceReference)` (`sourceOffset` alone when it
  was paused); then the source is let go. A source that cannot give a value yet gives no value. A cycle of sources
  recursed in 10240 until the stack ran out; ours gives no value. Once the value is known it goes to the application
  (below).
- `EnsureHandoffCachedData` (0x180008048), once: the curve at 0 and at the duration; the distance of the handoff value
  from the start; when the curve moves by at least FLT_EPSILON, the ratio `(end - value) / (end - start)`.
- `GetAdjustedHandoffValue` (0x18000813C): blend (1), until the duration: with a ratio, `(v - end) * ratio + end`;
  without, `(1 - t / duration) * distance + v` in floats. Offset (2): `v + distance` throughout.

## Bound properties (`MilAnimatedProperty`)
An animation's value is a float (`MilExpressionType::Scalar`), set through `MilProperties::Set` (`MilProperties.md`:
10240's ids, which are OpenDWM's, by the target's type). A property that takes another type refuses it
(`E_INVALIDARG`), as 10240's does: a manipulation transform's vector3s (its `SetProperty` 0x18007F070), a visual's
offset and size vectors, a property bag's typed values.

## The application's notifications
With a callback id and a channel (`SETCALLBACKID`), the animation tells its application, as 10240's does through
CoreMessaging (`CoreUICallSend` to `System\CompositionEngine`; ours: `../../src/platform/AppMessages.h`):
- **Each time event its time reached**, after the properties are set, once and in order (`UpdateAnimateValues`
  0x1800228A0: a signed comparison, the events in the order they came, the first not reached stops the search): a
  `MilMessageClass::AnimationTimeEvent` message `{callbackId, the event's two values}` to its channel.
- **The handoff value**, once, when `GetHandoffData` first knows it, whether or not there is a handoff (`HandoffSent`):
  an `AnimationHandoffValue` message `{callbackId, value}`.

The decoder's kernel channel sends these to the application's conversation (`CHANNEL_SETCALLBACKID`); other channels
keep them as any message. **XAML waits for the time events:** it removes a finished storyboard's bindings and sets the
final static values only when told (the D0 tape `d3`: Start's animations, a time event at 667 ms, `REMOVEBINDING` and
the static translate (0, 0) 0.7 s later). Without them an instance animation stays bound at its end value, which can
differ from the static one (D3 on the VM: a 48,522-pixel offset under Start's tiles, `../../docs/dcomp-plan.md` §10).

## Not kept
- `ANIMATION_APPEND` (0x79: 10240's uDWM sends it on its own channel, the kernel never does), telemetry (0x7B).

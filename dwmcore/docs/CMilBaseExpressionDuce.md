# CMilBaseExpressionDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e2-D7e4). **Base:** `CMilSlaveResource` · **Type:**
0x4F26 `TYPE_BASEEXPRESSION` (abstract; 10240's 89, `CBaseExpression`), and 0x4F25 `TYPE_NOTIFICATIONRESOURCE`
(abstract; 10240's 92, `CNotificationResource`) · **Derived:** `CMilExpressionDuce` (0x4F27), `CMilKeyframeAnimationDuce`
(0x4F28) · **Commands:** 0x4F51 `BASEEXPRESSION_SETTARGET`, 0x4F52 `BASEEXPRESSION_SETBINDINGBROKEN`, 0x4F57
`NOTIFICATIONRESOURCE_SETCALLBACKID` (10240's 0xA9, 0xAA, 0xB2; 0xAB, its tracing cookie, is dropped by the decoder);
19041's: 0x4F72 `BASEEXPRESSION_SETTARGET19041` (0x1A), 0x4F8A `BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS` (0x17), 0x4F8B
`BASEEXPRESSION_SETINITIALVALUEEXPRESSION` (0x19). Derived too: `CMilNaturalAnimationDuce` (0x4F49),
`CMilConditionalExpressionDuce` (0x4F4D).

## Purpose
A value computed each frame into a resource's property: Windows.UI.Composition's `ExpressionAnimation` and
`KeyFrameAnimation` once started on a property. The derived class computes the value (`CalculateValueWorker`); the base
sets its target's property, keeps the last value, and tells the application of its state (D7e4).

## State
| Field | 10240 | Meaning |
|---|---|---|
| `m_pComposition` | | no reference |
| `m_notifier` | `CNotificationResource` | the callback id and its channel (`CMilNotifier.md`) |
| `m_output`, `m_outputType` | +0x30, +0x48 | the last value; its `MilExpressionType` (the derived class's command sets it) |
| `m_computingFrame`, `m_computedFrame` | +0x50, +0x58 | the expression manager's pass numbers; ~0 at first |
| `m_pChannel` | +0x60 (a handle) | a reference: the channel whose handles its target and references are |
| `m_fHasTarget`, `m_hTarget`, `m_property` | +0x64, +0x68, +0x6C | the target; registered with the manager while it has one |
| `m_fMask`, `m_mask` | +0x70 (a pointer) | a `MilExpressionSwizzle`: only these floats of the target's value |
| `m_state` | +0x80 | the last `MilExpressionEvent` |
| `m_outputKind` | | 19041's `MilExpressionKind` of the value (a colour, a quaternion, a boolean, a path) |
| `m_fCounted` | | it plays, in the manager's count (`SetCounted`) |
| `m_fDetached` | 19041 +0xD0, 1 | an interaction tracker let go of it: no more frames (`Detach`) |
| `m_initialValueExpressions`, `m_fInitialValuesSet` | 19041 +0xD8, +0xD0 0x20 | references: computed once, each for its own target, before this one's first value (`CalculateInitialValues`) |
| `m_fInitialValueExpression` | 19041 +0xD0, 8 | it is such a one of another: the manager does not compute it |

## Commands
- `MILCMD_BASEEXPRESSION_SETTARGET {fHasTarget, hTarget, property, maskData (8), cMask (2), maskKind (2)}` (32 bytes).
  Without a target, the application hears at once: 8 (`BindingBroken`) if there was one, else 16 (`NoTarget`). Then the
  old target is unregistered, the new one kept, the channel set (another channel than the first: `E_INVALIDARG`, 44318),
  and the mask: `cMask`'s low byte of indices, kind 1 (`Vector`, the low byte of `maskData`) or 2 (`Matrix`, all of it);
  another kind: `E_FAIL` (44321). With a target it registers (44322).
- `MILCMD_BASEEXPRESSION_SETBINDINGBROKEN {}` (8 bytes): with a target, it unregisters (keeping the target) and queues
  8 (`BindingBroken`), sent after the frame's expressions.
- `MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID {callbackId}` (12 bytes): `CMilNotifier::SetCallbackId`. The dispatcher sends
  it to the visual (`CMilVisual::ProcessSetCallbackId`) or the base expression the handle names.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| constructor, destructor | 0x18010DAB0, 0x18010DB08 | no value; the destructor unregisters and releases the channel |
| `IsOfType` | 0x18010DE80 | 0x4F26 or 0x4F25 |
| `ResolveResource` | `CComposition::ResolveExpression{Target,Source}Reference` | a handle of its channel's table: its type, then its resource; none: `E_INVALIDARG` (44301) |
| `CalculateValue` | 0x18010DBB8 | once per pass: a computed frame returns at once; one computing reports a cycle (`*pfCycle`, `S_OK`). A valid value that need not be recomputed (`MustRecomputeValue`) stays. Past 16 levels of expressions computing others (`s_recursionLevel`): `E_FAIL` (44302). The worker's `S_FALSE` (no value of its own) pushes the target's own value, which must be of the output type (44304-44306). Then the stack must be one deeper (44307); the top goes to `SetOutputValue` and is popped. On failure the stack goes back to its depth and the frame is not computed. OpenDWM: a value that differs from the last one tells the manager (`SetChanged`, `CMilExpressionManager.md`) |
| `SetOutputValue` | 0x18010EAA8 | kept as the output; with a target, set: the whole value (`MilProperties::Set`, 44309), or with a mask the target's current value (44310) with the output's floats at the mask's indices (`CMilExpressionValueStack::GetSwizzleIndex`). A vector mask needs a scalar or vector target (44311), a matrix mask a matrix (44312); an index past the target's floats: `E_FAIL` (44315). **BUG FIX:** a mask of more than 16 indices fails (44314); 10240 reads past the value |
| `TryGetTargetValue` | 0x18010EF74 | the target's property (`MilProperties::Get`); a failure is captured (44317) |
| `SetChannel` | `SetChannelHandle` 0x18010EA64 | the first channel, with a reference |
| `QueueStateChange` | `ShouldNotify` + `CExpressionManager::QueueAnimationStateChange` | the state; queued only with a callback (44319) |
| `ProcessSetTarget` | 0x18010E878 | above |
| `ProcessSetBindingBroken` | 0x18010E7D0 | above |
| `ProcessSetCallbackId` | `CNotificationResource::ProcessSetCallbackId` 0x180111AA8 | above |
| `NotifyAnimationStateChanged` | 0x18010E508 | `MilMessageClass::ExpressionStateChange {callbackId, event, valueType, pValue}`: the event and the target's value; when it has none (16, a broken binding without a target, or a value it cannot read) 16 with a scalar 0 |

`CalculateDetached` (19041's `CConditionalExpression::CalculateConditionValue` 0x1801BD344): the worker's value alone, left
on the stack, for a resource that owns it (a condition, a tracker's animation).

`CalculateValueWorker` is pure; `MustRecomputeValue` is true unless the derived class says otherwise.

## Notifications
`ExpressionStateChange`'s value can be a 4x4 matrix, larger than a `MIL_MESSAGE`: `pValue` points at the sender's
floats, which last as long as the call. A client channel drops it (`CMilServerChannel::PostMessageToChannel`); the DComp
decoder's channel sends it to the application's conversation (`platform/AppMessages.h`: message 0, kind by the value's
type). Events (`MilExpressionEvent`): 1 `Completed`, 2 `Stopped`, 4 `Started` (a state, never sent), 8 `BindingBroken`,
16 `NoTarget`.

## Not kept
- 10240 sends a state change to callback id 0 too (`CoreUICallSend` to item 0); ours sends only with a callback.
- 10240 logs each output change for its diagnostics and signals a named event for its test hooks.
- Expressions are not expression sources: a reference to one fails, as 10240's `HrFindInterface` answers E_NOINTERFACE.

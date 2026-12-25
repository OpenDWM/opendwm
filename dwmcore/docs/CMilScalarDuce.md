# CMilScalarDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e1). **Base:** `CMilBaseAnimationDuce` · **Type:** 0x4F22
`TYPE_SCALAR` (10240's 76) · **Commands:** 0x4F46 `SCALAR_SETVALUE` (10240's 0x84), and the base's bindings.

## Purpose
10240's `CScalar`: one float an application sets, bound like an animation to properties of other resources. It sets
them in the frame after a new value or a new binding, then leaves the composition's list until the next one.

## State
- `m_value` (10240 +88): 0 until set.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `IsOfType` | 0x1800FA070 | `TYPE_SCALAR` or `TYPE_BASEANIMATION` |
| `ProcessSetValue` | 0x180108138 | `{value}` float: a different value registers the scalar and is kept; the same one: nothing |
| `OnAddBinding` | 0x180108100 | registers it: the new binding gets the value at the next frame |
| `UpdateAnimateValues` | 0x1801081A0 | the value into every binding (`MilExpressionType::Scalar`), then unregisters |
| `IsAnimate` | 0x1800F9D90 | true (it is in the list only until its next frame) |
| `HasEnded` | (the base's) | false: a binding removed gets the value once more |
| destructor | 0x180108058 | a value not yet set (registered) goes into the bindings first |

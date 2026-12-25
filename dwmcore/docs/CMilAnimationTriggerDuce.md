# CMilAnimationTriggerDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e1). **Base:** `CMilSlaveResource` · **Type:** 0x4F23
`TYPE_ANIMATIONTRIGGER` (10240's 83) · **Commands:** 0x4F48 `ANIMATIONTRIGGER_TRIGGER` (10240's 0xA2).

## Purpose
10240's `CAnimationTrigger`: Windows.UI.Composition starts animations together through it. An animation given a trigger
(`ANIMATION_SETTRIGGER`, `CMilAnimationDuce.md` "The trigger") waits until it fires, then begins at the trigger's time.

## State
| Field | 10240 | Meaning |
|---|---|---|
| `m_pComposition` | +16 | no reference: the frame time |
| `m_animations` | +40 (count +64) | the animations that wait for it, no references (each holds one on the trigger) |
| `m_qpcFired` | +72 | when it fired (QPC), 0 before |

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `IsOfType` | 0x180008830 | `TYPE_ANIMATIONTRIGGER` |
| `ProcessTrigger` | 0x180008840 | `{qpcTime}`, 0: the frame's time. Each animation of the list that has primitives begins at that time (begin and reference) and registers (`CMilAnimationDuce::OnTrigger`); then the time is kept, and an animation that gets the trigger later begins at it too. It may fire again: the list begins again |
| `AddAnimation`, `RemoveAnimation` | (inline in `CAnimation`) | the list, kept by the animations (`SETTRIGGER`, their destructor) |

A trigger deleted while animations hold it lives on until the last one lets it go.

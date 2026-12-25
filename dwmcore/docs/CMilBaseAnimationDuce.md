# CMilBaseAnimationDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e1). **Base:** `CMilSlaveResource` · **Type:** 0x4F21
`TYPE_BASEANIMATION`, abstract · **Commands:** 0x4F12 `ANIMATION_ADDBINDING`, 0x4F13 `ANIMATION_REMOVEBINDING`
(`milcore.h`) · **Derived:** `CMilAnimationDuce` (0x4F08), `CMilScalarDuce` (0x4F22).

## Purpose
10240's `CBaseAnimation` (type 74): a value bound to properties of other resources, which the composition's frame sets
while the object is registered with the composition (`CComposition::RegisterAnimation`, 10240's
`RegisterAnimateResource` 0x18004BE80). The composition's list (`CComposition::m_animations`) holds base animations, no
references; its frame (`UpdateAnimations`, 10240's `CCrossThreadComposition::PreRender` 0x1800212F0) calls
`UpdateAnimateValues` on each, last registered first, and composes another frame while one `IsAnimate`.

## State
| Field | 10240 | Meaning |
|---|---|---|
| `m_pComposition` | +16 | no reference: the frame time, the list |
| `m_bindings` | +48 (count +72) | `Binding {pTarget (a reference), property, type}`; 10240's are 16 bytes `{target, property}` |
| `m_fRegistered` | +80 | in the composition's list |

10240 calls each target's virtual `SetProperty(id, type, value)` (`CResource` vtable +80). Ours records the handle's
type at binding time and dispatches on it (`MilProperties::Set`, `MilProperties.md`), which leaves the vtables of
Windows 7's classes as they are.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `IsOfType` | 0x180082F70 | `TYPE_BASEANIMATION` |
| `ProcessAddBinding` | 0x180082FBC | `{hTarget, property}`: a resource of any type (its property is checked only when set); no resource: `UCEERR_MALFORMEDPACKET` (40901); then `OnAddBinding` |
| `ProcessRemoveBinding` | 0x1800830CC | the binding `{target, property}`; one that has not ended (`HasEnded`) sets the value once more (`UpdateAnimateValues`), then lets it go; unknown target: `UCEERR_MALFORMEDPACKET` (40911); not bound: nothing |
| `UpdateAnimateValues` | `IAnimationResource` | pure: the value into every binding |
| `IsAnimate` | `IAnimationResource` | pure: whether the value still changes |
| `OnAddBinding` | vtable +96 | nothing (a scalar registers) |
| `HasEnded` | vtable +104 | false (an animation that ended or has no primitives: true) |
| `SetBoundProperties` | | every binding's property set to a typed value; one that refuses (traced in `MilProperties`) does not stop the others |
| `RegisterAnimateResource` | 0x18008322C | into the composition's list once (a failure traced, 40931) |
| `UnregisterAnimateResource` | 0x1800831E8 | out of it |
| `ReleaseBindings` | | every target released, no bindings left |

The destructor lets the bindings go and unregisters.

# CTimeline<T>

**Base:** `CTimelineBase` (→ `CBaseObject`) · **Implements:** none · **Size:** `CTimeline<float>` 0x38, `CTimeline<unsigned int>` 0x38, `CTimeline<double>` 0x40 (allocations observed: 56 bytes for float/uint from `CAnimatedGlassSheet::StartRectAnimation`/`StartAlphaAnimation`; 56 from `WPF::g_pProcessHeap` vslot +0x10)
**Source:** `../shared/dll/udwm/export/classes/CTimeline.c` (3 functions: `GetCurrentValue` for `float`, `double`, `unsigned int`)

## Purpose
A template family that interpolates a value over the duration of a `CTimelineBase`. `GetCurrentValue()` returns `start + delta * ease(elapsed / duration)`, where `ease` is one of four curves selected by an integer. The three observed instantiations are `float` (glass sheet opacity and rect edges, ripple), `unsigned int` (integer positions; also used with a `float` layout in the rect animation, see below) and `double` (used by `CLivePreviewTimeline::GetCurrentOpacity` to read a 0..1 progress). Timelines are created with `WPF::g_pProcessHeap` allocations and released with `CBaseObject::Release` by their owners.

Because the three instantiations have no virtual functions, the vtable pointer is the folded `CBaseObject` vtable at `0x7FF72FE3188` (named `CTimeline<unsigned int>::vftable` by the linker). The constructors still write that pointer, so the object can be deleted through `CBaseObject::Release`.

## Field layout
Common part (all instantiations, from `CTimelineBase`): see `CTimelineBase.md` (+0x00 vptr, +0x08 refcount, +0x10 duration double, +0x18 start time double, +0x20 zero-duration byte).

Instantiation-specific part:

| Offset | `float` | `unsigned int` | `double` | Notes |
|--------|---------|----------------|----------|-------|
| +0x28 | float m_start | int m_start | double m_start | value at progress 0 |
| +0x2C | float m_delta | int m_delta | (at +0x30) | value added at progress 1 |
| +0x30 | int m_easing | int m_easing | double m_delta | easing enum (float/uint) or delta (double) |
| +0x38 | | | int m_easing | easing enum (double only) |
| total | 0x38 | 0x38 | 0x40 | |

Note the `double` instantiation shifts start to +0x28, delta to +0x30 and easing to +0x38 because each field is 8 bytes.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FE3188 | (shared CBaseObject vtable; `CTimeline<uint>::`vector deleting destructor'` at 0x7FF72FA7B30) |

## Methods
### `float CTimeline<float>::GetCurrentValue() const` — 0x7FF72FB16C
### `double CTimeline<double>::GetCurrentValue() const` — 0x7FF72FC0A34
### `unsigned int CTimeline<unsigned int>::GetCurrentValue() const` — 0x7FF72FDC868

All three share one algorithm. Pseudo-C for the float version (double and uint identical in logic, different field widths):

```
float CTimeline<float>::GetCurrentValue() {
    double x = 0.0;                                   // eased progress
    if (!m_zeroDuration) {                            // +0x20
        double t = m_duration;                        // +0x10 (saved as "elapsed" target)
        double elapsed = t;
        CTimelineBase::GetTimelineOffset(GetGlobalTime(), &elapsed);   // elapsed = now - start
        switch (m_easing) {                           // +0x30 (float/uint), +0x38 (double)
            case 0:  x = elapsed / m_duration; break;                     // linear
            case 1:  x = sqrt(elapsed / m_duration); break;               // ease-out sqrt
            case 2:  x = (elapsed * elapsed) / (m_duration * m_duration); break;  // ease-in quad
            case 3:  x = 1.0 - sqrt(1.0 - elapsed / m_duration); break;   // ease-out sqrt inverse
            default: x = 0.0; break;                                      // unknown -> start
        }
    }
    return m_delta * x + m_start;                     // +0x2C/+0x28 (float)
}
```

Details that matter for re-implementation:
- The easing `switch` is an if-chain on `m_easing`. Values 0, 1, 2, 3 are the only ones with curves. Any other value (including negative) yields `x = 0`, so the result is always `m_start`.
- `m_zeroDuration` (+0x20) short-circuits the whole curve: when the duration is effectively zero the value is `m_start` regardless of easing. Callers that use zero-duration timelines must set the result explicitly.
- `elapsed` is not clamped. When the caller asks after the end, the value can exceed 1.0 for linear (for example after `IsFinished` has become true). Callers in `CAnimatedGlassSheet::UpdateTransition` only call `GetCurrentValue` when `IsFinished` is false, so this does not happen in practice.
- Floating point: the `double` version computes `x` in double, then `m_delta * x + m_start` in double. The `float` version also works in double: the asm (0x7FF72FAB1D0) widens `m_delta` and `m_start` with `cvtps2pd`, computes `delta * x + start` with `mulsd`/`addsd`, and rounds the result to float once (`cvtsd2ss`). The pseudocode's `float` multiply/add is misleading.
- The `unsigned int` version converts `(double)m_delta * x + (double)m_start` to `int` and then to `unsigned int`. Truncation toward zero, no rounding.

## Constants, strings, registry values, messages
- Easing values (`enum InterpolationMode`; the curves are read from the switch, the enumerator names are ours): `0` linear, `1` sqrt (fast start, slow end), `2` quadratic ease-in, `3` inverse-sqrt (slow start, fast end). Other values: start value only.
- `1.0` literal in the `1.0 - sqrt(...)` branch.
- No strings.

## Instances seen in the code
| Owner | Instantiation | Start | Delta | Easing | Duration | Source |
|-------|---------------|-------|-------|--------|----------|--------|
| `CAnimatedGlassSheet::StartRectAnimation` (sheet+0x1A0) | `float` (vtable of uint) | 0 (int) | 1.0f | 0 (linear) | `a4` (float, e.g. 0.2 / 0.000001) | `CAnimatedGlassSheet.c` line 459-468 |
| `CAnimatedGlassSheet::StartAlphaAnimation` (sheet+0x1B0) | `float` | `a2` (from alpha) | `a3 - a2` | 0 (linear) | `a4` | `CAnimatedGlassSheet.c` line 510-519 |
| `CLivePreviewTimeline` (owner `CLivePreview`) | `double` base (see `CLivePreviewTimeline.md`) | 0.0 | 1.0 | 0 | set by `RestartTimeline` | `CLivePreviewTimeline.c` |

Note that the rect timeline's vtable and layout match `CTimeline<float>`, but the constructor writes the `uint` vtable pointer. The two are the same code after folding.

## Relationships
- Constructed inline by owners (no factory): `CAnimatedGlassSheet::StartRectAnimation` and `StartAlphaAnimation` (heap alloc 56 bytes, then `CTimelineBase::CTimelineBase(obj, duration)`, then fields, then vptr).
- Read by `CAnimatedGlassSheet::UpdateTransition` (`CTimeline<float>::GetCurrentValue` on sheet+0x1A0 and +0x1B0) and `CRippleEffect::UpdateTransition`.
- Calls `CTimelineBase::GetTimelineOffset` and `sqrt_0` (CRT-style sqrt helper, single/double).

## Re-implementation notes
- Implement as `template<typename T> class CTimeline : public CTimelineBase` with the three specialisations, or as three concrete classes if you want to avoid templates. Keep the field offsets above (they are read by `CAnimatedGlassSheet` and `CLivePreviewTimeline` directly, e.g. `CLivePreviewTimeline` relies on the double layout at +0x28/+0x30/+0x38).
- `sqrt_0` is the original's helper name for `sqrt` on the x64 target; use the standard `sqrt` (double) and cast as needed.
- Check the 3-way return type: `float` returns in xmm0, `unsigned int` in eax, `double` in xmm0 (returned as `__m128` in the pseudocode because of MSVC's return convention for `CTimeline<double>`).

## Open questions
None open.

Resolved:
- ~~Name of the easing enum~~ resolved as far as the symbols go: the type is the global `enum InterpolationMode`, which appears in the mangled names of `CButton::ActivateTimeline`, `CFlip3D::ActivateTimeline` and `CTopLevelWindow3D::StartAnimation`. Enumerator names are never in public symbols, so the four curves keep descriptive names: 0 linear, 1 sqrt, 2 square, 3 `1 - sqrt(1 - x)`.
- ~~Folded vtables~~ resolved: the binary has a single vtable, `0x7FF72FE3188` (named `CTimeline<unsigned int>::vftable`), used by `CBaseObject`, `CTimelineBase` and every `CTimeline<T>`. The vtables were distinct in the source and merged by `/OPT:ICF` because their only slot (the deleting destructor) is identical code. A re-implementation can let the compiler emit separate vtables; nothing compares vtable pointers.

# CLivePreviewTimeline

**Base:** `CTimelineBase` (→ `CBaseObject`) · **Implements:** none · **Size:** 0x50 bytes (80), allocated from `WPF::g_pProcessHeap` in `CLivePreview::Initialize` (`CLivePreview.c` line 740)
**Source:** `../shared/dll/udwm/export/classes/CLivePreviewTimeline.c` (4 functions)

## Purpose
The fade timeline owned by a `CLivePreview` (`CLivePreview+0x148`). It drives the live-preview cross-fade between the "normal" desktop (windows visible) and the "glass" state (windows faded, glass sheet visible). It is a `CTimeline<double>`-shaped object (start 0.0, delta 1.0, linear easing) whose progress is turned into an opacity by `GetCurrentOpacity`, depending on a fade kind stored in the object. The kind and a carry-over value let an in-progress fade be reversed smoothly: `RestartTimeline` rescales the new duration by how far the previous fade had got.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CLivePreviewTimeline::vftable` @ 0x7FF72FE3DC8 (single entry: deleting dtor 0x7FF72FBFB40) |
| +0x08 | DWORD | m_cRef | `CBaseObject` |
| +0x10 | double | m_duration | `CTimelineBase` |
| +0x18 | double | m_startTime | `CTimelineBase` |
| +0x20 | BYTE | m_zeroDuration | `CTimelineBase` |
| +0x28 | double | m_valueStart | `CTimeline<double>` layout; set to 0.0 in ctor |
| +0x30 | double | m_valueDelta | `CTimeline<double>` layout; set to `1.0 - xmm4` in ctor (see Open questions; effectively 1.0) |
| +0x38 | int | m_easing | `CTimeline<double>` layout; 0 (linear) in ctor |
| +0x40 | int | m_kind | `LivePreviewAnimation::Enum`: 3 = fade out of normal into glass, 4 = fade back into normal. Set by `RestartTimeline` |
| +0x48 | double | m_base | Carry-over opacity for the current fade (0..1). Initial value 0.0 (ctor does not set it; allocation is not zeroed, so treat as undefined until `RestartTimeline`) |
| total | 0x50 | | |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBFB40 | `CLivePreviewTimeline::`vector deleting destructor'` (calls `~CLivePreviewTimeline`, then frees if bit 0 of the flags is set) |

## Methods
### `CLivePreviewTimeline::CLivePreviewTimeline()` — 0x7FF72FB5CAC
```
CTimelineBase::CTimelineBase(this, 0.0);     // duration 0, start = now, zero flag = 1
m_valueStart = 0.0;                          // +0x28
m_valueDelta = 1.0 - <xmm4>;                 // +0x30  (xmm4 not set in pseudocode)
m_easing = 0;                                // +0x38  (linear)
vptr = CLivePreviewTimeline::vftable;        // 0x7FF72FE3DC8
```
Because the duration is 0, the object is "finished" immediately (see `CTimelineBase::GetTimelineOffset`). Its current opacity is therefore 1.0 until `RestartTimeline` is called.

### `CLivePreviewTimeline::~CLivePreviewTimeline()` — 0x7FF72FBFB74
Resets vptr, then `CBaseObject::~CBaseObject`.

### `double CLivePreviewTimeline::GetCurrentOpacity()` — 0x7FF72FC09D4
```
double result = 1.0;
if (CTimelineBase::IsFinished(this)) {
    if (m_kind == 3) result = 0.0;          // faded out
    // kind 4 or other: 1.0
} else {
    double v = CTimeline<double>::GetCurrentValue(this);   // eased progress 0..1 (start 0, delta 1)
    if (m_kind == 3)      result = (1.0 - v) * m_base;     // fading out: from base down to 0
    else if (m_kind == 4) result = (1.0 - m_base) * v + m_base;   // fading in: from base up to 1
}
return result;
```
Summary of opacity by kind:
- kind 3 (to glass): opacity goes from `m_base` (1.0 when started from normal) down to 0.
- kind 4 (to normal): opacity goes from `m_base` (0.0 when started from glass) up to 1.
- Any other kind: 1.0 while running, and 1.0 when finished.

### `HRESULT CLivePreviewTimeline::RestartTimeline(LivePreviewAnimation::Enum kind, double duration)` — 0x7FF72FC0AA8
Returns `0` (S_OK) or `0x80004005` (E_FAIL) for an unknown kind. Pseudocode:
```
hr = 0;
m_kind = kind;                                     // +0x40, written first
if (!IsFinished(this)) {
    v = (double)(float)GetCurrentValue(this);      // (float cast in the pseudocode)
    if (fabsf((float)v) >= 1.1920929e-6f) {        // only when the current value is not ~0
        cur = GetCurrentValue(this);
        if (m_kind == 3) {
            m_base = (1.0 - m_base) * cur + m_base;   // carry: current opacity in the kind-4 sense
            d = m_base * duration;                    // new duration scaled by carried opacity
        } else if (m_kind == 4) {
            m_base = (1.0 - cur) * m_base;            // carry: current opacity in the kind-3 sense
            d = (1.0 - m_base) * duration;            // new duration scaled by remaining fade
        } else {
            hr = 0x80004005;  d = duration;           // E_FAIL; still restarts below
        }
        goto restart(d);
    }
}
// not running, or current value ~0
if (m_kind == 3) {
    m_base = 1.0;                                   // start a fade-out from full opacity
} else if (m_kind == 4) {
    m_base = 0.0;                                   // start a fade-in from nothing
} else {
    hr = 0x80004005;                                // E_FAIL, still restarts
}
restart(d = duration);
return hr;
restart(d): CTimelineBase::Restart(this, d);        // m_startTime = now, m_duration = d, zero flag
```
Note the value computed by `GetCurrentValue` is used twice; the pseudocode's first read is a `float` truncation for the test only.

## Constants, strings, registry values, messages
- `1.0`, `0.0` literals.
- `0x80004005` (E_FAIL) for unknown `kind`.
- `1.1920929e-6` zero test (see `CTimelineBase.md`).
- No strings or registry values.

## Relationships
- Owned by `CLivePreview` at `+0x148` (created in `CLivePreview::Initialize`, released in `~CLivePreview`).
- Driven by `CLivePreview`:
  - `_FadeOutToGlass` calls `RestartTimeline(3, GetAnimationDuration(0))` (duration is the float return of `CLivePreview::GetAnimationDuration`, passed as double).
  - `_FadeInToNormal` calls `RestartTimeline(4, GetAnimationDuration(1))`.
  - `ValidateVisual` calls `IsFinished` and `GetCurrentOpacity` every frame while the 0x2000 dirty bit is set.
- The result is sent to MIL as opacity (`CResource` at `CLivePreview+0x150` gets `opacity`, `+0x158` gets `1 - opacity`), see `CLivePreview.md`.

## Re-implementation notes
- The timeline has no curve of its own beyond linear progress; keep `m_easing = 0` and `m_valueStart = 0.0`, `m_valueDelta = 1.0`.
- Respect the order in `RestartTimeline`: store `kind` first, then compute carry-over with the old kind, then restart. Reversing a running fade depends on the old `m_base`.
- `IsFinished` before start is true (see `CTimelineBase.md`), so a freshly constructed timeline reports opacity 1.0 without any special case.

## Open questions
None open.

Resolved:
- ~~`m_valueDelta` in the ctor~~ confirmed (asm 0x7FF72FB5CB0): `xmm4` is zeroed at entry and survives the `CTimelineBase(0.0)` call, so `start (+0x28) = 0`, `delta (+0x30) = 1.0 - 0.0 = 1.0`, `easing (+0x38) = 0`. The kind (+0x40) and `m_base` (+0x48) aren't written.
- ~~Uninitialised `m_base`~~ resolved: safe. It's read only on the "timeline still running and value ≠ 0" path of `RestartTimeline`. A new timeline is constructed with duration 0 (`CTimelineBase(0.0)` → `Restart(0)`), so it counts as finished, and the first `RestartTimeline` takes the branch that sets `m_base` (1.0 for kind 3, 0.0 for kind 4). Any other kind returns `E_FAIL` (0x80004005) without touching it.
- ~~`m_easing` and the `CTimeline<double>` layout~~ resolved: the ctor writes `+0x28`, `+0x30` and `+0x38` (first item), the same offsets `CTimeline<double>::GetCurrentValue` reads, and easing 0 is linear (`CTimeline.md`).

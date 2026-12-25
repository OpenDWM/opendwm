# CTimelineBase

**Base:** `CBaseObject` · **Implements:** none (no virtuals of its own) · **Size:** fields end at +0x21 (0x28 with alignment; `CBaseObject` occupies +0x00..+0x0F). Never allocated on its own; always the base part of a `CTimeline<T>` or `CLivePreviewTimeline` allocation
**Source:** `../shared/dll/udwm/export/classes/CTimelineBase.c` (4 functions)

## Purpose
`CTimelineBase` is the time-keeping half of every animation timeline in udwm. It records a start time (taken from the global desktop clock) and a duration, and answers "how far through the timeline are we" and "is it finished". It has no value/easing logic; `CTimeline<T>` (see `CTimeline.md`) adds a start/delta/easing value on top, and `CLivePreviewTimeline` (see `CLivePreviewTimeline.md`) adds a fade kind. Timelines are created by `CAnimatedGlassSheet` (rect and alpha animations), `CRippleEffect`, `CLivePreview` and `CTopLevelWindow`, and owned by those objects with a plain `Release` once finished or replaced.

Time base: `CDesktopManager::GetGlobalTime()` returns a `double` at `CDesktopManager+0x2F0` (index 94). It is advanced by `CDesktopManager::UpdateGlobalTime` by the QueryPerformanceCounter delta in seconds (see the Re-implementation notes).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | Shares the folded vtable at `0x7FF72FE3188` (see Vtable) |
| +0x08 | DWORD | m_cRef | `CBaseObject` refcount, set to 1 by `CBaseObject::CBaseObject` |
| +0x10 | double | m_duration | Set by `Restart(d)`. Seconds (see open questions) |
| +0x18 | double | m_startTime | Global time captured by `Restart` |
| +0x20 | BYTE | m_zeroDuration | 1 when `fabs((float)m_duration) < 1.1920929e-6` at `Restart` time (see constants) |

## Vtable
The constructor stores `CTimeline<unsigned int>::vftable` (0x7FF72FE3188). That table has a single entry, which is the same as `CBaseObject`'s own vtable after COMDAT folding:

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FA7B30 | `CTimeline<uint>::~CTimeline<uint>` (vector/scalar deleting dtor: calls `CBaseObject::~CBaseObject`, then `HeapFree` through `WPF::g_pProcessHeap` vslot +0x20 if bit 0 of the flags argument is set) |

No other virtuals. Timelines are not polymorphic beyond the dtor; `CTimeline<float/double/uint>` and `CLivePreviewTimeline` have their own vptrs only where folding leaves them distinct (see those docs).

## Methods
### `void CTimelineBase::Restart(double duration)` — 0x7FF72FAAF90
```
m_startTime = CDesktopManager::GetGlobalTime();   // +0x18
m_duration  = duration;                           // +0x10
m_zeroDuration = (fabsf((float)duration) < 1.1920929e-6f);  // +0x20
```
Note the comparison is done on the single-precision value. A negative duration is not rejected; `fabs` makes it "zero" only if tiny.

### `CTimelineBase::CTimelineBase(double duration)` — 0x7FF72FAAFF0
Calls `CBaseObject::CBaseObject(this)` (sets refcount 1 at +0x08 and the CBaseObject vptr), writes the vtable (0x7FF72FE3188), then calls `Restart(duration)`. Derived constructors call this first and then set their own vtable and fields.

### `bool CTimelineBase::IsFinished() const` — 0x7FF72FAB0E0
```
return !GetTimelineOffset(GetGlobalTime(), NULL);
```

### `int CTimelineBase::GetTimelineOffset(double now, double *pOffset) const` — 0x7FF72FAB108
Returns 1 (BOOL-like `__int64` 1) for "running", 0 for "not running or finished". Step by step:
1. `off = now - m_startTime`; if `pOffset` is non-NULL, `*pOffset = off` (written unconditionally, before any test).
2. If `off > 0.0` or `fabs((float)off) < 1.1920929e-6`:
   1. If `m_duration > off` → return 1.
   2. Otherwise compute `div = ((float)m_duration == 0.0f) ? CLivePreview::ms_opacityGlassSheet : (float)m_duration;` and if `fabs((float)((off - m_duration) / div)) < 1.1920929e-6` → return 1 (still "on" exactly at the end).
   3. Otherwise fall through and return 0.
3. If `off < -eps` (before the start), return 0.

Consequences:
- `IsFinished()` is true before the start time as well as after the end. Callers that create a timeline and query it immediately see it as finished until the global clock passes `m_startTime`. (The start time is "now" at creation, so this only matters for `off` in `(-eps, 0)` which is treated as running.)
- A zero-duration timeline is finished as soon as `off` is more than about eps times `div` past zero. `div` is the static `CLivePreview::ms_opacityGlassSheet` (see Constants), not 1.0 (value to be confirmed).

## Constants, strings, registry values, messages
- `1.1920929e-6` (single literal in the pseudocode, `0.0000011920929`). This is ten times `FLT_EPSILON` (1.1920929e-7). Used for "is zero" tests on durations and offsets. Keep the exact literal.
- `CLivePreview::ms_opacityGlassSheet` (`static float`, `.rdata` at 0x7FF72FE2888). Used as a divisor when the duration is zero. Value is **1.0f** (read from the DLL's bytes; most likely a shared pooled 1.0f literal).
- No strings, registry values or messages.

## Relationships
- Base of `CTimeline<T>` (`CTimeline.md`) and `CLivePreviewTimeline` (`CLivePreviewTimeline.md`). Those constructors call `CTimelineBase::CTimelineBase(this, duration)`.
- Calls `CDesktopManager::GetGlobalTime` (static, returns desktop+0x2F0).
- Timeline owners: `CAnimatedGlassSheet` (`CAnimatedGlassSheet.md`), `CRippleEffect`, `CLivePreview`, `CTopLevelWindow` (`CTimeline` objects at sheet+0x1A0 and +0x1B0, live preview at +0x148).

## Re-implementation notes
- Keep the timer source as `CDesktopManager::GetGlobalTime()`, not `GetTickCount` or wall time. Every timeline in udwm shares one clock, and the desktop clock is paused/slowed by the same mechanism (see `CDesktopManager` notes in `udwm.md`).
- Reproduce the exact comparison sequence in `GetTimelineOffset`, including the `(float)` casts on the zero tests. Floating-point differences change finish frames.
- `IsFinished` before start returning true is a quirk of the original code; reproduce it unless a caller is shown to rely on the opposite.

## Open questions
None open.

Resolved:
- ~~Value of `ms_opacityGlassSheet`~~ resolved: 1.0f, so the zero-duration divisor is harmless.
- ~~`m_duration` units~~ confirmed: seconds. The global clock (`CDesktopManager+0x2F0`) is a double in seconds advanced by QPC deltas, and every caller passes second-scale constants (0.25, 0.2, 0.175, 0.15, 0.1, 0.001, 0.000001).

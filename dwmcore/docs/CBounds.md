# CBounds

**Base:** none · **Size:** 0x21 bytes (33; 40 with alignment): four doubles plus a NaN flag.
**Source:** `export/classes/CBounds.c` (2 functions). The `CBoundsTask.c` file in the export holds the task class that
uses it (`CBoundsTask.md`).

## Purpose
An accumulator for a bounding box in **double** precision over points, used by the shape bounds code (`CShapeBase::UpdateBounds`,
`CFigureBase::UpdateBounds`, CBoundsTask). It remembers whether any point had a NaN coordinate, in which case the final
rectangle is NaN ("no bounds").

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `double` | m_left | minimum x (initially `+DBL_MAX` for an empty accumulator) |
| +0x08 | `double` | m_right | maximum x (initially `-DBL_MAX`) |
| +0x10 | `double` | m_top | minimum y (initially `+DBL_MAX`) |
| +0x18 | `double` | m_bottom | maximum y (initially `-DBL_MAX`) |
| +0x20 | `BYTE` | m_hasNaN | set when any added point had a NaN x or y |

Initial state used by `CShapeBase::GetFillBounds`: `{+DBL_MAX, -DBL_MAX, +DBL_MAX, -DBL_MAX, 0}` (right < left means empty).

## Methods
- `0x7FF4E0CD2CC UpdateWithPoint(const GpPointR &p)`:
  ```c
  if (m_left   > p.x) m_left   = p.x;
  if (p.x      > m_right)  m_right  = p.x;
  if (m_top    > p.y) m_top    = p.y;
  if (p.y      > m_bottom) m_bottom = p.y;
  m_hasNaN = m_hasNaN || isnan(p.x) || isnan(p.y);
  ```
  A NaN never compares greater or less, so it leaves the extremes unchanged and only sets the flag.
- `0x7FF4E0CD140 SetRect(MilRectF &out)` returns HRESULT (always 0):
  - if `m_hasNaN`: `out = {QNaN, QNaN, QNaN, QNaN}` (the FLOAT_QNAN constant);
  - else if `m_right < m_left || m_bottom < m_top` (empty): `out = {0, 0, 0, 0}`;
  - else `out = {(float)m_left, (float)m_top, (float)m_right, (float)m_bottom}`.
  The conversion to float is a plain narrowing (no outward rounding).

## Constants
| Value | Meaning |
|-------|---------|
| `+/-DBL_MAX` (1.797693134862316e308) | empty-accumulator sentinels |
| `FLOAT_QNAN` | "no bounds" output |

## Relationships
- Used by `CShapeBase::GetFillBounds`/`UpdateBounds` (CShapeBase.md), `CFigureBase::UpdateBounds` (CFigureBase.md), `CBoundsTask` (CBoundsTask.md).
- `GpPointR` (GpPointR.md) is the point type.

## Open questions
1. None critical; the float narrowing of an out-of-range double (beyond FLT_MAX) becomes infinity, which is what the binary does.

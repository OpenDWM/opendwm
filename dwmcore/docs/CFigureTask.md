# CFigureTask

**Base:** none (abstract visitor) · **Subclasses seen:** `CBoundsTask` (overrides slot 4 `DoLine` at `0x7FF4E0D8C90`) ·
**Size:** at least 0x10 bytes (vptr +0x00, stop flag +0x08).
**Source:** `export/classes/CFigureTask.c` (1 function). Its own vtable is not separately listed in `vtables.txt`
(the slot-4 entry is seen in `CBoundsTask`'s table at `0x7FF4E17E5F0`).

## Purpose
A **visitor over the segments of one figure**. `TraverseForward` walks an `IFigureData` from its first segment to its
last and calls a virtual per-point callback (`DoLine`) for each segment's point. A task can stop the walk by setting
its stop flag. Used for bounds (`CBoundsTask`) and, through the same interface, other point consumers.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | abstract: slot 0 dtor, slot 4 `DoLine(const MilPoint2F &)` (returns HRESULT) |
| +0x08 | `BYTE` | m_stop | set by a subclass to end the traversal after the current point |

## Vtable (as used by TraverseForward)
| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | scalar deleting destructor |
| 1..3 | +0x08..+0x18 | (not used here) |
| 4 | +0x20 | `virtual HRESULT DoLine(const MilPoint2F &pt)` (`CBoundsTask::DoLine` = `0x7FF4E0D8C90` in the bounds subclass) |

## Methods
- `0x7FF4E0D8C00 TraverseForward(const IFigureData &figure)` returns HRESULT:
  ```c
  m_stop = 0;
  if (!figure.SetToFirstSegment())                  // IFigureData slot 15 (+0x78); figure with no segments
      return 0;
  for (;;) {
      figure.GetCurrentSegment(&kind, &pt);         // slot 16 (+0x80); kind is ignored
      hr = this->DoLine(*pt);                       // virtual slot 4 (+0x20)
      if (hr < 0) break;                            // error 0x142 (322) reported below
      if (m_stop) return hr;                        // subclass asked to stop
      if (!figure.SetToNextSegment()) return hr;    // slot 17 (+0x88)
  }
  DoStackCapture(hr, 0x142);
  return hr;
  ```
  The loop visits each segment's current point once, in order, starting with the first segment's end point. The start
  point of the figure is not visited here (callers such as `CFigureBase::UpdateBounds` pass it to `DoLine` themselves).

## Constants
| Value | Meaning |
|-------|---------|
| line 0x142 (322) | error site of the `DoStackCapture` in TraverseForward |

## Relationships
- Walks `IFigureData` objects (`CFigureData`, `PathFigureData`, `CRectangleFigure`, `CParallelogramFigure`).
- Used by `CFigureBase::UpdateBounds` (`CFigureBase.md`) through `CBoundsTask`.
- `CBoundsTask` (not in this group) derives from `CFigureTask` and implements `DoLine`/`DoLineNoHRESULT`.

## Open questions
1. The CFigureTask vtable itself is not listed by name in `vtables.txt`; it is probably folded into the CBoundsTask /
   CFlatteningSink tables (the `CFlatteningSink::vftable` at `0x7FF4E17E348` shows the same bodies). The slot 4 offset
   (`+0x20`) is taken from the call in `TraverseForward`.
2. Whether `DoLine` can return a non-error stop code other than through `m_stop`: the pseudocode only checks `hr < 0`
   and `m_stop`.

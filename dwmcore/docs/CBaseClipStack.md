# CBaseClipStack

**Base:** none (has its own vptr, slot 0 is `CClipStack<CoordinateSpace::PageInPixels>::vftable`) · **Implements:** none (vtable is the `CClipStack<PageInPixels>` interface, not documented here) · **Size:** 0x28 bytes (40): vptr + embedded watermark stack
**Source:** export/classes/CBaseClipStack.c (5 functions)

## Purpose
Stack of axis-aligned clip rectangles (MilRectF, 16 bytes) in PageInPixels space, used during the render pass for
geometry clips and layer clips. Each push stores the intersection of the new rectangle with the current top, so the
top is always the effective clip. An empty stack means "no clip" and `Top()` returns the infinite rectangle.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | void* | vptr | `CClipStack<CoordinateSpace::PageInPixels>::vftable` (set by CPreComputeContext ctor; slot contents not in group 4) |
| +0x08 | CWatermarkStack<MilRectF,8,2,8> | m_stack | count +0x08, capacity +0x0C, tick +0x10, data +0x18, high-water +0x20 |

Size 0x28. (In CPreComputeContext it is at +912; the whole CBaseClipStack therefore occupies +912..+952.)

## Vtable
Slot 0 = `CClipStack<PageInPixels>` vtable; not enumerated here. The stack methods below are non-virtual.

## Methods
### 0x7FF4E0B6478 Clear()
`CWatermarkStack::Clear` on m_stack (count = 0).

### 0x7FF4E0B8330 Top(MilRectF *out) (protected)
If m_stack is empty → `*out = TMilRect::sc_rcInfinite` (global infinite rect). Else `*out = top`.

### 0x7FF4E0BE790 Push(const MilRectF &r) (protected)
1. `Top(&cur)`; `out = Intersect(cur, r)` (TMilRect intersect: componentwise max of left/top, min of right/bottom; empty allowed).
2. `CWatermarkStack::Push(out)`; on failure DoStackCapture line 64 (0x40).
Returns the HRESULT. Note the first push with an empty stack intersects with infinity, i.e. stores `r`.

### 0x7FF4E0BE8D8 Pop()
`CWatermarkStack::Pop` on m_stack.

### 0x7FF4E11D6C4 PushExact(const MilRectF &r) (protected)
Pushes `r` without intersecting with the current top (used for exact clips, e.g. CDrawingContext::PushExactClip).

## Constants
- sc_rcInfinite (`TMilRect<float,MilRectF>::sc_rcInfinite`): the "no clip" rectangle, global.
- DoStackCapture line 64 on push failure.

## Relationships
- Used by CPreComputeContext (+912 member; PreSubgraph pushes the geometry-bounds clip of each visual, PostSubgraph pops it), and by CDrawingContext (clip stack, see CDrawingContext.md).
- Uses CWatermarkStack<MilRectF> (see CWatermarkStack.md) and the MilRectF intersect helper.

## Open questions
None: `CClipStack<CoordinateSpace::PageInPixels>::vftable` (`0x7FF4E17EDE8`) has one slot, the scalar deleting destructor
(`0x7FF4E14A030`: destroys the watermark stack, frees through the process heap). `CClipStack<Space>` is the coordinate-space
tagged template over `CBaseClipStack` that owns the vtable; the stack methods are not virtual.

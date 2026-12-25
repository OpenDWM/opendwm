# CRenderTargetLayerStack

**Template:** `CRenderTargetLayerStack<TMilRect<int,tagRECT,MilPointAndSizeL,RectUniqueness::_CMILSurfaceRect_>, CHwRenderTargetLayerData>` · **Base:** `DynArrayImpl<1>` (dynamic array of layers, count at +0x18) · **Size:** `DynArrayImpl` header (0x20) + inline storage (not measured)
**Source:** export/classes/CRenderTargetLayerStack.c (4 functions)

## Purpose
Stack of render-target layers for the hardware render path (`CHwRenderTargetLayerData`): when the DWM draws an
offscreen layer (a group with opacity/effects/clip, or a redirected surface), the current render target state is
pushed as a `CRenderTargetLayer` (72 bytes) and popped when the layer is composited back. The stack is stored as a
`DynArray`, so element addresses change on growth; callers keep indices or re-query `Top()`.
The per-layer payload (surface, bounds, cached effect objects) is owned by the element; the stack releases it on Pop.

## Element layout (CRenderTargetLayer, 0x48 bytes, as seen in Push/Pop/dtor)
| Offset | Type | Notes |
|--------|------|-------|
| +0x00..+0x1F | (CRenderTargetLayer data: rect, surface data; not written here) | |
| +0x20 | owned object pointer | has a virtual scalar deleting destructor (vt[0]); called with flag 1 in the dtor, flag-less in Pop |
| +0x28 | float | initialised to **1.0f** (0x3F800000) in Push: a layer opacity / alpha default |
| +0x30 | owned object pointer | COM-like; released via vt[1] (Release) |
| +0x38 | - | not written |
| +0x40 | owned object pointer | released via vt[1] (Release) |

Push zeroes +0x20, +0x30, +0x40 and sets +0x28 to 1.0.

## Field layout (the stack object)
| Offset | Name | Notes |
|--------|------|-------|
| +0x00 | m_data | DynArrayImpl data pointer (elements of 0x48 bytes) |
| +0x18 | m_count | number of layers |
| (rest) | | inline storage / capacity of DynArrayImpl |

## Methods
### 0x7FF4E0CD748 Top()
Returns `&m_data[m_count - 1]` (no empty check; the caller must ensure count > 0).

### 0x7FF4E0CDB28 Push(CRenderTargetLayer **out)
`DynArrayImpl<0>::AddMultiple(this, 0x48, 1, out)`; on failure DoStackCapture line 74 (0x4A); on success zero the owned fields and set the float to 1.0 (see element layout).

### 0x7FF4E0CDC18 Pop()
Top element: (1) call its vt[0] (scalar deleting destructor, no flag) if non-null; (2) Release() the object at +0x30 if non-null; (3) Release() the object at +0x40 if non-null; then `m_count--`. The +0x20 object is destroyed before the others.

### 0x7FF4E0EF918 ~CRenderTargetLayerStack()
Walks all elements from the top down: calls vt[0] on +0x20 with flag 1 (delete), Release on +0x30 and +0x40. Then `DynArrayImpl<1>::~DynArrayImpl`.

## Relationships
- Used by the hardware render-target / layer code (CHwRenderTargetLayerData lives outside group 4). Used during DWM layer rendering to save and restore surface state.
- The element objects are created elsewhere; this class only stores and tears them down.

## Open questions
1. `CRenderTargetLayer` / `CHwRenderTargetLayerData` are not in any group list; their field meanings at +0x00..+0x1F and +0x20..+0x40 are guesses from this class only. The owner group (group 5, render targets) should confirm.

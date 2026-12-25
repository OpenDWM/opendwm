# CWatermarkStack

**Base:** none (value type, embedded in its owner) · **Implements:** none · **Size:** 0x20 bytes (32)
**Source:** export/classes/CWatermarkStack.c (23 functions; template instances, see below)

## Purpose
Template-based growable LIFO stack used throughout the render pass for transform, clip, interpolation-mode,
graph-walk frame and layer stacks. Template family `CWatermarkStack<T, MinCap, Growth(=2), OptimizeEvery>`.
Its distinguishing feature is the "watermark": it remembers the high-water mark of the element count between
calls to `Optimize`, and `Optimize` periodically shrinks the buffer to that high-water mark, so a stack that
was briefly deep does not keep its large buffer forever. Elements are copied by value; Pop does not destroy.
Not thread-safe; owned by one CDrawingContext / CPreComputeContext / CGraphWalker at a time.

Instances seen in group 4:

| Instance | Element | Elem size | MinCap | OptimizeEvery | Used by |
|----------|---------|-----------|--------|---------------|---------|
| `<CBaseMatrix,8,2,8>` | CBaseMatrix (4x4 float) | 64 | 8 | 8 | CBaseMatrixStack, CPreComputeContext (+880 world matrices), CDrawingContext |
| `<TMilRect<float,MilRectF>,8,2,8>` | MilRectF | 16 | 8 | 8 | CBaseClipStack, CPreComputeContext clip stack, CDrawingContext clip |
| `<MilBitmapInterpolationMode::Enum,64,2,10>` | enum (4 bytes) | 4 | 64 | 10 | CPreComputeContext (+8), CDrawingContext |
| `<CGraphWalker::CFrame,64,2,10>` | CFrame {IGraphNode* parent; uint index} | 16 | 64 | 10 | CGraphWalker frame stack (+32) |
| `<CModelWalker::CFrame,64,2,10>` | same layout as CGraphWalker::CFrame | 16 | 64 | 10 | CModelWalker (same code, folded) |
| `<CLayer,64,2,10>` | CLayer | 72 | 64 | 10 | CDrawingContext layer stack |
| `<CDrawingContext::StackStateType,64,2,10>` | enum StackStateType (4 bytes) | 4 | 64 | 10 | CDrawingContext state stack |

(The mangled names encode the template arguments: `$07$01$07` = 8,2,8; `$0EA@$01$09` = 64,2,10.)

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | uint32 | m_count | number of live elements (Push increments, Pop decrements) |
| +0x04 | uint32 | m_capacity | element capacity of m_data |
| +0x08 | uint32 | m_optimizeTick | incremented by every Optimize call; the shrink check runs when it equals OptimizeEvery |
| +0x0C | - | (pad) | |
| +0x10 | void* | m_data | element buffer, from `WPF::HrMalloc` on the process heap |
| +0x18 | uint32 | m_highWater | max m_count since the last shrink; updated by Push |
| +0x1C | - | (pad) | |

Initialize (used by the constructors, `CWatermarkStack<CFrame>::Initialize` @0x7FF4E0E46FC) zeroes count, capacity,
tick, high-water and sets m_data to NULL. Destructor frees m_data with the process heap's Free (vtable slot +0x20 of
`WPF::g_pProcessHeap`); the other heap calls are Alloc (slot +0x08).

## Methods
All instances share the same code shape; the `<T>` is given per method.

### 0x7FF4E0B750C Push(const CFrame&) (also `<CBaseMatrix>` 0x7FF4E0B7020, `<MilRectF>` 0x7FF4E0BE810, `<enum>` 0x7FF4E0B62D0, `<CLayer>` 0x7FF4E149998)
1. If m_count == m_capacity: `newCap = 2 * m_capacity`; if it exceeds 0xFFFFFFFF → HRESULT 0x8007000E path (DoStackCapture line 76).
   `newCap = max(newCap, MinCap)`. `WPF::HrMalloc(0, elemSize, newCap, &p)`; on failure DoStackCapture line 84 (returns the HRESULT).
   Copy `m_count * elemSize` bytes from the old buffer (size overflow check: line 86), free the old buffer, store p and newCap.
2. Store the element at `m_data[m_count]`, then `m_count++`.
3. `m_highWater = max(m_highWater, m_count)`.
Returns S_OK or the HRESULT.

### Pop(T* out) (`<CFrame>` 0x7FF4E0B7AE4 returns BOOL; `<enum>` 0x7FF4E0BEC74 variant; `<MilRectF>` 0x7FF4E0B6700 has no out parameter)
If m_count == 0 → nothing (returns FALSE / no-op). Else `m_count--`, copies `m_data[m_count]` to *out if out != NULL.
The element is not cleared.

### Top(T* out) (`<CBaseMatrix>` 0x7FF4E0B9370, `<enum>` 0x7FF4E0B978C, `<MilRectF>` 0x7FF4E0BADD0)
If empty → returns E_FAIL (0x80004005) and leaves *out untouched. Else copies `m_data[m_count - 1]`.
`GetTopByReference` (0x7FF4E0E88F0) returns `m_data + (m_count-1)*64` or NULL (CBaseMatrix instance only).

### IsEmpty() (0x7FF4E0B5A60)
Returns `m_count == 0`.

### Clear() (`<CFrame>` 0x7FF4E0B6740)
`m_count = 0`. Capacity is kept.

### Optimize() (`<CBaseMatrix>` 0x7FF4E0B6384, `<MilRectF>` 0x7FF4E0B6350, `<CFrame>` 0x7FF4E0B66C4, `<enum>` 0x7FF4E0B6F90, `<CLayer>` 0x7FF4E0B72C4)
Called at frame boundaries (EndWalk, PreCompute end, layer pops). Only meaningful when the stack is empty (no element copy is done).
1. `m_optimizeTick` != OptimizeEvery → `m_optimizeTick++`; return.
2. Otherwise `need = max(MinCap, m_highWater)` (MinCap default 8 or 64 as above).
   If `3 * need <= m_capacity` (buffer at least 3x too big): allocate `need` elements (HrMalloc, elemSize) and free the old buffer;
   on failure DoStackCapture line 242 (line 225 for size overflow).
3. `m_highWater = 0; m_optimizeTick = 0`. (Done in both branches.)

### Constructors
`CWatermarkStack<CBaseMatrix,8,2,8>::CWatermarkStack` (0x7FF4E0E46DC) just calls Initialize. Destructor (0x7FF4E0E4714) frees m_data only.

## Constants
- E_FAIL 0x80004005 (Top on empty), E_OUTOFMEMORY 0x8007000E (overflow in growth).
- DoStackCapture line numbers in this template: 76, 84, 86 (Push); 225, 242 (Optimize); 
- Element sizes: CBaseMatrix 0x40, MilRectF 0x10, CFrame 0x10, CLayer 0x48, enum 4.
- Growth: capacity doubles; the first allocation is MinCap elements (8 or 64).

## Relationships
- Owned by CBaseMatrixStack (is the stack itself), CBaseClipStack (embedded at +8), CPreComputeContext (interpolation stack at +8, matrix stack at +880, clip stack at +920), CGraphWalker (frame stack at +32), CDrawingContext (several).
- Templates instantiated for CBaseMatrix, MilRectF, CFrame, enum, CLayer and StackStateType.
- Heap: `WPF::HrMalloc`, `WPF::g_pProcessHeap` (see WPF.md).

## Open questions
1. The second template argument (2) is the growth factor: `Push` multiplies the capacity by it, and `Optimize` trims when the
   capacity is at least (factor + 1) = 3 times the target. Only factor 2 exists in the binary, so the trim threshold could
   also be a separate constant (guess).
2. `Optimize` never copies elements: its callers clear the stack first (true for every caller read so far).
3. `CWatermarkStack<MilVisualRenderParameter *,8,2,4>` (`Push` `0x7FF4E10C140`, `Top` `0x7FF4E0BED34`, in `_global.c`) is a
   further instance. `Push`, `Optimize` and `Top` are checked against the original by `Diff_CRecordAndStacks`.

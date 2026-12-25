# DynArray<T, N> (template family)

**Base:** `DynArrayImpl<0>` (DynArrayImpl.md), the untyped storage, · **Template family:** `DynArray<T,0>` for
`T = MilVisualRenderParameter` (40 bytes) and `T = MILGradientStop` (20 bytes) in this export · **Size:** same as DynArrayImpl (0x20).
**Source:** `export/classes/DynArray.c` (2 functions: `DynArray<MilVisualRenderParameter,0>::RemoveAt` `0x7FF4E1466C8`,
`DynArray<MILGradientStop,0>::InsertAt` `0x7FF4E173AA8`).

## Purpose
A typed wrapper over `DynArrayImpl<0>`: the same storage fields (DynArrayImpl.md, +0x00..+0x18), with element-typed
insert and remove. Only the two operations used by the gradient and visual parameter code are present in this export.

## Methods
- `RemoveAt(uint index)` for `T = MilVisualRenderParameter` (40 bytes) returns HRESULT:
  ```c
  if (index >= count) { DoStackCapture(E_INVALIDARG, 0x17D); return E_INVALIDARG; }   // 0x80070057
  for (i = index; i < count - 1; i++)
      memcpy(data + 40*i, data + 40*(i+1), 40);                                        // shift down
  count -= 1;
  return 0;
  ```
  (The shift loop copies elements `index+1 .. count-1` down by one slot.)
- `InsertAt(const MILGradientStop &value, uint index)` for `T = MILGradientStop` (20 bytes) returns HRESULT:
  ```c
  hr = DynArrayImpl<0>::AddMultiple(&arr, 20, 1, NULL);        // grow by one element (error 0x1B5 = 437)
  if (hr >= 0) {
      for (i = count-1; i >= 1; i--) memcpy(data + 20*i, data + 20*(i-1), 20);   // shift up
      memcpy(data, &value, 20);                                                    // element 0
  }
  ```
  In this binary the `index` argument is ignored (LTCG specialisation: every caller inserts at the front). A
  re-implementation that honours `index` must be the same for the callers in this binary (open question 1).

## Notes
- Element copies are plain `memcpy` (the types are POD: no constructors, no reference counts).
- Shrinking and freeing are handled by `DynArrayImpl<0>` (ShrinkToSize / dtor), not here.

## Relationships
- `DynArrayImpl<0>` (DynArrayImpl.md).
- `MilVisualRenderParameter` and `MILGradientStop` are defined by the gradient and visual code (outside this group).

## Open questions
1. `InsertAt`'s `index` is ignored in the binary: confirm that every caller passes 0 (search the export for calls to
   `DynArray<MILGradientStop,0>::InsertAt`).
2. `RemoveAt`'s error path reports `E_INVALIDARG` (0x80070057, line 0x17D = 381).

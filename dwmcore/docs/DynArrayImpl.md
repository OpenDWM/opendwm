# DynArrayImpl<fZeroMemory> (template family)

**Base:** none · **Template family:** `DynArrayImpl<0>` and `DynArrayImpl<1>`; the argument is WPF's `fZeroMemory`: `<1>`
zeroes the inline storage at construction and the new capacity when it grows. The element size is passed to every call in
both (the binary specializes some `<1>` methods for 8-byte elements, its callers' size) · **Size:** 0x20 bytes per array object (as an
embedded member: fields below). **Source:** `export/classes/DynArrayImpl.c` (11 functions: `<0>` ctor, dtor-like
`<1>::~`, `ShrinkToSize` x2, `Grow` x2, `AddMultiple`, `AddMultipleAndSet` x2, `<1>` ctor). `DynArray.md` wraps these for
typed elements.

## Purpose
The growable array used everywhere in this group and in the rest of dwmcore: CScanner heaps (`CHeap`), CFigureData
points and segment types, CShape figures, CChainList, CVisual instruction lists. It has **inline storage** for a small
number of elements (no heap allocation for small arrays), grows by **doubling up to 8092 elements, then by 8092-element
steps**, and allocates through the process heap (`WPF::g_pProcessHeap`).

## Field layout (both variants)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | m_data | current storage (inline or heap) |
| +0x08 | `void*` | m_inline | the inline storage address (set by the constructor; `m_data == m_inline` means "not on the heap") |
| +0x10 | `DWORD` | m_inlineCap | inline capacity in elements |
| +0x14 | `DWORD` | m_capacity | capacity in elements (`>= m_inlineCap` when on the heap, == inline when inline) |
| +0x18 | `DWORD` | m_count | number of elements in use |

The element size is not stored; it is a parameter of every call (`8` for `<1>` and for the heap-pointer callers).

## Variant <0> (generic element size)
- `DynArrayImpl<0>(void *inl, uint inlCap)` (`0x7FF4E0B101C`): `m_count = 0; m_data = m_inline = inl; m_inlineCap = m_capacity = inlCap`.
- `ShrinkToSize(uint elemSize)` (`0x7FF4E0B1C58`): if the storage is on the heap:
  - if `count <= inlineCap`: copy `count*elemSize` bytes into the inline storage, free the heap block, `m_data = m_inline`,
    `m_capacity = inlineCap`;
  - else: `Realloc(&m_data, count*elemSize)` through the heap's vtable slot +0x18 (error keeps the old block), `m_capacity = count`.
- `Grow(uint elemSize, uint addCount, bool exact)` (`0x7FF4E0B4428`) returns HRESULT. Let `need = count + addCount`:
  ```c
  if (need <= capacity) return 0;
  if (elemSize * need > 0xFFFFFFFF) return E_OUTOFMEMORY-like 0x80070216 (line 237);
  if (exact) newCap = need;
  else {
      step = min(max(capacity, 16), 8092);
      if (need - capacity > step) step = need - capacity;
      newCap = capacity + step;
      if (newCap < capacity || elemSize * newCap > 0xFFFFFFFF) newCap = need;
  }
  if (newCap > 0xFFFFFFFF / elemSize) return 0x80070216 (line 263);
  if (m_data == m_inline) {                                  // leaving inline storage: allocate and copy
      p = WPF::HrAlloc(0, elemSize*newCap, &p)  (error 270; 0x80070216 on failure)
      memcpy(p, m_data, elemSize*count);
  } else {                                                   // heap block: Realloc through the heap (line 295)
      p = m_data; heap->Realloc(&p, elemSize*newCap, 0x80070216);
  }
  m_data = p;  m_capacity = newCap;
  ```
  (The pseudocode's `(v11)` and `v14` names are the byte size and the new capacity. The step rule `max(min(max(cap,16),8092), need-cap)`
  gives doubling for small arrays and 8092-element growth for large ones.)
- `AddMultiple(uint elemSize, uint n, void **out)` (`0x7FF4E0BA3DC`): `Grow(elemSize, n, false)` (error 0x195 on failure);
  `*out = m_data + elemSize*count` (if out not NULL); `count += n`.
- `AddMultipleAndSet(uint elemSize, uint n, const void *src)` (`0x7FF4E0C7F40`): `Grow`, then copy `n*elemSize` bytes from
  `src` to the end, `count += n`.

## Variant <1> (pointer elements, zero-filled)
- `DynArrayImpl<1>(void *inl, uint inlCap, uint elemSize, ...)` (`0x7FF4E0DB2B0`): as <0>; additionally zeroes the
  inline storage (`memset(inl, 0, elemSize*inlCap)`).
- `~DynArrayImpl<1>()` (`0x7FF4E0B1C34`): if `m_data != m_inline`, free the heap block (vt+0x20); `m_data = 0`.
- `ShrinkToSize()` (`0x7FF4E0B1E18`): 8-byte elements, otherwise as <0>'s shrink.
- `Grow(uint elemSize = 8, uint addCount, bool)` (`0x7FF4E0DCC98`): as <0>, but the new tail `[oldCount, newCap)` is **zeroed**
  (`memset`), and the heap path uses `HrAlloc` for a new block then copies, or realloc through the heap.
- `AddMultipleAndSet(uint, uint, void *item)` (`0x7FF4E0DCDBC`): appends **one** 8-byte pointer `*item` (the element
  and count arguments are fixed in this binary: element size 8, one element). This is the form CHeap uses.
- `AddMultiple(uint elemSize, uint n, void **out)` (`0x7FF4E0E12BC`): as <0>'s, zero-filling.

## Constants
| Value | Meaning |
|-------|---------|
| 16 | minimum growth base (`max(cap, 16)`) |
| 8092 (0x1F9C) | maximum doubling step; larger arrays grow linearly by this amount |
| 0x80070216 | HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW): size or count overflow |
| 2147942934 (0x80070216) | also the failure value passed to the heap's realloc |

## Relationships
- `WPF::g_pProcessHeap` (WPF.md) for storage; `WPF::HrAlloc` (WPF.md).
- Used by: `DynArray.md` (typed wrappers), `CHeap.md` (`DynArrayImpl<1>`), `CFigureData.md`, `CShape.md`, `CScanner.md`
  (`DynArrayImpl<0>` for the inline 7-pointer heap storage), `CVisual` instruction lists.

## Open questions
None:
1. The `Grow` step is `max(min(max(capacity, 16), 8092), needed - capacity)`; the third argument is `fExact` (grow to exactly
   the count needed: `CMILResourceCache::EnsureCount` and `CRecord::Initialize` pass 1). Checked against the original by
   `Diff_DynArrayImpl_Grow`.
2. The constructor's third argument is not used (the count always starts at 0); the fourth is the element size (`<1>` only).
3. `DynArray<T>::Add` is inlined everywhere: a store when the capacity allows, else `AddMultipleAndSet`; failures are traced
   at lines 176 (count overflow) and 187. Callers add their own line (`CHeap::InsertElement` 316,
   `MilVisualTarget_AttachToHwnd` 44).
4. The destructor is the same for both instances (folded under `DynArrayImpl<1>::~DynArrayImpl<1>`, `0x7FF4E0B1C34`).

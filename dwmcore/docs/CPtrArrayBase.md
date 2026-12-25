# CPtrArrayBase

**Base:** none · **Size:** 8 bytes: one tagged QWORD. **Source:** `export/classes/CPtrArrayBase.c` (4 functions:
`operator[]` `0x7FF4E0B5600`, `Clear` `0x7FF4E0DAE70`, `Remove` `0x7FF4E0DBB28`, `InsertAt` `0x7FF4E0DBD40`).

## Purpose
A small pointer vector with the first element stored inline: no allocation for zero or one element, and a heap block only for
two or more. The tag lives in the low two bits of the word (element pointers are 4-byte aligned, which the insert code checks).

## Representation (the word w)
| w | Meaning |
|---|---------|
| 0 | empty |
| p | 1 (bit 0 set, bit 1 clear) | one element, the pointer p = w & ~3 |
| b | 2 (bit 1 set) | heap block b: b[0] = element count (QWORD), b[1] = capacity (QWORD, 4 when first created), elements at b + 16 + 8*i |

## Methods
- operator[](i) (0x7FF4E0B5600): count = (w & 2) ? *(w & ~3) : (w & 1). If i >= count return 0. A single element returns
  w & ~3; otherwise returns *((w & ~3) + 16 + 8*i).
- Clear() (0x7FF4E0DAE70): if heap, GpFree(block); w = 0.
- Remove(p) (0x7FF4E0DBB28) returns bool:
  - one element: if it equals p, w = 0 and return true;
  - heap: find p; if found and the count becomes 1, move the remaining element into the tagged word (w = e | 1) and free the
    block; otherwise memmove the tail down by one and decrement b[0]. Return true.
- InsertAt(index, p) (0x7FF4E0DBD40) returns HRESULT. Errors: 0x80070057 (E_INVALIDARG) if index > count (line 42) or if p is
  not 4-aligned (line 52).
  - empty: w = p | 1.
  - one element: a new block of capacity 4 (WPF::HrMalloc, error 87); the old element moves to position 1 - index and the new
    one to position index; w = block | 2.
  - heap, count < capacity: memmove the tail up by one, store p, count++.
  - heap, full: a larger block is allocated (WPF::HrMalloc, error 130). The new capacity is computed in the binary through a
    double multiplication by -1.5; the growth factor is about 1.5. The elements are copied and the old block freed.

## Relationships
- WPF::HrMalloc (WPF.md), GpFree.
- Used for small pointer lists in the resource and geometry code; the scanner containers use CHeap and DynArrayImpl instead.

## Open questions
None. The growth (asm at `0x7FF4E0E5C9D`): the new block holds `2 + trunc(capacity * 1.5)` QWORDs (computed in double; the
binary multiplies by -1.5 and subtracts from 2); the new capacity is that minus the 2-QWORD header. If it does not grow
(`<= capacity`) `InsertAt` fails with `E_OUTOFMEMORY` (line 122). Checked against the original by `Diff_CPtrArrayBase`.

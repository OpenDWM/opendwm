# CHeap<T, 6> (template family: CHeap<CScanner::CMasterChain,6>, CHeap<CScanner::CCandidateChain,6>)

**Base:** none · **Storage:** a `DynArrayImpl<0>` (DynArrayImpl.md, 0x20 bytes) of element pointers, 1-based · **Size:** 0x20 bytes
(the heap object is the dyn-array header itself) · **Source:** `export/classes/CHeap.c` (14 functions, two instantiations).
Used only by `CScanner` and `CChainList` (CScanner.md).

## Purpose
A binary **max-heap of chain pointers** that orders the sweep. The order is `CScanner::CVertex::CompareWith` on a key that
depends on the instantiation:
- `CMasterChain` heap (`CScanner+0x90`, owned by `CChainList`): key = the chain's **head vertex** (`chain+0x00`). Holds the chains
  that have not started yet; the top is the next chain to be started (`CScanner::MoveOn` pops it with `Activate`).
- `CCandidateChain` heap (`CScanner+0x140`): key = the vertex after the chain's **cursor** (`chain.cursor.next`, `cursor+0x20`).
  Holds the active chains; the top is the chain whose next vertex comes first in the sweep (`ProcessCandidate`).

Because `CompareWith` returns 1 when the first argument is later in the sweep, the heaps are max-heaps: the greatest key
(the earliest event in the decreasing-(y,x) sweep order) is at the top. The candidate heap also writes each element's
index into the element (`chain+0x4C`), so an element can be removed without a search (`CHeap::Remove`).

## Layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CChain**` | m_data | element pointers; index 0 is an unused sentinel |
| +0x08 | `CChain*[]` | (inline) | inline storage (7 slots in CScanner/CChainList) |
| +0x10 | `DWORD` | (inline cap) | 7 |
| +0x14 | `DWORD` | m_capacity | |
| +0x18 | `DWORD` | m_count | number of slots in use including the sentinel; **1 = empty** |

## Methods (common to both instantiations; candidate-only items marked)
- `InsertElement(CChain *c)` returns HRESULT (`0x7FF4E0CECD4` master, `0x7FF4E0D1250` candidate):
  ```c
  if (count + 1 overflows) return 0x80070216 (line 176);
  if (count + 1 > capacity) DynArrayImpl<0>::AddMultipleAndSet(this, 8, 1, &c)    // grows; error 187
  else { data[count] = c; count += 1; }
  BubbleUp(count - 1)              // candidate: also sets c.heapIndex = count-1 (chain+0x4C)
  ```
  Errors: 0x80070216 (176, 187 and 0x13C = 316 for the master path).
- `GetTopElement(CChain **out)` (candidate `0x7FF4E0CECC0`): `*out = data[1]`. For the master heap the same read is `*(*(H) + 8)`.
- `Pop()` = `RemoveByIndex(1)` (`0x7FF4E0CEF18` master, `0x7FF4E0CF548` candidate).
- `Remove(CChain *c)` (candidate only, `0x7FF4E0CECA8`) = `RemoveByIndex(c.heapIndex)`.
- `RemoveByIndex(uint i)` (`0x7FF4E0CEF28` master, `0x7FF4E0CF558` candidate):
  ```c
  if (candidate) data[i].heapIndex = 0;                   // the removed element forgets its index
  last = count - 1;
  if (i < last) {
      data[i] = data[last];                              // move the last element into the hole
      if (candidate) data[i].heapIndex = i;
      count -= 1;
      restore order: sift up from i (BubbleUp); if it did not move, sift down (PushDown(i))
  } else if (i == last) count -= 1;                      // removing the last slot
  else error 0x80070057 (E_INVALIDARG, line 0x17D)
  ```
  The decompiled code shifts the array down by one when the removed index is at the top (`i == 1` branch, for the master
  `Pop`): elements `1..count-1` move down one slot and `count--`, then the heap is re-established with `BubbleUp(1)`
  and `PushDown(1)` when needed. Both forms give a valid heap; the exact sequence affects only the order of equal keys.
- `BubbleUp(uint i)` returns the final index (`0x7FF4E0CF114`, `0x7FF4E0D12B4`):
  ```c
  while (i > 1) {
      parent = i >> 1;
      if (CompareWith(key(data[i]), key(data[parent])) != 1) break;   // child not greater: stop
      Swap(i, parent); i = parent;
  }
  return i;
  ```
- `PushDown(uint i)` (`0x7FF4E0CF164`, `0x7FF4E0CEE80`): sift down while a child is greater than the node:
  ```c
  while (2*i < count) {
      c = 2*i;
      if (c + 1 < count && key(data[c+1]) > key(data[c])) c = c + 1;     // greater child
      if (key(data[c]) <= key(data[i])) break;
      Swap(i, c); i = c;
  }
  ```
  (The pseudocode uses two CompareWith calls per level; the result is the same.)
- `Swap(uint a, uint b)` (`0x7FF4E0D1338` master, `0x7FF4E0D1E58` candidate): exchanges the two pointers; the candidate version
  also exchanges `heapIndex` (chain+0x4C) so each element knows its slot.

## Keys
- Master: `CompareWith(head(a), head(b))`, where `head(c) = c+0x00` (the first vertex of the chain).
- Candidate: `CompareWith(c.cursor.next, o.cursor.next)`, where `cursor = c+0x08`, `next = cursor+0x20`.
Both read the vertices through `CVertex::CompareWith` (CScanner.md), which is a lexicographic (y, x) comparison with the
intersection-aware cases.

## Constants
| Value | Meaning |
|-------|---------|
| 1 | empty heap (count of the sentinel only) |
| 0x80070216 | count overflow (HRESULT_FROM_WIN32 ERROR_ARITHMETIC_OVERFLOW) |
| 0x80070057 | index out of range (RemoveByIndex) |
| template arg 6 | the inline capacity parameter of the instantiation (inline storage holds 7 pointers in the scanner) |

## Relationships
- `DynArrayImpl<0>` (DynArrayImpl.md) for the storage; `CScanner::CVertex::CompareWith` (CScanner.md) for ordering.
- `CScanner` (`MoveOn`, `ProcessCandidate`, `TerminateBatch`, `InsertCandidate`, `GrabInactiveCoincidentChain`) and
  `CChainList::Insert` (CScanner.md) are the callers.

## Open questions
0. Confirmed in layer 2: the inline layout (DynArray, then T[7]) and the CScanner instances behave as the original's
   (`Diff_CTessellator`).
1. Resolved: both instances move the last element into the hole and then remove the last slot with the inlined
   `DynArray::RemoveAt(last)` (the loop that looked like a shift moves nothing: it starts at the last index; its failure path
   is line 381 = 0x17D). Then `BubbleUp(i)`, and `PushDown(i)` when it did not move. The master instance is specialized for
   `i == 1` (`Pop`). `PushDown` swaps with the left child when only it is above the node, or when both are and the left is
   above the right; else with the right child. `InsertElement` is `DynArray::Add` (lines 176/187) plus line 316.
2. The tie rule when `CompareWith` returns 0 (equal keys): BubbleUp and PushDown do not swap on equality, so equal keys keep
   their insertion-dependent order.

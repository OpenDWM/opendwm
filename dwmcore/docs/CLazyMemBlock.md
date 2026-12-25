# CLazyMemBlock

**Base:** none · **Size:** 16 bytes (pointer +0x00, DWORD size +0x08; padded).
**Source:** `export/classes/CLazyMemBlock.c` (2 functions: `Clean` `0x7FF4E0F1600`, `Reallocate` `0x7FF4E0F1634`).

## Purpose
A **lazily allocated scratch buffer**: it owns one block from the process heap, grows it on demand, and gives it
back with `Clean`. Users keep one per work item (for example a per-frame scratch area) so that the block is only
allocated when needed and freed when the user is done.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | m_ptr | the block (NULL when not allocated) |
| +0x08 | `DWORD` | m_size | the size of the block in bytes; 0 when there is no block |

## Methods
- `Clean()` (`0x7FF4E0F1600`): if `m_ptr`: `g_pProcessHeap->Free(m_ptr)` (vtable slot +0x20); `m_ptr = NULL; m_size = 0`.
- `Reallocate(uint size)` (`0x7FF4E0F1634`) returns the new pointer:
  ```c
  if (m_ptr) g_pProcessHeap->Free(m_ptr);          // vt+0x20: the old block is freed first, not resized
  p = g_pProcessHeap->Alloc(size);                 // vt+0x08
  m_ptr = p;
  m_size = p ? size : 0;
  return p;
  ```
  The old contents are not preserved: `Reallocate` is "discard and get a block of this size", not a realloc.

## Relationships
- `WPF::g_pProcessHeap` (WPF.md) for allocation (the heap's Alloc/Free slots, not `malloc`).
- Used by the scratch-buffer users in the render and geometry paths; not used by the scanner containers (those use TMemBlockBase.md).

## Open questions
1. The users of `CLazyMemBlock` are outside this group; the expected lifetime (per frame or per object) should be stated in
   the users' docs.

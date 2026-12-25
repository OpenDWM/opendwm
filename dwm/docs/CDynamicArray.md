# CDynamicArray

An array of fixed-size elements in zeroed process-heap memory, growing by 16 elements. Used through `CDynamicCountedObjectArray`; nothing uses this class directly.

**Size:** `0x20`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | `0x1000149C0` |
| `+0x08` | `SIZE_T` | `m_cbElement` | The constructor has 8 built in in the original |
| `+0x10` | `ULONG` | `m_cCount` | |
| `+0x14` | `ULONG` | `m_cCapacity` | |
| `+0x18` | `BYTE *` | `m_pbData` | Allocated by the first `Add` |

| Slot | Function |
|---|---|
| `+0x00` | Vector deleting destructor `0x100011018` |
| `+0x08` | `Add(const void *)` `0x100008FAC` |
| `+0x10` | `Remove(ULONG)` `0x1000082D0` |
| `+0x18` | `Remove(const void *)` `0x100011058` |

MSVC reverses overloaded virtuals in the vtable, so `src/CDynamicArray.h` declares `Remove(const void *)` first.

| Method | Address | Behaviour |
|---|---|---|
| `CDynamicArray(cb)` | `0x100003E10` | |
| `~CDynamicArray` | `0x10000806C` | `HeapFree`. The elements get no attention |
| `Add` | `0x100008FAC` | First call: `HeapAlloc(HEAP_ZERO_MEMORY)` of 16 elements. When full: `HeapReAlloc(HEAP_ZERO_MEMORY)` with 16 more. A failed growth only shows as `FALSE`. A failed first allocation is retried by the next `Add` |
| `Remove(index)` | `0x1000082D0` | `FALSE` when out of range. Moves the tail down and zeroes the old last element |
| `Remove(pv)` | `0x100011058` | By the element's address, checked for range and alignment |
| `Get(pv, index)` | `0x100008370` | Copies one element. `pv` is untouched on `FALSE` |
| `Iterate(callback)` | `0x10000A100` | Last to first, until the callback returns `FALSE`. The result says whether the callback ran at all, not how it ended |
| `GetCount` | `0x10000A408` | |

`CDynamicArrayCallback` has one slot, `Callback(pvElement, index)`, and no destructor. **`pvElement` is the address of the element**, not its value; see `dwm.md` §10.2.

**Kept oddities of `Remove(pv)`:**
- The upper bound is inclusive, so the address one past the last element is accepted, and it drops the last element.
- On an empty array whose buffer exists, the buffer's own address passes every check and the count underflows to `0xFFFFFFFF`. The callers in this binary use `Remove(ULONG)`, so neither case is reachable. The differential test avoids the second, because it crashes both sides.

**Differential test:** 40 seeded scripts of 300 operations, including heap failure, compare every field and element.

Open questions: none.

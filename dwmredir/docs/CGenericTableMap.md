# CGenericTableMap

**Template:** `CGenericTableMap<Key, Element>`. Wraps ntdll's `RTL_GENERIC_TABLE` (`0x48` bytes), a splay tree of elements whose first field is the key. The table owns copies of the elements, in the process heap. `src/CGenericTableMap.h`.

| Instance | Where | Element |
|---|---|---|
| `<HWND__ *, CMilWindowManager::HWND_WINDOW_CONTEXT_MAP_ENTRY>` | `CMilWindowManager` `+0x30`, and the same callbacks at `+0x78` for sprites | Key and a context reference |
| `<uint, AsyncFlushTableElement>` | `AsyncFlushQueue` `+0x00` | Id and a response |

**Object:** the table and nothing else (`0x48` bytes). The constructor and destructor are inlined:

- Constructor: `RtlInitializeGenericTable(table, compare, allocate, free, 0)`.
- Destructor: restarts `RtlEnumerateGenericTableWithoutSplaying` from null and deletes the first element, until there is none. It does not touch what an element refers to. Hex-Rays shows this loop twice in `CMilWindowManager::~CMilWindowManager` and once as `AsyncFlushQueue::~AsyncFlushQueue`: they are the destructors of members. That is why `src/CMilWindowManager.h` declares its members in that order.

**Callbacks** (static, folded across the instances):

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF71981150` | `<HWND__ *, …>::CompareTableData` | Unsigned compare of the 64-bit keys: 0 less, 1 greater, 2 equal |
| `0x7FF7198BCD0` | `<uint, …>::CompareTableData` | The same on 32 bits |
| `0x7FF719824A0` | `<HWND__ *, …>::AllocTableData` | `Alloc`. Used by all the tables |
| `0x7FF71981D28` | `<uint, …>::FreeTableData` | `Free`. Used by all the tables |

The sprite table has no callbacks of its own: an `HSPRITE` is compared as a pointer, like an `HWND`, and `src/` gives both tables one type.

Open questions: none.

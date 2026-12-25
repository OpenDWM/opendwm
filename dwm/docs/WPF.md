# WPF (process heap)

Every allocation in `dwm.exe` goes through this heap interface. `WPF::g_pProcessHeap` is built by `_WinMainStartup` before the CRT starts and destroyed after it ends.

**Bases:** `WPF::ProcessHeapImpl` implements the abstract `WPF::HeapBase` (the base's name is the sister projects', the original keeps only `ProcessHeapImpl`).
**Size:** 8 bytes, the vtable only.

| Vtable `0x100014948` | Slot | Function |
|---|---|---|
| `+0x00` | Deleting destructor | |
| `+0x08` | `Alloc(cb)` | `0x100001724`: `HeapAlloc(g_hProcessHeap, 0, cb)`, and 0 bytes becomes 1 |
| `+0x10` | `AllocClear(cb)` | `0x100003EAC`: the same, then `memset` of the requested `cb` |
| `+0x18` | `Realloc(ppv, cb)` | `0x10000FF80`: `HeapReAlloc` when `*ppv` is set, otherwise `Alloc`. `E_OUTOFMEMORY` leaves `*ppv` as it was |
| `+0x20` | `Free(pv)` | `0x100006180`: ignores null |

| Global | Address | Meaning |
|---|---|---|
| `WPF::g_pProcessHeap` | `0x10001A210` | The 8-byte object |
| `g_hProcessHeap` | `0x10001A228` | `GetProcessHeap()` |

| Function | Address | Behaviour |
|---|---|---|
| `AvCreateProcessHeap` | `0x10000435C` | Stores the heap, allocates the object directly with `HeapAlloc`, sets the vtable. `E_OUTOFMEMORY` when that fails, which ends the process with exit code 0 (`Globals.md` §1) |
| `AvDestroyProcessHeap` | `0x10000FF2C` | Destructor through slot 0 with flag 0, `HeapFree`, clears both globals. Always `S_OK` |
| `WPF::HrAlloc(unused, cb, ppv)` | `0x10000582C` | `E_INVALIDARG` for a null `ppv` or `cb` 0, `E_OUTOFMEMORY` with `*ppv` null |

Classes with virtual destructors free through this heap: `DECLARE_PROCESS_HEAP_DELETE` in `src/WPF.h` reproduces the original's `~X()` then `g_pProcessHeap->Free(this)`. Plain `new` would reach `msvcrt.dll`'s heap.

Used directly, past the interface, by `CDynamicArray` (`HeapAlloc`, `HeapReAlloc` and `HeapFree` with `g_hProcessHeap`, for the zeroing flag) and a few ghost classes.

Open questions: none.

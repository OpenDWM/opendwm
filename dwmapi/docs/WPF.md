# WPF (ProcessHeapImpl, HeapBase)

The process heap every allocation of `dwmapi.dll` goes through (avalonutil's). `src/WPF.cpp` (layer 2), copied from `../dwm/src/WPF.cpp`;
this binary's functions are the same code. Globals: `WPF::g_pProcessHeap` (`0x7FF70F6E198`), `g_hProcessHeap` (`0x7FF70F6E1A0`).

**`WPF::ProcessHeapImpl`**: 8 bytes, the vtable only. Derives from the abstract `WPF::HeapBase`.

| Slot | Method | Address | Behaviour |
|---|---|---|---|
| `+0x00` | deleting destructor | `0x7FF70F63FCC` (`HeapBase`'s) | Frees through `g_pProcessHeap->Free` when flag 1; `AvDestroyProcessHeap` passes 0 |
| `+0x08` | `Alloc(cb)` | `0x7FF70F61318` | `HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1)` |
| `+0x10` | `AllocClear(cb)` | `0x7FF70F69800` | The same, then `memset(pv, 0, cb)` (a zero-byte request stays uncleared) |
| `+0x18` | `Realloc(&pv, cb)` | `0x7FF70F69854` | `HeapReAlloc` of an existing block (failure keeps it, `E_OUTOFMEMORY`), else `Alloc` (failure stores NULL) |
| `+0x20` | `Free(pv)` | `0x7FF70F612EC` | `HeapFree` when non-null |

| Function | Address | Behaviour |
|---|---|---|
| `AvCreateProcessHeap` | `0x7FF70F61CF0` | `g_hProcessHeap = GetProcessHeap()`; the 8-byte object from `HeapAlloc`, its vtable set. `E_OUTOFMEMORY` if the allocation fails (the entry point then fails the attach) |
| `AvDestroyProcessHeap` | `0x7FF70F63FF8` | Slot 0 with flag 0, `HeapFree` of the object, both globals cleared |

`_DllMainStartup` creates the heap before the CRT (static constructors) and destroys it after the CRT's detach (`Globals.md` §1.2). The
deleting destructors of `CPortClient` (`0x7FF70F69D5C`) and `CPortClientRefCounted` (`0x7FF70F62620`) free through `Free`
(`DECLARE_PROCESS_HEAP_DELETE`). `Diff_ProcessHeap` runs every method on both sides' heap objects.

Open questions: none.

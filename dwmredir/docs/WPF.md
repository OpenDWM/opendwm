# WPF

Namespace `WPF`: the process heap behind every allocation of dwmredir. The name is a leftover: the code is the shared Avalon utility library. Same design as `../dwm/docs/WPF.md`; everything here was checked against this binary.

**Size of `ProcessHeapImpl`:** 8 bytes, the vtable only. There is one, allocated from the Windows process heap by `AvCreateProcessHeap`, and `WPF::g_pProcessHeap` (`0x7FF7199C0A0`) points to it. The handle is in `g_hProcessHeap` (`0x7FF7199C0B0`). `src/WPF.h`.

| Slot | Function | Behaviour |
|---|---|---|
| `+0x00` | `HeapBase` scalar deleting destructor `0x7FF71995D30` | Resets the vptr to `HeapBase`'s. `AvDestroyProcessHeap` calls it with flag 0 |
| `+0x08` | `Alloc` `0x7FF71981CA0` | `HeapAlloc`, flags 0. A size of 0 asks for 1 byte |
| `+0x10` | `AllocClear` `0x7FF719824F8` | The same, then `memset` of the size asked for |
| `+0x18` | `Realloc(void **, cb)` `0x7FF719847B4` | `HeapReAlloc`, or `Alloc` when `*ppv` is null. On a failed reallocation `*ppv` keeps the old block; on a failed allocation it stays null. `E_OUTOFMEMORY` |
| `+0x20` | `Free` `0x7FF71981D00` | `HeapFree`; ignores null |

`WPF::HeapBase::vftable` is `0x7FF71999328`, `WPF::ProcessHeapImpl::vftable` `0x7FF71997898`.

`WPF::HrAlloc(unused, cb, void **)` `0x7FF7198521C`: `E_INVALIDARG` for a null output or a size of 0, otherwise `Alloc`, and `E_OUTOFMEMORY` with `*ppv` null.

`FreeHeap(void *)` `0x7FF71981D80` is a free function that calls `Free`.

**Lifetime:** `AvCreateProcessHeap` `0x7FF71987108` runs in `_DllMainStartup` before the CRT and `AvDestroyProcessHeap` `0x7FF71995D68` after it (`Globals.md` §1). A process-termination detach destroys nothing.

Open questions: none.

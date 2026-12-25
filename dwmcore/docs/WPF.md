# WPF (namespace) and WPF::ProcessHeapImpl

**Base:** `WPF::HeapBase` (abstract heap interface; the vtable's slot 0 is its scalar deleting dtor) · **Implements:** the
process heap (`WPF::ProcessHeapImpl`, vtable `0x7FF4E175FA8`) · **Size:** not determined (the singleton is a static object;
its size is the vtable-only class `ProcessHeapImpl`, no data members besides `g_hProcessHeap`) ·
**Source:** `export/classes/WPF.c` (3 functions, 65 lines) and `export/classes/WPF__ProcessHeapImpl.c` (4 functions, 49 lines)

## Purpose
dwmcore allocates everything through one process-heap object, `WPF::g_pProcessHeap` (`.data` at `0x7FF4E189120`, a
`WPF::ProcessHeapImpl *`), which wraps the process heap `g_hProcessHeap` (`0x7FF4E189138`, `GetProcessHeap()` at DLL
startup). The free functions `WPF::HrAlloc`, `WPF::HrMalloc`, `WPF::HrMallocClear` are the error-returning wrappers
every class uses. Other code calls the vtable directly, e.g. `(*(heap->vtbl + 8))(heap, size)` in
`CComposition::Target_CaptureBits`, `CMilChannel::Create` uses `+16` (AllocClear) for the 288-byte channel.

Rule for re-implementation (`brief.md`): allocate through these wrappers, never plain `new`/`delete` (the original does
not use CRT heap calls for these objects, and `msvcrt`'s `free` must not be mixed with `HeapFree`).

## Vtable (`WPF::ProcessHeapImpl::vftable`, `0x7FF4E175FA8`)

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | 0x7FF4E154E90 | `WPF::HeapBase::scalar deleting destructor(uint)` |
| 1 | +0x08 | 0x7FF4E0B1910 | `Alloc(SIZE_T)` |
| 2 | +0x10 | 0x7FF4E0D9C1C | `AllocClear(SIZE_T)` |
| 3 | +0x18 | 0x7FF4E0DB50C | `Realloc(void **, SIZE_T)` |
| 4 | +0x20 | 0x7FF4E0B10B0 | `Free(void *)` |

## Methods

**0x7FF4E0B1910 `ProcessHeapImpl::Alloc(size)`**: `if (size == 0) size = 1`; `HeapAlloc(g_hProcessHeap, 0, size)`. Returns NULL on failure.

**0x7FF4E0D9C1C `ProcessHeapImpl::AllocClear(size)`**: same, then zero-fills `size` bytes (the original zeroes the requested
`a2`, not the rounded `v2`; for `size == 0` this writes nothing).

**0x7FF4E0DB50C `ProcessHeapImpl::Realloc(void **p, size)`**: if `*p` is non-NULL `HeapReAlloc(g_hProcessHeap, 0, *p, size)`, else
`Alloc(size)`; stores the new pointer in `*p`. Returns 0 (S_OK) or `2147942414` = `0x8007000E` (`E_OUTOFMEMORY`) when the
allocation fails. (On failure the old block is kept.)

**0x7FF4E0B10B0 `ProcessHeapImpl::Free(p)`**: `if (p) HeapFree(g_hProcessHeap, 0, p)`.

**0x7FF4E0C7E6C `WPF::HrAlloc(size, void **pOut, ...)`**: requires `pOut != NULL` and `size != 0` (else `0x80070057`
`E_INVALIDARG`, `-2147024809`). Calls heap slot 1 (`Alloc`) with `size`, stores the result in `*pOut`; NULL gives
`0x8007000E` (`E_OUTOFMEMORY`, `-2147024882`). Used in: `CMilChannel::PostMessageToChannel` (80-byte node),
`CTransportCmdPacker::AllocateNotification` (76 + extra), `CTransportCmdPacker::PackBatch`, `CComposition::Partition_VariablePayload`
(4096 bytes), `CMilConnection::PostMessageToClient` (reply data). The 4th argument of the pseudocode is unused.

**0x7FF4E0DAEFC `WPF::HrMalloc(count, elemSize, void **pOut)`** (pseudocode arguments `(this, a2, a3, a4)` = `(_, count, size, out)`): requires
`out`, `size`, `count` non-zero and `count < MAX / size` (else `E_INVALIDARG`); allocates `count * size` through slot 1.

**0x7FF4E154F14 `WPF::HrMallocClear(count, void **pOut)`**: requires `count` non-zero and `count * 88` not overflowing (`0x58` = 88
bytes per element); allocates `88 * count` through slot 2 (zeroed). The 88-byte element is a guess (WPF's `DynArray`
or handle-entry size; check the caller).

## Constants
- `g_hProcessHeap` (`0x7FF4E189138`) — the process heap handle.
- `WPF::g_pProcessHeap` (`0x7FF4E189120`) — the heap object pointer.
- HRESULTs: `E_INVALIDARG` `0x80070057`, `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Used by every class that allocates: `CMilChannel`, `CMilConnection`, `CComposition`, `CPresentHistory`, `ResponseItem`
  family, `CTransportCmdPacker`, `CMilDataStreamWriter` (`AllocHeap`/`GpFree` pair: `AllocHeap(n)` is an alias of slot 1 and `GpFree`
  of slot 4 for these buffers; both are used side by side in the pseudocode).
- `GpFree(p)` is the free helper used everywhere (`_global`, see `Globals.md`).

## Open questions
1. The `HrMallocClear` element size (88 bytes) — find the caller that uses `HrMallocClear` and its element struct.
2. `AllocHeap` vs `WPF::HrAlloc`: both appear with the same heap; check whether `AllocHeap` (`_global`) is a plain wrapper
   (group 1 owns it).

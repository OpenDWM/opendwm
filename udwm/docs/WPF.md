# WPF (namespace), WPF::HeapBase, WPF::ProcessHeapImpl

**WPF:** namespace (no instances). Provides the process-wide heap pointer `WPF::g_pProcessHeap` and the `HrAlloc`/`HrMalloc` helpers.
**WPF::HeapBase:** abstract heap interface. Vtable `WPF::HeapBase::vftable` @ `0x7FF72FE49C0`.
**WPF::ProcessHeapImpl:** concrete heap, derives `WPF::HeapBase`. Vtable `WPF::ProcessHeapImpl::vftable` @ `0x7FF72FE2860`. **Size:** 8 bytes (vptr only). Allocated with `HeapAlloc` in `AvCreateProcessHeap`.
**Source:** `../shared/dll/udwm/export/classes/WPF.c` (2 functions), `../shared/dll/udwm/export/classes/WPF__ProcessHeapImpl.c` (4 virtual methods); the heap glue (`AvCreateProcessHeap`, `AvDestroyProcessHeap`, `GpMalloc`, `GpFree`) is in `_global.c` and summarised below.

## Purpose
Every udwm allocation goes through one polymorphic heap object, `*WPF::g_pProcessHeap`, which is a thin wrapper over the **process default heap** (`GetProcessHeap()`, shared with `dwm.exe`). Objects, arrays (`DynArrayImpl`), command buffers and temporary RGNDATA buffers all use the vtable; the indirection exists so that a different heap could be substituted (the interface has four pure virtuals). No code in this DLL allocates with `new`/`malloc` on its own paths except the CRT's `atexit` table (`malloc(0x100)` in `pre_c_init`).

Object construction pattern (used by `CResource::Create`, `CTimeline`, `CDrawMesh2DInstruction::Create`, etc.):
```c
p = (T*)g_pProcessHeap->AllocClear(sizeof(T));   // vtable +0x10, zeroed
if (p) T::T(p) else E_OUTOFMEMORY;
...
destructor with flags&1:  g_pProcessHeap->Free(p);  // vtable +0x20
```

## Field layout
### WPF::ProcessHeapImpl (8 bytes)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `WPF::ProcessHeapImpl::vftable` (`0x7FF72FE2860`) |

The object has no data members. The process heap handle is the global `g_hProcessHeap` (`0x7FF72FE90F8`, `HANDLE`).

### Globals
| Address | Name | Type | Notes |
|---------|------|------|-------|
| `0x7FF72FE90C8` | `WPF::g_pProcessHeap` | `WPF::HeapBase*` (pointing at a ProcessHeapImpl) | set in `AvCreateProcessHeap`, cleared in `AvDestroyProcessHeap` |
| `0x7FF72FE90F8` | `g_hProcessHeap` | `HANDLE` | `GetProcessHeap()`; read by every `ProcessHeapImpl` method |

## Vtable
### `WPF::HeapBase::vftable` (0x7FF72FE49C0)
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FDEB2C` | `virtual HeapBase::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | `0x7FF72FE0944` | `_purecall` (pure: Alloc) |
| 2 | +0x10 | `0x7FF72FE0944` | `_purecall` (pure: AllocClear) |
| 3 | +0x18 | `0x7FF72FE0944` | `_purecall` (pure: Realloc) |
| 4 | +0x20 | `0x7FF72FE0944` | `_purecall` (pure: Free) |

### `WPF::ProcessHeapImpl::vftable` (0x7FF72FE2860)
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FDEB2C` | `HeapBase::scalar deleting destructor` (shared code; resets vptr to HeapBase, frees the 8-byte block if flag bit 0) |
| 1 | +0x08 | `0x7FF72FA2484` | `virtual ProcessHeapImpl::Alloc(unsigned __int64)` → `LPVOID` |
| 2 | +0x10 | `0x7FF72FA205C` | `virtual ProcessHeapImpl::AllocClear(unsigned __int64)` → `void*` |
| 3 | +0x18 | `0x7FF72FA7368` | `virtual ProcessHeapImpl::Realloc(void**, unsigned __int64)` → `__int64` (HRESULT-like) |
| 4 | +0x20 | `0x7FF72FA2168` | `virtual ProcessHeapImpl::Free(void*)` |

Call convention used throughout: `((fn)(*(QWORD*)g_pProcessHeap + slot))(g_pProcessHeap, args...)`. Slot numbers are byte offsets: `+0x08` Alloc, `+0x10` AllocClear, `+0x18` Realloc, `+0x20` Free.

## Methods

### `WPF::HeapBase::\`scalar deleting destructor'(uint)` — 0x7FF72FDEB2C
```c
this->vptr = WPF::HeapBase::vftable;                  // 0x7FF72FE49C0
if (flags & 1) WPF::g_pProcessHeap->Free(this);       // vtable +0x20 of the global heap
return this;
```

### `LPVOID ProcessHeapImpl::Alloc(SIZE_T cb)` — 0x7FF72FA2484
```c
if (cb == 0) cb = 1;
return HeapAlloc(g_hProcessHeap, 0, cb);      // not zeroed
```

### `void* ProcessHeapImpl::AllocClear(SIZE_T cb)` — 0x7FF72FA205C
```c
SIZE_T n = cb ? cb : 1;
void *p = HeapAlloc(g_hProcessHeap, 0, n);
if (p) memset(p, 0, cb);                      // zeroes the REQUESTED size (0 when cb == 0)
return p;
```

### `__int64 ProcessHeapImpl::Realloc(void** pp, SIZE_T cb)` — 0x7FF72FA7368
```c
if (*pp) {
    void *q = HeapReAlloc(g_hProcessHeap, 0, *pp, cb);
    if (q) { *pp = q; return 0; }                      // on failure *pp keeps the old block
} else {
    void *q = this->Alloc(cb);                         // same as Alloc, via the object's own vtable
    *pp = q;
    if (q) return 0;
}
return 0x8007000E;                                     // E_OUTOFMEMORY (returned as a positive 64-bit value)
```
Note: when `*pp` is NULL and allocation fails, `*pp` is set to NULL (the same as before).

### `void ProcessHeapImpl::Free(void* p)` — 0x7FF72FA2168
```c
if (p) HeapFree(g_hProcessHeap, 0, p);
```

### `static HRESULT WPF::HrAlloc(__int64 unused, SIZE_T cb, void** ppv)` — 0x7FF72FA2560
Mangled `?HrAlloc@WPF@@YAJ_J_KPEAPEAX@Z`. The first argument is unused in the body (callers pass 0). The pseudocode's first parameter is the implicit `this`.
```c
if (ppv && cb) {
    void *p = g_pProcessHeap->Alloc(cb);            // vtable +0x08, not zeroed
    *ppv = p;
    if (!p) return 0x8007000E;                      // E_OUTOFMEMORY
    return 0;
}
return 0x80070057;                                  // E_INVALIDARG
```
Callers: `DynArrayImpl::Grow` (`WPF::HrAlloc(0, bytes, &buf)`).

### `static HRESULT WPF::HrMalloc(__int64 unused, SIZE_T elemSize, SIZE_T count, void** ppv)` — 0x7FF72FDEBBC
Mangled `?HrMalloc@WPF@@YAJ_J_K1PEAPEAX@Z`. The body ignores `elemSize` and allocates **8 bytes per element** (pointer-sized); every caller passes 8 for `elemSize`.
```c
if (ppv && count && (0xFFFFFFFFFFFFFFFFull / count) > 8) {     // count*8 cannot overflow
    void *p = g_pProcessHeap->Alloc(8 * count);                 // vtable +0x08, not zeroed
    *ppv = p;
    if (!p) return 0x8007000E;
    return 0;
}
return 0x80070057;                                               // E_INVALIDARG
```
Caller: `DynArrayImpl::DetachData` (`WPF::HrMalloc(0, 8, capacity, &p)`).

### `static void* GpMalloc(__int64 unused, SIZE_T cb)` and `static void GpFree(void*)` (`_global.c`, 0x7FF72FA8F40 / 0x7FF72FA8F54)
Thin wrappers: `GpMalloc(_, cb) = g_pProcessHeap->Alloc(cb)` (vtable +0x08), `GpFree(p) = g_pProcessHeap->Free(p)` (vtable +0x20). Used by `ResourceHelper::CreateGeometryFromHRGN` and `CMeshImage` for `GetRegionData` buffers.

### `__int64 AvCreateProcessHeap(void)` — `_global.c` 0x7FF72FBA240
```c
g_hProcessHeap = GetProcessHeap();
ProcessHeapImpl *p = (ProcessHeapImpl*)HeapAlloc(g_hProcessHeap, 0, 8);
WPF::g_pProcessHeap = p;
if (!p) return 0x8007000E;
p->vptr = WPF::ProcessHeapImpl::vftable;
return 0;
```
Called from `DllMainStartup` on `DLL_PROCESS_ATTACH` before the CRT starts (so before any allocation through the vtable). `GetProcessHeap()` failure is not checked.

### `__int64 AvDestroyProcessHeap(void)` — `_global.c` 0x7FF72FDEB70
```c
if (WPF::g_pProcessHeap) {
    (*(void(***)(void*, int))WPF::g_pProcessHeap)[0](WPF::g_pProcessHeap, 0);   // scalar deleting dtor, flags 0: no free
    HeapFree(g_hProcessHeap, 0, WPF::g_pProcessHeap);
    WPF::g_pProcessHeap = 0;
    g_hProcessHeap = 0;
}
return 0;
```
Called from `DllMainStartup` on `DLL_PROCESS_DETACH` after the CRT's detach path (after `atexit` handlers have run).

## Constants, strings, registry values, messages
- HRESULTs: `0x8007000E` (E_OUTOFMEMORY, `2147942414` when returned as unsigned/positive), `0x80070057` (E_INVALIDARG).
- No strings or registry keys in these functions.
- `_purecall_0` (0x7FF72FE0944) is the CRT's pure-virtual handler; `HeapBase` slots 1..4 point at it.

## Relationships
- **Users:** every class that allocates an object (`CResource`, `CTimeline`, `CBitmapSource`, `CDrawMesh2DInstruction` ...), every `DynArrayImpl` growth, `ResourceHelper` and `CMeshImage` (region buffers), `CDesktopManager`, glyph and text caches. See individual docs.
- **Initialised by:** `DllMainStartup` → `AvCreateProcessHeap` (attach) and `AvDestroyProcessHeap` (detach).
- **Imports used:** `GetProcessHeap`, `HeapAlloc`, `HeapReAlloc`, `HeapFree`, `memset`, `memcpy`.

## Re-implementation notes
- Keep the interface shape: an abstract `HeapBase` with four pure virtuals in the order Alloc, AllocClear, Realloc, Free at byte offsets +0x08..+0x20, and a scalar deleting destructor at +0x00. Only udwm's own code calls these slots (dwmcore/dwm.exe do not see this object), so the layout is internal, but keeping the order makes diffing against the original easier.
- `AllocClear(0)` must not return NULL (it allocates 1 byte); `Alloc(0)` likewise. `Realloc` must leave `*pp` unchanged on failure.
- `HrAlloc` / `HrMalloc` must set `*ppv = NULL` on failure, and return the exact HRESULTs above.
- `AvCreateProcessHeap` must run before any `CRT`-initialised static constructor; `AvDestroyProcessHeap` must run after the CRT's atexit table is drained.
- All memory is process-heap memory shared with dwm.exe; never free with `free`/`delete`.

## Open questions
None open.

Resolved:
- ~~`HrMalloc` elemSize~~ confirmed (asm 0x7FF72FDEBBC): the size is `count << 3`, overflow-checked as `0xFFFFFFFFFFFFFFFF / count > 8`; `rcx`/`rdx` are never read. Returns `E_INVALIDARG` for a NULL out pointer, zero count or overflow, and `E_OUTOFMEMORY` if the allocation fails.
- ~~`Realloc`'s return type~~ resolved: it is `HRESULT`. The mangled name `?Realloc@ProcessHeapImpl@WPF@@UEAAJPEAPEAX_K@Z` returns `J` (`long`), the body only sets `eax` (`xor eax, eax` / `mov eax, 8007000Eh`), and both callers in `DynArrayImpl` test `eax` (0x7FF72FD04D3, 0x7FF72FB18A2). Hex-Rays' `__int64` was a guess.
- ~~`AvDestroyProcessHeap`'s deleting-destructor call~~ resolved: with flags 0 the scalar deleting destructor only runs the destructor, which just resets the vptr to `HeapBase`'s (the heap object is a static, never freed). Calling the destructor directly, or doing nothing, behaves the same.

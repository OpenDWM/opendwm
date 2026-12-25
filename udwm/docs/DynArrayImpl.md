# DynArrayImpl (template family `DynArrayImpl<N>`)

**Base:** none · **Implements:** none · **Size:** 0x20 bytes per object (observed: 4 consecutive 0x20-byte arrays in `Mesh2D`, `v28[3]`+count layout in `CMeshImage`; heap-allocated 32-byte objects in `CMeshImage` at `this+0x50` via `AllocClear`/`Alloc(32)`)
**Source:** `../shared/dll/udwm/export/classes/DynArrayImpl.c` (7 functions, all `DynArrayImpl<0>`)

Template family note: the only instantiation in the binary is `DynArrayImpl<0>` (mangled `?$DynArrayImpl@$0A@@`), i.e. an integer template argument of 0. The element type is **not** part of the template: the element size is a runtime argument of each method. Typed wrappers exist in the program (`globals.txt` shows `class DynArray<struct CTopLevelWindow::WindowFrame *,0>` for `CTopLevelWindow::s_rgpwfWindowFrames`).

## Purpose
A growable array of fixed-size elements, with optional inline storage (the constructor's buffer), heap growth through the process heap (`WPF::g_pProcessHeap`, see `WPF.md`), and a "detach" operation. Used by udwm for per-window frames, mesh vertex/index lists (`Mesh2D`), iconic-bitmap registries, glyph and button lists, live-preview animation lists, and Flip3D tables.

Every call site in the project passes a NULL inline buffer and inline capacity 0 (see Open questions). The effective behaviour is therefore "heap only": `m_pData` starts NULL, `m_pInline` = NULL, and `ShrinkToSize` moves an empty array back to the (NULL) inline pointer.

## Field layout (per object, byte offsets)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | m_pData | current element buffer (heap block, or `m_pInline`) |
| +0x08 | `void*` | m_pInline | inline buffer given to the ctor (NULL everywhere in this build) |
| +0x10 | `UINT` | m_cInline | inline capacity in elements (ctor third argument; 0 everywhere) |
| +0x14 | `UINT` | m_cCapacity | current capacity in elements (= m_cInline while on the inline buffer) |
| +0x18 | `UINT` | m_cCount | number of elements in use |
| +0x1C | 4 bytes | (padding) | |

Element size is **not stored**. It is passed to `ShrinkToSize`, `Grow`, `AddMultiple`, `AddMultipleAndSet`, `DetachData`, and must be the same across calls.

Mesh2D layout check: `Mesh2D::Reset` writes counts at `this+0x18`, `+0x38`, `+0x58`, `+0x78`, confirming count at +0x18 of each 0x20-byte array.

## Vtable
None.

## Methods

### `DynArrayImpl<0>::DynArrayImpl<0>(void* pInline, UINT cInline, ...)` — 0x7FF72FA20B0
```c
this->m_cCount = 0;                 // +0x18
this->m_pData   = pInline;          // +0x00
this->m_pInline = pInline;          // +0x08
this->m_cInline = cInline;          // +0x10
this->m_cCapacity = cInline;        // +0x14
```
The mangled name has three `UINT` arguments after the pointer, but the body reads only the second `UINT` (the pseudocode's `a3`). Call sites pass 3 or 5 arguments; see Open questions.

### `DynArrayImpl<0>::~DynArrayImpl<0>(void)` — 0x7FF72FA2190
```c
if (this->m_pData != this->m_pInline) {
    WPF::g_pProcessHeap->Free(this->m_pData);     // vtable +0x20 (pseudocode omits the pointer argument)
    this->m_pData = NULL;
}
// count and capacity are NOT reset; element destructors are NOT run
```

### `HRESULT DynArrayImpl<0>::Grow(UINT elemSize, UINT cAdd, int unused)` — 0x7FF72FA2430
Ensures room for `cAdd` more elements. Does not change `m_cCount`.
```c
UINT cnt = this->m_cCount;   UINT cap = this->m_cCapacity;
UINT need = cnt + cAdd;
if (need < cnt) { Stack(E_ARITH_OVERFLOW, 228); return E_ARITH_OVERFLOW; }       // 0x80070216
if (need > cap) {
    UINT64 bytes = (UINT64)elemSize * need;
    if (bytes > 0xFFFFFFFF) { hr = E_ARITH_OVERFLOW; Stack(hr, 237); return hr; }
    // growth policy
    UINT inc = (cap > 16 ? cap : 16);      // start at 16, or the current capacity if larger
    if (inc >= 8092) inc = 8092;          // 0x1F9C: per-step growth limit
    if (need - cap > inc) inc = need - cap;
    UINT newCap = cap + inc;
    UINT bytesNew = elemSize * newCap;
    if (newCap < cap || bytesNew > 0xFFFFFFFF) { newCap = need; bytesNew = (UINT)bytes; }   // fallback: exact
    if (newCap > 0xFFFFFFFF / elemSize) { Stack(E_ARITH_OVERFLOW, 263); return E_ARITH_OVERFLOW; }
    void *newData;
    if (this->m_pData == this->m_pInline) {            // currently inline / empty: allocate fresh
        hr = WPF::HrAlloc(0, bytesNew, &newData);     // E_OUTOFMEMORY -> Stack(hr, 270)
        if (hr < 0) { Stack(hr, 270); return hr; }
        if (cnt) memcpy(newData, this->m_pData, elemSize * cnt);
    } else {                                            // heap block: realloc
        newData = this->m_pData;
        hr = g_pProcessHeap->Realloc(&newData, bytesNew);   // vtable +0x18; newData unchanged on failure
        if (hr < 0) { Stack(hr, 295); return hr; }
    }
    this->m_cCapacity = newCap;     // +0x14
    this->m_pData     = newData;    // +0x00
}
return S_OK;
```
Growth sequence (cap = current capacity, need = count + cAdd): first allocation holds `max(16, need)`; afterwards `cap + max(min(max(cap,16), 8092), need - cap)`. So capacities grow geometrically until 8092 elements, then in 8092-element steps.

`Stack(hr, line)` = `DoStackCapture(hr, line)` (see `Globals.md`).

### `HRESULT DynArrayImpl<0>::AddMultipleAndSet(UINT elemSize, UINT cAdd, const void* src)` — 0x7FF72FA25B0
```c
hr = Grow(elemSize, cAdd, 0);
if (hr >= 0) {
    memcpy(this->m_pData + elemSize * this->m_cCount, src, elemSize * cAdd);
    this->m_cCount += cAdd;
}
return hr;
```

### `HRESULT DynArrayImpl<0>::AddMultiple(UINT elemSize, int cAdd, void** ppNew)` — 0x7FF72FA3000
```c
hr = Grow(elemSize, cAdd, ...);
if (hr < 0) { Stack(hr, 0x195 /*405*/); return hr; }
if (ppNew) *ppNew = this->m_pData + elemSize * this->m_cCount;     // first new slot, uninitialised
this->m_cCount += cAdd;
return S_OK;
```
Note the count is bumped even if `ppNew` is NULL.

### `HRESULT DynArrayImpl<0>::ShrinkToSize(UINT elemSize)` — 0x7FF72FA1010
Note: the argument is the **element size**, not a count. The function shrinks the capacity to the current count (or moves back to inline storage) and is used by `Mesh2D::Reset` with sizes 12, 16, 4, 4.
```c
if (this->m_pData == this->m_pInline) return elemSize;                 // nothing to do (result value is unused)
UINT64 bytes = (UINT64)elemSize * this->m_cCount;
if (bytes > 0xFFFFFFFF) return 0xFFFFFFFF;                             // no change
if (this->m_cCount <= this->m_cInline) {                                // fits inline
    memcpy(this->m_pInline, this->m_pData, (UINT)bytes);
    g_pProcessHeap->Free(this->m_pData);                                // vtable +0x20
    this->m_pData = this->m_pInline;
    this->m_cCapacity = this->m_cInline;
} else {
    void *p = this->m_pData;
    hr = g_pProcessHeap->Realloc(&p, (UINT)bytes);                    // vtable +0x18
    if (hr < 0) return hr;                                             // state unchanged
    this->m_pData = p;
    this->m_cCapacity = this->m_cCount;
}
```
With `m_cCount == 0` (all `Reset` calls) this frees the heap block and leaves the array empty on the inline pointer, with capacity = m_cInline (0 here). Note the pseudocode writes `*(_DWORD*)(a1+20) = result` at the end; the "result" is `m_cInline` (inline path) or `m_cCount` (realloc path).

### `HRESULT DynArrayImpl<0>::DetachData(UINT elemSize, void** ppOut)` — 0x7FF72FDF4CC
Transfers the element buffer to the caller as a heap block of **8-byte** entries (the body uses the literal 8, not `elemSize`; every caller passes 8).
```c
void *p = this->m_pData;
if (this->m_pData == this->m_pInline) {                 // inline: must allocate a heap copy
    hr = WPF::HrMalloc(0, 8, this->m_cCapacity, &p);    // allocates 8 * capacity bytes (uses Alloc, not zeroed)
    if (hr < 0) { *ppOut = NULL; return hr; }
    if (this->m_cCount) memcpy(p, this->m_pData, 8 * this->m_cCount);
}
this->m_pData = NULL;  this->m_cCapacity = 0;  this->m_cCount = 0;
*ppOut = p;
return S_OK;
```
Important: for a heap-backed array the heap block is returned as-is (no copy). Only reachable with `CDesktopManager` (`this+0x2F8`, `DetachData((char*)this+760, 8, &v17)`, `CDesktopManager.c:2515`).

## Constants, strings, registry values, messages
- HRESULTs: `0x80070216` (`ERROR_ARITHMETIC_OVERFLOW`, `-2147024362`) for overflow of count, bytes or capacity; `E_OUTOFMEMORY` from `HrAlloc` / `Realloc`.
- `DoStackCapture` line numbers in this file: 228 (count overflow), 237 (byte overflow), 263 (capacity overflow), 270 (alloc failure), 295 (realloc failure), 405 (AddMultiple failure).
- Growth constants: 16 (minimum capacity), 8092 (0x1F9C, per-step growth limit).
- `WPF::HrAlloc(0, cb, &p)` and `WPF::HrMalloc(0, 8, count, &p)` (see `WPF.md`).

## Relationships
- **Mesh2D**: four DynArrays at `Mesh2D+0x00/0x20/0x40/0x60` with element sizes 12, 16, 4, 4 (use is in `Mesh2D.md`; the meaning of each array is a guess). `CMeshImage::AppendMesh` (`CMeshImage.c:581-706`) adds 4 elements of 12 bytes to `+0x00`, 4 of 16 bytes to `+0x20`, 1 DWORD to `+0x40` and 4 DWORDs to `+0x60`.
- **Static members** initialised with the ctor and registered with `atexit` for the dtor: `CWindowIconic::s_rgpBitmapPendingImages` (`_dynamic_initializer_for__CWindowIconic.c`), `CTopLevelWindow::s_rgpwfWindowFrames` (`_dynamic_initializer_for__CTopLevelWindow.c`).
- **Embedded members** (DynArray stored inside the owner object): `CButton` (`this+288`, `this+320`), `CLivePreview` (`this+232`, `+264`, `+296`), `CMesh2DVisual` (`this+224`), `CIconicBitmapRegistry` (`this+16`, `this+48`), `CGlyphCache` (`this+8`), `CFlip3D` (locals `v44`, `v47`), `CDesktopManager` (`this+760`, the `DetachData` user), `CMeshImage` (locals for `Mesh2D`).
- **Heap-allocated DynArray** (32 bytes from `g_pProcessHeap->Alloc(32)`, pointer stored at `CMeshImage+0x50`): the per-mesh vertex list with 16-byte elements (`CMeshImage.c:1040-1063`).
- Uses `WPF::g_pProcessHeap` vtable slots +0x18 (Realloc), +0x20 (Free); `WPF::HrAlloc`, `WPF::HrMalloc`; `DoStackCapture`.

## Re-implementation notes
- Keep the 0x20 layout: `void* data @0x00`, `void* inl @0x08`, `UINT inlCap @0x10`, `UINT cap @0x14`, `UINT count @0x18`. `static_assert(sizeof == 0x20)`, offsets as above. `Mesh2D` depends on the stride being 0x20.
- Implement as a non-template class with `elemSize` passed to each method, or as a template on the element type if preferred; the element size must produce the same byte counts (`elemSize * count`), which are checked against 32-bit overflow.
- Grow must keep the old buffer on failure (the realloc and alloc failure paths return without changing `m_pData`/`m_cCapacity`).
- `ShrinkToSize` is the only way capacity is ever reduced; `Reset`-style code relies on it freeing memory when count is 0.
- Heap: use the process heap through `WPF::g_pProcessHeap` (see `WPF.md`) so that `Realloc` semantics (old block valid on failure, `HeapReAlloc`) carry over.
- `DetachData` returns memory allocated with `Alloc`(not zeroed) and sized `8*capacity`; the caller frees it with `WPF::g_pProcessHeap->Free`.

## Open questions
None open.

Resolved:
- ~~Ctor arity~~ resolved (asm 0x7FF72FA20B0): the ctor stores `rdx` (inline buffer) into `+0x00` and `+0x08`, `r8d` (inline capacity) into `+0x10` and `+0x14`, and zeroes `+0x18`. The 4th (`r9d`) and stack arguments are never read, so the layout table is complete. The extra caller values are unused template parameters (probably element size and growth policy in the `DynArray<T>` wrapper).
- ~~`Grow`'s third parameter~~ resolved: the mangled name is `Grow(uint, uint, int)` (`?Grow@?$DynArrayImpl@$0A@@@IEAAJIIH@Z`), and the `int` in `r9d` is overwritten with the capacity (`mov r9d, [rcx+14h]`, 0x7FF72FA245D) before it is read. Every caller passes 0; an LTCG-specialized parameter.
- ~~`DetachData` elemSize~~ confirmed (asm 0x7FF72FDF4CC): literal 8. If the data is still the inline buffer, it `HrMalloc`s `capacity` elements and copies `count*8` bytes (on failure `*out = NULL` and the array is left alone); then `*out = data`, and `data`, `capacity` and `count` are zeroed.
- ~~`ShrinkToSize` return~~ resolved: it returns `void` (mangled `XI`; the `eax` contents are leftovers). If the data is on the heap and `count*elemSize` fits in 32 bits: when `count <= inline capacity`, copy back to the inline buffer, free the heap block and set capacity = inline capacity; otherwise reallocate to exactly `count` elements (0x7FF72FD04B9 path).
- ~~Division by zero for `elemSize == 0`~~ not reachable: `Grow` computes `0xFFFFFFFF / elemSize`, and every caller passes a non-zero constant element size (4 to 0x88 bytes).

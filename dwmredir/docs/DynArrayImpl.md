# DynArrayImpl

**Template family:** `DynArrayImpl<0>` and its typed view `DynArray<T, 0>`. A growable array whose element size is passed to each call. `src/DynArrayImpl.h`, `src/DynArrayImpl.cpp`.

**Size:** `0x20`. No user has an inline buffer here, so the first two fields are equal while the array is empty.

| Offset | Type | Meaning |
|---|---|---|
| `+0x00` | `void *` | Current buffer |
| `+0x08` | `void *` | Inline buffer, always null |
| `+0x10` | `UINT` | Inline capacity, always 0 |
| `+0x14` | `UINT` | Capacity, in elements |
| `+0x18` | `UINT` | Count |

**Users:** `CMilWindowContext` `+0x28` children and `+0x110` DX children (`CMilWindowContext *`), `CMilWindowManager` `+0x200` pending write-to-screen ids (`UINT`), `CDxSharedHandleManager` `+0xD0` frames in flight (16 bytes each).

**Every caller adds one element,** so the compiler built `cAdd` in as 1 in `Grow`, `AddMultiple` and `AddMultipleAndSet`. The source keeps the parameter, as `../dwm` does; no caller passes another value.

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF719824C0` | Constructor | All fields 0. Hex-Rays shows parameters, but the code ignores them |
| `0x7FF719835B0` | Destructor | Frees a heap block and nulls `+0x00`. Elements are not destroyed |
| `0x7FF71981FC0` | `Grow(cbElement, cAdd, unused)` | Capacity grows by `max(16, capacity)`, at most 8092 elements a step, at least what is needed. Falls back to the exact need when the size overflows. Each failure goes through `DoStackCapture`: lines 228 and 237 and 263 overflow, 270 first allocation, 295 reallocation. On failure the array is unchanged |
| `0x7FF719821B8` | `AddMultiple(cb, cAdd, unused)` | `Grow`, line 405, then the count. The element is left uninitialized and the third parameter is unused: `InsertAt`, the only caller, reads the buffer itself |
| `0x7FF71988870` | `AddMultipleAndSet(cb, cAdd, source)` | `Grow`, copies, counts |
| `0x7FF71981DA0` | `ShrinkToSize(cb)` | Capacity down to the count; at count 0 the block is freed. A failed reallocation keeps the array |
| `0x7FF71982118` | `DynArray<CMilWindowContext *,0>::InsertAt(value, index)` | `E_INVALIDARG` past the count, line `0x1AC`; `AddMultiple`, line `0x1B5`; shifts up; stores. An index equal to the count appends |

`DynArray::Add` is **inlined** at each call (`dynarray.h`, lines `0xB0` and `0xBB`, through `MilInstrumentationCheckHR`, not `DoStackCapture` as in dwmcore): overflow check, a store when the capacity allows, else `AddMultipleAndSet`. Seen in `UpdateFramesInFlight`, `QueuePendingWriteToScreenUpdate` and a child insertion. It is in `src/DynArrayImpl.h`, and no address comment names it.

Open questions: none.

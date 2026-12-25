# CHwColorComponentSource
**Base:** `CMILRefCountBase` · **Implements:** none (refcount only; the pipeline identifies it through `GetSourceType`) · **Size:** 0x10 bytes (vptr + refcount; `Create` allocates 16 bytes from the process heap)
**Source:** export/classes/CHwColorComponentSource.c (3 functions)

## Purpose
A colour source that delivers a **colour component** (one channel of the colour, taken from the vertex/texture stream instead of a constant). It carries no state of its own: its only job is to tell the pipeline, via `GetSourceType`, that the colour comes from the component path (type code 4). Its vtable's deleting destructor is the generic `CMILRefCountBase` deleter, which is why `vtables.txt` shows the folded name `CHwColorComponentSource::vector deleting destructor` at `0x7FF4E117A10` (see `CMILRefCountBase.md`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwColorComponentSource::vftable` (secondary of nothing; primary) |
| +0x08 | `int` | m_cRef | `CMILRefCountBase` refcount |

## Vtable
`CHwColorComponentSource::vftable` @ `0x7FF4E175C40` (`{...}` table, 3 emitted slots in `vtables.txt`): `AddRef`/`Release` from `CMILRefCountBase`, `GetSourceType` override. The deleting destructor is the generic `CMILRefCountBase` one (`0x7FF4E117A10`).

## Methods
### 0x7FF4E104BC0 `CHwColorComponentSource::CHwColorComponentSource(void)` (ctor)
`CMILRefCountBase::CMILRefCountBase(this)`; `vptr = CHwColorComponentSource::vftable`.

### 0x7FF4E0D4200 `int GetSourceType(void)` (out parameter)
`*out = 4`.

### 0x7FF4E104B54 `HRESULT CHwColorComponentSource::Create(CHwColorComponentSource **out)` (static)
```
p = g_pProcessHeap->vt[+0x08](g_pProcessHeap, 16)       // Alloc(16)
obj = p ? ctor(p) : NULL
if (!obj) { hr = E_OUTOFMEMORY; DoStackCapture(hr, 0x2A (42)); return hr }
obj->vt[0]()                                             // AddRef -> count 1
*out = obj
return S_OK
```

## Constants
- Source type `4` (component).
- `DoStackCapture` line 42 (0x2A).
- `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Not derived from `CHwConstantColorSource`; it is an independent colour source for the pipeline (`CHwPipelineBuilder`, outside this group).
- Created by the colour-source selection code (caller not yet identified; search `CHwColorComponentSource::Create`).

## Open questions
1. Which caller creates it and what the pipeline does with source type 4 (the component index is not stored here; it is presumably in the pipeline's builder state).

## Re-implementation (layer 7b)
`src/CHwColorComponentSource.h/.cpp`: 0x10 bytes; one per device (`InitColorComponentSource`), used by `CHw3DGeometryRenderer` for meshes with blend colours (`Set_AAColorSource`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

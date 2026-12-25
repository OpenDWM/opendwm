# CMILRefCountBase
**Base:** none (root of the plain MIL refcount hierarchy) · **Implements:** none (AddRef/Release only, no QueryInterface) · **Size:** 0x10 (guess: vptr + DWORD refcount + padding; no allocation site of its own, always embedded in a derived object)
**Source:** export/classes/CMILRefCountBase.c (4 functions)

## Purpose
Smallest refcounting base of the MIL object model. It provides a plain, non-COM refcount (`InterlockedIncrement/Decrement` on a DWORD) and the "delete when the count reaches zero" path through a virtual slot. Derived examples: `CMILPoolResource` (overrides `Release`, see its doc), `CComposition`, `CSameThreadComposition`, `CCrossThreadComposition`, `CHw3DGeometryRenderer`, `CHwFFShader`, `CHwBlurShader` (their secondary vtables are `{for CMILRefCountBase}` in `vtables.txt`). The COM-style sibling is `CMILCOMBase` (negative "freed" marker, QueryInterface helpers); the bitmap, brush and factory side uses that one.

Lifetime: the owner calls `Release`; the object deletes itself through its own deleting destructor when the count hits zero. The constructor sets the count to 0, so the creator must `AddRef` once (the usual pattern is construct then AddRef). No thread affinity; the refcount is interlocked.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILRefCountBase::vftable` @ `0x7FF4E175F78` |
| +0x08 | `DWORD` | m_cRef | refcount; set to 0 by the constructor (`*((_DWORD*)this+2)`); target of the interlocked ops |
| +0x0C | - | (pad) | |

## Vtable
`CMILRefCountBase::vftable` @ `0x7FF4E175F78` (3 slots emitted; the base has no other virtuals).

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E0B103C` | `ULONG AddRef()` |
| 1 | +0x08 | `0x7FF4E0B1050` | `ULONG Release()` |
| 2 | +0x10 | `0x7FF4E117A10` | `virtual void* ~CMILRefCountBase()`, vector/scalar deleting destructor. The PDB name in `vtables.txt` is the folded `CHwColorComponentSource::\`vector deleting destructor'`; the body is the generic one below. |

Derived classes that need cleanup override slot 2 (their own deleting destructor); `CMILPoolResource` also overrides `Release` (slot 1).

## Methods
### 0x7FF4E0B103C `ULONG CMILRefCountBase::AddRef(void)`
`return _InterlockedIncrement(&m_cRef)` (`this+8`). No overflow or freed-object check (contrast `CMILCOMBase::InternalAddRef`).

### 0x7FF4E0B1050 `ULONG CMILRefCountBase::Release(void)`
```
n = _InterlockedDecrement(&m_cRef);          // this+8
if (n == 0 && this)
    this->vt[2](this, 1);                     // deleting destructor, EDX = 1 -> free storage
return n;
```
The call passes `v1+1` (= 1) as the flag. The count is not poisoned afterwards (unlike `CMILCOMBase`).

### 0x7FF4E0B475C `CMILRefCountBase::~CMILRefCountBase(void)`
Sets `vptr = CMILRefCountBase::vftable`. Nothing else (no members to release).

### 0x7FF4E0BA358 `CMILRefCountBase::CMILRefCountBase(void)`
`vptr = CMILRefCountBase::vftable; m_cRef = 0; return this;`

### 0x7FF4E117A10 deleting destructor (vtable slot 2)
```
CMILRefCountBase::~CMILRefCountBase(this);
if (flags & 1)                                // flag in DL: 1 = free the storage
    WPF::g_pProcessHeap->vt[+0x20](g_pProcessHeap, this);   // ProcessHeap::Free
return this;
```
`WPF::g_pProcessHeap` is the process heap singleton (`WPF::ProcessHeapImpl`; vtable `+0x08` Alloc, `+0x10` AllocClear, `+0x18` Realloc, `+0x20` Free). Heap-allocated objects are freed here; embedded ones are destroyed with flag 0.

## Constants
None. The vtable address and the deleting destructor are the only data.

## Relationships
- Used directly by: `CMILPoolResource` (adds the pool pointer and overrides Release), the composition classes (`CComposition`, `CSameThreadComposition`, `CCrossThreadComposition`), `CHw3DGeometryRenderer`, `CHwFFShader`, `CHwBlurShader`. Pipeline objects (`CHw*`) reach it through `CMILPoolResource`.
- Unrelated to `CMILCOMBase` (separate hierarchy; a class deriving from `CMILCOMBase` never uses this refcount).

## Open questions
1. Resolved: the deleting destructor at `0x7FF4E117A10` is COMDAT-folded under the name of `CHwColorComponentSource`, because `CHwColorComponentSource` (a 16-byte `CMILRefCountBase` object with no destructor of its own) uses this generic deleter. See `CHwColorComponentSource.md`.
2. The size 0x10 is inferred (vptr + DWORD + alignment), not seen at an allocation site.

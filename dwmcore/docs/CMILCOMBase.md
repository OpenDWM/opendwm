# CMILCOMBase
**Base:** none · **Implements:** none (abstract; supplies the COM refcount and the QueryInterface helper used by IUnknown-style MIL classes) · **Size:** 0x10 (vptr + int refcount + pad; `CMILObject` and `CMILFactory` embed it so the next member lands at +0x10 / +0x18 from it)
**Source:** export/classes/CMILCOMBase.c (5 functions)

## Purpose
COM-style refcount and QueryInterface base of the MIL object model. Classes that are handed out as `IUnknown`-style interfaces (`CBitmap`, `CPalette`, `CDemandBitmap`, `CBitmapLock`, `CBitmapLockUnaligned`, `CMILBitmapSourceFromWic`, `CSourceBitmap`, `CCompressedSourceBitmap`, `CSystemMemoryBitmap`, `CClientMemoryBitmap`, `CBitmapColorKey`, `CFormatConverter`, `CMILObject`, the `CMILBrush*` family, `CMILMesh3D`) derive from it or embed it as a subobject. It supplies:
- `InternalAddRef` / `InternalRelease`: interlocked count, a "freed" poison value (-1) and an assertion on AddRef-after-free.
- `InternalQueryInterface(riid, ppv)`: answers `IID_IUnknown` itself, otherwise calls the virtual `HrFindInterface` (vtable slot 4) and AddRefs the result.

Its own vtable is abstract: slots 0, 1, 2 and 4 are `_purecall_0`, so every concrete class supplies `QueryInterface`, `AddRef`, `Release` and `HrFindInterface`. Slot 3 (the scalar deleting destructor) is implemented here.

Threads: the refcount is interlocked; there is no lock.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILCOMBase::vftable` @ `0x7FF4E17ACA8` (abstract, see Vtable) |
| +0x08 | `int` | m_cRef | COM refcount. `>= 0` normal; `-1` after the last release ("freed"); `InternalAddRef` asserts `m_cRef >= 0`. Set to 0 by the constructor. |
| +0x0C | - | (pad) | |

## Vtable
`CMILCOMBase::vftable` @ `0x7FF4E17ACA8` (abstract base; derived classes overwrite the first five slots).

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E174594` (`_purecall_0`) | `QueryInterface(REFIID, void**)` (pure) |
| 1 | +0x08 | `0x7FF4E174594` | `AddRef()` (pure) |
| 2 | +0x10 | `0x7FF4E174594` | `Release()` (pure) |
| 3 | +0x18 | `0x7FF4E16B728` | `virtual void* ~CMILCOMBase()`, scalar deleting destructor (EDX = 1: free storage) |
| 4 | +0x20 | `0x7FF4E174594` | `HrFindInterface(REFIID, void**)` (pure; called by `InternalQueryInterface`) |

## Methods
### 0x7FF4E0B10C8 `LONG CMILCOMBase::InternalAddRef(void)`
```
if (m_cRef < 0)
    AssertW(L"Tried to AddRef an object which has previously been freed (refcount went to 0).",
            0, L"CMILCOMBase::InternalAddRef",
            L"d:\\w7rtm\\windows\\dwm\\common\\shared\\milcom.cpp", 31);
return _InterlockedIncrement(&m_cRef);       // new count
```
Source line 31 (`0x1F`) identifies the check.

### 0x7FF4E0B1100 `LONG CMILCOMBase::InternalRelease(void)`
```
n = _InterlockedDecrement(&m_cRef);
if (n == 0) {
    --m_cRef;                                 // 0 -> -1: "freed" marker, a later AddRef asserts
    this->vt[3](this, 1);                     // scalar deleting destructor, EDX = 1 (free storage)
}
return n;
```
The destructor is reached through `vt[3]`, not called directly, so derived classes can override it.

### 0x7FF4E0B5750 `HRESULT CMILCOMBase::InternalQueryInterface(REFIID riid, void **ppv)`
```
hr = E_INVALIDARG                              // 0x80070057, initial value
if (ppv != NULL) {
    if (riid == IID_IUnknown) {                // 16-byte compare, see Constants
        *ppv = this;                           // the subobject pointer itself
        hr = S_OK
    } else {
        hr = this->vt[4](this, riid, ppv);     // HrFindInterface
        if (hr < 0) { *ppv = NULL; return hr; }
    }
    (*ppv)->vt[1]();                           // AddRef the answer (vt slot 1)
}
return hr
```
So with `ppv == NULL` nothing is written and E_INVALIDARG comes back. On failure of `HrFindInterface` the output is NULL. The AddRef is applied to the interface actually returned (which may be a different subobject than `this`). The AddRef happens after both branches.

### 0x7FF4E0B5A70 `CMILCOMBase::CMILCOMBase(void)`
`m_cRef = 0; vptr = CMILCOMBase::vftable;`

### 0x7FF4E0B5A90 `CMILCOMBase::~CMILCOMBase(void)`
`vptr = CMILCOMBase::vftable`. No other cleanup.

### 0x7FF4E16B728 scalar deleting destructor (slot 3)
```
CMILCOMBase::~CMILCOMBase(this);
if (flags & 1)                                 // EDX bit 0
    WPF::g_pProcessHeap->vt[+0x20](g_pProcessHeap, this);   // ProcessHeap::Free
return this;
```
Same shape as `CMILRefCountBase`'s deleter.

## Constants
- `IID_IUnknown` @ `0x7FF4E179E78` = `{00000000-0000-0000-C000-000000000046}` (read from the binary). The compare is two QWORD compares (`Data1..Data4[0..3]`, then `Data4[4..7]`), i.e. a plain 16-byte equality test.
- `E_INVALIDARG` `0x80070057` (initial hr of `InternalQueryInterface`), `E_NOINTERFACE` `0x80004002` (returned by `CMILObject::HrFindInterface` when `ppv != NULL`), `E_POINTER` `0x80004003`.
- Assertion site: `milcom.cpp` line 31 (`0x1F`) in `InternalAddRef`.

## Relationships
- Base (or embedded base) of `CMILObject`, `CMILFactory` (subobject at +8), `CBitmap`, `CPalette`, `CDemandBitmap`, `CBitmapLock`, `CBitmapLockUnaligned`, `CMILBitmapSourceFromWic`, `CSourceBitmap`, `CCompressedSourceBitmap`, `CSystemMemoryBitmap`, `CClientMemoryBitmap`, `CBitmapColorKey`, `CFormatConverter`, `CMILBrush*`, `CMILMesh3D` (see the `{for CMILCOMBase}` headers in `vtables.txt`).
- Compare with `CMILRefCountBase` (plain refcount, no QueryInterface, no freed poison).

## Open questions
1. `InternalQueryInterface` returns `*ppv = this` for `IID_IUnknown` with no adjustment. For a class with several bases (`CMILFactory`) `this` is the CMILCOMBase subobject (+8), so QueryInterface(IUnknown) through the primary interface returns the subobject. The thunks in the secondary vtables (`CMILFactory` `{for CMILCOMBase}` at `0x7FF4E17FA90`, adjustor{8}) make that work. A re-implementation must keep the same convention or IUnknown identity differs. Addresses: `InternalQueryInterface` `0x7FF4E0B5750`, thunks `0x7FF4E140920`, `0x7FF4E140910`, `0x7FF4E141170`.

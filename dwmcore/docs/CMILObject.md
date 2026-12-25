# CMILObject
**Base:** `CMILCOMBase` (+0x00 vptr, +0x08 refcount) · **Implements:** `IUnknown` (through `CMILCOMBase::InternalQueryInterface`); `HrFindInterface` returns E_NOINTERFACE for every IID · **Size:** 0x18 (from the derived classes' allocation sites; the base itself is never allocated). Derived sizes are in the derived docs.
**Source:** export/classes/CMILObject.c (3 functions)

## Purpose
Common base of the MIL "objects" that carry a back pointer to the factory that created them: `CMILBrushBitmap`, `CMILBrushGradient`, `CMILBrushSolid` and `CMILMesh3D` (all with `CMILObject` ctors in `export/classes`). It adds the factory pointer on top of the COM refcount, and provides a default `HrFindInterface` that answers nothing. Derived classes override `HrFindInterface` to expose their own interfaces (for example `IMILBrush`, `IMILMesh3D`, see their docs).

The factory pointer is **non-owning**: the constructor stores it without `AddRef`, and the destructor does not release it. The factory (`CMILFactory`, see `CMILFactory.md`) must outlive the objects it created.

Lifetime: refcounted through `CMILCOMBase::InternalAddRef/InternalRelease`; deleted by the scalar/vector deleting destructor at vtable slot 3 when the count reaches 0.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILObject::vftable` @ `0x7FF4E178190` |
| +0x08 | `int` | m_cRef | COM refcount inherited from `CMILCOMBase` (set to 0 by the base ctor) |
| +0x10 | `CMILFactory*` | m_pFactory | set from the ctor argument (`RDX`); non-owning, never released here |

Object size of the base: 0x18. Derived classes append their fields at +0x18 and later.

## Vtable
`CMILObject::vftable` @ `0x7FF4E178190`. Several entries are COMDAT-folded (the names `vtables.txt` shows for slots 0-2 belong to other classes; the bodies are the `CMILCOMBase` helpers).

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E0B5748` | `QueryInterface(REFIID, void**)`: thunk that calls `CMILCOMBase::InternalQueryInterface(this, riid, ppv)` (folded name `CBitmapColorKey::QueryInterface`) |
| 1 | +0x08 | `0x7FF4E0B10A8` | `AddRef()`: thunk to `CMILCOMBase::InternalAddRef` (folded name `CMilSlaveResource::AddRef`) |
| 2 | +0x10 | `0x7FF4E0B2C70` | `Release()`: thunk to `CMILCOMBase::InternalRelease` (folded name `CSlaveHWndRenderTarget::Release`) |
| 3 | +0x18 | `0x7FF4E172510` | `virtual void* ~CMILObject()`, vector/scalar deleting destructor |
| 4 | +0x20 | `0x7FF4E172544` | `HrFindInterface(REFIID, void**)` (override of the pure slot of `CMILCOMBase`) |

Derived classes can replace slots 0-4; the base destructor chain restores `vptr` to `CMILObject::vftable` first and then calls `~CMILCOMBase`.

## Methods
### 0x7FF4E0B5C30 `CMILObject::CMILObject(CMILFactory *factory)`
```
CMILCOMBase::CMILCOMBase(this);             // m_cRef = 0, vptr = CMILCOMBase::vftable
this->m_pFactory = factory;                  // +0x10 (RDX), no AddRef
this->vptr = CMILObject::vftable;            // set last
return this;
```
(The Hex-Rays output drops the `m_pFactory` store; it is visible in the asm: `mov [rcx+10h], rdx` at `0x7FF4E0B5C40`.)

### 0x7FF4E0B5C6C `CMILObject::~CMILObject(void)`
```
vptr = CMILObject::vftable;
CMILCOMBase::~CMILCOMBase(this);              // vptr = CMILCOMBase::vftable
```
Does not touch `m_pFactory`.

### 0x7FF4E172510 deleting destructor (vtable slot 3)
```
CMILObject::~CMILObject(this);
if (flags & 1)                                // EDX bit 0: free storage
    WPF::g_pProcessHeap->vt[+0x20](g_pProcessHeap, this);   // ProcessHeap::Free
return this;
```

### 0x7FF4E172544 `HRESULT CMILObject::HrFindInterface(REFIID riid, void **ppv)`
```
if (ppv == NULL) return E_INVALIDARG;        // 0x80070057
return E_NOINTERFACE;                        // 0x80004002, *ppv untouched
```
(In the decompilation the `result` default is `2147942487` = E_INVALIDARG, and the non-NULL branch returns `2147500034` = E_NOINTERFACE.) The base never returns an interface; derived classes must override this to hand out their own interfaces.

## Constants
- `E_INVALIDARG` `0x80070057`, `E_NOINTERFACE` `0x80004002`.

## Relationships
- Derives from `CMILCOMBase`.
- Derived (ctor calls `CMILObject::CMILObject` in `export/classes`): `CMILBrushBitmap`, `CMILBrushGradient`, `CMILBrushSolid`, `CMILMesh3D` (not in group 7; their docs belong to the group that owns them).
- Its `m_pFactory` points to a `CMILFactory`; the factory is created by `MILCreateFactory` (see `CMILFactory.md`).

## Open questions
1. The base vtable slots 0-2 are folded into unrelated classes' names (`CBitmapColorKey::QueryInterface`, `CMilSlaveResource::AddRef`, `CSlaveHWndRenderTarget::Release`). The bodies are the generic `CMILCOMBase` thunks (checked: they call `InternalQueryInterface`, `InternalAddRef` and `InternalRelease`). The address is authoritative; do not reuse the folded names.
2. No code in this file reads `m_pFactory`. Its users (the brush and mesh objects) are in other groups; see their docs for the factory use.

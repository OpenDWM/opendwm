# CMILPoolResource
**Base:** `CMILRefCountBase` (+0x00 vptr, +0x08 refcount) · **Implements:** none (plain refcount; the pool hand-back goes through `IMILPoolManager`, an interface of the owning pool object) · **Size:** 0x18 minimum (vptr, refcount, pool pointer); the actual size is set by each derived class (`CD3DResource`, `CHwDestinationTexture`, `CHwLinearGradientBrush` and `CHwCacheablePoolBrush` embed it at +0x08 or +0x00 as their base).
**Source:** export/classes/CMILPoolResource.c (4 functions)

## Purpose
Refcounted base of the "pooled" MIL resources of dwmcore's D3D side: a resource that, when its last reference goes away, is not necessarily destroyed but handed back to the pool it came from (`IMILPoolManager`). Pooled resources are the D3D textures and brushes that the HW layer recycles: `CD3DResource` (textures/surfaces; `CD3DSurface::Release` forwards to `CMILPoolResource::Release`), `CHwDestinationTexture`, `CHwLinearGradientBrush` (its `CMILPoolResource` subobject is at `this+8`, `CHwLinearGradientBrush.c:12`), `CHwCacheablePoolBrush` (`this+8`, `CHwCacheablePoolBrush.c:14`), `CD3DDeviceLevel1` (the primary base at +0: constructed at `CD3DDeviceLevel1.c:1979` with the `IMILPoolManager*` argument of `CD3DDeviceLevel1::Create`, destroyed at `:2201`; so the D3D device object itself is a pool resource).

Construction takes the pool (`IMILPoolManager*`) or `NULL` for "no pool". With no pool, the last `Release` deletes the object (vtable slot 2). With a pool, the last `Release` calls the pool's `ReleaseResource`-style slot 0 with the object, and the pool decides what to do (typically it keeps the object alive in a free list and later re-issues it). The pool pointer is **non-owning**; the constructor does not `AddRef` it.

Threads: refcount is interlocked (`lock xadd`). The pool's own lock is taken by the pool, not here.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILPoolResource::vftable` @ `0x7FF4E175F90` |
| +0x08 | `DWORD` | m_cRef | refcount (`CMILRefCountBase`); the ctor sets 0, callers `AddRef` to 1 when they take ownership |
| +0x10 | `IMILPoolManager*` | m_pPool | constructor argument (the pool that owns this object), NULL for "no pool"; non-owning |

## Vtable
`CMILPoolResource::vftable` @ `0x7FF4E175F90`.

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E0B103C` | `AddRef()` (= `CMILRefCountBase::AddRef`) |
| 1 | +0x08 | `0x7FF4E0B4710` | `Release()` (overrides `CMILRefCountBase::Release`, see Methods) |
| 2 | +0x10 | `0x7FF4E17255C` | `virtual void* ~CMILPoolResource()`, scalar deleting destructor (EDX bit 0 = free) |

Derived classes add the rest. `CHwCacheablePoolBrush`'s secondary `{for CMILPoolResource}` vtable (`0x7FF4E1834D8`) uses the same three slots with adjustor{8} thunks; `CHwLinearGradientBrush`'s is `0x7FF4E1834B8`.

## Methods
### 0x7FF4E0B4000 `DWORD CMILPoolResource::GetRefCount(void) const`
`return m_cRef` (`this+8`). Used by `CCompositionTimeLimits.c:35`, `CD3DDeviceManager.c:504` (`!GetRefCount(a2)`, checks whether a pooled resource is idle).

### 0x7FF4E0B4710 `DWORD CMILPoolResource::Release(void)`
```
n = InterlockedDecrement(&m_cRef);            // lock xadd on this+8
if (n == 0) {
    if (m_pPool != NULL)
        m_pPool->vt[0](m_pPool, this);        // IMILPoolManager slot 0: hand the object back to the pool
    else
        this->vt[2](this, 1);                 // scalar deleting destructor, EDX = 1 (free)
}
return n;
```
Only the zero transition is special; intermediate releases just return the count. The pool slot 0 receives the resource as its second argument. Its return value is ignored. The object is still valid after the pool call (the pool must `AddRef` it if it keeps it, and it must re-set the count to 1 when it re-issues it: those steps belong to the pool classes, see `CHwBrushPool`, `CHwDestinationTexturePool` and `CHwSolidColorTextureSourcePool` docs).

### 0x7FF4E0DD280 `CMILPoolResource::CMILPoolResource(IMILPoolManager *pool)`
```
CMILRefCountBase::CMILRefCountBase(this);     // vptr = CMILRefCountBase::vftable, m_cRef = 0
m_pPool = pool;                               // +0x10 (RDX), no AddRef
vptr = CMILPoolResource::vftable;
```
(Hex-Rays drops the `m_pPool` store; asm shows it stored from the second argument.)

### 0x7FF4E0DDE10 `CMILPoolResource::~CMILPoolResource(void)`
`vptr = CMILPoolResource::vftable; CMILRefCountBase::~CMILRefCountBase(this);`. Does not touch `m_pPool`.

### 0x7FF4E17255C scalar deleting destructor (slot 2)
`~CMILPoolResource(this); if (flags & 1) g_pProcessHeap->vt[+0x20](heap, this); return this;` (ProcessHeap::Free).

## Constants
None. The call through `vt[0]` on the pool and the `vt[2]` deleter are the only protocol values (EDX = 1 means "free storage").

## Relationships
- Base/subobject of: `CD3DResource` (`CD3DResource.c:58`, dtor `:87`), `CHwDestinationTexture` (`:443`, dtor `:474`), `CD3DDeviceLevel1` (`CD3DDeviceLevel1.c:1979`, dtor `:2201`), `CHwLinearGradientBrush` (`this+8`), `CHwCacheablePoolBrush` (`this+8`).
- Pool owners (implementers of the `IMILPoolManager` slot 0): group 7's `CHwBrushPool`, `CHwBrushPoolManager`, `CHwLinearGradientBrushPoolManager`, `CHwSolidColorTextureSourcePool`, `CHwDestinationTexturePool` (see their docs for which of them is `IMILPoolManager`).
- Unrelated: `CMILCacheableResource` (cache-side resources; `CMILPoolResource` is for pool-side resources).

## Open questions
1. The `IMILPoolManager` interface has no vtable in `vtables.txt` under its own name. Its slot 0 is the release hand-back; find the implementing class(es) (search `{for IMILPoolManager}`) to name the slot, and check whether any implementer also needs the object's refcount reset to 1 (that is the pool's job, not visible in this file).
2. `CD3DDeviceManager.c:504` tests `GetRefCount(a2) == 0`; that test is the idle check for a pooled object. Confirm the pool-side meaning in `CD3DDeviceManager` (other group).

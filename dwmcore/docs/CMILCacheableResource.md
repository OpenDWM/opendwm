# CMILCacheableResource
**Base:** none (abstract interface base for `IMILCacheableResource`) · **Implements:** `IMILCacheableResource` (slots 0-4 as used by the cache, see below) · **Size:** not allocated by itself; derived classes (`CHwCacheablePoolBrush`, `CHwLinearGradientBrush`, `CHwBitmapCache`) define it · **Vtable:** no `CMILCacheableResource::vftable` in the export (see Vtable)
**Source:** export/classes/CMILCacheableResource.c (1 function)

## Purpose
Interface base for objects that can live in a `CMILResourceCache` slot (see `CMILResourceCache.md`). The cache calls these methods on the stored object:
- `AddRef` (slot 0) and `Release` (slot 1): normal refcounting.
- `CacheAddRef()` (slot 2, returns HRESULT): called once when the object is inserted into the cache; can refuse (the insert then fails).
- `CacheRelease()` (slot 3): called when the cache drops its reference (replacing or clearing a slot, or destroying the cache). This class implements it as `Release`.
- `IsValid()` (slot 4, returns bool): checked by `GetResource` before handing the object out; false means the cache drops its reference and the slot is cleared.

This file has the only piece of code of the base: `CacheRelease`, which forwards to `Release` through the vtable (slot 1). The rest of the protocol is implemented by the concrete classes.

## Vtable
The base has no emitted vtable. The interface layout as seen from the callers (`CMILResourceCache::GetResource`/`SetResource`/`~CMILResourceCache`, and the `{for IMILCacheableResource}` secondary vtables of `CHwCacheablePoolBrush` at `0x7FF4E17E750` and `CHwLinearGradientBrush` at `0x7FF4E17E720`):

| Slot | Offset | Method | Implemented by (in those vtables) |
|------|--------|--------|-----------------------------------|
| 0 | +0x00 | `ULONG AddRef()` | `CMilServerChannel::AddRef` (folded name at `0x7FF4E0D9D7C`; the body was not checked) |
| 1 | +0x08 | `ULONG Release()` | `CHwCacheablePoolBrush::Release` at `0x7FF4E15D07C` |
| 2 | +0x10 | `HRESULT CacheAddRef()` | `CHwCacheablePoolBrush::CacheAddRef` at `0x7FF4E0DDAF0` |
| 3 | +0x18 | `void CacheRelease()` | `CMILCacheableResource::CacheRelease` at `0x7FF4E0DE1A0` |
| 4 | +0x20 | `bool IsValid()` | `CHwLinearGradientBrush::IsValid` (`0x7FF4E15CE30`); pure in `CHwCacheablePoolBrush` |
| 5 | +0x28 | `SetBrushAndContext(...)` (linear gradient only) | `CHwLinearGradientBrush::SetBrushAndContext` (`0x7FF4E15CE4C`) |

For the `CHwCacheablePoolBrush` view slots 4 and 5 are `_purecall_0` (the brush is not valid by itself, so the cache always holds a derived class that implements `IsValid`).

## Methods
### 0x7FF4E0DE1A0 `void CMILCacheableResource::CacheRelease(void)` (slot 3)
`this->vt[1](this)`, i.e. `Release()` through the vtable (`(*(void (**)(void*))(*(QWORD*)this + 8))(this)`).

## Constants
None.

## Relationships
- Called by `CMILResourceCache` (`GetResource`, `SetResource`, `ReleaseResources`, dtor) through `IMILCacheableResource`.
- Implemented by `CHwCacheablePoolBrush` (`CacheAddRef`, `Release`) and `CHwLinearGradientBrush` (`IsValid`, `SetBrushAndContext`), both group 7 classes; the bitmap cache `CHwBitmapCache` has its own `{for CMILCacheableResource}` secondary vtable at `0x7FF4E17B0B8` (see `CHwBitmapCache.md`).
- The inert counterpart is `CMILCacheableResourceDummy`, the sentinel used by the cache during lookups (`CMILCacheableResourceDummy.md`).

## Open questions
1. No vtable named `CMILCacheableResource::vftable` appears in `vtables.txt`; the base's `CacheRelease` is only reachable through the derived secondary tables. Check whether any class's primary vtable uses this slot-3 entry directly (search `0x7FF4E0DE1A0` in the vtables).
2. `CHwCacheablePoolBrush`'s `{for CMILCacheableResource}` view has pure slots 4 and 5, while `CHwLinearGradientBrush` implements them. A cacheable brush that is not a linear gradient would crash on `IsValid`; check whether such objects are ever inserted into a `CMILResourceCache` (suspect: no).

# CHwCacheablePoolBrush
**Base:** `CMILPoolResource` (subobject at +0x08) · **Implements:** `IMILCacheableResource` [primary subobject view, `CHwCacheablePoolBrush::vftable{for IMILCacheableResource}` @ `0x7FF4E17E750`], `IMILRefCount` [`0x7FF4E1834F0`, adjustor{32}], `CMILPoolResource` [`0x7FF4E1834D8`] · **Size:** not known here (derived brush classes add to it; minimum 0x20)
**Source:** export/classes/CHwCacheablePoolBrush.c (2 functions)

## Purpose
The pooled, cacheable base of HW brushes: a pool resource (`CMILPoolResource` at +0x08, so its pool hand-back works as in `CMILPoolResource.md`) that can also be stored in a `CMILResourceCache` slot (`IMILCacheableResource`). Its methods are thin:
- `CacheAddRef()` returns `S_OK` after an `AddRef` (through the view's slot 0). Insertion into a cache always succeeds.
- `Release()` forwards to `CMILPoolResource::Release` on the embedded subobject (`this+8`).
Derived: `CHwLinearGradientBrush` (`CHwLinearGradientBrush.md`), which implements `IsValid` and `SetBrushAndContext` on the same view.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (`IMILCacheableResource` view) | `CHwCacheablePoolBrush::vftable{for IMILCacheableResource}` |
| +0x08 | `CMILPoolResource` | (base subobject) | vptr, refcount (+0x10), pool (+0x18) |

The `IMILCacheableResource` view's slots 4 and 5 (`IsValid`, `SetBrushAndContext`) are `_purecall_0` here (see `CMILCacheableResource.md`).

## Vtable
- `{for IMILCacheableResource}` @ `0x7FF4E17E750`: AddRef `CMilServerChannel::AddRef` (folded, `0x7FF4E0D9D7C`), Release `CHwCacheablePoolBrush::Release` (`0x7FF4E15D07C`), CacheAddRef `CHwCacheablePoolBrush::CacheAddRef` (`0x7FF4E0DDAF0`), CacheRelease `CMILCacheableResource::CacheRelease` (`0x7FF4E0DE1A0`), IsValid/SetBrushAndContext = `_purecall_0`.
- `{for CMILPoolResource}` @ `0x7FF4E1834D8`: adjustor{8} thunks: AddRef, Release, `vector deleting destructor` (`0x7FF4E15D060`).
- `{for IMILRefCount}` @ `0x7FF4E1834F0`: adjustor{32} thunks for AddRef `0x7FF4E15D06C` and Release `0x7FF4E15D08C`.

## Methods
### 0x7FF4E0DDAF0 `HRESULT CHwCacheablePoolBrush::CacheAddRef(void)` (IMILCacheableResource slot 2)
`this->vt[0](this)` (AddRef through the view); `return S_OK`.

### 0x7FF4E15D07C `ULONG CHwCacheablePoolBrush::Release(void)`
`return CMILPoolResource::Release(this + 8)`.

## Constants
None.

## Relationships
- Base of `CHwLinearGradientBrush` (`this+8` for the pool resource, `CHwLinearGradientBrush.c:12`).
- Used by `CMILResourceCache` through `IMILCacheableResource` (`CMILResourceCache.md`).
- Pool owner: the brush pool classes (`CHwBrushPool`, `CHwBrushPoolManager`, group 7; see their docs).

## Open questions
1. `CacheAddRef` calls `vt[0]` (AddRef) on the view it is called through; the AddRef of this view is the folded `CMilServerChannel::AddRef` body. The address is authoritative (the folded name is misleading); the body was not checked.

## Re-implementation (layer 7b)
`src/CHwCacheablePoolBrush.h/.cpp`: the pool resource +0x08, `CHwBrush` +0x20, the unused-list link +0x40, the manager's list link +0x50, valid flag +0x60; AddRef/Release are the pool resource's (adjustor thunks 0x7FF4E15CFE0, 0x7FF4E15D06C, 0x7FF4E15D08C).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

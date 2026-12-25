# CMILCacheableResourceDummy
**Base:** `IMILCacheableResource` (no real base class; a vtable-only object) · **Implements:** `IMILCacheableResource` (inert implementation) · **Size:** 8 bytes (vptr only; the only instance is the global `g_MILCacheableResourceDummy`)
**Source:** export/classes/CMILCacheableResourceDummy.c (1 function, `CacheAddRef`); the rest of its vtable is folded into other classes' functions

## Purpose
A null-object sentinel for `CMILResourceCache`. The cache stores the address of the single global `g_MILCacheableResourceDummy` (`0x7FF4E18D688`, `.data`) in a slot while a `GetResource` call is inspecting the slot, so that a concurrent `GetResource` on the same index waits (`SleepEx(0,1)` loop) instead of touching a half-processed entry. Nothing else is ever stored in the dummy's place.

Its methods are deliberately inert:
- `AddRef`/`Release` return 0 without touching anything (no refcount).
- `CacheAddRef` returns `E_POINTER`, so it can never be inserted as a real resource (`SetResource` would fail on it).
- `CacheRelease` is a no-op (so `SetResource` releasing the replaced dummy and `GetResource` releasing a probed value are harmless).
- `IsValid` returns false.

Created once as a global object (no constructor call in the file; it is laid out in `.data`, its vptr set by the module's static initialisation). Never freed.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILCacheableResourceDummy::vftable` @ `0x7FF4E179740` |

## Vtable
`CMILCacheableResourceDummy::vftable` @ `0x7FF4E179740` (`.rdata`; folded names in `vtables.txt`, addresses are authoritative):

| Slot | Offset | Address | Method | Body |
|------|--------|---------|--------|------|
| 0 | +0x00 | `0x7FF4E0B44A8` | `AddRef()` (folded name `CFillTessellator::SendGeometryModifiers`) | `xor eax, eax; ret`: returns 0 |
| 1 | +0x08 | `0x7FF4E0B44A8` | `Release()` (same folded body) | returns 0 |
| 2 | +0x10 | `0x7FF4E16C39C` | `HRESULT CacheAddRef()` | returns `E_POINTER` (`0x80004003`) |
| 3 | +0x18 | `0x7FF4E0B44CC` | `void CacheRelease()` (folded name `CHwHWNDRenderTarget::UpdatePresentProperties`) | `ret 0`: no-op |
| 4 | +0x20 | `0x7FF4E0B441C` | `bool IsValid()` (folded name `CMilMatrixCameraDuce::ShouldComputeClipPlanes`) | `xor al, al; ret`: false |

## Methods
### 0x7FF4E16C39C `HRESULT CMILCacheableResourceDummy::CacheAddRef(void)`
`return E_POINTER` (`2147500035` = `0x80004003`). The only non-folded method in the file.

The other four slot bodies are the shared folded routines listed above (their names in `vtables.txt` belong to other classes).

## Constants
- `g_MILCacheableResourceDummy` @ `0x7FF4E18D688` (`.data`, `class CMILCacheableResourceDummy`).
- `E_POINTER` `0x80004003`.

## Relationships
- Used only by `CMILResourceCache` (`CMILResourceCache.md`): `GetResource` swaps it into a slot while probing (`CAS(slot, dummy, v)`), tests for it when the slot is already locked, and restores the value afterwards. `SetResource` replaces it with a plain `InterlockedExchange` and then calls `CacheRelease` on the old value (a no-op for the dummy).
- Implements the same `IMILCacheableResource` slot layout as `CMILCacheableResource` (`CMILCacheableResource.md`).

## Open questions
1. The folded bodies at `0x7FF4E0B44A8` (AddRef/Release) and `0x7FF4E0B441C` (IsValid) are shared with unrelated classes. Confirmed by the asm (`xor eax,eax`, `xor al,al`); no action needed.
2. A re-implementation must reproduce the sentinel's identity (a unique global address), not just its behaviour, because `CMILResourceCache` compares slot values with its address.

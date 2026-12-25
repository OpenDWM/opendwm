# CMILResourceIndex
**Base:** none (protected RAII holder, embedded as a base class of `CHwSurfaceRenderTargetSharedData`) · **Implements:** none · **Size:** 4 bytes (one DWORD index; the embedding class pads it)
**Source:** export/classes/CMILResourceIndex.c (2 functions)

## Purpose
Owns one cache index taken from `CMILResourceCacheIndexManager` (see that doc). The index value is `-1` (0xFFFFFFFF) when none is held. The destructor gives the index back if one is held. The index is the slot number a device-level object uses in the `CMILResourceCache` world.

Its only real user in the file set is `CHwSurfaceRenderTargetSharedData` (its first member, at `+0x00`, `CHwSurfaceRenderTargetSharedData::CHwSurfaceRenderTargetSharedData` sets it to -1 at `0x7FF4E1049C0`; `~CHwSurfaceRenderTargetSharedData` ends with `CMILResourceIndex::~CMILResourceIndex(this)`). That object is embedded at `CD3DDeviceLevel1 + 0x18`, and `CD3DDeviceLevel1::Init` calls `CMILResourceIndex::AcquireIndex` on it (`CD3DDeviceLevel1.c:1717`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `DWORD` | m_index | cache index, `-1` = none held (set to -1 by the embedding class's constructor) |

## Vtable
None (non-virtual, protected destructor `CMILResourceIndex::~CMILResourceIndex` @ `0x7FF4E117FCC`, protected `AcquireIndex` @ `0x7FF4E1045B8`).

## Methods
### 0x7FF4E1045B8 `HRESULT CMILResourceIndex::AcquireIndex(void)` (protected)
Thunk: `return CMILResourceCache::AllocateResourceIndex((ULONG*)this)`. It writes the allocated index straight into `m_index` (the first DWORD of the object) and returns the allocator's HRESULT. On failure `m_index` is left as `0xFFFFFFFF` (the allocator writes it). The caller `CD3DDeviceLevel1::Init` (`CD3DDeviceLevel1.c:1717`) ignores the return value, so an allocation failure is silent (see Open questions).

### 0x7FF4E117FCC `CMILResourceIndex::~CMILResourceIndex(void)` (protected)
```
if (m_index != 0xFFFFFFFF)
    CMILResourceCache::ReleaseResourceIndex(m_index)     // -> CMILResourceCacheIndexManager::ReleaseIndex
```
Does not reset `m_index` (the object is going away). No check on the manager's initialised flag.

## Constants
- `-1` (0xFFFFFFFF) = no index held.

## Relationships
- Uses `CMILResourceCache::AllocateResourceIndex` / `ReleaseResourceIndex` (`CMILResourceCache.md`) and, through them, `CMILResourceCacheIndexManager` (`CMILResourceCacheIndexManager.md`).
- Embedded by `CHwSurfaceRenderTargetSharedData` (`CHwSurfaceRenderTargetSharedData.c:1024` dtor, ctor at `0x7FF4E1049C0` sets -1), which is embedded at `CD3DDeviceLevel1 + 0x18` (`CD3DDeviceLevel1.c:1717`).

## Open questions
1. `CD3DDeviceLevel1::Init` ignores the result of `AcquireIndex` (`CD3DDeviceLevel1.c:1717`). If the allocation fails (manager not initialised, or all 31 indices in use), the device runs with index -1 and the cache calls that use it will index the table at -1. Confirm the device's use of the index (search `CHwSurfaceRenderTargetSharedData` for reads of its first DWORD) before deciding whether the re-implementation should fail the init.

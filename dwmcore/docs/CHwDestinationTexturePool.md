# CHwDestinationTexturePool
**Base:** none (refcounted pool object, `Release` + process-heap free at zero) · **Implements:** the `IMILPoolManager` callback (`UnusedNotification`) for `CHwDestinationTexture` · **Size:** 0x28 bytes (40, from `Create`: `g_pProcessHeap->Alloc(40)`, error 0x88 = 136)
**Source:** export/classes/CHwDestinationTexturePool.c (8 functions; 151 lines)

## Purpose
A **pool of destination textures** (`CHwDestinationTexture`: render-target textures used as intermediate surfaces of the HW pipeline, for example a layer or a filter's destination). An unused texture goes onto an intrusive free list instead of being destroyed; the next request takes it from the list. The pool is itself a pool manager for its textures: a texture that becomes unused is reported with `UnusedNotification` (the texture is a `CMILPoolResource`, see `CMILPoolResource.md`). When the list grows past 4 unused textures the surplus one is released (destroyed).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwDestinationTexturePool::vftable` |
| +0x08 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument) |
| +0x10 | `LIST_ENTRY` (16 bytes) | m_unused | circular list head of unused textures; the links of each texture are at `texture+0xD8` (216) and `texture+0xE0` (224) (`AddToUnused`) |
| +0x20 | `UINT` | m_unusedCount | number of textures in the unused list (decremented by `RemoveFromUnused`, incremented by `AddToUnused`) |
| +0x24 | `LONG` | m_refCount | references held by the owners and by the textures issued (`GetHwDestinationTexture` increments it; `Release` decrements; -1 deletes) |

Texture layout used here: the list links of a `CHwDestinationTexture` are at `+0xD8` (`next`) and `+0xE0` (`prev`), and its `CMILPoolResource` base is the owner pointer at `texture-216 + 16`. The `+216` offset is the pool-resource view of the texture (the `CMILPoolResource` subobject); these are inferred from `UnusedNotification` (which releases `v4 - 216`).

## Methods
### 0x7FF4E104EB8 `HRESULT Create(CD3DDeviceLevel1 *device, CHwDestinationTexturePool **out)` (static)
`p = g_pProcessHeap->Alloc(40)`; `CHwDestinationTexturePool(p, device)`; `*out = pool`; on failure `DoStackCapture` 136 (0x88), `E_OUTOFMEMORY`.

### 0x7FF4E104F20 `CHwDestinationTexturePool(CD3DDeviceLevel1 *device)` (ctor)
`m_refCount = 0; m_unusedCount = 0; m_pDevice = device;` the unused list is empty (both links to `this+0x10`).

### 0x7FF4E117F00 `~CHwDestinationTexturePool(void)`
Restores the vptr and walks the unused list: each texture is unlinked and its pool-resource view is released (`vt[2]` with flag 1, i.e. delete), until the list is empty.

### 0x7FF4E117ECC `Release(void)`
`if (--m_refCount == -1) { ~CHwDestinationTexturePool(this); g_pProcessHeap->Free(this) }`.

### 0x7FF4E0C8510 `HRESULT GetHwDestinationTexture(CHwDestinationTexture **out)`
```
if (m_unusedCount != 0) RemoveFromUnused(out)                                    // reuse
else {
    hr = CHwDestinationTexture::Create(m_pDevice, this, out)                        // DoStackCapture 326 (0x146) on failure
    if (hr >= 0) m_refCount++
}
```
(The reused texture keeps its own refcount through the pool-resource view; the decompile's `RemoveFromUnused` bumps `m_refCount` and decrements `m_unusedCount`.)

### 0x7FF4E0C8BC8 `RemoveFromUnused(CHwDestinationTexture **out)`
Takes the head of the unused list, unlinks it, calls its `vt[0]` (AddRef-like on the pool-resource view), `m_refCount++`, `m_unusedCount--`, `*out = texture`.

### 0x7FF4E0C8464 `AddToUnused(CHwDestinationTexture *t)`
Links `t` at the head of the unused list (`t+0xE0 = this+0x10`, `t+0xD8 = old head`, `old head->next = t+0xD8`, head = `t+0xD8`); `m_unusedCount++`.

### 0x7FF4E0C8430 `UnusedNotification(CMILPoolResource *r)`
```
AddToUnused(texture of r)                                    // the texture becomes idle
if (m_unusedCount > 4) {                                     // keep at most 4 idle textures
    victim = the list tail (oldest) ; unlink it
    victim.pool-view->Release() (vt[2] with flag 1: destroy)
    m_unusedCount--
}
if (--m_refCount == -1) { destroy the pool and free it }
```

## Constants
- Idle-texture cap: 4 (`> 4` triggers the release of the surplus).
- Object size 40 bytes; `DoStackCapture` lines 136 (0x88, pool creation), 326 (0x146, texture creation).
- `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Creates `CHwDestinationTexture` (group 7 list does not include the texture class; see `CD3DDeviceLevel1`/`CHwDestinationTexture.md` outside this group: `CHwDestinationTexture.c:443` constructs a `CMILPoolResource` with this pool as the pool).
- Owned by `CD3DDeviceLevel1` / the render-target layer code (outside this group).

## Open questions
1. The exact texture offsets (`+216`, `+224`) and the pool-resource view offset (the decompile uses `v3 - 216` and `+16`): verify against `CHwDestinationTexture` (its `CMILPoolResource` at `+0x??`).
2. `UnusedNotification` releases the victim through `vt[2]` of its pool view with flag 1 (delete). Confirm that the victim cannot still be in use (it is idle, so the pool owns the only reference).

## Re-implementation (layer 7b)
`src/CHwDestinationTexturePool.h/.cpp`.

- 0x28 bytes: device +0x08, the unused list +0x10 (newest first), unused count +0x20, outstanding count +0x24. The device's reference is the step from 0 to -1: `Release` and `UnusedNotification` delete the pool at -1. At most 4 unused textures are kept (the oldest is deleted).
- **OpenDWM, `ReleaseUnused(ms)`**: deletes the textures unused for `ms`, the oldest first; true while one is kept. The original keeps up to 4 for good, each as large as the largest layer it ever held (`CD3DDeviceLevel1::ReleaseUnusedTextures`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

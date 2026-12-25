# CD3DResource

**Base:** `CMILPoolResource` (constructed with a null pool; `Init` attaches the device's `CD3DResourceManager`) · **Size:** 0x50
(abstract) · **Vtable:** `0x7FF4E1759D0` · **Source:** `export/classes/CD3DResource.c` (10 functions) · **Re-implementation:**
`src/CD3DResource.h/.cpp` (layer 7a) · **Tests:** `Device_ResourceManagerLifetime`

## Purpose
The base of every video-memory object of a device: `CD3DSurface`, `CD3DTexture` (and `CD3DLockableTexture`,
`CD3DVidMemOnlyTexture`), `CD3DVertexBuffer`, `CHwD3DVertexBuffer`, `CHwD3DIndexBuffer`. `Init` registers it with the device's
`CD3DResourceManager`, which keeps it in exactly one of its four lists, accounts its size as video memory and, when a D3D call
runs out of memory, may destroy its D3D objects (`ReleaseD3DResources`). The wrapper then stays alive but `IsValid` is false; its
owners check `IsValid` and re-create it.

The last `Release` goes through `CMILPoolResource`: with a manager attached it calls `UnusedNotification`, which pushes the
resource on the manager's lock-free unused list (any thread may release); the device thread destroys it in
`CD3DResourceManager::DestroyResources` (at `AdvanceFrame` and `FreeSomeVideoMemory`). A detached resource (destroyed by the
manager, `m_pManager` null) is deleted by its last `Release` at once.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | |
| +0x08 | `LONG` | `m_cRef` | `CMILPoolResource` |
| +0x10 | `IMILPoolManager *` | `m_pManager` | the `CD3DResourceManager`; null once destroyed |
| +0x18 | `LIST_ENTRY` | `m_link` | the node in one of the manager's lists |
| +0x28 | `void *` | | zeroed nowhere, never read |
| +0x30 | `SLIST_ENTRY` | `m_slistEntry` | the node in the manager's unused list (16-byte aligned) |
| +0x40 | `UINT` | `m_uUseContext` | the use-context depth it was last used in, 0 outside one |
| +0x44 | `bool` | `m_fEvictable` | |
| +0x48 | `UINT` | `m_cbSize` | the accounted video memory |
| +0x4C | `bool` | `m_fValid` | true from `Init` until the D3D objects are destroyed |
| +0x4D | `bool` | `m_fRecyclable` | OpenDWM: a texture the manager keeps for `TakeRecycledTexture` |
| +0x4E | `BYTE` | `m_cRecycledFrames` | OpenDWM: frames ended since it keeps it |

## Vtable (0x7FF4E1759D0)
| Slot | Method |
|---|---|
| +0x00 / +0x08 | `CMILPoolResource::AddRef` / `Release` |
| +0x10 | deleting destructor (`0x7FF4E157934`) |
| +0x18 | `IsValid` (`0x7FF4E0BB4B0`) |
| +0x20 | `RequiresDelayedRelease`: false (folded `0x7FF4E0B441C`); the textures return true (the GPU may still read them) |
| +0x28 | `ReleaseD3DResources` (pure; `DestroyResource` calls it) |
| +0x30 | `CheckD3DResidencyAndDestroy`: no-op (folded `0x7FF4E0B44CC`); called by `TryReleaseNonResidentVideoMemoryResources` |

## Methods
- `CD3DResource()` `0x7FF4E0DD2A8`: `CMILPoolResource(nullptr)`, zeroes `m_cbSize`, `m_uUseContext`, `m_fValid`, `m_fEvictable`,
  `m_slistEntry`, `m_link`.
- `~CD3DResource()` `0x7FF4E0DDDFC` (vector deleting destructor `0x7FF4E157934`): nothing of its own.
- `Init(IMILPoolManager *pManager, UINT cbSize)` `0x7FF4E0DD2E8`: `m_cbSize`, `m_fValid = true`,
  `CD3DResourceManager::RegisterResource(this)`, then `m_pManager = pManager`. Subclasses set `m_fEvictable` before calling it.
- `Manager()` `0x7FF4E0B4750`: `*m_pManager`. `Device()` `0x7FF4E0B4738`: the manager's device (`+0x70`).
- `IsValid()` `0x7FF4E0BB4B0`: `m_fValid`.
- `SetAsEvictable()` `0x7FF4E0DC83C`: `m_fEvictable = true`, then `Manager().Use(*this)`, inside a one-call
  `CD3DUseContextGuard` on the device when no use context is open (so the resource ends up in the current frame's list).
- `SetAsNotEvictable()` `0x7FF4E116728`: `CD3DResourceManager::SetAsNotEvictable(this)`.
- `InvalidateAndDestroy()` `0x7FF4E11767C`: `CD3DResourceManager::InvalidateAndDestroyResource(this)`.
- `DestroyAndRelease()` `0x7FF4E0F6AB0`: `m_fValid = false`, `m_pManager->UnusableNotification(this)` (destroys the D3D objects now
  and detaches), then drops the caller's reference (`delete` at zero).

## Relationships
`CD3DResourceManager` (the lists and the accounting), `CD3DUseContextGuard`, `CMILPoolResource`.

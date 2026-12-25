# CD3DUseContextGuard

**Base:** none · **Implements:** none · **Size:** 16 bytes (device pointer + nesting depth)
**Source:** `export/classes/CD3DUseContextGuard.c` (2 functions)
**Re-implementation:** `src/CD3DUseContextGuard.h/.cpp` (layer 7a) · **Tests:** `Device_ResourceManagerLifetime` (through `SetAsEvictable`)

## Purpose
A scope guard. Constructing it on a device enters a **use context**: the device's resource-manager use depth goes up, so resources touched inside the scope are treated as in use (not evictable). Destroying it leaves the context via `CD3DResourceManager::ExitUseContext`. It is used by `CD3DResource::SetAsEvictable` (group 6 resource layer) when no context is active.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CD3DDeviceLevel1*` | m_pDevice | the device whose resource manager is used |
| +0x08 | `DWORD` | m_depth | the nesting depth after entry (value of the device's use-depth counter at construction) |

## Methods

### CD3DUseContextGuard(CD3DDeviceLevel1 &dev) `0x7FF4E0BB5BC`
`m_pDevice = &dev`; `m_depth = ++dev.+0x532C` (the device DWORD at byte offset 5320, which is `CD3DResourceManager.+8`, the use-depth counter of the embedded manager at +0x14C0).

### ~CD3DUseContextGuard() `0x7FF4E0BC6CC`
`CD3DResourceManager::ExitUseContext(m_pDevice + 0x14C0)`.

## Relationships
- Uses `CD3DResourceManager` (`ExitUseContext`, `+8` depth counter).
- Used by `CD3DResource::SetAsEvictable` (`CD3DResource.md`).

## Open questions
None left. The counter is the resource manager's `m_uUseContextDepth` (manager +0x08, device +0x14C8; the first pass's "+0x532C" was wrong). `ExitUseContext` does not destroy anything: it only moves the context's resources to the current frame's list (`CD3DResourceManager.md`).

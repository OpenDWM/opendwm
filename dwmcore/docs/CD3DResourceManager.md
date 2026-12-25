# CD3DResourceManager

**Base:** `IMILPoolManager` (`UnusedNotification` +0x00, `UnusableNotification` +0x08) · **Size:** 0x80 (16-byte aligned for the
`SLIST_HEADER`) · **Embedded in:** `CD3DDeviceLevel1` at +0x14C0 · **Vtable:** `0x7FF4E17E7B0` · **Source:**
`export/classes/CD3DResourceManager.c` (26 functions) · **Re-implementation:** `src/CD3DResourceManager.h/.cpp` (layer 7a) ·
**Tests:** `Device_ResourceManagerLifetime` (lists, eviction, delayed release, accounting on a WARP device)

## Purpose
The video-memory bookkeeping of one device. Every `CD3DResource` is in one of four intrusive lists (through its `m_link`, +0x18):

- **not evictable** (`+0x28`);
- **previous frames** (`+0x38`), least recently used first: the eviction candidates;
- **current frame** (`+0x48`): the resources used since the last `EndFrame`;
- **use context** (`+0x58`): resources used inside an open `CD3DUseContextGuard`; the innermost context's resources are the tail.

An evictable resource moves to the use-context list at its first `Use` in a context (it records the depth in its `m_uUseContext`),
to the current frame's list when that context closes (`ExitUseContext`, in order), and to the previous frames' list at `EndFrame`
(the device's `AdvanceFrame`). A resource whose last reference went is pushed (from any thread) on the lock-free unused list
(`+0x10`, through the resource's `m_slistEntry` at +0x30) and destroyed by the device thread in `DestroyResources`; textures ask for
a delayed release and wait one more frame on the released list (`+0x20`).

Every D3D call that may allocate runs in a retry loop `do { hr = call(); } while (FreeSomeVideoMemory(hr));` (see
`CD3DDeviceLevel1.md`): on `E_OUTOFMEMORY` this frees the cheapest thing first, then evicts the least recently used resource.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `0x7FF4E17E7B0` |
| +0x08 | `UINT` | `m_uUseContextDepth` | `CD3DUseContextGuard` increments it (device +0x14C8) |
| +0x10 | `SLIST_HEADER` | `m_unusedList` | |
| +0x20 | `SLIST_ENTRY *` | `m_pReleasedList` | unused resources with a delayed release, destroyed at the next `DestroyReleasedResourcesFromLastFrame` |
| +0x28 | `LIST_ENTRY` | `m_nonEvictable` | |
| +0x38 | `LIST_ENTRY` | `m_previousFrames` | |
| +0x48 | `LIST_ENTRY` | `m_currentFrame` | |
| +0x58 | `LIST_ENTRY` | `m_useContext` | |
| +0x68 | `UINT` | `m_cbVideoMemory` | the sum of the registered resources' `m_cbSize` |
| +0x6C | `UINT` | `m_cbVideoMemoryPeak` | |
| +0x70 | `CD3DDeviceLevel1 *` | `m_pDevice` | |
| +0x78 | `SLIST_ENTRY *` | `m_pRecycledList` | OpenDWM: textures waiting for their next user, each with a reference |

## Recycled textures (OpenDWM)
A composition of effect brushes makes and drops dozens of intermediate textures a frame, and making one costs more than
drawing to it. An intermediate (`CDrawingContext::CreateIntermediate`, usage flag 8 of `IMILRenderTarget.h`) is
`m_fRecyclable`: when its last reference goes the manager keeps it, and `TakeRecycledTexture(desc)` gives it to the next
one with the same description. One whose surface is still held is not given out. After `c_cMaxRecycledFrames` (60) frames
without a user it is destroyed. A device that draws nothing counts no frames: `CD3DDeviceLevel1::TrimMemory` frees them all
(`ReleaseAllRecycled`) after 4 seconds without one.
They stay in the accounted video memory, and `FreeSomeVideoMemory` frees them before it evicts anything.

## Methods
- `CD3DResourceManager()` `0x7FF4E104420`: empty lists, `InitializeSListHead`, zero counters. `~` `0x7FF4E1178C0`: nothing (the
  device calls `DestroyAllResources` first). `Init(pDevice)` `0x7FF4E10448C`.
- `RegisterResource(r)` `0x7FF4E0DD320`: evictable: tail of the use-context list, then `Use(r)`; otherwise the not-evictable list.
  Then `AddToVideoMemoryUsage(r.m_cbSize)`.
- `Use(r)` `0x7FF4E0BF178`: for an evictable resource with `m_uUseContext == 0`: record the current depth and move it to the tail
  of the use-context list.
- `ExitUseContext()` `0x7FF4E0BC6F0`: walks back from the use-context list's tail while `m_uUseContext` equals the depth, clearing
  it, cuts that run out and appends it (in order) to the current frame's list; depth - 1.
- `SetAsNotEvictable(r)` `0x7FF4E116744`: an evictable resource moves to the not-evictable list, `m_fEvictable = false`.
- `EndFrame()` `0x7FF4E0C36A0`: appends the current frame's list to the previous frames' list.
- `DestroyReleasedResourcesFromLastFrame()` `0x7FF4E0B44D8` / `DestroyListOfReleasedResources(list)` `0x7FF4E0B44F0`: detaches the
  released list; `DestroyResource` and `delete` each; returns the count.
- `DestroyResources(style)` `0x7FF4E0B4534`: flushes the unused list; with `style` 0 (`HonorDelayedRelease`) a resource whose
  `RequiresDelayedRelease` (+0x20) is true goes to the released list (not counted); the others (all of them with style 1) are
  destroyed and deleted. Returns the number destroyed.
- `FreeSomeVideoMemory(hr)` `0x7FF4E0BA3A4`: false unless `hr == E_OUTOFMEMORY`. Else true after the first step that does
  something: `DestroyReleasedResourcesFromLastFrame`; `DestroyResources(0)`; `DestroyReleasedResourcesFromLastFrame` again; evict
  the head of the previous frames' list (`FindLRUResourceInAPreviousFrame` `0x7FF4E157968`), else the tail of the current
  frame's (`FindMRUResourceInCurrentFrame` `0x7FF4E157984`); false when both are empty. Eviction: `InterlockedIncrement(m_cRef)`;
  if that gave 1, the last reference is being dropped on another thread: reset to 0 and `Sleep(1)` (still true, so the caller
  retries); otherwise `InvalidateAndDestroyResource` and drop the extra reference (delete at zero).
- `TryReleaseNonResidentVideoMemoryResources()` `0x7FF4E1171F8` / `...InList(list)` `0x7FF4E117220`: for each resource of the
  previous frames that is not being released: `CheckD3DResidencyAndDestroy` (+0x30), `Release`. Then `DestroyResources(0)`.
- `AreActiveResources()` `0x7FF4E117898`: any of the four lists non-empty.
- `DestroyAllResources()` `0x7FF4E117A44`: if active: `DestroyReleasedResourcesFromLastFrame`, `DestroySomeActiveResources`
  (`0x7FF4E117AAC`, the four lists through `DestroyListOfResources` `0x7FF4E117B00`, which destroys each resource it can pin and
  counts those whose last reference is going), then `Sleep(1)` until the unused list holds that many, and `DestroyResources(1)`.
- `DestroyResource(r)` `0x7FF4E0DDE28`: `r->ReleaseD3DResources()` (+0x28), `r->m_pManager = nullptr`, unlink,
  `SubtractFromVideoMemoryUsage`. `InvalidateAndDestroyResource(r)` `0x7FF4E116E54`: `m_fValid = false` first.
- `AddToVideoMemoryUsage(cb)` `0x7FF4E0DD364` / `SubtractFromVideoMemoryUsage(cb)` `0x7FF4E0DDE70`: with `g_pMediaControl`, the
  shared counters `dwVideoMemory` (+0x40 of the file), its peak (+0x48) and low-water mark (+0x44) (see `CMediaControl.md`); then the
  own counter and peak.
- `UnusedNotification(r)` `0x7FF4E0DDEA0`: `InterlockedPushEntrySList(&m_unusedList, &r->m_slistEntry)`.
- `UnusableNotification(r)` `0x7FF4E0F6AEC`: `DestroyResource(r)`, then `DestroyReleasedResourcesFromLastFrame()`.

## Relationships
`CD3DResource` and its subclasses, `CD3DUseContextGuard`, `CD3DDeviceLevel1` (owner; `AdvanceFrame` calls `EndFrame` and the
destroys), `CMediaControl`.

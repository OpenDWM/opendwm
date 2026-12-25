# CHwBrushPoolManager
**Base:** none (pool manager; implements the `IMILPoolManager` callbacks used by the pooled brushes) · **Implements:** `IMILPoolManager`-style notifications (`UnusedNotification`, `UnusableNotification`) plus `Release`; the concrete subclass `CHwLinearGradientBrushPoolManager` supplies `CreateHwBrush` · **Size:** 0x58 bytes (fields to +0x50, plus the SList header at +0x08)
**Source:** export/classes/CHwBrushPoolManager.c (11 functions)

## Purpose
Recycling pool for **cacheable pool brushes** (`CHwCacheablePoolBrush` and its gradient subclass `CHwLinearGradientBrush`). Brushes that have no references are kept on an unused list instead of being destroyed, so that a later gradient with the same shape can reuse one (`AllocateHwBrush` takes an unused brush, asks it to take the new brush context, and returns it). Brushes that become unusable are removed from the lists. The manager itself is reference-counted (`+0x48`) by the brushes it has issued, and deletes itself when the last brush and the owner drop their references.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwBrushPoolManager::vftable` (`CreateHwBrush` slot is virtual, overridden by `CHwLinearGradientBrushPoolManager`) |
| +0x08 | `SLIST_HEADER` (16 bytes) | m_unusedSList | interlocked list of brushes reported unused by `UnusedNotification` (entries at `brush+0x40`) |
| +0x20 | `LIST_ENTRY` (16 bytes) | m_activeList | circular list of all live brushes (`AddToList` links `brush+0x50`); sentinel is `this+0x20` |
| +0x30 | `UINT` | m_activeCount | count of entries in `m_activeList` (decremented by `Remove`) |
| +0x38 | `void*` | m_unusedHead | consolidated unused list (singly linked through `brush+0x40`) |
| +0x40 | `void*` | m_unusedTail | last element of the consolidated unused list |
| +0x48 | `LONG` | m_refCount | combined count: +1 per issued brush (`AllocateHwBrush`), -1 per `UnusedNotification` and per owner `Release`; the manager is deleted on the transition to -1 |
| +0x50 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument) |

## Methods
### 0x7FF4E1044F0 `CHwBrushPoolManager(CD3DDeviceLevel1 *device)` (ctor)
vptr; `InitializeSListHead(this+8)`; `m_activeList` empty (both links to `this+0x20`); `m_activeCount = 0`; `m_unusedHead = m_unusedTail = NULL`; `m_refCount = 0`; `m_pDevice = device`.

### 0x7FF4E117E60 `~CHwBrushPoolManager(void)`
vptr; `ReleaseUnusedBrushes()`.

### 0x7FF4E117E74 `ReleaseUnusedBrushes(void)`
`ConsolidateUnusedLists()`; for each entry of the consolidated unused list: release the brush's pool-resource view (`brush+8`, `vt[2]` with flag 1, i.e. delete); then `m_unusedHead = NULL`, `m_unusedTail = NULL`… (the decompile sets `m_unusedTail = 0` and `m_unusedCount = 0`).

### 0x7FF4E117EA4 `ConsolidateUnusedLists(void)`
`InterlockedFlushSList(this+8)` moves all pending unused brushes into the consolidated singly-linked list (`m_unusedHead`/`m_unusedTail`), counting each one (the count field at +0x38 region). Called before any allocation or release.

### 0x7FF4E1182A0 `Release(void)`
`ReleaseUnusedBrushes()`; `MarkAllBrushesInvalid()`; `m_refCount--`; if it reaches -1, delete the manager (`vt[2]` with flag 1).

### 0x7FF4E1182F0 `MarkAllBrushesInvalid(void)`
Walks `m_activeList` and clears each brush's `m_valid` (`+0x60`, i.e. the DWORD 16 bytes past its list node `+0x50`). A brush whose `IsValid` is false is re-realized the next time it is issued (see `CHwLinearGradientBrush.md`).

### 0x7FF4E15C9E4 `AddToList(CHwCacheablePoolBrush *b)`
Inserts `b+0x50` at the head of `m_activeList`.

### 0x7FF4E15CA04 `Remove(CHwCacheablePoolBrush *b)`
Walks the consolidated unused list for `b` and unlinks it; `m_activeCount` is decremented when it was found (the decompile's `--*(this+12)` is on the active count, the unused-list walk uses `brush+0x40` links).

### 0x7FF4E15CA50 `UnusedNotification(CMILPoolResource *r)`
`InterlockedPushEntrySList(this+8, r - 8 + 0x40)` (the brush's SList entry); `m_refCount--`; delete the manager at -1.

### 0x7FF4E15CAA4 `UnusableNotification(CMILPoolResource *r)`
`Remove(r - 8)`: the brush is removed from the consolidated unused list.

### 0x7FF4E15CAC0 `HRESULT AllocateHwBrush(CMILBrush *brush, CHwBrushContext const &ctx, CHwBrush **out)`
```
ConsolidateUnusedLists()
hr = E_FAIL-like 0x80004005? : the decompile starts with v8 = -2147467259 (0x80004005 E_FAIL)
do {
    b = m_unusedHead; if (!b) break
    Remove(b)                                                  // take it off the unused list
    if (b->vt[+32]()) {                                        // IsValid-like check (vt slot 4)
        hr = b->vt[+40](b, brush, ctx)                         // SetBrushAndContext (slot 5)  // DoStackCapture 443 (0x1BB) on failure
        if (hr >= 0) goto issue
    }
    if (hr < 0) { b->pool-view->Release(); continue }          // unusable: drop it and try the next
issue:
    *out = b + 0x20 (IMILRefCount view); AddRef(the view)
} while (hr < 0)
if (hr < 0) hr = CreateHwBrush(brush, ctx, out)                // virtual, subclass creates a new brush
if (hr >= 0) m_refCount++ (InterlockedAdd)
```
(The decompile's loop structure is followed; the failure values and the exact `vt` slot numbers are as read.)

## Constants
- `E_FAIL`-class `0x80004005` (the initial loop result), `DoStackCapture` 443 (0x1BB).
- Brush view offset `+0x20` (IMILRefCount view of the brush) returned in `*out`.

## Relationships
- Subclass: `CHwLinearGradientBrushPoolManager` (`CHwLinearGradientBrushPoolManager.md`) creates `CHwLinearGradientBrush` objects.
- Owned by `CHwBrushPool` (`CHwBrushPool.md`, `+0x08`) and through it by `CHwSurfaceRenderTargetSharedData`.
- Brushes: `CHwCacheablePoolBrush` (`CHwCacheablePoolBrush.md`), `CHwLinearGradientBrush` (`CHwLinearGradientBrush.md`).

## Open questions
1. The count field of the consolidated list: the decompile increments `+0x38` (`LODWORD(this[3].Alignment)`), which is the `m_unusedCount` (not in the table above); the table shows the unused head at +0x38. Re-check the struct layout in the asm (`disasm/CHwBrushPoolManager.asm`) since the `SLIST_HEADER` alignment makes the offsets easy to misread.
2. The vtable slot numbers used by `AllocateHwBrush` (`+32` IsValid, `+40` SetBrushAndContext) and the `Release` of the pool-resource view were read from the byte offsets of the brush; confirm against `CHwCacheablePoolBrush`'s vtables.

## Re-implementation (layer 7b)
`src/CHwBrushPoolManager.h/.cpp`: 0x60 bytes, 16-aligned: SLIST of unused brushes +0x10, the list of its brushes +0x20, count +0x30, head +0x38, tail +0x40, reference count +0x48, device +0x50.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

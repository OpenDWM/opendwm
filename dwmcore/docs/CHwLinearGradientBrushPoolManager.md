# CHwLinearGradientBrushPoolManager
**Base:** `CHwBrushPoolManager` (whole base, +0x00..+0x58) · **Implements:** as the base · **Size:** the base size (0x58); the object itself is allocated by `CHwBrushPool::Init` with `g_pProcessHeap->Alloc(80)`
**Source:** export/classes/CHwLinearGradientBrushPoolManager.c (1 function)

## Purpose
The gradient-specific subclass of the brush pool manager: its only override is `CreateHwBrush`, which makes a new `CHwLinearGradientBrush` (128 bytes) when no unused brush of the pool fits (`CHwBrushPoolManager::AllocateHwBrush` falls back to it). The new brush is registered on the active list and returned with an extra reference.

## Methods
### 0x7FF4E15CBA8 `HRESULT CreateHwBrush(CMILBrush *brush, CHwBrushContext const &ctx, CHwBrush **out)` (virtual, overrides the base)
```
*out = NULL
b = g_pProcessHeap->Alloc(128)                                 // DoStackCapture 520 (0x208) on failure (E_OUTOFMEMORY)
if (b) b = CHwLinearGradientBrush::CHwLinearGradientBrush(b, this (pool manager), m_pDevice (+0x50 of the manager))
if (b) {
    hr = b->vt[SetBrushAndContext](brush, ctx)               // CHwLinearGradientBrush slot 5 (IMILCacheableResource view)
    if (hr >= 0) {
        CHwBrushPoolManager::AddToList(this, b)              // link on the active list
        *out = b + 0x20                                      // IMILRefCount view
        b.IMILRefCount->AddRef()
    } else {
        DoStackCapture(hr, 0x20E (526))                      // on failure: release the brush (its pool view, delete)
        b.pool-view->Release()
    }
} else { hr = E_OUTOFMEMORY; DoStackCapture(hr, 520) }
return hr
```

## Constants
- Allocation size: 128 bytes (the brush), 80 bytes (the manager, in `CHwBrushPool::Init`).
- `DoStackCapture` lines: 520 (0x208, allocation), 526 (0x20E, bind failure).
- `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Subclass of `CHwBrushPoolManager` (`CHwBrushPoolManager.md`); creates `CHwLinearGradientBrush` (`CHwLinearGradientBrush.md`).
- Created by `CHwBrushPool::Init` (`CHwBrushPool.md`) for the gradient brushes of a device.

## Open questions
1. The device argument: the decompile passes `*(this+0x50)` (the manager's device, set by the base ctor as `m_pDevice`) to the brush ctor, which stores it at `+0x30`; confirm.

## Re-implementation (layer 7b)
`src/CHwLinearGradientBrushPoolManager.h/.cpp`: `CreateHwBrush` makes a `CHwLinearGradientBrush` (lines 520/526).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

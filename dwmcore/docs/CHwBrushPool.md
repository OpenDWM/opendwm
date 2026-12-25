# CHwBrushPool
**Base:** none · **Implements:** none (a device-side dispatcher; the objects it hands out implement `IMILRefCount` / `IHwPrimaryColorSource`) · **Size:** 0x18 bytes (three pointers), embedded in `CHwSurfaceRenderTargetSharedData` at `+0x08` (its constructor is called there, `CHwSurfaceRenderTargetSharedData.c`)
**Source:** export/classes/CHwBrushPool.c (4 functions)

## Purpose
The per-device **brush dispatcher**: given a MIL brush and a `CHwBrushContext`, it returns the HW brush object that renders it. The kind of brush (the brush's type code from its `GetType`-style virtual, `vt[3]`) selects the path:
- `1` **solid**: the pool's one `CHwSolidBrush` gets the colour (`SetColor`) and is returned;
- `2` **gradient** (and other pool-managed brushes): `CHwBrushPoolManager::AllocateHwBrush` allocates (or reuses) a pooled brush;
- `3` **bitmap**: the pool's `CHwBitmapBrush` is bound to the brush (`SetBrushAndContext`), which derives the bitmap colour source (`CHwBitmapColorSource::DeriveFromBrushAndContext`);
- anything else: `E_NOTIMPL` (`0x80004001`) with `DoStackCapture` 679.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CHwSolidBrush*` | m_pSolid | the solid-colour brush (created in `Init`, 80-byte allocation, `CHwSolidBrush` ctor) |
| +0x08 | `CHwBrushPoolManager*` | m_pManager | pool manager for pooled brushes (gradients etc.), created in `Init` |
| +0x10 | `CHwBitmapBrush*` | m_pBitmap | the bitmap brush, created in `Init` (its device pointer is the `+0x10` value the brush uses) |

## Methods
### 0x7FF4E104548 `CHwBrushPool::CHwBrushPool(void)` (ctor)
All three pointers NULL.

### 0x7FF4E104DA4 `HRESULT Init(CD3DDeviceLevel1 *device)`
Creates the solid brush (`CHwSolidBrush::CHwSolidBrush(device)`, 80 bytes), the pool manager (`CHwBrushPoolManager`, for the pooled brushes) and the bitmap brush (`CHwBitmapBrush::CHwBitmapBrush(device)`); on any failure the already-created ones are released. (Allocation sizes and the exact error codes were not all read.)

### 0x7FF4E0BF750 `HRESULT GetHwBrush(CMILBrush *brush, CHwBrushContext const &ctx, CHwBrush **out)`
```
kind = brush->vt[3]()                                   // brush type: 1 solid, 2 pooled, 3 bitmap
switch (kind) {
case 1:  CHwSolidBrush::SetColor(m_pSolid, brush->colour (at brush+8))  ; *out = m_pSolid ; AddRef
case 2:  hr = m_pManager->AllocateHwBrush(brush, ctx, out)              // DoStackCapture 664 (0x298) on failure
case 3:  hr = CHwBitmapBrush::SetBrushAndContext(m_pBitmap, brush, ctx)  // DoStackCapture 672 (0x2A0)
         *out = m_pBitmap
default: *out = NULL; hr = E_NOTIMPL (0x80004001); DoStackCapture 679 (0x2A7)
}
```
(The `SetColor` argument is the brush's colour block at `brush+0x08`.)

## Constants
- Brush kind codes: `1` solid, `2` pooled (gradient and similar), `3` bitmap.
- `E_NOTIMPL` `0x80004001`.
- `DoStackCapture` lines: 664, 672, 679.
- Allocation size of the solid brush: 80 bytes.

## Relationships
- Owned by `CHwSurfaceRenderTargetSharedData` (`CHwSurfaceRenderTargetSharedData.md`, which is embedded in `CD3DDeviceLevel1`).
- Uses `CHwSolidBrush` (`CHwSolidBrush.md`), `CHwBrushPoolManager` (`CHwBrushPoolManager.md`), `CHwBitmapBrush` (`CHwBitmapBrush.md`), `CHwBrushContext` (`CHwBrushContext.md`).
- Brush objects come from the MIL brush classes `CMILBrushSolid`, `CMILBrushGradient`, `CMILBrushBitmap` (outside this group).

## Open questions
1. The brush type code: the value returned by `vt[3]` of `CMILBrush` (confirm the enum values in the `CMILBrush` class, outside this group).
2. The `Init` allocations and failure cleanup were summarised, not read line by line.

## Re-implementation (layer 7b)
`src/CHwBrushPool.h/.cpp` · tests: Pipeline_*Fill. `Init`, the destructor and `GetHwBrush` (solid brushes from the pool's one `CHwSolidBrush`, linear gradients from the pool manager, bitmap brushes through `CHwBitmapColorSource::DeriveFromBrushAndContext`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

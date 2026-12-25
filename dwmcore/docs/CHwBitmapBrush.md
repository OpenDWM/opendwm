# CHwBitmapBrush
**Base:** none (brush; primary `IMILRefCount` view, secondary `IHwPrimaryColorSource` view at +0x08) · **Implements:** `IMILRefCount`, `IHwPrimaryColorSource` · **Size:** 0x20 bytes (vptr, vptr, device, derived colour source)
**Source:** export/classes/CHwBitmapBrush.c (5 functions)

## Purpose
The HW **bitmap brush**: a brush whose colour comes from a bitmap. One object per device lives in the brush pool (`CHwBrushPool`, `+0x10`). `SetBrushAndContext` derives the bitmap colour source for the MIL bitmap brush (`CHwBitmapColorSource::DeriveFromBrushAndContext`) and keeps it in `+0x18`; `SendOperations` hands the device-side source to the pipeline builder.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (IMILRefCount) | `CHwBitmapBrush::vftable{for IMILRefCount}` @ `0x7FF4E17A898` |
| +0x08 | `void*` | vptr (IHwPrimaryColorSource) | `CHwBitmapBrush::vftable{for IHwPrimaryColorSource}` @ `0x7FF4E17B108` |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument) |
| +0x18 | `CHwColorSource*` | m_pColorSource | the derived bitmap colour source (`CHwBitmapColorSource` or a solid texture source); NULL until `SetBrushAndContext`; released by the `Release` method below |

## Methods
### 0x7FF4E104E90 `CHwBitmapBrush::CHwBitmapBrush(CD3DDeviceLevel1 *device)` (ctor)
`m_pColorSource = NULL; m_pDevice = device;` vptrs: `{IMILRefCount}` at +0, `{IHwPrimaryColorSource}` at +8.

### 0x7FF4E1186B8 `~CHwBitmapBrush(void)`
Restores the two vptrs only (the colour source is released by `Release`, called by the pool).

### 0x7FF4E0BB97C `ULONG Release(void)` (IMILRefCount view)
```
if (m_pColorSource) { m_pColorSource->vt[1]() (Release); m_pColorSource = NULL }
return 0
```
(The method releases the derived source so that the pool can rebind the brush; it does not free the brush.)

### 0x7FF4E0BF7E8 `HRESULT SetBrushAndContext(CMILBrush *brush, CHwBrushContext const &ctx)`
```
hr = CHwBitmapColorSource::DeriveFromBrushAndContext(m_pDevice,
        (IMILBitmapSource*)(brush - 24) (the brush's bitmap source view, NULL-safe),
        ctx, &m_pColorSource)                               // DoStackCapture 133 (0x85) on failure
```
`DeriveFromBrushAndContext` creates or reuses the realized texture source for the brush's bitmap and the context (see `CHwBitmapColorSource.md`, `DeriveFromBitmapAndContext`).

### 0x7FF4E0BB9A8 `HRESULT SendOperations(CHwPipelineBuilder *pb)` (IHwPrimaryColorSource slot 0)
```
hr = pb->vt[1](pb, m_pDevice)                           // DoStackCapture 162 (0xA2) on failure
```
(As in `CHwTexturedColorSourceBrush`, the decompile passes `this+0x10`. The builder slot 1 receives the colour source owner; confirm, see Open questions.)

## Constants
- `DoStackCapture` lines: 133 (0x85) for `SetBrushAndContext`, 162 (0xA2) for `SendOperations`.

## Relationships
- Created in `CHwBrushPool::Init`, dispatched by `CHwBrushPool::GetHwBrush` for brush kind 3 (`CHwBrushPool.md`).
- Uses `CHwBitmapColorSource::DeriveFromBrushAndContext` (`CHwBitmapColorSource.md`), `CHwBrushContext` (`CHwBrushContext.md`).

## Open questions
1. `SendOperations` passes the device pointer, not `m_pColorSource`, to the builder (same pattern as `CHwTexturedColorSourceBrush`). Check the asm: the source at `+0x18` is the plausible argument; if the builder wants the source, this is a bug in the decompile reading.
2. The brush-to-bitmap-source conversion `brush - 24` is the IMILBitmapSource view of the bitmap brush (inferred from the constant offset; confirm with `CMILBrushBitmap`).

## Re-implementation (layer 7b)
`src/CHwBitmapBrush.h/.cpp`: 0x20 bytes; Release drops the colour source.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

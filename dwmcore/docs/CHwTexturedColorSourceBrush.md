# CHwTexturedColorSourceBrush
**Base:** none (brush wrapper; primary `IMILRefCount` view, secondary `IHwPrimaryColorSource` view at +0x08) · **Implements:** `IMILRefCount`, `IHwPrimaryColorSource` · **Size:** 0x20 bytes (vptr, vptr, device, source pointer)
**Source:** export/classes/CHwTexturedColorSourceBrush.c (3 functions)

## Purpose
A thin HW brush that **wraps an existing `CHwTexturedColorSource`** (a textured source owned elsewhere, usually a `CHwBitmapColorSource` built for a bitmap brush) so that the pipeline can treat it as a brush. It stores the device and the source pointer and forwards `SendOperations` to the pipeline builder with the device value.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (IMILRefCount) | `CHwTexturedColorSourceBrush::vftable{for IMILRefCount}` @ `0x7FF4E17A6B8` |
| +0x08 | `void*` | vptr (IHwPrimaryColorSource) | `CHwTexturedColorSourceBrush::vftable{for IHwPrimaryColorSource}` @ `0x7FF4E17E2B0` |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument 2) |
| +0x18 | `CHwTexturedColorSource*` | m_pSource | the wrapped source (ctor argument 3); not AddRef'd here (see Open questions) |

## Methods
### 0x7FF4E0CE788 `CHwTexturedColorSourceBrush::CHwTexturedColorSourceBrush(CD3DDeviceLevel1 *device, CHwTexturedColorSource *source)`
`m_pDevice = device; m_pSource = source`; `vptr(+0) = {IMILRefCount}`; `vptr(+8) = {IHwPrimaryColorSource}`.

### 0x7FF4E0CE850 `~CHwTexturedColorSourceBrush(void)`
Restores both vptrs only. The source is not released.

### 0x7FF4E0CE86C `HRESULT SendOperations(CHwPipelineBuilder *pb)` (IHwPrimaryColorSource slot 0)
```
hr = pb->vt[1](pb, m_pDevice)                // send the textured colour source to the builder (slot 1); DoStackCapture 92 (0x5C) on failure
return hr
```
(The decompile passes `this+0x10` as the second argument; the value is the device pointer. The builder slot 1 takes the colour-source owner. Confirm in `CHwPipelineBuilder`.)

## Constants
- `DoStackCapture` line 92 (0x5C).

## Relationships
- Wraps `CHwTexturedColorSource` (`CHwTexturedColorSource.md`), created by the bitmap brush path (`CHwBitmapBrush.md`, `CHwBrushPool.md`).

## Open questions
1. The source pointer is not reference-counted by this class; confirm the owner keeps it alive (the brush pool).
2. `SendOperations` forwards the device pointer (`this+0x10`) instead of the source (`this+0x18`) in the decompile; check the asm (this may be an LTCG argument mix-up, the source is the more plausible argument).

## Re-implementation (layer 7b)
`src/CHwTexturedColorSourceBrush.h/.cpp`: 0x20 bytes.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

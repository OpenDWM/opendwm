# CHwBrush

**Base:** `IMILRefCount`, `IHwPrimaryColorSource` (at +0x08) · **Size:** 0x18 · **Source:** `src/CHwBrush.h`

The base of the HW brushes the brush pool hands out (`CHwSolidBrush`, `CHwBitmapBrush`, `CHwTexturedColorSourceBrush`,
`CHwCacheablePoolBrush` and its `CHwLinearGradientBrush`). The pipeline builder reads it through its
`IHwPrimaryColorSource` (`SendOperations`), which the diffuse shader passes as `brush + 8`.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `IMILRefCount` (AddRef, Release, deleting destructor) |
| +0x08 | vptr | | `IHwPrimaryColorSource` (`SendOperations`) |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | |

## Re-implementation (layer 7b)
`src/CHwBrush.h` · tests: Pipeline_*Fill.

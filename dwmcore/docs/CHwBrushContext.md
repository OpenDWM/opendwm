# CHwBrushContext
**Base:** none (value type passed by reference to the brush code) · **Implements:** none · **Size:** 0x18 bytes as seen by the two methods (a 16-byte bounds block at +0x34..+0x44, a 4-byte flag area and a matrix pointer in the output record)
**Source:** export/classes/CHwBrushContext.c (2 functions, one per matrix-space overload)

## Purpose
The per-draw context of a brush: where the brush's content is realized (the bounds in realization space) and which transform applies. `GetRealizationBoundsAndTransforms` builds the record the HW brush needs (bounds, a transform matrix pointer, a flag). The choice of transform depends on two flag bytes of the owning brush (`brush+320`, `brush+321`): when either is set the transform is the **world-space** one, otherwise the **sample-space** one. The two overloads serve the bitmap brush (`CMILBrushBitmap`) and the generic matrix case.

## Field layout (as read from the methods)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x34..+0x43 | `__m128i` (16 bytes) | m_bounds | copied from the context (`a1 + 52`): the realization bounds rectangle |
| +0x44 (out: `a5+16`) | `void*` | m_pTransform | pointer to a 0x40-byte matrix (copy) |
| +0x4C (out: `a5+24`) | `BYTE` | m_flag | 0 |

## Methods
### 0x7FF4E0BFB1C `GetRealizationBoundsAndTransforms(CMILBrushBitmap *brush, CBaseMatrix *sampleSpaceOut, ...)`
```
CMILBrushBitmap::GetBitmapToSampleSpaceTransform(brush, ctx.m_matrix, out)          // out = bitmap-to-sample matrix
if (brush->flag321 || brush->flag320) CMILBrushBitmap::GetBitmapToWorldSpaceTransform(brush, pMatrixCopy)
else memcpy(pMatrixCopy, out, 0x40)                                                  // reuse the sample-space matrix
record.bounds = ctx.bounds (16 bytes); record.pTransform = pMatrixCopy; record.flag = 0
```

### 0x7FF4E15B890 `GetRealizationBoundsAndTransforms(CMatrix<RealizationSampling, ...> const &a2, CBaseMatrix *out, void *matrixCopy, record *a5)`
```
out = ctx.matrix * a2                                       // CBaseMatrix::SetToMultiplyResult
src = (brush->flag321 || brush->flag320) ? a2 : out
memcpy(matrixCopy, src, 0x40)
record.bounds = ctx.bounds; record.pTransform = matrixCopy; record.flag = 0
```
So the sample-space overload multiplies the context matrix by the given matrix; in world-space mode it passes the given matrix straight through, otherwise the product.

## Constants
- Brush flags: `+320` and `+321` (bytes) on the owning brush: world-space selection.
- Matrix size: 0x40 bytes (4x4 float matrix, `CBaseMatrix`).

## Relationships
- Used by all HW brushes when they are realized (`CHwBitmapBrush`, `CHwLinearGradientBrush`, `CHwBrushPool::GetHwBrush` passes it as the `CHwBrushContext const &` argument).
- Uses `CMILBrushBitmap::GetBitmapToSampleSpaceTransform` / `GetBitmapToWorldSpaceTransform` (MIL brush class, outside this group), `CBaseMatrix::SetToMultiplyResult`.

## Open questions
1. The field offsets (+52 bounds) are from the decompile's `a1` (a `const CBaseMatrix **`, so offsets are in bytes from the context object): verify the context struct layout in the caller (`CHwBrushPool::GetHwBrush`) before fixing the header.
2. Which exact bounds (`+52..+68`) they are (realization rectangle, probably `TMilRect<float>`).

## Re-implementation (layer 7b)
`src/CHwBrushContext.h/.cpp`: the `CContextState` (layer 9) fields are read by offset (world-space flags +0x140/+0x141, render options pointer +0x160: interpolation mode +0x54, prefilter +0x58/+0x5C). Both `GetRealizationBoundsAndTransforms` overloads done.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

# CBaseMatrixStack

**Base:** none · **Implements:** none · **Size:** 0x20 bytes (the embedded `CWatermarkStack<CBaseMatrix,8,2,8>`; derived from the use at CPreComputeContext+880 and CDrawingContext)
**Source:** export/classes/CBaseMatrixStack.c (6 functions)

## Purpose
Stack of accumulated world-space transforms (4x4 float `CBaseMatrix`, 64 bytes each). It is the transform stack of the
render pass: CPreComputeContext (at +880) and CDrawingContext (at its matrix-stack member) push one matrix per visual
transform, offset or layer, and read `Top()` as the current world transform (`PageInPixels` space). The class is a
thin wrapper: the object IS the watermark stack (no vptr), so `this` is the `CWatermarkStack` at +0.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CWatermarkStack<CBaseMatrix,8,2,8> | (base) | count +0x00, capacity +0x04, tick +0x08, data +0x10, high-water +0x18 (see CWatermarkStack.md) |

## Vtable
None.

## Methods
### 0x7FF4E0B6FC0 Push(const CMILMatrix *m, bool multiply)
- If the stack is empty, or `multiply == false`: push `*m` as is (CWatermarkStack::Push, failure line 54).
- Else: `top = Top()`; `out = D2DMatrixMultiply(m, top)`; push `out` (failure lines 61 for Top, 68 for the push).
  The product is `m * top` in the row-vector convention (the new matrix is applied first, then the parent).
Returns the HRESULT.

### 0x7FF4E0B8770 PushOffset(float dx, float dy)
- If empty: push identity with translation (dx, dy) (`D2DMatrixIdentity`, then m[12]=dx, m[13]=dy; failure line 101).
- Else: `top = Top()`; the new translation is the old one plus `(dx,dy)` transformed by the top's 2x2 part:
  `m[12] += top[0]*dx + top[4]*dy`, `m[13] += top[1]*dx + top[5]*dy`; the other entries are copied from top (push, failure lines 109, 122).
  Note: this is a pre-offset in the current local space; the rotation/scale of the parent applies to the offset.

### 0x7FF4E154328 PushPostOffset(float dx, float dy)
- Pushes `identity` with translation (dx,dy) if empty (failure 162); otherwise the post-multiplied variant (the offset is added to the top's translation without rotating it; see the code at that address).

### OpenDWM: 4x4 transforms (`../../docs/dcomp-plan.md` D4; `Matrix3D.md`)
- `PushProjective(const CMILMatrix *m)`: `m * top`, divided by w at the plane's origin (`Matrix3D::NormalizeW`), pushed
  (line 41001). A visual's 3D transform and its offset with a z go so.
- `PushOffset` and `PushPostOffset` under a projective top (w varying over the plane): the offset is a translation
  matrix, pre-multiplied (`PreMultiply`) or multiplied (`Multiply`), since adding it to the translation row ignores w;
  `PushPostOffset` takes that path for any top whose w column is not (0, 0, 0, 1). Otherwise the original's paths.

### 0x7FF4E0B66F4 Pop()
`CWatermarkStack::Pop` on this (count--; no-op if already empty).

### 0x7FF4E0B9330 Top(CBaseMatrix *out)
If empty: copies `IdentityMatrix` (global, the identity 4x4). Else copies the top element.

### 0x7FF4E0E88DC GetTopByReference() (thunk)
Returns a pointer to the top element or NULL.

## Matrix conventions (as used here)
- CBaseMatrix is a 4x4 float matrix stored row-major: elements [0..15] as floats; the 2D affine part is `m[0]=a, m[1]=b, m[4]=c, m[5]=d` and the translation is `m[12]=dx, m[13]=dy` (`CBaseMatrix::SetTranslation` writes floats 12 and 13). Points are row vectors: `p' = p * M`.
- The identity matrix is the global `IdentityMatrix` (`_global` data; see Globals.md).

## Constants
- Failure line numbers (DoStackCapture): 54, 61, 68 (Push), 101, 109, 122 (PushOffset), 162 (PushPostOffset).

## Relationships
- Used by: CPreComputeContext (PreSubgraph pushes offsets/transforms, PostSubgraph pops them; PreCompute pushes the root matrix), CDrawingContext (push/pop transforms during the draw pass).
- Element type CBaseMatrix (group 8 class, `D2DMatrix`-style helpers `D2DMatrixMultiply`, `D2DMatrixIdentity`).

## Open questions
None: `PushPostOffset` with a non-empty stack takes the top and calls `CBaseMatrix::Translate` (`MatrixAppendTranslate2D`:
`m[12] += dx`, `m[13] += dy`, not rotated by the top), then pushes it (line 173). Checked against the original by
`Diff_CRecordAndStacks`.

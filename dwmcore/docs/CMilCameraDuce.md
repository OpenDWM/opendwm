# CMilCameraDuce

**Base:** `CMilSlaveResource` (abstract camera base; the concrete camera in this group is `CMilMatrixCameraDuce`, factory type 0x03) · **Implements:** none · **Size:** n/a (abstract)
**Source:** export/classes/CMilCameraDuce.c (1 function: `PrependInverseTransform`, 0x7FF4E0E8F30).

## Purpose
Base of the 3D camera resources. Its only function applies the inverse of a camera's 3D transform to a view matrix, so that the camera's `GetViewTransform` yields the world-to-view matrix.

## Methods
### 0x7FF4E0E8F30 `HRESULT PrependInverseTransform(CMilTransform3DDuce *t, CMILMatrix *m)` (static-like, called with the camera's transform)
1. `hr = 0`. If `t != NULL`: `hr = t->vtable[+0x48](t, &tmp)` (the 3D transform's `GetRealization`, which copies its 4×4 matrix into a local temporary). Failure → return `hr`; the caller logs it (`CMilMatrixCameraDuce::GetViewTransform`, line 0x4E).
2. Invert the realised matrix and prepend it to `m` (`m = inverse(t) × m`, row-vector convention). The inversion helper is in the matrix library (not traced here).
3. Return 0. If `t == NULL`, `m` is unchanged.

## Constants
- Realisation slot +0x48 (slot 9) of the 3D transform base, consistent with `CMilMatrixTransform3DDuce::GetRealization` (slot 9).

## Relationships
- Used by: `CMilMatrixCameraDuce::GetViewTransform`.
- Transform: `CMilMatrixTransform3DDuce` (`CMilTransform3DDuce` base, not in this group).

## Open questions
1. The inversion helper and the multiplication order (`inverse(t) × m`) follow the call sequence; confirm with `CBaseMatrix` (group 2/4).
2. The 3D transform base class (`CMilTransform3DDuce`) is not in this group; its vtable was assumed from `CMilMatrixTransform3DDuce`.

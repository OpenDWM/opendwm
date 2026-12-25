# CMilPointAndSize3F

**Base:** none · **Size:** 24 bytes (six floats: origin x, y, z at +0x00..+0x08; size x, y, z at +0x0C..+0x14).
**Source:** `export/classes/CMilPointAndSize3F.c` (1 function, `ToD2DVector4Array` at `0x7FF4E0E7C10`).

## Purpose
The 3-D box `MilPointAndSize3F` (origin plus extents), as used by the 3-D mesh and bounds code. The one method converts
it to the eight corners of the box as homogeneous points (`D2DVector4`, w = 1), in the order used by the 3-D projection
code (Globals.md, the 3-D/projection free functions).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `float` | x | origin |
| +0x04 | `float` | y | |
| +0x08 | `float` | z | |
| +0x0C | `float` | dx | size along x (the decompiled `this[3]`) |
| +0x10 | `float` | dy | size along y (`this[4]`) |
| +0x14 | `float` | dz | size along z (`this[5]`) |

## Method: `0x7FF4E0E7C10 ToD2DVector4Array(D2DVector4 (&out)[8])`
Eight corners, each `(x, y, z, w)` with w = 1.0 (floats, 16 bytes each, 128 bytes total):
```
out[0] = (x,      y,      z,      1)
out[1] = (x + dx, y,      z,      1)
out[2] = (x + dx, y + dy, z,      1)
out[3] = (x,      y + dy, z,      1)
out[4] = (x,      y,      z + dz, 1)
out[5] = (x + dx, y,      z + dz, 1)
out[6] = (x + dx, y + dy, z + dz, 1)
out[7] = (x,      y + dy, z + dz, 1)
```
The first four are the face at `z`, the last four the same face at `z + dz`. (Verified by stepping through the
pseudocode's loop: each iteration reads the x, z of corner k and writes corner k+4 with z + dz.)

## Relationships
- `D2DVector4` (a 16-byte homogeneous vector, not separately documented here).
- Used by the 3-D bounds and mesh code (CMILMesh3D.md, GetBounds).

## Open questions
1. None for the layout; check the callers of `ToD2DVector4Array` for the vertex order they expect (CMILMesh3D.md).

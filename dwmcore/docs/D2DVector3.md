# D2DVector3

**Base:** none (value type) · **Size:** 12 bytes (`float x, y, z`). **Source:** `export/classes/D2DVector3.c` (1 function,
constructor `0x7FF4E0E6008`).

## Purpose
A 3-component float vector (points or directions in 3-D: the mesh positions, `CMILMesh3D::CopyPositionsFrom`, and the
projection helpers in Globals.md).

## Layout
| Offset | Name |
|--------|------|
| +0x00 | x |
| +0x04 | y |
| +0x08 | z |

## Constructor
`D2DVector3(float x, float y, float z)`: stores the three floats in order. No normalisation.

## Relationships
- `D2DMatrix` (D2DMatrix.md) for 4x4 transforms of 3-component points (row-vector convention, w = 1).
- `CMILMesh3D` (CMILMesh3D.md) stores its positions as `D2DVector3` arrays.

## Open questions
None.

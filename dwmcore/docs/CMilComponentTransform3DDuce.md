# CMilComponentTransform3DDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7a). **Base:** `CMilTransform3DDuce` (a 3D transform, type
0x0E) · **Type:** 0x4F12 `TYPE_COMPONENTTRANSFORM3D` · **Command:** 0x4F2C `MILCMD_COMPONENTTRANSFORM3D` (184 bytes).

## Purpose
A 3D transform made of components: 10240's `CComponentTransform3D` (dwmcore 10240, type 29), which the
DirectComposition decoder creates for it. Its setters (center, orientation, rotation axis and angle, scale, a matrix)
are those of a composition visual's transform properties (guess: Windows.UI.Composition's `Visual`).

## State
10240's object at +112..+287 (`ProcessUpdate` copies the command's +8..+183 there; the constructor 0x1800F8C80 sets the
defaults):

| Field | Command | Default |
|---|---|---|
| `m_rgCenter[3]` (doubles) | +0x08 | 0 |
| `m_rgOrientation[4]` (a quaternion x, y, z, w) | +0x20 | (0, 0, 0, 1) |
| `m_rgAxis[3]` | +0x40 | (0, 0, 1) |
| `m_angle` (degrees) | +0x58 | 0 |
| `m_rgScale[3]` | +0x60 | (1, 1, 1) |
| `m_matrix` (a 4x4 of floats) | +0x78 | the identity |
| `m_rgOffset[3]` | 19041's property 23 only | 0 |
| `m_rgAnchorPoint[2]` | 19041's property 22 only | 0 |

## Methods
- `ProcessUpdate`: every component (10240's `CComponentTransform3D::ProcessUpdate` 0x180118204), then `NotifyOnChanged`.
- `GetRealization` (10240's 0x18011EFA0): the matrix, then each step that is not neutral, as floats, in order:
  `Translate(-center)` (any coordinate not 0), the scale (any not 1), the rotation by the angle (not 0) about the axis
  (`D2DMatrixRotationAxis`, the angle times `0.017453292f`), the orientation (not (0, 0, 0, 1);
  `D2DMatrixRotationQuaternion`), `Translate(center)`.
- `Append`: `*pMatrix = *pMatrix · realization`.
- `IsOfType`: 0x4F12 and 0x0E.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
10240's `SetProperty` (0x18011F780) takes the rotation angle as a float (10), the center (15), the rotation axis (17) and
the scale (18) as vector3s, the orientation as a quaternion (16) and the matrix as a 4x4 (14). OpenDWM's animations drive
floats only, so `SetProperty(property, value)` takes the angle (`SetRotationAngle` 0x18011F8D0), notified when changed;
another id: `E_INVALIDARG` (41801).

D7e1 (`MilProperties.md`): `SetProperty(property, valueType, pValue)` takes a float as above, the center, axis and scale
as vector3s, the orientation as a vector4 and the matrix as a 4x4, each notified when changed
(`// BUG FIX`: to 10240 a matrix is always a change, so Start, whose expressions set the same ones every frame, was
redrawn while nothing moved); another id or type: `E_INVALIDARG`
(41805). `GetSourcePropertyValue` (0x18011F470) gives the same back (the doubles as floats); another id: 41806.

## OpenDWM: 19041 (`../../docs/dcomp-plan.md` §11)
Two more components, set as properties: the anchor point (`ComponentAnchorPoint`, a vector2: a part of the visual's size)
and the offset (`ComponentOffset`, a vector3); and the angle in radians (`ComponentRotationAngleInRadians`).
`GetRealization(width, height, pMatrix)` is the transform of a visual of that size: the first step moves by
`-(center + anchor * size)`, the offset follows it, then the scale and the rotations as above, and the last step moves back by
the center alone, so that the anchor point ends at the visual's offset. The other `GetRealization` is for a size of 0.

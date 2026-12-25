# Matrix3D

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D4). A namespace of functions (`src/Matrix3D.h`) for the
4x4 transforms of DirectComposition's visuals on the walkers' matrix stacks.

## Conventions
A matrix maps the row vector (x, y, z, 1) to (x', y', z', w') (`D2DMatrix`: m[0..3] the x row, m[12..15] the
translation row, m[3], m[7], m[11], m[15] the w column). A visual's content lies in its plane z = 0; a point of it ends
at (x' / w', y' / w'). A matrix and its positive multiples are the same transform.

Windows 7's readers of the stacks take m[0], m[1], m[4], m[5], m[12], m[13] as a 2D affine transform. That is right for
a matrix that is not projective once w at the plane's origin is 1 (`NormalizeW`), which is how the walkers keep their
tops (`CBaseMatrixStack::PushProjective`); only a projective top needs the functions here.

## Functions
- `SetToTranslation(m, x, y, z)`: the translation (a visual's offset with its z, `CMilVisual::GetOffset3D`).
- `IsProjective(m)`: w varies over the plane (m[3] or m[7] is not 0): the plane is seen in perspective.
- `KeepsPlane(m)`: m[2], m[6] and m[14] are 0, so the plane stays in itself (a 2D transform, or a perspective whose
  depth the transform mode flattened): `TransformBounds` gives bounds in the target plane
  (`CPreComputeContext::ConvertInnerToOuterBounds3D`).
- `NormalizeW(m)`: divides by m[15] when it is positive and not 1.
- `TransformPoint(m, x, y, pt)`: the plane's point; false at or behind the eye (w at most `c_rMinW` = 1e-6).
- `TransformBounds(m, rc, out)`: the bounds of the part of rc in front of the eye: its corners, the edges cut at
  w = `c_rMinW`, divided by w. Empty when none of it is in front; infinite for an infinite rc.
- `TransformRectToQuad(m, rc, corners)`: rc's quadrilateral, clockwise from its top left; false when a corner is at or
  behind the eye.
- `ProjectShape(m, shape)`: each point projected (a curve's control points as points); a shape that reaches behind the
  eye becomes the rectangle bounding its part in front. `CDrawingContext::PushLayer` projects a visual's clip so.
- `IsFacingUser(m)`: 10240's `CMILMatrix::IsFacingUser` (0x1800F42B0): the determinant of the whole matrix and that of
  its part on the plane (rows and columns x, y, w) have the same sign; a matrix that cannot be inverted faces away
  (10240's `CBaseMatrix::IsInvertableDeterminant` 0x180007310). `CMilVisual::IsBackfaced`
  uses it, and so does the walk, for whether a plane shows its back in the world (`CDrawingContext::m_fFacing`,
  19041's rule on every build).

## Relationships
`CBaseMatrixStack`, `CPreComputeContext`, `CDrawingContext`, `CMilVisual`, `platform/DCompDump.cpp`.

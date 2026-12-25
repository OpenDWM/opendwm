# ClipTransform

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7a). A value class, held by OpenDWM's clips:
`CMilRectangleGeometryDuce` (after the original's fields) and `CMilGeometryGroupDuce`.

## Purpose
A DirectComposition clip's own transform. 10240 keeps it in every `CGeometry` (+0x38, a 64-byte matrix allocated by
`CGeometry::ProcessSetTransform` 0x180107A8C) and applies it in `CGeometry::GetShapeDataNoRef` (0x180058BBC): the shape
is combined under the matrix with nothing (`CShape::Combine`, union) when the matrix is not the identity. Only clips
receive `GEOMETRY_SETTRANSFORM` (the kernel's `CBaseClipMarshaler::EmitUpdateCommands`), and the decoder's clips are
rectangle geometries and geometry groups, so OpenDWM keeps it in those two rather than in the Windows 7 geometry base,
whose subclasses' layouts are the original's.

## State
`m_fSet` (a transform was given), `m_matrix` (`CMILMatrix`: the command's 3x2 matrix as floats, the rest of the identity);
`m_pTransform`: 19041's, a registered 2D or 3D transform resource, or NULL. The last command of the two kinds counts.

## Methods
- `Set(cmd)`: the command's `{m11, m12, m21, m22, dx, dy}` doubles as floats.
- `SetResource(table, owner, cmd)` (19041's `CGeometry::ProcessSetTransform` 0x1800D52F0): the transform a handle names, 2D
  or 3D (`CMilTransform3DDuce::Find`), registered for the owner's notifications; 0: none. Another type:
  `UCEERR_MALFORMEDPACKET` (41813). `UnRegister` lets go of it.
- `Apply(shape, &pTransformed, width, height)`: the resource's matrix when there is one (one of 2D components for the
  visual's size, which its anchor point is relative to), else when set and not the identity, a new `CShape` with the shape's figures under the matrix
  (`CShape::AddShapeData`: the same area as 10240's union with nothing); otherwise `nullptr`, the shape standing as it
  is. Trace lines 41811-41815.

## The command
`MILCMD_GEOMETRY_SETTRANSFORM` (0x4F2D, 56 bytes; 10240's 0x5B) names a geometry (0x2B); the dispatcher hands it to a
geometry group's or a rectangle geometry's `ProcessSetTransform` and refuses any other geometry (`UCEERR_MALFORMEDPACKET`,
41845).

`MILCMD_GEOMETRY_SETTRANSFORMRESOURCE` (0x4F5B, 12 bytes; 19041's 0xA2, whose transform is a handle) goes the same way to
`ProcessSetTransformResource`.

# CMilGeometryGroupDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7a). **Bases:** `CMilGeometryDuce` (a geometry, type 0x2B)
and `CMilCyclicResourceListEntry` (a group can be part of a reference cycle, as `CMilCombinedGeometryDuce`) · **Type:**
0x4F13 `TYPE_GEOMETRYGROUP` · **Commands:** 0x4F2E `MILCMD_GEOMETRYGROUP` (16 bytes and the clips' handles), 0x4F2D
`MILCMD_GEOMETRY_SETTRANSFORM` (56 bytes).

## Purpose
A clip group: 10240's `CGeometryGroup` (dwmcore 10240, type 62; the kernel's `CClipGroupMarshaler`), which the
DirectComposition decoder creates for it. Its shape is the intersection of its clips, under its own transform.

## State
- `m_rgpChildren`, `m_cChildren`: the clips (any geometry), registered: the group depends on them.
- `m_pOwnedShape`: the shape `GetShapeDataCore` built (a `CShape`).
- `m_transform` (`ClipTransform`): `GEOMETRY_SETTRANSFORM`'s matrix.

## Methods
- `ProcessUpdate(cmd, handles)`: 10240's `ProcessUpdate` (0x1801184D0) and `ProcessAppend` (0x180117BD8): with `fAppend`
  0 the clips replace the group's, else they follow them. A handle that is not a geometry fails the command (and, when
  replacing, leaves the group without clips); `NotifyOnChanged` either way.
- `ProcessSetTransform`: the clip's transform (10240's `CGeometry::ProcessSetTransform` 0x180107A8C), then
  `NotifyOnChanged`.
- `GetShapeDataCore` (10240's `GetShapeDataCoreNoRef` 0x18011FD50, then `CGeometry::GetShapeDataNoRef`'s transform): the
  first clip's shape, intersected with each next one's (`CShapeBase::Combine`, `MilCombineMode::Intersect`; 10240's
  `CShape::Combine` mode 1); a rectangle (0, 0, 0, 0) without clips; then the transform (`ClipTransform::Apply`). In a
  reference cycle the inner entry gives no shape (`EnterResource`), which intersects as an empty shape.
- `IsOfType`: 0x4F13 and 0x2B. `GetResource` (the cyclic list's): the geometry.

Trace lines 41821-41832.

# CMilProxyGeometryDuce

**OpenDWM** (not in the original; `../../docs/win10-19041-plan.md` §6, 2026-12-22). **Base:** `CMilGeometryGroupDuce` ·
**Type:** 0x4F35 `TYPE_PROXYGEOMETRY`, also a clip group (0x4F13) and a geometry (0x2B) · **Commands:** the group's.

## Purpose
19041's `CProxyGeometry` (type 135; the kernel's `CProxyGeometryClipMarshaler`): the clip a Windows.UI.Composition
`CompositionGeometricClip` makes, standing for the geometry it names. A group of one clip gives the same shape under the
same transform, so the decoder turns `PROXYGEOMETRY_SETGEOMETRY` (0x148) into a `MILCMD_GEOMETRYGROUP` of one clip, or of
none when the handle is 0 or names a type the decoder does not create (an ellipse, a path).

## Methods
- `GetShapeDataCore` (19041 0x1801E6090): with a geometry, the group's. Without one, everything (19041's infinite
  rectangle; ours ends 1,000,000 units out, so that transforms do not overflow it), where a group without clips is empty.
  The clip's transform is not applied to it.

## The view box
`PROXYGEOMETRY_SETVIEWBOX` (0x149) names a view box (`TYPE_VIEWBOX`), a slot of `m_node` (`CMilNode.md`). It maps its
rectangle to the clipped visual's size, which the visual gives with `SetLayoutSize`, over the geometry's own transform
(`ShapeTree::GetViewBoxMatrix`; 44785-44786).

Trace lines 41833-41834.

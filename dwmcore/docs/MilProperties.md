# MilProperties

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D3, D7e1). A namespace of three free functions
(`src/MilProperties.h`).

## Purpose
10240 gives every resource an animation can drive a virtual `SetProperty(id, DCOMPOSITION_EXPRESSION_TYPE, const void *)`
(`CResource` vtable +80), and every resource an expression can read the interface `IExpressionSource`
(`GetSourcePropertyValue`, its vtable +24, found through `HrFindInterface`). Ours dispatches on the resource's type
instead, recorded when it was bound, so that the vtables of Windows 7's classes stay as they are. The ids are 10240's,
which are OpenDWM's (`MilAnimatedProperty` in `milcore.h`); the values are `CMilExpressionValue`'s types.

## `Set(pTarget, type, property, valueType, pValue)`
| Target | Takes | Class method |
|---|---|---|
| visual | a float (offset x, y, z 0-2; width, height 20-21; opacity 22; relative offset 26-27, relative size 28-29), a vector3 offset (24), a vector2 size (25) | `CMilVisual::SetProperty` (10240 0x1801050B0) |
| 3D transform of components | floats (the angle 10, ...), vector3s (center 15, axis 17, scale 18), a vector4 orientation (16, a quaternion), a 4x4 matrix (14) | `CMilComponentTransform3DDuce::SetProperty` (0x18011F780) |
| manipulation transform | vector3s only (translation 0, 1, scale 2, center 3) | `CMilManipulationTransformDuce::SetProperty` (0x18007F070) |
| property bag | a change of a value of the same type | `CMilPropertyBagDuce::SetProperty` (0x1801167E0) |
| rectangle geometry | floats (left, top, right, bottom 0-3; the corner radii 4-11), 19041's vector2 position (17) and size (18) | `CMilRectangleGeometryDuce::SetProperty` (0x180107D70; 19041 0x1801E8410) |
| keyframe animation | a float: its driver's progress (24) | `CMilKeyframeAnimationDuce::SetProperty` (19041 0x1800C3AB0) |
| 2D transform of components (19041) | the anchor and center points, the offset, the scale (0-2, 5) vector2s; the angle in radians (3) or degrees (4); a 3x2 matrix (6) | `CMilComponentTransform2DDuce::SetProperty` (19041 0x1800BDA40) |
| colour, surface and nine-grid brush (19041) | the colour (0) a vector4; the alignment ratios (2, 3) floats, snapping (7); the insets and their scales | `CMilCompositionBrushDuce.md` |
| natural animation, interaction tracker (19041) | | `CMilNaturalAnimationDuce.md`, `CMilInteractionTrackerDuce.md` |
| a resource with a node (19041) | its schema's properties | `CMilNode::SetProperty` (`CMilNode.md`); a visual's own ids come first |
| any other | a float only (`E_INVALIDARG` otherwise, 44021) | below |

The float-only classes, each `SetProperty(UINT, float)`: effect group (opacity 0), translate (x, y), matrix transform
(its six elements), scale (x, y, center x, y), rotate (angle, center x, y), skew (angles, center x, y), translate 3D
(x, y, z), rotate 3D (angle 0, center 1-3, axis 4-6), scale 3D (x, y, z, center x, y, z), 3D matrix transform (element
id / 4, id % 4: 0-15; `CMatrixTransform3D::SetProperty` 0x18011C480, D7e1), primitive colour (red, green, blue, alpha 1-4), the filter effects (`FilterEffects.md`).
Another type of target: `E_INVALIDARG` (40921). Each method sets one field and notifies when it changed; an unknown id
or a value of another type fails with `E_INVALIDARG`, traced where it is refused.

## `Get(pSource, type, property, pValue)`
The values an expression reads (D7e2), as 10240's `GetSourcePropertyValue` gives them:

| Source | Gives | Class method (10240) |
|---|---|---|
| visual | opacity (22) a float, offset (24) a vector3, size (25) a vector2 | `CMilVisual::GetSourcePropertyValue` |
| 3D transform of components | the angle (10) a float, the matrix (14), the vectors (15-18) | `CMilComponentTransform3DDuce::GetSourcePropertyValue` (0x18011F470) |
| translate 3D | x, y, z (0-2) | `CMilTranslateTransform3DDuce::GetSourcePropertyValue` (0x18011EB10) |
| rotate 3D | angle, center, axis (0-6) | `CMilRotateTransform3DDuce::GetSourcePropertyValue` (0x18011EE70) |
| manipulation transform | the vector3s (0-3), the matrix it makes (4, a 4x4) | `CMilManipulationTransformDuce::GetSourcePropertyValue` (0x180111960) |
| rectangle geometry | left, top, right, bottom (0-3), the radii (4-11), floats; position and size (17, 18), vector2s | `CMilRectangleGeometryDuce::GetSourcePropertyValue` (0x180107CC0) |
| property bag | the value | `CMilPropertyBagDuce::GetSourcePropertyValue` (0x180115B20) |
| 2D transform of components, the brushes above, natural animation, interaction tracker, a node (19041) | what they take, and more | as above |
| interaction source (19041) | positions, deltas, scales, velocities (0-3, 6, 7) | `CMilInteractionSourceDuce` (`CMilInteractionTrackerDuce.md`) |
| hover pointer source (19041) | the point (0), a vector2 | `CMilHoverPointerSourceDuce` (`CMilInteractionDuce.md`) |
| keyframe animation (19041) | its controller's rate and progress | `CMilKeyframeAnimationDuce::GetSourcePropertyValue` (0x1801D10C0) |

Any other source: `E_INVALIDARG` (44022). Expressions are not sources: 10240's `CBaseExpression` answers
`HrFindInterface` with `E_NOINTERFACE`, so a reference to one fails there too.

## `MapFrom19041(type, property)`
19041 numbers the properties of visuals, rectangle geometries and 3D transforms of components anew: the id as OpenDWM's
(`MilAnimatedProperty`). Any other type's ids are taken as they are. The decoder maps a target's id before it sends the
command; an expression maps a reference's as it reads it (`CMilExpressionDuce::QueryObjectPropertyValue19041`).

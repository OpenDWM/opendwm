# CMilNode, MilNodeSchema, CMilNodeDuce, CMilNodeGeometryDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). **Types:** 0x4F36-0x4F47, 0x4F4A-0x4F4C, and the
state 19041's visuals and proxy geometries have beyond Windows 7's · **Commands:** 0x4F7E `RESOURCE_SETUINT`, 0x4F7F
`RESOURCE_SETREFERENCE`, 0x4F80 `RESOURCE_SETARRAY`; the animatable values come with `RESOURCE_SETVALUEPROPERTY`.

## Purpose
Most of 19041's Windows.UI.Composition classes hold state and do nothing else: a gradient stop, a shape, a shadow, a
light. A node is that state, driven by a table: floats (the animatable values), UINTs (plain settings), references to
other resources, and arrays of resources or bytes, each at a slot. `MilNodeSlots` names the slots; `MilNodeSchemas.cpp`
has a `MilNodeSchema` per type: 19041's property ids with their value types and float slots, the defaults (from each
class's constructor), and the types the references and arrays take. What the state means is in the code that draws it:
`ShapeTree.md`, `CMilCompositionGradientDuce.md`, `LayerEffects.md`, `Lighting.md`, `ProjectedShadow.md`,
`CMilVisualSurfaceDuce.md`.

## Classes
- `CMilNode`: the state. `m_pOwner` is the resource that holds it, whose notifiers the references and arrays are.
- `CMilNodeDuce`: a resource that is its node. `IsOfType` takes the schema's type and its base type.
- `CMilNodeGeometryDuce`: an ellipse, line or path, a `CMilGeometryDuce` with a node.
- `CMilCompositionGradientDuce`, `CMilVisual` (`m_pNode`, made when a command first needs it) and
  `CMilProxyGeometryDuce` (its view box) hold one too. `CMilSlaveResource::GetMilNode` returns it, `nullptr` for a resource
  without one.

## Methods of CMilNode
- `Init`, `UnRegisterNotifiers`.
- `SetProperty`, `GetProperty`: by 19041's property id, for expressions and animations as for commands
  (`MilProperties.md`). `E_INVALIDARG` for an id the type lacks, or a value of another type.
- `ProcessSetUInt`, `ProcessSetReference`, `ProcessSetArray`: a slot each. A handle to a resource the decoder did not
  create, or of a type the slot does not take, is taken as none: one unsupported resource must not fail the batch.
  `fAppend` adds to an array.
- `Floats`, `Float`, `UInt`, `Reference`, `ArrayCount`, `ArrayResource`, `ArrayBytes`: the readers.
- `Changed`: the owner's dependents are told. A light names its targets, so the visuals it lights are its references; what
  they do is no change of the light's (`CMilNodeDuce::OnChanged`), else a visual and its light would tell each other for
  ever. `Lighting::NotifyVisuals` tells the targets of a light's own change.

A visual's node also has two flags no command sets: `Lit` (a light named it) and `Receives` (a receiver of projected
shadows named it), so that visuals without either cost no search.

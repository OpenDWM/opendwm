# CMilPropertyBagDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e1). **Base:** `CMilSlaveResource` · **Type:** 0x4F24
`TYPE_PROPERTYBAG` (10240's 95, `CPropertyBag`; its base `CPropertyBagBase` is 94) · **Commands:** 0x4F49-0x4F4E
`PROPERTYBAG_SET{SCALAR,VECTOR2,VECTOR3,VECTOR4,MATRIX3X2,MATRIX4X4}PROPERTY` (10240's 0xBE-0xC3).

## Purpose
Typed values (`CMilExpressionValue`) an application adds and changes by its own ids: `CompositionPropertySet` and the
properties of a Windows.UI.Composition object. Animations and scalars bound to a bag change its values
(`MilProperties::Set`); expressions read them (`MilProperties::Get`, D7e2).

## State
- `m_properties`: `Entry {property, value}`, in the order they were added. 10240 keeps a table by id
  (`CGenericTableMap`); a bag holds a few, which ours searches in order (`FindProperty`).

## Commands
`MILCMD_PROPERTYBAG_SETPROPERTY {type, handle, property, update}` (16 bytes), then the value's floats: 1, 2, 3, 4, 6 or
16 by the opcode (sizes 20, 24, 28, 32, 40, 80). `update` is `MilPropertyBagUpdate::Add` (0) or `Change` (1).
10240's 0xC4 (`PROPERTYBAGBASE_SETTRACINGCOOKIE`, the dispatcher's inline handler: `CPropertyBagBase` +48) only names
the bag in 10240's traces; the decoder drops it.

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| `IsOfType` | 0x180120F20 | `TYPE_PROPERTYBAG` |
| `ProcessSetProperty` | `ProcessSetScalarProperty` 0x180116560, `Vector2` 0x1801165E8, `Vector3` 0x180116678, `Vector4` 0x180116730, `Matrix3x2` 0x1801163EC, `Matrix4x4` 0x1801164A4 | the value's type from the opcode, then `UpdatePropertyValue` (44011) |
| `UpdatePropertyValue` | `CPropertyBag::UpdatePropertyValue` 0x180120F30 / 0x180120BB0, `AddPropertyValue` 0x1801207C0, `ChangePropertyValue` 0x180120A8C | Add: an id already there fails with `E_UNEXPECTED` (44013). Change: a missing id fails with `HRESULT_FROM_WIN32(ERROR_NOT_FOUND)` (44016), another type with `E_INVALIDARG` (44017). Any other update: `E_INVALIDARG` (44012) |
| `SetProperty` | `CPropertyBagBase::SetProperty` 0x1801167E0 | a bound animation's or scalar's value: a change (44018) |
| `GetSourcePropertyValue` | `CPropertyBagBase::GetSourcePropertyValue` 0x180115B20, `CPropertyBag::GetPropertyValue` 0x180120E50 | the value; a missing id: `HRESULT_FROM_WIN32(ERROR_NOT_FOUND)` (44019) |

## Not kept
- 19041's bag (`CPropertySet`, type 134) is the same resource: the decoder turns its `PROPERTYSET_SETPROPERTYVALUE` (0x146) into
  the commands above by the value's type, and ignores 0x147, which only names the set in traces. An effect graph reads its
  parameters from the bag as it draws (`EffectGraph.md`).
- 10240 tells the compiled effect that uses the bag (its listener, `CCompiledEffect`, D7f) and traces each value for its
  diagnostics.

# CMilPrimitiveColorDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7c). **Base:** `CMilSlaveResource` · **Type:** 0x4F14
`TYPE_PRIMITIVECOLOR` · **Command:** 0x4F33 `MILCMD_PRIMITIVECOLOR_SETVALUE` (24 bytes).

## Purpose
A primitive group's colour resource: 10240's `CPrimitiveColor` (dwmcore 10240, type 85; the kernel's
`CPrimitiveColorMarshaler`, command 0x85). A group takes colours with `PRIMITIVEGROUP_ADDCOLORRESOURCES`; a layer whose
state gives it one has its colour multiplied by it (`CMilPrimitiveGroupDuce.md`, "Colour resources"). Animations drive
its channels, so a colour can change without the group's buffer changing.

## State
- `m_color` (`D3DCOLORVALUE`): a D2D colour, sRGB, not premultiplied. A new one is transparent black (10240's factory
  clears it, `CResourceFactory::Create` 0x180068F74).

## Methods
- `ProcessSetValue(cmd)` (10240: 0x180108478): the colour; when it differs, `NotifyOnChanged`, which draws the groups that
  use it again (they registered it).
- `SetProperty(property, value)` (10240: 0x1801084E0, a float, `DCOMPOSITION_EXPRESSION_TYPE` 17): red, green, blue and
  alpha are properties 1 to 4 (`MilAnimatedProperty::PrimitiveColorR`..`A`); another fails with `E_INVALIDARG` (trace
  41911). A change notifies as above.
- `IsOfType`: 0x4F14 only.

10240 also keeps a D2D "primitive properties" object per D2D context for its D2D path
(`FindOrCreatePrimitiveProperties`, `UpdateD2D1PrimitiveProperty`); OpenDWM draws through Windows 7's pipeline and reads
the colour when it draws.

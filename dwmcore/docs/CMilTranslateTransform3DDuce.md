# CMilTranslateTransform3DDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2c). **Base:** `CMilTransform3DDuce` (a 3D transform,
type 0x0E, as `CMilMatrixTransform3DDuce`) · **Type:** 0x4F00 `TYPE_TRANSLATETRANSFORM3D` · **Command:** 0x4F03
`MILCMD_TRANSLATETRANSFORM3D` (32 bytes).

## Purpose
A 3D translation: 10240's `CTranslateTransform3D` (dwmcore 10240, type 25), which the DirectComposition decoder creates
for it.

## State
`m_x`, `m_y`, `m_z` (doubles), 0 by default as 10240's (`CResourceFactory::Create` 0x180068F74).

## Methods
- `ProcessUpdate`: `{x, y, z}` (10240's `CTranslateTransform3D::ProcessUpdate` 0x180006D20), then `NotifyOnChanged`.
- `GetRealization`: the identity with x, y, z as floats in `m[12..14]` (10240's `GetRealization` 0x180080FD0).
- `Append`: `*pMatrix = *pMatrix · realization`.
- `IsOfType`: 0x4F00 and 0x0E.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: x, y, z (0-2), notified when changed (10240's `CTranslateTransform3D::SetProperty`
0x180006C70); another id: `E_INVALIDARG` (40971). `GetSourcePropertyValue` (D7e1, `MilProperties.md`; 0x18011EB10):
the same ids, floats; another id: 40972.

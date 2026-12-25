# CMilScaleTransform3DDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §10, "the DirectComposition Effects sample"). **Base:**
`CMilTransform3DDuce` (a 3D transform, type 0x0E, as `CMilMatrixTransform3DDuce`) · **Type:** 0x4F0F
`TYPE_SCALETRANSFORM3D` · **Command:** 0x4F29 `MILCMD_SCALETRANSFORM3D` (56 bytes).

## Purpose
A 3D scale about a center: 10240's `CScaleTransform3D` (dwmcore 10240, type 26; dcomp's `IDCompositionScaleTransform3D`),
which the DirectComposition decoder creates for it. The D0 tapes have none; the Windows SDK's DirectComposition Effects
sample scales its tiles by a third with one, in a 3D transform group with a translation.

## State
`m_scaleX`, `m_scaleY`, `m_scaleZ` (doubles, 1 by default), `m_centerX`, `m_centerY`, `m_centerZ` (0 by default), as 10240's
(`CResourceFactory::Create` 0x180068F74: a 152-byte object, the scales at +104, +112, +120, the center at +128, +136, +144).

## Methods
- `ProcessUpdate`: `{scale x, y, z, center x, y, z}` (10240's `CScaleTransform3D::ProcessUpdate` 0x180118CE8, the command's
  doubles at +8..+48), then `NotifyOnChanged`.
- `GetRealization`: the scales, as floats, on the diagonal (`m[0]`, `m[5]`, `m[10]`); when a center coordinate is not 0,
  `c - c * s` for each axis in `m[12..14]` (10240's `GetRealization` 0x18011EBA0).
- `Append`: `*pMatrix = *pMatrix · realization`.
- `IsOfType`: 0x4F0F and 0x0E.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: scale x, y, z (0-2), center x, y, z (3-5), notified when changed (10240's
`CScaleTransform3D::SetProperty` 0x180119150, float values only); another id: `E_INVALIDARG` (41741).

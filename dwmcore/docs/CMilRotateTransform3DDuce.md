# CMilRotateTransform3DDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2c). **Base:** `CMilTransform3DDuce` (type 0x0E) ·
**Type:** 0x4F01 `TYPE_ROTATETRANSFORM3D` · **Command:** 0x4F04 `MILCMD_ROTATETRANSFORM3D` (64 bytes).

## Purpose
A rotation about an axis through a center: 10240's `CRotateTransform3D` (type 27).

## State
`m_angle` (degrees), `m_axisX/Y/Z`, `m_centerX/Y/Z` (doubles). Defaults as 10240's (`CResourceFactory::Create`
0x180068F74): no angle, the axis (0, 0, 1), the center at 0.

## Methods
- `ProcessUpdate`: `{angle, axis x, y, z, center x, y, z}` (10240's `ProcessUpdate` 0x180118C20).
- `GetRealization` (10240's 0x18011ECB0): `D2DMatrixRotationAxis(axis, (float)angle × 0.017453292)` (`MilMath.h`, shared
  with `CMilComponentTransform3DDuce`), D3DX's rotation for row vectors (10240's `D2DMatrixRotationAxis` 0x18014979C)
  about the axis normalized as 10240's `D3DXVec3Normalize`
  (0x1801499B8) does: a length² within 2⁻²³ of 1 is kept, one at most FLT_MIN gives 0. When the center (as floats) is
  not 0: `translate(-center) · rotation · translate(center)`.
- `Append`, `IsOfType` (0x4F01, 0x0E) as `CMilTranslateTransform3DDuce`.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: the angle (0), the center x, y, z (1-3), the axis x, y, z (4-6), notified when changed
(10240's `CRotateTransform3D::SetProperty` 0x180119080); another id: `E_INVALIDARG` (40991).
`GetSourcePropertyValue` (D7e1, `MilProperties.md`; 0x18011EE70): the same ids, floats; another id: 40992.

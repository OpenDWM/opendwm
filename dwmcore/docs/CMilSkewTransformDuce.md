# CMilSkewTransformDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7a). **Base:** `CMilTransformDuce` (a 2D transform, type
0x26) · **Type:** 0x4F11 `TYPE_SKEWTRANSFORM` · **Command:** 0x4F2B `MILCMD_SKEWTRANSFORM` (40 bytes).

## Purpose
A 2D skew about a center: 10240's `CSkewTransform` (dwmcore 10240, type 58; dcomp's `IDCompositionSkewTransform`),
which the DirectComposition decoder creates for it.

## State
`m_angleX`, `m_angleY` (degrees), `m_centerX`, `m_centerY` (doubles), 0 by default as 10240's (`CResourceFactory::Create`
0x180068F74: a cleared 136-byte object). The constructor marks the cached matrix out of date.

## Methods
- `ProcessUpdate`: `{angle x, angle y, center x, center y}` (10240's `CSkewTransform::ProcessUpdate` 0x18007F598), then
  `NotifyOnChanged`.
- `GetMatrixCore` (10240's `GetRealization` 0x18011FA40): `Translate(-center) · Skew · Translate(center)`, the skew with
  `tan(angle y)` at m12 and `tan(angle x)` at m21 (D2D's `Matrix3x2F::Skew`: x moves by y times tan(angle x)), each
  angle taken modulo 360 and its tangent computed in doubles.
- `IsOfType`: 0x4F11 and 0x26.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: angle x (0), angle y (1), center x (2), center y (3), notified when changed (10240's
`CSkewTransform::SetProperty` 0x180119210); another id: `E_INVALIDARG` (41791).

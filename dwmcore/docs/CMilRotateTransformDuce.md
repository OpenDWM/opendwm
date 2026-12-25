# CMilRotateTransformDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7a). **Base:** `CMilTransformDuce` (a 2D transform, type
0x26: its matrix is cached and made again by `GetMatrixCore` after a change) · **Type:** 0x4F10 `TYPE_ROTATETRANSFORM` ·
**Command:** 0x4F2A `MILCMD_ROTATETRANSFORM` (32 bytes).

## Purpose
A 2D rotation about a center: 10240's `CRotateTransform` (dwmcore 10240, type 57; dcomp's
`IDCompositionRotateTransform`), which the DirectComposition decoder creates for it. A client of our DWM animates them
(seen as unknown 0xF1 commands before D7a).

## State
`m_angle` (degrees), `m_centerX`, `m_centerY` (doubles), 0 by default as 10240's (`CResourceFactory::Create`
0x180068F74: a cleared 128-byte object). The constructor marks the cached matrix out of date, so the first `GetMatrix`
computes the identity.

## Methods
- `ProcessUpdate`: `{angle, center x, center y}` (10240's `CRotateTransform::ProcessUpdate` 0x180080428), then
  `NotifyOnChanged`.
- `GetMatrixCore` (10240's `GetRealization` 0x1800800C0): `Translate(-center) · RotationZ · Translate(center)`; the
  angle is taken modulo 360 (`fmod`, in doubles) and turned into radians (`0.01745329238474369`), then `D2DMatrixRotationZ`
  takes its sine and cosine in floats.
- `IsOfType`: 0x4F10 and 0x26.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: the angle (0), center x (1), center y (2), notified when changed (10240's
`CRotateTransform::SetProperty` 0x180080280); another id: `E_INVALIDARG` (41781).

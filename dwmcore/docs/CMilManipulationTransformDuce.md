# CMilManipulationTransformDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D3). **Base:** `CMilTransformDuce` · **Type:** 0x4F09
`TYPE_MANIPULATIONTRANSFORM` (a 2D transform, 0x26) · **Command:** 0x4F1A `MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS`
(56 bytes).

## Purpose
10240's `CManipulationTransform` (type 60): the transform DirectManipulation moves (touch panning and zooming), which
XAML puts above its scroll contents. Its application sets its components; the DWM's own input (`CManipulationManager`)
moving it is D5's. D2 created a translate in its place (an identity stand-in), which would also have taken float
animations bound to it; 10240's refuses those.

## State
- `m_rgTranslation`, `m_rgComponent1` ((guess) a rotation; kept, not used), `m_rgScale` (1, 1, 1 by default),
  `m_rgCenter`: 10240's +112, +124, +136, +148 (`CManipulationTransform::CManipulationTransform` 0x18007EE38).
- The cached matrix is dirty from the start, so that the first `GetMatrix` computes it.

## Methods
- `ProcessSetComponents`: four vector3s (10240's `ProcessSetComponents` 0x18007F1CC, through `SetProperty` 0x18007F070
  with type 51); notifies when any changed.
- `GetMatrixCore` (10240's `CalculateMatrix` 0x18007EEF8): `translate(-center) * scale * translate(center)` when the
  scale is not 1 (the translations only when the center is not 0), then `* translate(translation)` when that is not 0,
  each within FLT_EPSILON (`WithinEpsilon` 0x180081194: NaN is not within).
- `IsOfType`: 0x4F09 and 0x26 (a 2D transform: transform groups and `VISUAL_SETTRANSFORM` take it).
- `SetProperty(property, valueType, pValue)` (D7e1, `MilProperties.md`; 10240's `SetProperty` 0x18007F070): a vector3
  component (translation 0, the second vector 1, scale 2, center 3), notified when it changed; another type or id:
  `E_INVALIDARG` (41821).
- `GetSourcePropertyValue` (0x180111960): a component as a vector3, or the matrix (4) as a 4x4, computed when out of
  date (41822); another id: 41823.

## Observed
Every `SETCOMPONENTS` on the D0 tapes is the identity (translation 0, scale 1, center 0): applications leave the
manipulation transforms at rest; what moves them is DirectManipulation in the DWM (D5).

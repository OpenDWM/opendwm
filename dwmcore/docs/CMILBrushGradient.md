# CMILBrushGradient
**Base:** `CMILObject` (+0x00), `CMILBrush` (+0x18), `CMILResourceCache` (+0x20), `IMILBrushGradient` (+0x60) ·
**Size:** 0xD0 bytes · abstract (its IUnknown slots and `IMILBrushGradient::SetColors` are `_purecall`)
**Source:** export/classes/CMILBrushGradient.c (10 functions); `/src/CMILBrushGradient.{h,cpp}`. Tested through
`Diff_CMILBrushLinearGradient`.

## Purpose
The shared part of the gradient brushes: colours and positions (`CGradientColorData`), wrap and interpolation modes,
the three gradient points, and a uniqueness token for the realization caches.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x20 | CMILResourceCache | | 0x40 bytes (vptr, slots, inline slots, lock) |
| +0x60 | vptr | IMILBrushGradient | 0x7FF4E180BB0 |
| +0x68 | `UINT` | m_uniqueness | 1; incremented by SetColors, AddColorWithPosition, SetColorInterpolationMode (0 skipped) |
| +0x6C | `MilPoint2F[3]` | m_ptStart, m_ptEnd, m_ptDirection | zero |
| +0x88 | `CGradientColorData` | m_colorData | |
| +0xC8 | `MilGradientWrapMode` | m_wrapMode | Extend |
| +0xCC | `MilColorInterpolationMode` | m_interpolationMode | SRgbLinearInterpolation (1) |

## Vtables
Primary 0x7FF4E178110: CMILCOMBase slots (scalar deleting destructor 0x7FF4E1720E0), HrFindInterface
(`CMILObject`'s), then two virtuals of its own: +0x28 `GetUniquenessToken(UINT*) const`, +0x30
`SetColors(const D3DCOLORVALUE*, UINT)` (a different signature from the interface's non-const `SetColors`, which is
pure here). CMILBrush: `CMILBrush::vftable` (GetType pure). IMILBrushGradient: purecall ×3, GetClass, SetEndPoints,
GetColorInterpolationMode (folded with the linear gradient's), SetColorInterpolationMode, SetWrapMode, purecall,
AddColorWithPosition.

## Methods
- 0x7FF4E172010 constructor (passes NULL to CMILObject), 0x7FF4E172120 destructor.
- 0x7FF4E1722F8 `GetUniquenessToken(UINT *)`: S_OK.
- 0x7FF4E17222C `SetColors(const D3DCOLORVALUE *, UINT n)`: NULL or `n < 2` → E_INVALIDARG (443);
  `m_colorData.SetColors` (failure captured at 448 and returned), token bumped either way.
- 0x7FF4E1721A4 `GetClass()`: the CMILBrush sub-object.
- 0x7FF4E1721F4 `SetEndPoints`: stores the points; no token change.
- 0x7FF4E1721BC `SetColorInterpolationMode`: stored unchecked; token bumped.
- 0x7FF4E1721D8 `SetWrapMode`: `> 2` → E_INVALIDARG without a capture; no token change.
- 0x7FF4E172298 `AddColorWithPosition`: NULL → E_INVALIDARG (475); failure captured at 478; token bumped.
- 0x7FF4E172210 `GetEndPoints` (non-virtual).

(The first-pass size of 0xC0 was wrong.)

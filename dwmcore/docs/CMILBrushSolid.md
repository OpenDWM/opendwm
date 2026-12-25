# CMILBrushSolid
**Base:** `CMILObject` (+0x00), `CMILBrush` (+0x18), `IMILBrushSolid` (+0x20) · **Size:** 0x38 bytes
**Source:** export/classes/CMILBrushSolid.c (8 functions); `/src/CMILBrushSolid.{h,cpp}`. Differential test:
`Diff_CMILBrushSolid`.

## Purpose
A solid scRGB colour brush. `CBrushRealizer` embeds one (`LocalMILObject<CMILBrushSolid>`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | CMILObject | | vtable, refcount +0x08, factory +0x10 (NULL: the constructor passes 0) |
| +0x18 | vptr | CMILBrush | 0x7FF4E17A8B0 |
| +0x20 | vptr | IMILBrushSolid | 0x7FF4E17AF18 |
| +0x28 | `D3DCOLORVALUE` | m_color | |

## Vtables
Primary 0x7FF4E1780B0: the CMILCOMBase slots (scalar deleting destructor 0x7FF4E148CDC), HrFindInterface. CMILBrush:
GetType (folded `return 1`), ObviouslyHasZeroAlpha. IMILBrushSolid: GetClass, GetColor, SetColor.

## Methods
- 0x7FF4E0B5E1C `CMILBrushSolid(CMILFactory *)`: passes NULL to CMILObject (every caller does; `/src` passes the argument).
- 0x7FF4E0B5C84 `~CMILBrushSolid()`.
- 0x7FF4E1717DC `HrFindInterface`: NULL `ppv` → E_INVALIDARG (273); `IID_IMILBrush` or `IID_IMILBrushSolid` → the
  `IMILBrushSolid` pointer; else `CMILObject::HrFindInterface`.
- 0x7FF4E0D50A0 `ObviouslyHasZeroAlpha()` (via CMILBrush, this-0x18) → `HasZeroAlpha()`.
- 0x7FF4E0D5880 `HasZeroAlpha()`: `1.1920929e-7 > a && a > -1.1920929e-7` (the first constant is
  `MILMatrix3x2::IsDegenerated`'s `eps`); NaN is not zero.
- 0x7FF4E171780 `GetClass()`: the CMILBrush sub-object.
- 0x7FF4E171798 `GetColor(D3DCOLORVALUE *)`: NULL → E_INVALIDARG with two captures (223, 231).
- 0x7FF4E0BBE50 `SetColor(const D3DCOLORVALUE *)`: no uniqueness token.

(The first-pass doc's size of 0x20 was wrong.)

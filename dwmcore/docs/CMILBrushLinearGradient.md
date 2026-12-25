# CMILBrushLinearGradient
**Base:** `CMILBrushGradient` (+0x00), `IMILBrushLinearGradient` (+0xD0) · **Size:** 0xD8 bytes
**Source:** export/classes/CMILBrushLinearGradient.c (15 functions); `/src/CMILBrushLinearGradient.{h,cpp}`.
Differential test: `Diff_CMILBrushLinearGradient` (the original's object driven through our interface declarations).

## Purpose
The concrete linear gradient brush. Both `IMILBrushGradient` sub-objects (+0x60 from the base, +0xD0 as the base of
`IMILBrushLinearGradient`) share one set of overrides; the +0xD0 vtable holds adjustor{112} thunks to them.

## Vtables
Primary 0x7FF4E1780D8 (destructor `LocalMILObject<...>` 0x7FF4E1718D8, folded), CMILBrush 0x7FF4E17AC58 (GetType
returns 2, folded 0x7FF4E0C7690), CMILResourceCache (the constructor stores `CMILBrushBitmap`'s identical vtable
0x7FF4E17AEE8: COMDAT folding), IMILBrushGradient 0x7FF4E180B60, IMILBrushLinearGradient 0x7FF4E183A40.

## Methods
- 0x7FF4E171880 constructor, 0x7FF4E171918 destructor.
- 0x7FF4E1719A8 `HrFindInterface`: NULL → E_INVALIDARG (925); `IID_IMILBrush` → the +0x60 sub-object;
  `IID_IMILBrushLinearGradient` → +0xD0; else `CMILObject::HrFindInterface`.
- 0x7FF4E14AC34 GetClass, 0x7FF4E14AC50 SetEndPoints, 0x7FF4E14AC78 SetColorInterpolationMode, 0x7FF4E14AC90 SetWrapMode,
  0x7FF4E14ACD0 AddColorWithPosition: jumps to the `CMILBrushGradient` methods.
- 0x7FF4E115864 `GetColorInterpolationMode()`: `m_interpolationMode`.
- 0x7FF4E14ACB0 `SetColors(D3DCOLORVALUE *, UINT)`: `CMILBrushGradient::SetColors(this - 0x60, ...)`.
- 0x7FF4E17195C `SetLinePoints(start, end)`: direction = `(start.x - (end.y - start.y), (end.x - start.x) + start.y)`,
  then `CMILBrushGradient::SetEndPoints`.

The IUnknown adjustor thunks (0x7FF4E171A54/8C {96}, 0x7FF4E171A64/78 {208}, 0x7FF4E14ABD4, 0x7FF4E14AC00) are
compiler-generated.

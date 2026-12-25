# CMILBrushBitmapLocalSetterWrapper
**Base:** none · **Size:** 8 bytes (a stack object)
**Source:** export/classes/CMILBrushBitmapLocalSetterWrapper.c (2 functions); `/src/CMILBrushBitmap.{h,cpp}`. Tested in
`Diff_CMILBrushBitmap`.

## Purpose
Points a `CMILBrushBitmap` at the values of one draw without AddRef'ing the bitmap, and detaches the bitmap when it goes
out of scope (CDrawingContext::FillShapeWithBitmap, DrawLayer; layer 9).

## Field layout
| Offset | Type | Name |
|---|---|---|
| +0x00 | `CMILBrushBitmap *` | m_pBrush |

## Methods
- 0x7FF4E0BBE60 `Initialize(brush, bitmap, flags, colorKey, wrapMode, matrix, xSpace)` (private; the constructor
  inlined at the callers calls it): stores the brush, bumps its uniqueness, then sets `m_pBitmap` (no AddRef), the wrap
  mode (unchecked), the matrix, the XSpace, the colour key (a default `CColorKey` when NULL) and the flags.
- 0x7FF4E0BE620 destructor: bumps the uniqueness and clears `m_pBitmap`.

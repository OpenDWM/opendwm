# CMILBrush
**Base:** `IUnknown` (the IUnknown slots are pure: `_purecall` in `CMILBrush::vftable` 0x7FF4E17AC80) · **Implements:**
none · **Size:** 8 bytes (a vtable pointer; a base sub-object at +0x18 of every MIL brush)
**Source:** no functions of its own; `/src/CMILBrush.{h,cpp}` (also the brush interfaces and IIDs).

## Purpose
The realized brush as the render targets see it: `CMILBrushSolid`, `CMILBrushLinearGradient`, `CMILBrushBitmap`. The
draw code asks for the kind (`GetType`) and whether it obviously draws nothing.

## Vtable
| Slot | Method | Notes |
|---|---|---|
| +0x00..+0x10 | QueryInterface, AddRef, Release | from the derived class (adjustor{24} thunks) |
| +0x18 | `BrushTypes GetType() const` | pure; solid 1 (folded 0x7FF4E0B44B4), linear gradient 2 (folded 0x7FF4E0C7690), bitmap 3 (0x7FF4E0BAD9C) |
| +0x20 | `BOOL ObviouslyHasZeroAlpha() const` | default FALSE (folded 0x7FF4E0B44A8) |

`BrushTypes` names are (guess): `BrushSolid` 1, `BrushGradientLinear` 2, `BrushBitmap` 3.

## The client interfaces
IIDs from the HrFindInterface methods; the interface names are (guess).

| Interface | IID | Address | Slots after IUnknown |
|---|---|---|---|
| `IMILBrush` | {42D076E2-DE9A-47CC-A5E7-F07C7F260685} | 0x7FF4E183A98 | +0x18 `CMILBrush *GetClass()` |
| `IMILBrushSolid : IMILBrush` | {78430D18-FA62-47FC-923E-5BA7DA930CFE} | 0x7FF4E183AA8 | +0x20 `HRESULT GetColor(D3DCOLORVALUE*)`, +0x28 `void SetColor(const D3DCOLORVALUE*)` |
| `IMILBrushGradient : IMILBrush` | (none answered) | | +0x20 `SetEndPoints(3 points)`, +0x28 `GetColorInterpolationMode() const`, +0x30 `SetColorInterpolationMode`, +0x38 `SetWrapMode`, +0x40 `SetColors(D3DCOLORVALUE*, UINT)`, +0x48 `AddColorWithPosition` |
| `IMILBrushLinearGradient : IMILBrushGradient` | {8EBB46A9-FA49-49B3-BA37-01417203913E} | 0x7FF4E183AB8 | +0x50 `SetLinePoints(start, end)` |

`IID_IMILBrush` answers with `IMILBrushSolid` for a solid brush and with the `IMILBrushGradient` sub-object for a
linear gradient.

## Relationships
Implemented by `CMILBrushSolid`, `CMILBrushGradient`/`CMILBrushLinearGradient`, `CMILBrushBitmap`. Embedded copies use
`LocalMILObject<T>` (LocalMILObject.md). Consumers: `CBrushRealizer`, the render targets (layers 6-9).

# CGradientColorData
**Base:** none · **Implements:** none · **Size:** 0x40 bytes (two `DynArray` headers; embedded in `CMILBrushGradient`
at +0x88)
**Source:** export/classes/CGradientColorData.c (4 functions); `/src/CGradientColorData.{h,cpp}`. Differential test:
`Diff_CGradientColorData`.

## Purpose
The colours of a gradient brush and their positions (0..1), the input of
`CGradientTextureGenerator::GenerateGradientTexture`. The two arrays always have the same count; any failure empties
both.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DynArray<D3DCOLORVALUE,0>` | m_colors | header 0x20 (data +0x00, inline +0x08, inline count +0x10, capacity +0x14, count +0x18) |
| +0x20 | `DynArray<float,0>` | m_positions | |

## Methods
### 0x7FF4E171B08 `HRESULT SetColors(const D3DCOLORVALUE *colors, UINT n)`
Clears both counts; `n == 0` → S_OK. `n == 1`: the colour is added **twice** (123, 124). `n > 1`: the colours appended
with one inlined AddMultipleAndSet (memcpy when the capacity allows; 176 overflow, 187 grow, then 128). Positions:
`0.0` (139), `i / (n - 1)` for `i = 1 .. n - 2` (each `(float)i / (float)(int)(n - 1)`, 144), `1.0` (151). So one colour
gives two stops at 0 and 1. On failure `DoStackCapture(hr, line)` and both counts 0.

### 0x7FF4E171E50 `HRESULT AddColorWithPosition(const D3DCOLORVALUE *c, float position)`
Appends the colour (188) and the position (189); on failure both counts 0.

### 0x7FF4E171F5C `HRESULT CopyFrom(const CGradientColorData *src)`
Clears both, `AddMultipleAndSet` of the colours (228) and positions (229).

### 0x7FF4E171FE0 `HRESULT ApplyOpacity(float opacity)`
`a = opacity * a` for every colour (the colours are not premultiplied). S_OK.

## Relationships
Embedded in `CMILBrushGradient` (+0x88). Read by `CGradientTextureGenerator` and the HW gradient brush (layer 8).

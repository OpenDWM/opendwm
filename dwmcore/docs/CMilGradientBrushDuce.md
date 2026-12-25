# CMilGradientBrushDuce (template family, instantiated for the linear gradient)

**Base:** `CMilBrushDuce` (the gradient brush family base; instantiated as a template for `CMilLinearGradientBrushDuce`) · **Implements:** gradient realisation helpers · **Size:** n/a (helper templates; the object is `CMilLinearGradientBrushDuce`, 0x1E8 bytes)
**Source:** export/classes/CMilGradientBrushDuce.c (3 functions, all template instantiations: `IsConstantOpaqueInternal<CMilLinearGradientBrushDuce>` 0x7FF4E14AAD0, `GetGradientColorData<CMilLinearGradientBrushDuce>` 0x7FF4E1525E8, `GetSolidColorRealization(CGradientColorData *, CMILBrushSolid *)` 0x7FF4E153CF4).

## Purpose
Shared helpers of the gradient brushes: the constant-opacity test over the stop list, the construction of the gradient colour table (`CGradientColorData`) from the brush's stops and interpolation mode, and the solid-colour realisation for single-colour gradients. Parameterised by the concrete gradient class (the template argument); only the linear gradient is in this binary's group.

## Methods
### 0x7FF4E14AAD0 `IsConstantOpaqueInternal<T>(T *brush)`
True when the opacity is 1.0 (`brush.m_opacity == 1.0`, `+0x50`), there is no opacity animation (`+0x58 == NULL`), and every stop's colour alpha is 1.0 (the stop array at `+0x80`, 24-byte stops, `size = +0x7C`). Used by `CMilLinearGradientBrushDuce::IsConstantOpaque`.

### 0x7FF4E1525E8 `GetGradientColorData<T>(T *brush, CGradientColorData *out)`
Builds the gradient colour table from the stop array: each stop `{offset, colour}` (24 bytes) is copied, the colour is converted to the interpolation space (`m_colorInterpolation` at `+0x70`: sRGB or scRGB), and the stops are validated (offsets must be non-decreasing; a violation returns an error). The spread method (`+0x78`) is stored with the table. Errors are `DoStackCapture`d.

### 0x7FF4E153CF4 `GetSolidColorRealization(CGradientColorData *table, CMILBrushSolid *out)`
When the table has a single colour (or all stops are equal), the gradient is realised as a solid colour: `out` receives that colour.

## Constants
- Stop record 24 bytes: `double offset`, `MilColorF color`.
- Interpolation mode values: as the WPF `ColorInterpolationMode` (0 sRGB, 1 scRGB, guess).
- Spread method values: WPF `SpreadMethod` (Pad 0, Reflect 1, Repeat 2, guess).

## Relationships
- Concrete: `CMilLinearGradientBrushDuce` (`CMilLinearGradientBrushDuce.md`).
- Uses: `CGradientColorData` (group 2/4), `CMILBrushSolid`.

## Open questions
1. The stop validation rules (non-decreasing offsets, the handling of an invalid order) were taken from the code branches; confirm the error codes in the asm.
2. The interpolation and spread enum values are WPF's (guess); verify against the udwm writer.

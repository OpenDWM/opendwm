# CCapturedGlassColorizationParameters

**Base:** none · **Implements:** none · **Size:** at least 0x4C bytes (highest field +0x48); allocation site outside group 4
**Source:** export/classes/CCapturedGlassColorizationParameters.c (4 functions)

## Purpose
A snapshot of the DWM glass colorization settings (the glass tint colour, the "afterglow" colour, and the opacity
weights) captured for one glass draw. The drawing context reads it in `DrawGlass` (CDrawingContext.md) and the occlusion
pass reads it in `COcclusionContext::DrawGlass` to decide whether the glass is opaque and which colour to fill with.
The colours are stored twice: as sRGB and as scRGB (linear), already scaled by a per-set weight.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | float[4] | m_glassSRGB | glass colour, sRGB (RGBA), scaled by the glass weight (+0x40) |
| +0x10 | float[4] | m_glassScRGB | glass colour, scRGB (linear RGBA), scaled by the glass weight |
| +0x20 | float[4] | m_afterglowSRGB | afterglow colour, sRGB, scaled by the afterglow weight (+0x44) |
| +0x30 | float[4] | m_afterglowScRGB | afterglow colour, scRGB, scaled by the afterglow weight |
| +0x40 | float | m_glassWeight | weight applied to the glass colour (1.0 typical) |
| +0x44 | float | m_afterglowWeight | weight of the afterglow (translucency term A) |
| +0x48 | float | m_opacityTerm | translucency term B (blend strength) |

The alpha component of the glass colour is set to 1.0 in both SetscRGB functions; the alpha of the afterglow is set to 1.0 too.

## Methods
### 0x7FF4E0B98C0 SetscRGBGlassColor(const D3DCOLORVALUE *c)
Sets the glass colour: stores `c` scaled by m_glassWeight into +0x10 (scRGB), converts to sRGB into +0x00 (`Convert_MilColorF_scRGB_To_MilColorF_sRGB`), scaling by the same weight, and sets alpha to 1.0 in both.

### 0x7FF4E0B9EDC SetscRGBAfterglowColor(const D3DCOLORVALUE *c)
The same for the afterglow pair (+0x20 sRGB and +0x30 scRGB), scaled by m_afterglowWeight.

### 0x7FF4E0B994C IsGlassFullyOpaque() const
`fabs(m_afterglowWeight + m_opacityTerm) < 1.19209e-6`: true when the afterglow and the blend terms are both zero. Used by DrawGlass (skip the blur path; draw the colour path) and by COcclusionContext::DrawGlass (skip the glass occluder).

### 0x7FF4E0EC2B4 GetEffectivescRGBBlendColor(bool useGlass, D3DCOLORVALUE *out) const
- `useGlass == true`: `out = m_glassScRGB` with alpha 1.0.
- `useGlass == false` (default blend): `out.rgb = clamp(m_glassScRGB.rgb + 0.6 * m_afterglowScRGB.rgb, 0, 1)` (per channel), `out.a = clamp(m_glassScRGB.a + m_afterglowScRGB.a, 0, 1)`, then the alpha is replaced by `max(0.1, 1 - m_opacityTerm)` (the constant 0.6 is written as `0.60000002`, and 0.1 is `FLOAT_0_1`).

## Constants
- Afterglow mixing factor: 0.6.
- Minimum blend alpha: 0.1 (`FLOAT_0_1`).
- Fully-opaque threshold: 1.19209e-6.

## Relationships
- Read by CDrawingContext::DrawGlass (0x7FF4E0C8EE0, uses GetEffectivescRGBBlendColor and IsGlassFullyOpaque), by COcclusionContext::DrawGlass (0x7FF4E0B9990, IsGlassFullyOpaque), and by CSwRenderTargetGetBounds::BlurShapes (passed through).
- Converted with `Convert_MilColorF_scRGB_To_MilColorF_sRGB` (global helper).
- Owner: the glass / colorization state of the window manager (group 3, CMilGlass* or CWindowManager), not in group 4.

## Open questions
1. The names of +0x40, +0x44 and +0x48 are inferred from their use in IsGlassFullyOpaque and GetEffectivescRGBBlendColor. Confirm with the code that sets them (the DWM glass setters in group 3). Address 0x7FF4E0EC2B4.
2. The second parameter of GetEffectivescRGBBlendColor is a bool; the `true` branch is the solid colour. The DrawGlass call passes `(v28 = 1 if fully opaque or flags 0x10)`, so `true` means "use the plain glass colour". Confirm.

# CMilCompositionGradientDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). **Base:** `CMilCompositionBrushDuce` · **Types:**
0x4F38 `TYPE_COMPOSITIONLINEARGRADIENT` (19041's `CLinearGradientBrush`, 97), 0x4F39 `TYPE_COMPOSITIONRADIALGRADIENT`
(`CRadialGradientBrush`, 136), both also 0x4F37 `TYPE_COMPOSITIONGRADIENT` · **Commands:** the node's (`CMilNode.md`).

Not Windows 7's gradient brushes (`CMilGradientBrushDuce.md`), which draw the frames' gradients.

## State
`m_node`: the points (start and end, or center, radius and origin offset), the extend mode, the interpolation space, the
mapping mode, a transform, and the stops, each a node of its own (0x4F36: an offset and a colour).

## Methods
- `DrawInto(image, world, width, height)`: the gradient over a whole image. A pixel shader (`FilterEffectShader::Gradient`)
  computes it as Direct2D's gradient brushes do; `world` takes the area's space to the image's pixels. With the relative
  mapping (1) the points are fractions of the area (19041's `CGradientBrush::GetBrushParameters`). Without stops, or with a
  transform that cannot be inverted, nothing is drawn. Masks, effect inputs and shapes use it.
- `Draw`: the same as a visual's content, within the visual's rectangle, whose edges are antialiased.

## The stops
`GetEntries` sorts them by offset, cut to 0..1; equal offsets keep their order, which makes a hard edge. The table the
shader reads has them in the space they are interpolated in: sRGB, linear RGB (converted here, and back in the shader), or
HSL and linear HSL, whose curve is laid out in steps between each two stops, around the shorter side of the hue circle; a
colour without a hue takes the other's.

Trace lines 44720-44724.

# CMilPrimitiveDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7c). **Base:** `CMilSlaveResource` · **Type:** 0x4F15
`TYPE_PRIMITIVE` (also 0x4F07, a visual's DirectComposition content) · **Commands:** 0x4F36
`MILCMD_PRIMITIVE_COLORSTATEUPDATE` (24 bytes), 0x4F37 `MILCMD_PRIMITIVE_SURFACESTATEUPDATE` (104 bytes).

## Purpose
10240's `CPrimitive` (dwmcore 10240, type 100; the kernel's `CPrimitiveMarshaler`, commands 0xC5-0xC7): the content
Windows.UI.Composition gives a visual. A `SolidColorVisual` fills its visual with a colour, an `ImageVisual` stretches a
composition surface into it, an `EffectVisual` draws an effect brush. Its size is the visual's (layout) size, which it
fills: unlike a primitive group it has no bounds of its own. 10240's dcomp creates these for Windows.UI.Composition's
visuals only; no Win32 client reaches them, and the D0 tapes have none.

## State
- `m_mode` (`MilPrimitiveMode`): none, colour, surface, or effect (D7f).
- `m_color`: the colour state's (a D2D colour, sRGB, not premultiplied).
- `m_pSurface` (`CMilCompositionSurfaceBitmapDuce`, registered): the surface state's; `m_rcSource`, the part of it shown;
  `m_rgSourceToSurface` (3x2), from the source rectangle's space to the surface's 0..1 (an atlas entry's place);
  `m_stretch` (`MilCompositionStretch`: none, fill, uniform, uniform to fill) and the alignment ratios
  `m_horizontalRatio`, `m_verticalRatio` (0 left/top, 1 right/bottom).

## Methods
- `ProcessColorStateUpdate(cmd)` (10240: 0x180117900): a new colour, or a primitive in another mode, lets the surface go
  (`ReleaseResources` 0x180117B88) and becomes a colour; `NotifyOnChanged`.
- `ProcessSurfaceStateUpdate(cmd)` (10240: 0x180117A24): a surface other than the current one (a handle that names none:
  no surface) is registered and the mode becomes surface (or none); the source rectangle, matrix, stretch and ratios are
  taken in any case; `NotifyOnChanged`. Its layout: `{horizontal ratio, stretch, surface, source rectangle, 16 bytes the
  kernel writes and 10240 does not read, the matrix as 6 doubles, vertical ratio}`. With no surface named, a colour
  primitive stays one (as 10240).
- `GetBounds(width, height)` (10240: 0x1800F9D10): (0, 0)-(width, height), the visual's layout size
  (`CMilVisual::GetContentBounds`).
- `Draw(context, width, height)` (10240: 0x180117290, through `CDrawingContext::DrawPrimitiveMesh` 0x1800F303C), from
  `CMilVisual::RenderContent` with the visual's layout size: nothing without a size or at a content opacity of 0;
  - colour: a rectangle of the visual's size in the colour (sRGB to scRGB), its alpha times the content opacity, when
    the alpha is above 0, as a primitive mesh (`CMilPrimitiveGroupDuce::BuildMesh`, `PrimitiveMesh.md`) with every edge
    antialiased (`DrawPrimitiveMesh` passes the edge flags 0x03030303), aliased under hard borders;
  - surface (`DrawSurface`): the source's size (a swap chain's: the bounds of its shown part through its transform,
    `CMilCompositionSurfaceBitmapDuce::GetShownPart`, as 10240's `CalculateSwapChainContentSize` 0x180116CC8 does;
    another surface's: the source rectangle's), placed by `CalculateDestinationRect`; the destination, cut to the
    visual, is filled through the primitive group's surface fill (`CMilPrimitiveGroupDuce::DrawLayerPrimitive`: a white
    layer whose surface matrix is visual-to-source times source-to-surface, its clamp rectangle the whole surface), on
    the destination's mesh with every edge antialiased as the colour's, sampled as the visual's render options say and
    clamped. A source without a size draws nothing.
  - effect: D7f's compiled effects; nothing until then (its command stays unsupported in the decoder).
- `CalculateDestinationRect(source size, visual size, stretch, ratios, &rc, visual-to-source, &fIdentity)` (10240:
  0x18011684C), in 10240's order of operations: none, the source's size at `ratio x (visual - source)`; fill, the
  visual; uniform, the largest of the source's shape inside, placed by the ratios; uniform to fill, the smallest covering
  it, placed by the ratios; another stretch, an empty rectangle. The transform is the destination's corner moved to the
  origin, then (but for none) the source's size over the destination's when they differ by more than 2^-23 (1.19e-6);
  the rectangle is then cut to the visual.
- `IsOfType`: 0x4F15 and 0x4F07.

Not kept: 10240's hit testing (`HitTest` 0x180117740: D6-input), its draw-list caches.

Trace lines 41961-41965.

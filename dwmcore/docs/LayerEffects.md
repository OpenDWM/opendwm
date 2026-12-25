# LayerEffects, DropShadow

**OpenDWM** (namespaces; not in the original; `../../docs/dcomp-plan.md` §11). What 19041's layer and sprite visuals add
to a visual's drawing: a layer visual's effect and shadow (`CLayerVisual`, `CTreeEffectLayer`) and a sprite's shadow
(`CDropShadow`, type 53, ours 0x4F42). The state is nodes (`CMilNode.md`).

## Layer visuals
`LayerEffects::Has`: a visual of the layer kind with a shadow or an effect, and a size or automatic bounds. Such a visual
is drawn into a layer by `CDrawingContext::PushEffects`, as one with a filter effect is, and `PopEffects` has `Draw` make
the output:

1. The layer's content is cut to the layer's rectangle: its size, or with automatic bounds all it draws.
2. The effect brush, if any, draws it (`CMilEffectBrushDuce::DrawLayer`, `EffectGraph.md`).
3. The shadow (19041's `RenderShadow` 0x180190638) in its colour, without its opacity, then the layer over it
   (`RenderEffect` 0x1800052F4).

A layer with a shadow of a mask or of its rectangle and no effect shows only the shadow, not what it holds. So does
Windows (wucsuite `layer.shadow`). With the policy "inherit from the content" the shadow is of the layer's own alpha, and
the content shows.

- `GetBounds`: what shows, the shadow included.
- `GetLayerRect`: the pixels the layer must hold. An effect or shadow that spreads reads up to 2048 pixels further.
- `SpreadsPixels`: a change anywhere below can show anywhere in the visual, so all of it is dirty
  (`CPreComputeContext.md`).

## Redirect visuals and visual surfaces
Both show another visual as the root of its tree: 19041's `CRedirectedVisualContent::Draw` (0x1800DC29C) for the redirect
visual (its kind and `Source` are in the visual's node). `CDrawingContext::DrawVisualContents` draws the visual's content
and children in its clip and with its layer effects, without its own offset, transforms and opacity (measured: wucsuite's
`redirect.*`, `vsurf.source.*`). `CMilVisual::EnterNode` stops a visual that would show itself. In Windows, a layer shadow
drawn both on screen and by one of these is cut off at the right and lower edge of the layer; ours fades on every side.

## Drop shadows
`DropShadow::Draw`: the shadow of a visual of a size: of its mask, else of its rectangle, or with the policy that says so
of the visual's own brush. `DrawShape` draws the caster's alpha into an image, blurs it by a third of the radius
(19041's `GenerateBlurIntermediate` 0x18000F6C8) and shows it in the colour. Projected shadows use it too
(`ProjectedShadow.md`).

19041 blurs at the visual's own size and stretches the result. Ours blurs at the size it is seen in; under a transform
that turns it, upright and then turned. The offset's z is not used (guess: it would show in a perspective only).

Trace lines 44828-44850.

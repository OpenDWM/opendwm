# Filter effects

How OpenDWM draws DirectComposition's filter effects (`../../docs/dcomp-plan.md` D7d, done 2026-11-21). The classes have
their own docs: `CMilFilterEffectDuce.md`, `CFilterEffectRenderer.md`, `CHwFilterEffectShaders.md`.

## What 10240 does

An application sets a filter effect (`IDCompositionDevice3::Create*Effect`, Windows.UI.Composition's effects) as a
visual's effect. The kernel sends each effect's values as its own command (`BRIGHTNESSEFFECT` 0xDA, ...) and its inputs
as `FILTEREFFECT_UPDATEINPUTS` (0xB4): another effect, a part of a composition surface, or nothing, meaning the drawing
of the visual itself (its content and its children). 10240's dwmcore draws the visual into a layer bitmap in device
pixels, builds a Direct2D effect graph from the effects (`CFilterEffect::GetD2DEffectNoRef`), and draws the graph over
the layer's place under the identity transform (`CDrawingContext::FillEffect`). The pixels are Direct2D's built-in
effects'.

## What OpenDWM does

The same graph, evaluated by dwmcore itself with its own pixel shaders: one shader per kind of pass, written from
Direct2D's documented formulas. No Direct2D, and no second renderer: every pass goes through dwmcore's own D3D10.1
device and its state cache, as the Windows 7 pipeline's draws do.

```
kernel stream ─ DComp10240.inl ─▶ OpenDWM commands 0x4F21-0x4F25, 0x4F38-0x4F42 ─▶ CMilFilterEffectDuce (parameters, inputs)
visual with a filter effect:
  CPreComputeContext ─ CMilVisual::GetFilterBounds ─▶ the visual's bounds through the effect
  CDrawingContext::PushLayer ─▶ an intermediate with what the graph reads of the visual's drawing
  CDrawingContext::PopEffects ─ RenderFilterEffect ─▶ CFilterEffectRenderer: the graph, input by input
      each effect ─▶ FilterEffectPass(es) ─▶ DrawFilterEffectPass(target)
          meta target: each display's sub-target          hardware target: CHwFilterEffectShaders::Draw
  the output drawn in the layer's place, with the layer's clip and opacity
```

1. **The resource.** `CMilFilterEffectDuce` is all fourteen kinds (the resource type picks one). It keeps the last
   command of its kind as its parameters, its input records, a table transfer's tables, and 10240's animated properties
   (`SetProperty`). It also knows the graph's geometry: the bounds of an effect's output from its inputs' (10240's
   `GetBoundsFromInputs` of each effect) and the part of an input an output needs.
2. **Effect space.** Effects work in device pixels, as 10240's do: a blur of deviation 5 is 5 pixels whatever the
   visual's scale. Its origin is the visual's origin on the target, in whole pixels, so a surface input or a turbulence
   sits at the visual's corner (guess: 10240 puts it at its layer's corner).
3. **The layer.** `PushLayer` makes the visual's layer an intermediate over the pixels the graph reads for what shows
   (a blur reads three deviations around), within where the visual drew. The pre-compute walk keeps that "where it drew"
   (`CMilVisual::m_rcFilterInput`) and gives the visual the bounds of the effect's output instead.
4. **The graph.** `CFilterEffectRenderer` evaluates an effect's inputs first (the layer, another effect's output, or a
   surface's buffer cropped to its rectangle), then the effect's output over the needed part of its bounds, in a new
   intermediate. Each effect is one or two passes.
5. **A pass** (`FilterEffectPass.h`) names a shader, up to two inputs with a map from effect space to each input's
   texels and the texels that hold it, sixteen float4s of parameters, a table, and a composite mode. The free function
   `DrawFilterEffectPass` hands it to the render target: a meta target (several displays) sends it to each display's
   sub-target; a hardware target resolves each input to its own device's texture (a meta intermediate's part for its
   display) and draws.
6. **The shaders** (`src/shaders/FilterEffects.hlsl`, compiled by the build with the Windows SDK's fxc into headers;
   `CHwFilterEffectShaders` makes them per device). A quad covers the pass's pixels; each pixel samples its inputs at its
   effect-space position through their maps, transparent outside them (soft borders: bilinear sampling fades the edge
   texel over its last half; hard ones leave the edge aliased) or mirrored (a hard-bordered blur).

## The effects

All colours are premultiplied; "straight" means divided by alpha first and multiplied back after.

| Effect | Passes | Formula (Direct2D's documentation unless noted) |
|---|---|---|
| Gaussian blur | blur along x, then y | weights exp(-k²/2σ²) out to 3σ, two taps a bilinear sample; soft border transparent, hard mirrored and cut to the input |
| Shadow | the same | its colour times the blurred alpha |
| Colour matrix | colour matrix | [r g b a 1] × the 5x4 matrix, straight in premultiplied alpha mode; clamp optional |
| Hue rotation, saturation | colour matrix | SVG's feColorMatrix hueRotate and saturate |
| Linear transfer | colour matrix | slope × c + intercept per channel, straight |
| Brightness | brightness | the documented transfer curve of white and black points, on straight colour (its helpers read as an inverse pair: guess, the printed formulas lack a term) |
| Table transfer | table transfer | each channel piecewise linear through its table, straight; tables in a constant buffer |
| Flood | flood | its colour everywhere (cut to what shows) |
| Turbulence | turbulence | SVG 1.1 feTurbulence's reference algorithm (guess: Direct2D documents Perlin noise only), the lattice from the seed in a constant buffer |
| Arithmetic composite | arithmetic | C1·A·B + C2·A + C3·B + C4, A input 0, B input 1 |
| Composite | sample, sample | input 0 copied, input 1 drawn over it with the mode's blend state (Porter-Duff); source in, destination in, source out and destination atop leave input 0 out when input 1's bounds do not contain it, as Windows' DWM does |
| Blend | blend | f(F, B)·FA·BA + F·FA·(1-BA) + B·BA·(1-FA), 26 modes of f; input 0 the destination; documented formulas, with two of the documentation's images taken as typos (lighten as max, colour burn as W3C's); dissolve's random numbers a hash (guess) |
| Affine transform | sample | input 0 through the inverse matrix, nearest or bilinear (cubic modes as bilinear: guess) |

## What differs from 10240

- Pixels are Direct2D's or close: `dcompprobe --effects` under OpenDWM on 10240, compared with Windows' own DWM on the
  host (19045's Direct2D, not 10240's), is identical for the colour effects, the transfers, the affine transform,
  the composite and the hard-bordered blur, within 1 for the turbulence, and within 3 (blur) and 6 (shadow) at their
  soft edges, where Direct2D's blur takes shortcuts and ours is the exact kernel (`../../docs/dcomp-plan.md` §10,
  "D7d"). The blend modes were not on the probe (its device has no flood); a host test checks multiply.
- A slot without an input reads nothing here; Direct2D fails the draw (guess).
- An effect reads across displays only within one display (each display's sub-target sees its own part).
- On a feature level 9 device the shaders do not exist and effects draw nothing.
- The blur's and shadow's optimization (Direct2D's downscaling) is not done: every blur is exact, its cost growing with
  the deviation.

## Tests

`dwmcore_tests`: `Command_FilterEffects` (defaults, inputs, geometry, cycles, animated properties, tables, a visual's
bounds), `Render_FilterEffects` and `Render_FilterEffectGraphs` (pixels of every effect, and a Windows 7 rectangle drawn
right after them), `Platform_10240_DCompDecoderGraph` (each 10240 opcode and type decoded). On a 10240 client:
`tools/win10/dcompprobe/dcompprobe --effects` and `probecheck.py --effects`.

## Other users of the passes (19041)
The passes and `CFilterEffectRenderer::CreateOutput` also draw the images of Windows.UI.Composition's effect graphs
(`EffectGraph.md`), masks (`CMilCompositionBrushDuce.md`), shadows and layer effects (`LayerEffects.md`) and lights
(`Lighting.md`). A brush's effect graph keeps its intermediates in half floats, as its effects are one shader in 19041 and
the values between them are not cut to 0..1.

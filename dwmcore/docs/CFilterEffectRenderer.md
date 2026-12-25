# CFilterEffectRenderer

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7d; the design: `FilterEffects.md`). A helper object on
the stack of `CDrawingContext::RenderFilterEffect`, one per effect layer drawn. Source: `src/CFilterEffectRenderer.{h,cpp}`.

## Purpose
Evaluates a visual's filter-effect graph (`CMilFilterEffectDuce`) as 10240 evaluates its D2D graph
(`CFilterEffect::GetD2DEffectNoRef` 0x180011C44): each effect's inputs first, then the effect's passes
(`FilterEffectPass.h`) into a new intermediate over the part of its output that is needed. Everything is in effect
space (the target's pixels, `CDrawingContext::GetFilterEffectSpace`).

## Types
- `FilterEffectImage {pBitmap (a reference), ptOrigin, rcBounds}`: an image in effect space, its bitmap's texel (0, 0)
  at `ptOrigin`, transparent outside `rcBounds`. `ReleaseFilterEffectImage` releases it.
- `FilterEffectOutput {pTarget, image}`: an intermediate being drawn: its render target and its image.

## Fields
- `m_pContext`: the drawing context whose `CreateIntermediate` makes the intermediates (on its current target: a meta
  target makes meta intermediates).
- `m_content`: during `Render`, the visual's drawing (no reference).
- `m_pTable`: a pass's table, `c_cFilterEffectTableEntries` float4s (64 KB), made on first use (the table transfer's
  tables, the turbulence's lattice) and freed by the destructor.

## Methods
- `Render(pEffect, content, rcNeeded, pOutput)`: the effect's output over rcNeeded. A failure (a graph that cannot be
  drawn, an intermediate or a pass that fails) is counted (`CMilFilterEffectDuce::CountUndrawable`) and traced (42401);
  the caller then draws nothing, as 10240 does.
- `Evaluate(pEffect, rcNeeded, depth)` (42411-42414): each input slot (`GetInput`, over what the effect needs of it,
  `CMilFilterEffectDuce::GetInputNeeded`), then the output's rectangle, `GetBoundsFromInputs` of the inputs' bounds within
  rcNeeded, rounded out to whole pixels; nothing when it is empty, else a new intermediate of that size and
  `DrawEffect`. More than 16 deep fails (a cycle).
- `GetInput` (42421): nothing; the visual's drawing (`m_content`, referenced); another effect's output (`Evaluate`); or a
  composition surface's part: its buffer (`CMilCompositionSurfaceBitmapDuce::GetBitmapNoRef`), `rcSource` of it, moved to
  the origin (10240's `GetInputEffectForAtlasedSurface` 0x180111DF0: a D2D crop, then a translation). An `Invalid` input
  fails.
- `CreateOutput` (static, 42431): an intermediate of the rectangle's size (`CDrawingContext::CreateIntermediate`) and its
  bitmap; in `format`, by default the target's (effect graphs ask for half floats, `EffectGraph.md`).
- `DrawEffect` (42451): each kind as its passes and parameters (the formulas are in `FilterEffects.md`):
  colour matrix, hue rotation, saturation and linear transfer as one colour-matrix pass (SVG's matrices for the hue
  rotation and saturation, a diagonal for the linear transfer); brightness (the curve's constants computed here:
  `SetBrightness`); table transfer (the tables into `m_pTable`, resampled at 4096 points when longer: `SetTables`);
  flood (its colour premultiplied); turbulence (SVG 1.1's lattice for the seed and its stitch values: `SetTurbulence`);
  arithmetic composite and blend (two inputs); composite (input 0 copied, then input 1 with the mode's blend; input 0
  left out of source in, destination in, source out and destination atop when input 1's bounds do not contain it, as
  10240's and 19045's DWM draw them; a bounded source copy over its bounds only); affine transform (input 0 through
  the inverse matrix, nearest or bilinear, a hard border leaving the edge aliased). Inputs are sampled nearest at texel
  centres, transparent outside them, unless a pass says otherwise.
- `DrawBlur` (42461-42463): a Gaussian blur or a shadow as two passes of one direction each: along x into an
  intermediate over the rows the second pass reads (the output's, three deviations above and below), then along y into
  the output; bilinear sampling, transparent outside the input (soft) or mirrored at its edges (hard). A shadow's second
  pass outputs its colour, premultiplied, times the blurred alpha.

## Relationships
`CDrawingContext` (its caller, and a friend for `CreateIntermediate`), `CMilFilterEffectDuce` (parameters, inputs,
geometry), `DrawFilterEffectPass` (`FilterEffectPass.h`: the render targets draw the passes), `CMilCompositionSurfaceBitmapDuce`
(surface inputs).

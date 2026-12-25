# CMilCompositionBrushDuce

**OpenDWM** (not in the original; `../../docs/win10-19041-plan.md`, `../../docs/dcomp-plan.md` §11). **Base:**
`CMilSlaveResource` · **Type:** 0x4F2B `TYPE_COMPOSITIONBRUSH` (abstract; also `TYPE_DCOMPCONTENT`) · **Derived:** the brushes
below, and the gradients (`CMilCompositionGradientDuce.md`). Source: `src/CMilCompositionBrushDuce.{h,cpp}`.

## Purpose
Windows.UI.Composition's brushes, as 19041 has them. A sprite visual's brush is its content (`SPRITEVISUAL_SETBRUSH`,
`CMilVisual::m_pContent`), drawn over the visual's layout size. Shapes, shadows and other brushes take them too.

| Class | Type | 19041 | Commands |
|---|---|---|---|
| `CMilColorBrushDuce` | 0x4F2C | `CColorBrush` | 0x4F64 |
| `CMilSurfaceBrushDuce` | 0x4F2D | `CSurfaceBrush` | 0x4F65-0x4F69, 0x4F81 |
| `CMilNineGridBrushDuce` | 0x4F2E | `CNineGridBrush` | 0x4F6A-0x4F6C |
| `CMilMaskBrushDuce` | 0x4F2F | `CMaskBrush` | 0x4F6D, 0x4F6E |
| `CMilBackdropBrushDuce` | 0x4F30 | `CBackdropBrush` | |
| `CMilEffectBrushDuce` | 0x4F31 | `CEffectBrush` | 0x4F6F, 0x4F70, 0x4F83 |
| `CMilWindowBackdropBrushDuce` | 0x4F33 (also a backdrop) | `CWindowBackdropBrush` | |

## The base
- `Draw(context, width, height)`: over (0, 0)-(width, height) at the context's content opacity. In the bounds pass a brush
  drawn from images fills its bounds (`FillBounds`).
- `HasBackdropBlur`, `HasWindowBackdrop`: it reads what lies under it, in its window or behind it
  (`../../docs/accent-plan.md` §10). A mask, nine-grid or effect brush answers for its sources.
- `TakesLight`: the lights are drawn by the brush, not on what it draws (`Lighting.md`).
- `TryGetSolidColor`: one colour all over, which others can then draw without an image.
- `GetLayoutBrush`: the surface brush whose layout a nine-grid over this brush divides.
- `RenderImage(brush, width, height, rc, image)` (44745): the brush over the target's pixels `rc`, as an image
  (`ContentImage.md`); one that reads the backdrop starts from a copy of the target.
- `RenderTexture(...)` (44746-44748): the brush as a new bitmap at a scale (`BrushTexture`), for a nine-grid's slices.
- `DrawTexture` (44287): a rectangle of a `BrushTexture`, or a colour times its alpha, as one antialiased primitive
  (`CMilPrimitiveGroupDuce::DrawLayerPrimitive`).
- **Min blend.** Under the composite mode MinBlend nothing is antialiased (`BuildRectMesh`): the MIN of premultiplied colours
  would turn a covered edge black. 19041's shaders add 1 - alpha before the MIN, which leaves alone what is hardly covered.

## Surface brush
- The surface: a composition surface's bitmap, a primitive group (a virtual surface's tiles), a visual surface
  (`CMilVisualSurfaceDuce.md`), or none (`CSurfaceBrush::SetSurface` 0x1800A0D3C). `m_rcSource`: a part of it in texels; all
  0: the whole.
- `GetLayout` (`CSurfaceBrush::ComputeLayout` 0x1800871D0): the source's size, where the whole of it lies by the stretch and
  the alignment ratios, that part cut to the visual, and the map from the visual to the source.
- `DrawSurface` (`CSurfaceBrush::GetBrushParameters` 0x1800565B0; 44741-44744): the shown part. Under the brush's transform the
  whole source, clipped to the visual. `SnapToPixels` moves its corner to a whole device pixel.
- `DrawGroup` (44606-44609): a primitive group through the same mapping, clipped to the source rectangle and to the visual.
- The interpolation mode is the brush's own (linear at first), not the visual's.

## Nine-grid brush
`DrawGrid` (`CNineGridBrush::GetBrushParameters` 0x180006F00, `CNineGridDrawListBrush::Initialize` 0x18000771C): the grid divides
the rectangle its source's surface brush lays its surface out in, or the visual for a source without one. The insets are
texels of the source, times their scales in the destination; those that do not fit shrink together. Only the outer edges
(and a hollow center's) are antialiased. A surface under a brush transform draws nothing. The insets are properties by
19041's ids (`TryGetInsetFieldPointer` 0x1800CB28C).

## Mask brush
Without a mask, the source. A colour through a surface or a nine-grid, and one plain surface through another
(`DrawSurfaceThroughSurface`), are drawn at once; any others become two images, one times the other's alpha (44760-44763).

## Backdrop brushes
What lies under the brush in its own window is there already, so drawing one does nothing; an effect that reads it starts
from a copy (`RenderImage`). A window backdrop is what lies behind the top-level window.

## Effect brush
Up to 8 inputs, a property set with the parameters, and a template with the graph (`EffectGraph.md`).
- With a graph, `DrawGraph` draws it, except for two kinds that stay Windows 7's glass (`../../docs/win10-19041-plan.md` §4,
  decision 2): a graph that blurs a backdrop (Acrylic), and whatever reads what lies behind the window. Those go to
  `CDrawingContext::DrawBackdropBlur`, tinted by the property set's colour. This is why wucsuite's `backdrop.blur` cell
  differs from Windows.
- Without a graph: the glass for a backdrop, else the tint, else input 0.
- `DrawLayer`: as a layer visual's effect (`LayerEffects.md`), the inputs without a brush are the layer.

## Tests
`Render_GradientsShapesAndSurfaces` and the other `Render_*` brush tests; wucsuite pages 2 and 3.

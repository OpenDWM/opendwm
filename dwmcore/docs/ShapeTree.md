# ShapeTree

**OpenDWM** (namespace; not in the original; `../../docs/dcomp-plan.md` §11). 19041's `CShapeVisual`, `CShapeTree`,
`CSpriteVectorShape` and `CContainerVectorShape`: what a shape visual shows. The state is nodes (`CMilNode.md`): the
visual's `Shapes` and `ViewBox`, sprite shapes (0x4F3E), container shapes (0x4F3F) and the view box (0x4F40).

## Functions
- `Draw(context, visual, width, height)`: the visual's shapes in order, cut to its size. A shape's transform, then the
  containers' around it, then the view box, then the context's. While the context only bounds, the visual's rectangle.
- `GetViewBoxMatrix`: the view box's space to the visual's. A box without a size is as none. A box that overflows the
  visual (stretch none, uniform to fill) is squeezed into it, not cut: 19041's `CViewBox::GetRealization` (0x1801F1310) maps
  it to the part that shows.

## A sprite shape
19041's `CSpriteVectorShape::CreateRenderTasks` (0x1801ECE14). The geometry's outline, trimmed (`VectorShape.md`), is
filled, then stroked, each with a brush of a colour or a gradient; other brushes draw nothing. A gradient lies over the
geometry's bounds. Dashes and their offset are lengths, not multiples of the thickness. A stroke that does not scale is as
thick as the visual makes it, whatever the shape's own transforms.

Each area is a coverage bitmap, which a colour or the gradient's image is multiplied by.

## Kept different
Windows draws a plain rectangle in a turned container (`shape.container`) with hard edges. Ours are smooth, as those of
every other shape in both.

Trace lines 44771-44783.

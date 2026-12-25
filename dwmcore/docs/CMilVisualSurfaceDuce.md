# CMilVisualSurfaceDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). **Base:** `CMilNodeDuce` · **Type:** 0x4F41
`TYPE_VISUALSURFACE` (19041's `CVisualSurface`, 200) · **Commands:** the node's (`CMilNode.md`).

## Purpose
Part of a visual's tree as the surface of a surface brush (`CompositionVisualSurface`). A surface brush keeps it as
`m_pVisualSurface` (`CMilCompositionBrushDuce.md`), lays out `GetSize()` and asks for the image with `GetBitmap`.

## State
- Of the node: `SourceOffset` and `SourceSize` (properties 1 and 2, the part shown, in the source visual's units),
  `RealizationSize`, `Frozen`, `StretchMode` and the reference `SourceVisual`.
- `m_pImage`: a `CMilCachedVisualImageDuce` made at the first draw, premultiplied B8G8R8A8, with `m_fContentsOnly` set.
- `m_fRendering`: it is being drawn; a surface that is inside its own source shows nothing there.

## GetBitmap
19041's `CVisualSurface::GetCVIForRealizationSize` (0x1801F2298) and `CCachedVisualImage::UpdateFromVisualSurface`
(0x1801AB930). The image is as large as the brush shows the part (the caller's pixels a unit), or the realization size; one
larger than a D3D 10 texture (8192) is scaled down, its shape kept. Frozen, which counts only with a realization size
(`ProcessFreeze` 0x1801F253C), it keeps the image it has until the source visual changes.

## What it shows of the source visual
The source visual is the root of the tree it draws, so its own offset, transform and opacity do not count; its clip and,
for a layer visual, its shadow and effect do (measured: wucsuite's `vsurf.source.*`). `CDrawingContext::DrawVisualContents`
draws that, as for a redirect visual.

One difference is left. A root inherits no border mode, so in Windows the edges of a source visual without a mode of its
own are hard in the surface, even where the visual inherits soft ones on screen. Ours keeps the inherited mode, and such an
edge that falls between two pixels is softer than Windows'.

Trace lines 44730-44733.

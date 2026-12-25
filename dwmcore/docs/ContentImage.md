# CContentImage

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). An intermediate that part of a drawing goes into, to
be combined with other images by `FilterEffectPass`es (`CFilterEffectRenderer.md`) and drawn back. Brushes over other
brushes, gradients, shapes, shadows, layer effects, lights and soft clips are drawn with it.

An image is placed in the pixels of the context's target at the time (`FilterEffectImage::ptOrigin`, `rcBounds`). That
holds in every nesting: inside `Begin` and `End` the context's transform still gives the pixels the image was begun with,
less its corner.

## Use
1. `GetShownRect` or `ClipToTarget`: the whole pixels of the target something shows in. False when there are none, when
   they are more than an intermediate holds, or while the context only bounds.
2. `Create(rc)`: a cleared intermediate for them, of the target's format.
3. Either `Begin`, the context's own drawing calls, `End`; or passes: `NewPass`, `SetInput`, `Draw`. `Begin(pWorld)` gives
   the context another transform, whose pixels are then the image's. Between them the opacity is 1.
4. `Show` (as it is), `ShowMask` (a colour times its alpha), `ShowScaledMask` (the same of an image that is upright in a
   scaled space, under a transform that turns it), or `ShowWithin` (the part in a rectangle with antialiased edges).

Between: `CopyTarget` (what the target holds there already), `Blur` (soft borders), `MultiplyByAlpha`, `DrawBitmap` (a
bitmap in system memory too, with a compositing mode).

## State
`m_output`: the intermediate and its image, released by the destructor. `m_pPrevious`, `m_rPreviousOpacity`,
`m_fPreviousFacing`, `m_previousMode`: what `End` puts back into the context.

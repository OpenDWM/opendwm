# ProjectedShadow (OpenDWM)

19041's projected shadows (`CompositionProjectedShadow` and its caster and receiver): the shadows casters throw on
receivers in the light of one composition light. Not in the original. Source: `src/ProjectedShadow.h/.cpp`; the blur and
the drawing of a shape are `DropShadow::DrawShape`'s (`src/DropShadow.cpp`).

Addresses are 19041 dwmcore's classes `CProjectedShadowScene`, `CProjectedShadowCaster`, `CProjectedShadowReceiver`,
`CProjectedShadow`.

## Resources

All three are nodes (`CMilNode`, `src/MilNodeSchemas.cpp`), filled by the decoder's rows 0x133-0x144.

| Type | 19041 | Slots |
|---|---|---|
| `TYPE_SHADOWCASTER` 0x4F4A | 130 | references `AncestorClip`, `Brush`, `Visual`, `Mask` |
| `TYPE_SHADOWRECEIVER` 0x4F4B | 131 | `DrawOrder`; references `Mask`, `Visual` |
| `TYPE_SHADOWSCENE` 0x4F4C | 132 | the floats below; reference `Light`; arrays `Casters`, `Receivers` |

A receiver marks its visual (`MilNodeSlots::Visual::Receives`), so that drawing asks for shadows only there.

| Scene float | Property | Default |
|---|---|---|
| blur radius multiplier | 0 | 1 |
| max blur radius | 3 | `FLT_MAX` |
| max opacity | 4 | 1 |
| min blur radius | 5 | 0 |
| min opacity | 6 | 0 |
| opacity falloff | 7 | -1 (none) |

## A shadow

- **The light**, in the receiver's space: a point or spot light at its offset (w = 1), a distant light from the opposite
  of its direction (w = 0). An ambient light, or a light without a coordinate space, throws none.
- **The projection** onto the receiver's plane z = 0: `M[i][j] = P[i] * L[j] - d(i, j) * (L . P)`, P the plane and L the
  light. A caster at or above a point light throws none.
- **With z the caster's height** over the receiver: opacity = falloff <= 0 ? max : min(max, max(min, 1 - z / falloff));
  blur radius = min(max, max(min, z * multiplier)). The blur's sigma is a third of the radius, in the caster's space, and
  is projected with it.
- **The colour** is the caster's brush colour (none: opaque black) times its effective opacity up to the root. The mask is
  the caster's (none: its whole size); its bounds are its size within its clips; ancestors clip it only when the caster
  names an ancestor clip visual.
- **Order**: draw order 0 is after the receiver's children, 1 after its content and before its children. The last scene of
  a receiver is drawn first. A scene draws at most 5 casters.
- The receiver's size clips the shadow, and its mask multiplies it. The receiver's bounds include its size
  (`CPreComputeContext`), since it may have no content of its own.

## Updates

`CComposition::m_pShadowScenes` lists the scenes. `CMilProjectedShadowSceneDuce::UpdateAll`, each frame after the
expressions, computes a hash of every shadow's geometry and colour and dirties the receivers when it changed: a caster or
a light that moves elsewhere in the tree reaches them only this way.

## Tests

`Render_ProjectedShadows`; wucsuite page 4, cell `projectedshadow` (same as Windows).

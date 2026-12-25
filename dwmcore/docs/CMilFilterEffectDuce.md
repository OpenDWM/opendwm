# CMilFilterEffectDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D4, D7d; the design: `FilterEffects.md`). **Base:**
`CMilSlaveResource` · **Types:** the abstract 0x4F0A `TYPE_FILTEREFFECT` and fourteen kinds: 0x4F0B Gaussian blur, 0x4F0C
colour matrix, 0x4F0D hue rotation, 0x4F0E saturation, 0x4F16 brightness, 0x4F17 shadow, 0x4F18 turbulence, 0x4F19
flood, 0x4F1A arithmetic composite, 0x4F1B linear transfer, 0x4F1C table transfer, 0x4F1D composite, 0x4F1E blend,
0x4F1F affine transform · **Commands:** 0x4F21 `FILTEREFFECT_SETINPUTS`, 0x4F22-0x4F25 and 0x4F38-0x4F42, one per kind
and `TABLETRANSFEREFFECT_UPDATETABLE` 0x4F3F (`milcore.h`: 10240's layouts; `dwmcore.md` §5).

## Purpose
10240's `CFilterEffect` (type 9) and the effects derived from it (types 10-23; `IDCompositionDevice3`'s effects and
Windows.UI.Composition's flood): one class, its kind the resource type it was created as (`CResourceFactory::Create`
passes it). As a visual's effect (`VISUAL_SETEFFECT`) it applies to what the visual and its children draw. It holds an
effect's parameters and inputs and the geometry of its graph; `CFilterEffectRenderer` draws it.

## State
- `m_type`: the kind.
- `m_rgInputs` / `m_cInputs`: the input records, each `{index, resource (registered) or nullptr, rcSource, fUnknown}`.
- `m_parameters`: a union of the kinds' commands; each kind keeps the last command of its kind, which holds all its
  parameters (10240 copies the same fields, in order, into its effect).
- `m_rgTables[4]`, `m_rgfTableSet[4]`: a table transfer's tables (`DynArray<float>`), {0, 1} until set.

Defaults are 10240's (each effect's constructor; the rest cleared): a blur of deviation 3 (0x1800111F8), the identity
colour matrix in premultiplied alpha mode (0x1800F8BA4), saturation 0.5 (`CResourceFactory::Create` 0x180068F74), a
brightness white point (1, 1) (0x1800F8B5C), a black shadow of deviation 3 (0x1800F8F94), a turbulence of base frequency
0.01 and one octave (0x18011D4F0), a black flood (0x1800F8D00), C1 = 1 (0x1800F8B18), linear transfers of slope 1 and
**intercept 1** (0x18011DB18; D2D's intercept is 0), tables {0, 1} (0x180113E74), the identity affine transform of
sharpness 1 (0x1800F8AC0). Composite (source over) and blend (multiply) start at 0.

## Methods
- `ProcessSetInputs` (10240's `CFilterEffect::ProcessUpdateInputs` 0x180112120): `MilFilterEffectInput` records of 28
  bytes, each setting the input at its index to a filter effect, a composition-surface bitmap with its `rcSource`, or 0
  (the visual's drawing), or removing it (flags 2). A size that is not 28 bytes a record empties the inputs and fails
  (`UCEERR_MALFORMEDPACKET`, line 41401), as 10240's. 10240 takes any resource and fails a graph that names another
  kind; a handle of another kind, or one the table does not know, is kept here as such an input (`fUnknown`).
- `Process<Kind>` (each effect's `ProcessUpdate`, addresses in the source): the command into `m_parameters`, notified.
  The dispatcher has checked the handle's kind.
- `ProcessUpdateTable` (10240's `CTableTransferEffect::ProcessUpdateTable` 0x180114030): the floats replace the
  channel's table, or are added to it (`fAppend`); no data changes nothing. 10240 indexes its tables by the channel
  unchecked; a channel past 3 fails here (42002).
- `SetProperty(property, value)` (10240's `SetProperty` of each effect, a float; `MilProperties::Set`
  binds animations and scalars to it): the blur's deviation (0, never below 0), the colour matrix's elements (3-22, row by row), the
  hue rotation's angle and the saturation (0), the brightness's white and black points (2-5), the shadow's deviation (0)
  and colour (2-5), the arithmetic composite's coefficients (2-5), the linear transfer's intercepts and slopes (D2D's
  property ids), a table's entries (`0xF | channel << 4 | entry << 6`, below its count) and the affine transform's
  matrix (4-9). Anything else fails (`E_INVALIDARG`, 42004), as 10240's. The turbulence, flood, composite and blend take
  none.
- `GetInputCount`: D2D's input count of the kind: none for the turbulence and the flood, two for the composites and the
  blend (the composite effect's default; 10240 sets no other), one otherwise.
- `GetInput(slot)`: what the slot reads: with no record at all, the visual's drawing at slot 0 (10240's
  `GetD2DEffectNoRef` 0x180011C44); otherwise the slot's record (`None` when none: guess, D2D fails a draw with an
  unset input), `Content`, `Effect`, `Surface` (with its `rcSource`) or `Invalid`.
- `GetBoundsFromInputs(rgBounds)`: 10240's `GetBoundsFromInputs` of the kind: the union of the inputs' (`CFilterEffect`
  0x180111D80); a soft-bordered blur and a shadow three deviations wider (0x180011320, 0x18011D270), a hard-bordered blur
  not; the arithmetic composite's by its coefficients (0x18011D790: C1 alone, the intersection; C2 or C3 alone, input 0's
  or 1's; none, empty); the affine transform's input through its matrix (0x18011E420); a flood everywhere
  (0x180099AF0); the turbulence its offset and size (D2D's output rectangle; 10240 has none of its own).
- `GetInputNeeded(slot, rcOutput)`: what an input slot gives for rcOutput: three deviations around for a blur or shadow,
  the inverse of the matrix for an affine transform (nothing when it has none), the same pixels otherwise (10240's
  `CalcDirectInversedWorldInputBoundsFromVisibleWorldOutputBounds`).
- `GetBounds(rcContent)`, `GetContentNeeded(rcOutput)`: the two above through the graph, from and to the visual's
  drawing; false for a graph that cannot be drawn (an `Invalid` input, or more than 16 effects deep: a cycle).
- `SpreadsPixels`: a blur, a shadow or an affine transform anywhere in the graph.
- `GetUndrawableCount`, `CountUndrawable`: the graphs `CFilterEffectRenderer` could not draw.

## Relationships
- `CMilVisual::GetFilterEffect`, `GetFilterBounds`; `CDrawingContext` (the layer, `RenderFilterEffect`);
  `CFilterEffectRenderer` (the passes); `CPreComputeContext` (bounds, whole redraws); `COcclusionContext` (no occlusion
  under it); `CMilAnimationDuce` (animated properties).
- The decoder (`platform/DComp10240.inl`): types 10-23; opcodes 0xB4, 0xB8 and 0xD9-0xE6.

## Open questions
1. 10240's affine transform composes a centre (+212, +216) into its matrix (`SetD2DEffectProperties` 0x18011E670) that
   nothing found sets; not kept.
2. The optimization of the blur and the shadow (D2D's downscaling) and the affine transform's sharpness are kept, not
   used.

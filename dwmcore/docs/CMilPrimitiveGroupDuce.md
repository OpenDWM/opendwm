# CMilPrimitiveGroupDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2d, D2e). **Base:** `CMilSlaveResource` · **Type:** 0x4F05
`TYPE_PRIMITIVEGROUP` (and the abstract 0x4F07, DComp content) · **Commands:** 0x4F09 `PRIMITIVEGROUP_ADDPRIMITIVES`
(20 bytes), 0x4F0A `PRIMITIVEGROUP_SETDIRTYRECT` (12 + rectangles), 0x4F0B `PRIMITIVEGROUP_SETBOUNDSRECT` (24), 0x4F0D
`PRIMITIVEGROUP_ADDSURFACERESOURCES` (12 + handles), 0x4F0E `PRIMITIVEGROUP_CLEARSURFACERESOURCES` (8).

## Purpose
10240's `CPrimitiveGroup` (type 84): a visual's content as D2D's compositor primitives, which XAML writes into a shared
section (`CMilSharedSectionDuce`). Every XAML visual's content in the D0 tapes is one: no render data, no brushes. A
primitive is a rectangle under a 3x2 matrix, filled with a colour or a surface. `VISUAL_SETCONTENT` (33) takes a group
as well as render data (`CMilVisual.md`).

## The buffer (`PrimitiveBuffer` in the header)
OpenDWM's buffer is 10240's D2D compositor buffer, as 10240's dwmcore reads it: `CPrimitiveGroup::ResolveSharedMemoryBuffer`
(0x180056CCC), `CPrimitiveGroupDrawListGenerator::UpdateHWDrawListCache` (0x180015EBC), `CPrimitiveBuffer::Iterator`
(0x180099E14), `CDrawListPrimitiveBuilder::AppendRect` (0x180016A30). A later build whose D2D writes another layout would
get a translation in the platform layer (D6). The D0 tapes do not carry the sections' contents; XAML's own buffers were
first drawn on the 10240 VM in D2g (Settings' pages, with their text, in place).

Header (60 bytes), then `cbStates` bytes of drawing states, `cbPrimitives` bytes of primitives, `cbHitTest` bytes of
hit-test shapes:

| Offset | Field | Meaning |
|---|---|---|
| +0x00 | `cSurfaces` | how many of `ADDSURFACERESOURCES`' surfaces are surfaces (D2e) |
| +0x04 | `cMaskSurfaces` | how many after them are masks |
| +0x08 | `cColors` | colour resources (`ADDCOLORRESOURCES`, none in the D0 tapes) |
| +0x0C | `cbPrimitives` | |
| +0x10 | `cbStates` | 144 bytes a state; a remainder is ignored |
| +0x14 | `cbHitTest` | hit-test records (a rectangle, a flag byte, a 3x2 matrix when the flag is set); kept for the drag regions (Hit-test shapes) |
| +0x18 | `cHitTestExtra` | (guess: name) |
| +0x1C | `ibHitTestClip` | 0xFFFFFFFF, or a primitive's offset (at most `cbPrimitives` - 148); kept (Hit-test shapes) |
| +0x20 | 12 bytes | not read here; 10240 keeps +0x24 and +0x28 |
| +0x2C | `rcOpaque` | the largest opaque rectangle (10240's `GetLargestOpaqueRect`, for occlusion; not kept) |

Drawing state (`D2D1_COMPOSITOR_DRAWING_STATE`, 144 bytes): `+0x00 cLayers` (a primitive is 48 + 100 × cLayers bytes),
`+0x04 flags` (0x40: a clip state; 0x01, 0x02, 0x20: how 10240 meshes the primitives), `+0x08 iFirstColor`,
`+0x0C cColors`, `+0x10 ibPrimitives`, `+0x14 cPrimitives`, `+0x28 iSurface`, `+0x2C` its extend modes x and y and
interpolation, `+0x38 iMask`, `+0x3C` its sampler. The rest is not read.

Primitive (48 bytes): `left, top, right, bottom` floats, a 3x2 matrix `m11, m12, m21, m22, dx, dy` to the group's
space (row vectors), a DWORD not read, `edgeFlags` (`D2D1_EDGE_FLAGS`: a byte per edge, top, right, bottom, left, low
2 bits each: 1 the inner half of the antialiasing ramp, 2 the outer half, 3 both; see Rendering). With a layer, 100
bytes follow: an sRGB colour `r, g, b, a` (not premultiplied), the surface's 3x2 matrix
from the primitive's space to 0..1 and its clamp rectangle (10 floats), the same for the mask, and `iColor` (a colour
resource: the state's `iFirstColor` + min(`iColor`, 7), when below its `cColors`).

## State
- `m_pStates`, `m_cStates`; `m_pbPrimitives`, `m_cbPrimitives`: copies of the buffer's states and primitives.
- `m_cSurfaces`, `m_cMaskSurfaces`: the header's counts.
- `m_pbHitTest`, `m_cbHitTest`: a copy of the hit-test records; `m_ibHitTestClip`: the header's. Kept when the header
  passes the checks.
- `m_pHitShapes`, `m_fHitShapes`: the hit-test shapes, once built (Hit-test shapes).
- `m_rcBounds`: the content's bounds (`SETBOUNDSRECT`), 0 until then.
- `m_rgpSurfaces`, `m_cSurfaceResources`: `ADDSURFACERESOURCES`' composition-surface bitmaps, registered (a surface's
  update reaches the group, then its visual). The first `m_cSurfaces` (the header's count) are the states' surfaces, the
  rest their masks.

## Methods
- `ProcessAddPrimitives`: `{hSection, cbAllocation, ibAllocation}` (10240's `ProcessAddPrimitives` 0x180056F38).
  Fails (`0x88980403`) without a section (OpenDWM's line 40701; a handle of another type fails the dispatcher's check,
  40092) or when `cbAllocation` < 60 (40702). Then it drops the old content and copies the new one: the allocation
  must lie in the section's view, its parts fit it, and the hit-test fields pass 10240's checks (`cbPrimitives / 148 +
  cHitTestExtra` does not overflow, `ibHitTestClip` as above); otherwise the group has no content and the command
  still succeeds, as 10240's.
  - 10240 reads the header here and copies the states and primitives when it first draws; ours copies them here, while
    the batch that names them is still the client's to keep unchanged.
  - Nothing is redrawn: as 10240's, the new primitives are drawn where the `SETDIRTYRECT` that follows them says (D4).
- `ProcessSetDirtyRect`: `{cRects}` + rectangles (10240's 0x180057164): each, out to whole pixels, is redrawn in the
  visuals that show the group (`CMilVisual::InvalidateContentRect`: an additional dirty rectangle each; past four, the
  whole visual). A count of 0, a size that is not 16 bytes a rectangle, or a rectangle past 2^24 redraws them whole
  (`NotifyOnChanged`), as 10240's. Fails nothing, as 10240's. 10240 keeps the rectangles as the group's dirty region
  for its visuals to read (D4).
- `ProcessSetBoundsRect`: `{left, top, right, bottom}` floats (10240's 0x18005738C): a well-ordered rectangle that
  differs replaces the bounds; anything else is ignored.
- `ProcessAddSurfaceResources`: `{cSurfaces}` + handles, appended (10240's 0x180057014). One that is no
  composition-surface bitmap fails the command (`0x88980403`, OpenDWM's line 40723) and drops every surface, as 10240's.
- `ProcessClearSurfaceResources`: every surface dropped (10240's 0x18005713C).
- `ProcessAddColorResources`: `{cColors}` + primitive-colour handles (`CMilPrimitiveColorDuce`), appended and
  registered (10240's 0x18010CC8C; D7c). One that is not a primitive colour fails the command (`0x88980403`, 41925) and
  drops every colour, as 10240's. `ProcessClearColorResources` (0x18010CE5C) drops them. The group draws again when one
  changes (an animation of its channels).
- `GetBounds`: `m_rcBounds` (10240's `GetBounds` 0x1800562A0). `CMilVisual::GetContentBounds` returns it for a group.
- `Draw(CDrawingContext *)`: the states in order (see Rendering).

## Hit-test shapes
PORT10, for the drag regions (`../src/platform/DragRegions.h`, `CMilInteractionDuce.md`). 19041's
`CPrimitiveGroup::HitTest` (0x180013DA0) hits a point in the group's bounds that lies in its hit-test regions, which
`CreateHitTestRegions` (0x180013EB0) builds when `HitTest` first needs them (Hex-Rays drops the result of the two
regions' `FillContainsPoint`; the asm sets it). `GetHitShapes` builds the same shapes once a content, on the
composition thread, and hands out a reference to them (`PrimitiveBuffer::HitShapes`: parallelograms in the group's
space, read-only, shared with the input thread; `Contains(x, y)`):
- the hit-test records: a rectangle, a flag byte, and a 3x2 matrix after it when the flag is set;
- the primitives of the states that count. A state with flag 0x20 whose primitives are not at `ibHitTestClip` counts,
  and the states after it do not, until a state with flag 0x20 at `ibHitTestClip`. Any other state counts unless it
  has flag 0x02 (asm 0x180013F7B-0x180014033).

Each is its rectangle under its matrix. 19041 joins them with D2D: pixel-aligned rectangles as a region, the rest as
a path filled by winding, so shapes of opposite orientation cancel there. Ours keeps the parallelograms, and a point
in any of them is in. A record past the buffer, or a counted state whose primitives are not in it, leaves 19041's
group without regions (never hit); ours gets no shapes. 19041 steps through every state's primitives at 148 bytes (one
layer); ours as the state says (`GetPrimitives`). ApplicationFrameHost's title-bar groups have shapes where they lie
over XAML's drag region, so only their opacity 0 lets the drag through (`DragRegions.h`).

## Rendering
10240 draws a group through D2D or a draw list of meshes it builds. Ours draws it through the Windows 7 pipeline
(`CMilVisual::RenderContent`), in the same order, each primitive as 10240's mesh of it (`BuildMesh`, `PrimitiveMesh.md`;
Edges and clamps below):
- **Clip state** (flag 0x40): its first primitive's rectangle, under its matrix, clips the states after it until the
  next clip state (10240's `UpdateHWDrawListCache`: the clip is the outer clip ∩ this rectangle, not cumulative). Ours
  pushes it with `CDrawingContext::PushPrimitiveClip`: a clip rectangle while it stays axis-aligned in the world, else a
  layer that clips to it exactly (D4).
- **Surface state**: a state with a layer whose `iSurface` < `cSurfaces` draws a surface (`DrawLayerPrimitive`): each
  primitive's mesh filled (`CDrawingContext::FillPrimitiveMesh`) with the surface's current buffer at the texture
  coordinates the layer's surface matrix gives each vertex (the primitive's space to 0..1, scaled to the buffer's
  pixels; `PrimitiveMesh::SetTextureCoordinates`), times the layer's colour, as 10240's vertex colour multiplies the texel: a colour transform whose diagonal is
  the colour premultiplied by its alpha (D2g: Start's background is a white texel under a dark grey), or for white only
  an alpha scale. A state whose surface has no buffer yet draws nothing. A surface whose alpha means nothing
  (`CMilCompositionSurfaceBitmapDuce::IsOpaque`: alpha mode unspecified or ignore) takes the layer's alpha for the
  texel's (the transform's alpha column 0, its offset the alpha; D4). The buffer is drawn whole: a source rectangle,
  rotation and matrix are a swap chain's, which XAML shows as a visual's content (guess).
  The layer's alpha is multiplied by the multiply-opacity visuals' above (`CDrawingContext::GetContentOpacity`, D4), as
  the colour of a colour primitive is.
  (10240 draws the layer's colour when the surface index is past the surfaces it has; ours goes by the header's counts,
  so that a surface's state never draws as its colour.)
- **Mask state**: a state with a layer whose `iMask` < `cMaskSurfaces` and no surface: the layer's colour times the
  mask's alpha, the mask mapped by the layer's mask matrix as a surface by its surface matrix (10240's `AppendRect`
  computes both textures' coordinates the same way). XAML draws its text and glyph icons so (D2g: on the VM, no text
  at all without it). Windows 7's pipeline has precompiled shaders only (`DerivePipelineShader`), none for a colour
  through an alpha mask but one for a texture through a colour transform: so the mask's buffer is filled through a
  colour transform (`CLSID_MILEffectColorTransform`) whose alpha row is the layer's sRGB colour premultiplied by its
  alpha, the rest 0, which gives the same colour × mask alpha (the pipeline's colour is premultiplied and in the
  target's sRGB). A mask without a buffer yet draws nothing. The mask is BGRA or A8 (`DXGI_FORMAT_A8_UNORM`), by the GPU:
  VMware's adapter had BGRA, an NVIDIA one A8, which Windows 7's texture classes refused until 2026-12-25
  (`../../docs/win10-19041-plan.md` §6).
- **Singular layer matrices** (D2g). D2D gives a solid fill in a state with a surface or mask a matrix of 0 and a
  clamp rectangle around one texel (Start's background and tiles: (0, 0)-(1/1024, 1/704) of a 1024x704 atlas, D2D's
  white texel), so every pixel samples that texel. 10240 applies the matrix as it is at each vertex, and so does ours
  since D7c-edges (before, ours inverted it for a brush and gave a singular one a diagonal of 1/10000 of a pixel).
- **Surface and mask** in one state: one pass samples one texture here. When one of the two matrices is a constant (all
  four linear terms 0), that texture counts as opaque white and the state draws as the other alone (guess: D2D's white
  texel, as the clamp rectangles above show). With neither constant (XAML's image in an ellipse: Start's account
  picture, `../../docs/dcomp-plan.md` §10), `DrawMaskedPrimitive`: the surface's fill as a surface state draws it
  (`GetLayerFill`: its buffer times the layer's colour and the content opacity), times the mask's alpha through the
  mask's matrix, which 10240's `AppendRect` samples in the same pass. Windows 7's pipeline cannot: the precompiled set
  has a texture through an alpha mask (`CLSID_MILEffectAlphaMask`), but as built the mask's own mapping is not applied (a
  host test found the surface drawn whatever the mask), and its layers refuse an alpha mask. So it takes two passes
  through an intermediate (`CDrawingContext::FillMeshWithBitmapThroughMask`, `CDrawingContext.md`): the mesh at the
  surface's coordinates, then the same mesh at the mask's, its coverage full.
- **Colour**: every other primitive fills its mesh (`FillPrimitiveMesh` without a bitmap) with its layer's colour, or
  white without a layer (10240's `AppendRect` vertex colour). The sRGB colour becomes scRGB, as
  dwmcore's solid colours are (`Convert_MilColorF_sRGB_To_MilColorF_scRGB`), clamped to 0..1.
- **Heat map** (`../../docs/dcomp-plan.md` D7b): under a heat-mapped visual (`CDrawingContext::GetHeatMapColor` not
  NULL) every state but the clips' draws as colour primitives of the heat map's colour, at the content opacity, its
  surfaces and masks left out (drawn whether they have a buffer or not), as 10240's heat-map copy of the group does
  (`CPrimitiveGroup::BuildHeatMap` 0x18010C3CC: the states' surface, mask and colour indices cleared, the layer colour
  the heat map's). Clip states keep clipping.
- A primitive whose matrix has a zero (or NaN) determinant is skipped, as in 10240 (`D2D1IsMatrixInvertible`), and so is
  an empty rectangle. A state whose primitives do not lie in the buffer, or with none, is skipped.
- **Colour resources** (D7c): a layer's colour is first multiplied by its colour resource's (`ApplyColorResource`), when
  `min(layer.iColor, 7)` is below the state's `cColors`: the group's colour `iFirstColor + min(iColor, 7)` (one past the
  group's colours: none). 10240 multiplies the two premultiplied colours (`CHWDrawListCache::EnsureColorAnimationsProcessed`
  0x1800DEAC8), which is the product of the straight colours channel by channel; ours multiplies the sRGB colours before
  the usual conversion.
- **Samplers** (D7c): a state's surface and mask each have `{D2D1_INTERPOLATION_MODE, D2D1_EXTEND_MODE x, y}`
  (`StateSampling`). Linear (1) and multi-sample linear (3) sample linearly, the others at the nearest texel (10240's
  `GetSamplerModeType` 0x1800168CC); a visual of nearest-neighbour render options samples nearest whatever the state
  (10240 passes the context's D2D interpolation to `AppendHWDrawListEntries` 0x1800DE8A4, which then forces nearest
  with `ForceSamplerModeTypeToNearestNeighbor` 0x1800072FC: guess, the pseudocode loses the flag's source). Clamp, wrap
  and mirror along each axis become the bitmap brush's wrap mode (Windows 7's `Extend`, `Tile`, `FlipX`/`FlipY`/
  `FlipXY` and OpenDWM's `ExtendXTileY`, `ExtendXFlipY`, `TileXExtendY`, `FlipXExtendY`), which the pipeline now
  samples (`CHwTexturedColorSource::ConvertWrapModeToTextureAddressModes`, `CHwDeviceBitmapColorSource::SetWrapModeForUse`,
  OpenDWM's mirrored samplers in `CD3DDeviceLevel1`). The fills go through `CDrawingContext::FillPrimitiveMesh`, which
  sets the brush's wrap mode and the context's interpolation for the fill, and `FillMeshWithBitmapThroughMask`'s two
  samplings. `BuildMesh` and `DrawLayerPrimitive` are static, and `CMilPrimitiveDuce` draws its colour and surface with
  them.
- **Edges and clamps** (D7c-edges; `PrimitiveMesh.md`). Each primitive is 10240's mesh of its rectangle
  (`CDrawListPrimitiveBuilder::AppendRect` 0x180016A30, `Mesh::CreateRectangleMesh` 0x180019EC4,
  `Mesh::GenerateGridAntialiasBorder` 0x180018590): an edge with both halves (3) ramps from full coverage half a device
  pixel inside to none half a pixel outside; the inner half alone (1) moves the edge in by half a pixel, the outer half
  alone (2) out, both then aliased; 0 leaves it aliased where it is. So two primitives that meet with flags 0 on the
  shared edge leave no seam (before, each edge was antialiased: 75% where two met at a half pixel), and an atlas entry's
  edge pixel samples only the entry: each vertex's texture coordinates are clamped to the layer's clamp rectangle unless
  that is (0, 0, 1, 1), as 10240's are (`SetTextureCoordinates`). Under a visual of hard borders (`CMilVisual`'s border
  mode, `CDrawingContext::HasHardBorders`) every edge is aliased, as 10240's `AppendRect` clears the flags for
  `D2D1_ANTIALIAS_MODE_ALIASED`. A clip state's edges stay the pipeline's (antialiased, `PushPrimitiveClip`).
- Not kept: the mesh options (state flags 0x01, 0x02, 0x20), occlusion (`AddOcclusionInformation`), hit testing
  (D6-input).

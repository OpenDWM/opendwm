# PrimitiveMesh

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7c-edges, done 2026-12-04). `src/PrimitiveMesh.{h,cpp}`:
the struct `PrimitiveMesh`, the geometry generator `CPrimitiveMeshGenerator` (on `IGeometryGenerator`,
`CFillTessellator.h`), and the free function `FillPrimitiveMesh`. With them a DirectComposition primitive is drawn as
10240 meshes it: each edge antialiased, moved or aliased as its edge flag says, its texture coordinates clamped per
vertex. Users: `CMilPrimitiveGroupDuce` (every primitive of a group), `CMilPrimitiveDuce` (its colour and surface).

## What 10240 does

`CDrawListPrimitiveBuilder::AppendRect` (0x180016A30) builds each rectangle's vertices itself, for its own shaders
(`CVertexXYAAColorDUV2`, which compute the coverage):
- The primitive's matrix is split into its rows' lengths and the rest (`D2DMatrixHelper::DecomposeMatrixIntoScaleAndRemaining`
  0x18012546C), with the realization's scale applied (`CDrawListPrimitive::Create` 0x180045620), so that the mesh is
  built where half a unit is half a device pixel along each of the rectangle's axes.
- `Mesh::CreateRectangleMesh` (0x180019EC4) makes a 2x2 grid of the rectangle's corners, then
  `Mesh::GenerateGridAntialiasBorder` (0x180018590) adds the antialiasing border from the edge flags as
  `Mesh::ComputeAntialiasBorderFlags` (0x180084668) gives them (4 the inner half, 8 the outer, 12 both, for D2D's 1, 2
  and 3; the bytes are top, right, bottom, left, as `CalcClippedRectEdgeFlags` 0x1800184AC tells them apart):
  - an edge with both halves, or the edge after it, adds a transparent copy of its first corner, moved out along its
    own axis when it has the outer half, and along the previous edge's axis when that has a flag: out for the outer
    half, in for the inner half alone;
  - each flagged edge moves its two corners along its axis by half a pixel: in when it has the inner half, out for the
    outer half alone (`OffsetBaseVertices` 0x18001A41C);
  - an edge with both halves joins its corners to its two border vertices by two triangles (none when those meet).
- The surface's and the mask's texture coordinates are the layer's 3x2 matrices applied to each vertex's place in the
  primitive's space, clamped to the layer's clamp rectangle (`left, top, right, bottom` in 0..1) unless that is exactly
  (0, 0, 1, 1).
- `AppendRect`'s antialias mode `D2D1_ANTIALIAS_MODE_ALIASED` (1) clears the edge flags: the drawing context passes it for
  a border mode in force other than soft (its +248, from the visual's render options, `PushRenderOptionsInternal`
  0x180040380; `VISUAL_SETMODESTODEFAULT` sets hard).

So a flag of 3 ramps the coverage over one device pixel centred on the edge, 1 or 2 alone move the edge by half a pixel
and leave it aliased, and 0 leaves it aliased where it is. D2D writes 0 on the edges two primitives share, so that they
meet without a seam, and clamp rectangles around atlas entries, so that the border's half pixel outside an entry
samples the entry's edge, not its neighbour.

## What OpenDWM does

The same mesh, filled through Windows 7's pipeline as `CHwSurfaceRenderTarget::DrawMesh2D` fills a mesh: the brush
times each vertex's diffuse colour (the coverage: white inside, transparent on the border), the bitmap sampled at each
vertex's texture coordinates. Clips, blend modes, colour spaces and multi-display targets come from the pipeline as for
any fill. Windows 7's precompiled shader tables (`DerivePipelineShader`) have the combinations used: a solid colour times
the diffuse colour, and a texture at vertex coordinates through a colour transform or an alpha scale, times the diffuse
colour (the host tests draw each).

```
CMilPrimitiveGroupDuce::Draw / CMilPrimitiveDuce::Draw
  BuildMesh ─ PrimitiveMesh::Build(rect, matrix, edge flags or 0 under hard borders, the context's world-to-device)
  [SetTextureCoordinates(layer's surface or mask map and clamp, bitmap size)]
  CDrawingContext::FillPrimitiveMesh(mesh, bitmap or colour, effects, sampling)
      bounds pass: the mesh's bounds as a rectangle
      FillPrimitiveMesh(render target) ─▶ meta target: each enabled sub-target (CMetaRenderTarget::FillPrimitiveMesh)
                                          hardware target: CHwSurfaceRenderTarget::FillPrimitiveMesh
                                              brush realized, CPrimitiveMeshGenerator, AcceleratedFillPath
```

### PrimitiveMesh

| Field | Meaning |
|---|---|
| `rgVertices[8]` | `MilVertexXYZDUV2`: (x, y) in the world (the group's space), z 0.5, the coverage as the diffuse colour (0xFFFFFFFF or 0), (u, v) in the bitmap's pixels |
| `rgLocal[8][2]` | each vertex in the primitive's space, for the texture coordinates |
| `rgIndices[30]`, `cVertices`, `cIndices` | two triangles inside, two on each edge with both halves |

- `Build(rc, matrix, edgeFlags, worldToDevice)`: the mesh above. The half-pixel offsets are made in the primitive's space:
  half a pixel over the device length of the primitive's unit x (`|(1, 0) · M · W|`, M the primitive's linear part, W the
  world-to-device transform's) and of its unit y, which is where 10240's decomposed space puts them. The vertices are
  then taken to the world by the primitive's matrix. False for an empty rectangle, a singular matrix (as 10240 skips
  one), or an axis the device sees at no size. A primitive under a projective transform never gets here: its visual's
  content is drawn into an intermediate first (`CDrawingContext::RenderProjectedContent`), so the world-to-device
  transform is affine.
- `SetTextureCoordinates(map[10], width, height)`: (u, v) = the layer's map at each vertex's local place, clamped to
  `map[6..9]` unless that is (0, 0, 1, 1), then times the bitmap's size. A constant map (D2D's solid fills, the
  white texel) gives every vertex the same coordinates.
- `SetCoverageFull()`: every vertex white (the mask pass of `FillMeshWithBitmapThroughMask`).
- `GetBounds`, `GetTextureBounds`: the vertices' bounds in the world and in the bitmap's pixels.

### CPrimitiveMeshGenerator

`CMesh2DGeometryGenerator`'s way with vertices the caller keeps: `GetPerVertexDataType` XYZ, diffuse and UV1 (0x10B, as
`DrawMesh2D`'s 267); `SendGeometry` hands the vertices and indices to the sink (`AddIndexedVertices`, stride 32) and the
world-to-device transform (`SetTransformMapping`); `SendGeometryModifiers` multiplies the brush by the diffuse colour
(`Mul_BlendColors` of the device's colour-component source). Its failure lines are OpenDWM's (42501, 42502).

### FillPrimitiveMesh

- `FillPrimitiveMesh(IRenderTargetInternal *, CContextState *, mesh, CBrushRealizer *)`: dispatches as
  `DrawFilterEffectPass` does: a meta target (`GetMetaRenderTarget`) fills on each enabled sub-target, through
  `CMetaIterator`, which moves the context state's world into the sub-target's coordinates (42521-42523), then restores
  the fill's meta intermediates; a hardware target (`GetType` 1024) fills itself; the bounds pass's and the dummy
  targets draw nothing.
- `CHwSurfaceRenderTarget::FillPrimitiveMesh` (42511-42517): as `DrawMesh2D`, in world space (`m_fUsesWorldSpace`), the
  fill realized as `DrawPath` realizes one (`EnsureRealization`, its brush and effects), the brush context's
  world-to-sample transform the identity and its sampling bounds the mesh's texture bounds, then `AcceleratedFillPath`
  with the context state's compositing mode and the fill's effects. `MILERR_NONINVERTIBLEMATRIX` and `MILERR_BADNUMBER`
  draw nothing and succeed, as in `DrawMesh2D`. `FillPrimitiveMeshEntered` is the part inside the device's lock.
- `CDrawingContext::FillPrimitiveMesh` (42531-42535): a bitmap through the context's scratch bitmap brush (the identity
  matrix in world space, so that the brush maps a vertex's (u, v) in pixels to the texture, the sampling's wrap mode,
  the sampling's interpolation for the fill), or a solid colour; the bounds pass takes the mesh's world bounds as a
  rectangle (`DrawPath`).

## Open

- The pixel shader of 10240's border uses one of each vertex's two coordinate sets (`AppendRect` writes the clamped
  coordinates of two places a vertex has); ours computes them at the vertex's place (guess: the same on the border's
  outer half pixel).
- A clip state's edges, and a visual's clip, stay the pipeline's (antialiased) under hard borders; 10240 clips aliased
  there (`UseAntialiasingForCpuClipping`, guess from the context's +248 readers).
- The state flags 0x01, 0x02, 0x20 (10240's mesh options) are not read.

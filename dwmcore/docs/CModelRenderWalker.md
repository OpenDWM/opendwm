# CModelRenderWalker

**Base:** none (no vptr) · **Implements:** `IModelIteratorSink` (PreSubgraph / PostSubgraph) · **Size:** at least 0x80 bytes (CModelWalker at +0x38, last field at +0x84); allocated by the 3D scene code (group 3) or on the stack of CDrawingContext::DrawScene3D
**Source:** export/classes/CModelRenderWalker.c (7 functions)

## Purpose
The render pass of a 3D scene. CDrawingContext::DrawScene3D hands the scene to `RenderModels`, which walks the
CMilModel3DDuce tree (CModelIterator, CModelWalker.md) with this object as the sink. At each node the walker calls the
node's own Render hook (`vt+0x58`, e.g. CMilModel3DGroupDuce::Render, CMilGeometryModel3DDuce::Render), and after the
children its PostRender hook (`vt+0x60`). Geometry models are drawn by `RenderGeometryModel3D`: the mesh is taken from the
model's geometry, the model's transform is pushed onto the walker's matrix stack, and the mesh is either sent to the
render target as a 3D mesh (`IMILRenderTarget::DrawMesh3D`, slot 14) with the material brush realized through
`ProcessBrushAndRender` / `RealizeBrushAndRender`, or drawn with no brush when the target is a bounds target.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr? | | (not written in the shown code) |
| +0x08 | CDrawingContext* | m_drawingContext | the owning drawing context (`CDrawingContext+0x…` ; read for IsBounding, GetBrushRealizer, Get3DBrushContext and the flags at +0x6BC) |
| +0x10 | CContextState* | m_context | the drawing state of the scene (`CContextState`, CContextState.md); +0x40 matrix (identity or the scene matrix) receives the model world matrix; +0x148 (DWORD +328) holds the 3D cull/facing mode; +0x160 (QWORD +352) points to a record whose DWORD at +84 holds the fill/cull mode |
| +0x18 | CBaseMatrixStack (32 bytes) | m_matrixStack | world matrices of the model tree (CBaseMatrixStack.md) |
| +0x38 | CModelIterator/CModelWalker (64 bytes) | m_walker | the 3D walker (CModelWalker.md) |
| +0x78 | IRenderTargetInternal* | m_renderTarget | the target to draw meshes into (`vt[14]` DrawMesh3D); AddRef'd only for the call |
| +0x80 | float | m_viewWidth | from RenderModels (a5) |
| +0x84 | float | m_viewHeight | from RenderModels (a6) |

## Methods
### 0x7FF4E0E8E50 CModelRenderWalker(CDrawingContext *ctx)
Constructs the matrix stack and the walker; `m_drawingContext = ctx`; m_context = NULL; m_renderTarget = NULL.

### 0x7FF4E0E8570 RenderModels(CMilModel3DDuce *scene, IRenderTargetInternal *rt, CContextState *ctx, float w, float h)
1. `m_context = ctx; m_renderTarget = rt; m_viewWidth = w; m_viewHeight = h`.
2. Clears the walker's frame stack.
3. `CBaseMatrixStack::Push(&ctx->matrix1 (ctx+0x40), multiply=1)` (line 63 on failure).
4. `CModelIterator::Walk(&m_walker, scene, this)` (line 66 on failure).
5. Clears `m_context` and `m_renderTarget`.

### 0x7FF4E0E7A54 PreSubgraph(CMilModel3DDuce *node, bool *descend)
`*descend = 1`; returns `node->vt[11](this)` (the node's Render hook: CMilModel3DGroupDuce::Render at vt+0x58, or CMilGeometryModel3DDuce::Render).

### 0x7FF4E0E7A90 PostSubgraph(CMilModel3DDuce *node)
`node->vt[12](this)` (PostRender hook, vt+0x60). Returns S_OK.

### 0x7FF4E0E8480 RenderGeometryModel3D(CMilGeometryModel3DDuce *model)
1. If the model has no geometry (+0x28) or no material (+0x30): nothing.
2. `mesh = geometry->vt[9](&mesh)` (the CMILMesh3D of the geometry; line 140 on failure). If there is no mesh: nothing.
3. If the model has no transform (+0x20): if the target is a bounds target (`ctx->IsBounding()`, vt[14]): `rt->vt[?](ctx? ...)` the mesh is measured with `DrawMesh3D` into the bounds target (line 178 on failure); otherwise `ProcessBrushAndRender(material brush (+0x30), mesh)` (line 166).
4. If the model has a transform: `transform->vt[9](&m)`; `CBaseMatrixStack::Push(m, 1)` (line 158; 156 on transform failure); `CBaseMatrixStack::Top(&ctx->matrix1 (ctx+0x40))` — the world matrix of the mesh is placed in the context; then the same as step 3.
5. Pops the matrix if it was pushed; releases the mesh.

### 0x7FF4E0EAF9C ProcessBrushAndRender(CMilBrushDuce *brush, CMILMesh3D *mesh)
Saves `ctx+328` (the 3D facing mode). If a brush exists: sets `ctx+328 = 3 - (mirrored != (saved == 2))`, where `mirrored = D2DMatrixDeterminant(ctx+64) < 0`; clears `ctx+168` (flags); calls RealizeBrushAndRender; restores `ctx+328`.

### 0x7FF4E0EB030 RealizeBrushAndRender(CMilBrushDuce *brush, CMILMesh3D *mesh)
1. Saves the record mode (`*(ctx+352)+84`) into v7.
2. Intersects the context's aliased clip (`ctx+332`) with the infinite surface rectangle (`IntersectCAliasedClipWithSurfaceRect`). If the result is non-empty:
3. `ApplyProjectedMeshTo2DState(ctx, mesh, rect, …, &needsBrush, …)` projects the mesh to 2D state (errors at line 0x...); if `needsBrush`: `CDrawingContext::Get3DBrushContext(dc, rect, matrix, &brushCtx)` (the 3D brush context at dc+0x520), set the record mode to 4 or 5 depending on the dc flags (`flags1724 & 0x20`, `& 0x40`), `dc->GetBrushRealizer(brush, brushCtx, &realizer)` (line 367), then `rt->vt[14](ctx, brushCtx, mesh, realizer, NULL)` (DrawMesh3D; line 379 on failure), and release the realizer.
4. Restores the record mode.

## Constants
- Lines: 63, 66 (RenderModels); 140, 156, 158, 166, 178 (RenderGeometryModel3D); 367, 379 (RealizeBrushAndRender).
- Facing mode values written to ctx+328: 2 and 3 (computed from the matrix determinant); record modes 4 and 5 (3D brush contexts).
- Mesh draw slot on IRenderTargetInternal: vt[14] (+0x70, DrawMesh3D).

## Relationships
- Driven by CDrawingContext::DrawScene3D and by CMilScene3DDuce (group 3). Walker: CModelIterator / CModelWalker. Matrix stack: CBaseMatrixStack.
- Calls: CDrawingContext (IsBounding, GetBrushRealizer, Get3DBrushContext), CMilBrushDuce, CMILMesh3D (CMILMesh3D.md), CMilGeometryModel3DDuce, CBrushRealizer.
- Render target: IRenderTargetInternal::DrawMesh3D (group 5 implementations; CSwRenderTargetGetBounds::DrawMesh3D at 0x7FF4E0E8068).

## Open questions
1. The offsets of the model object (+0x20 transform, +0x28 geometry, +0x30 material) are read from `a2+32/40/48` in the shown code; confirm against CMilGeometryModel3DDuce (group 3).
2. The `vt[?]` slot used for the bounds-target path in step 3 of RenderGeometryModel3D (it draws the mesh without a brush) is lost in the pseudocode; check the asm.
3. The meaning of the record mode values 4 and 5 (`record+84`) and of ctx+328 (2 or 3) is not named in this export; they are the 3D cull/facing modes. Confirm with the CMILMesh3D doc.

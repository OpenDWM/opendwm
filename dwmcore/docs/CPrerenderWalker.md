# CPrerenderWalker

**Base:** none · **Implements:** `IModelIteratorSink` (PreSubgraph(CMilModel3DDuce*, bool*), PostSubgraph(CMilModel3DDuce*)) · **Size:** at least 0x80 bytes (CModelWalker at +0x38, light pointer at +0x78); allocation site outside group 4
**Source:** export/classes/CPrerenderWalker.c (5 functions)

## Purpose
The pre-render pass for 3D scenes (before CModelRenderWalker draws). It walks the model tree once per scene
(CModelIterator::Walk with this walker as sink), maintaining a world matrix stack of the 3D transforms and, for each
node:
- lets lights register themselves (`CMilAmbientLightDuce::PreRender(walker, matrix)` is vtable slot 10 of the light
  nodes; the lights add their ambient contribution to the CMILLightData passed in);
- optionally (when the walker's flag is set) computes the **depth span** of the scene: the min and max depth of all
  geometry under the current transform (`AddDepthSpan`, via the node's slot 13 `GetDepthSpan(matrix, &min, &max)`), which
  the renderer uses to choose the depth range of the 3D projection.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | (IModelIteratorSink) | presumed vtable (PreSubgraph/PostSubgraph) |
| +0x08 | bool | m_computeDepthSpan | set by RenderLightsAndPossiblyComputeDepthSpan (argument a6) |
| +0x10 | CWatermarkStack<CBaseMatrix,8,2,8> (CBaseMatrixStack) | m_matrixStack | world matrices of the 3D tree |
| +0x30 | float | m_minDepth | initialized to FLT_MAX (0x7F7FFFFF); min over AddDepthSpan |
| +0x34 | float | m_maxDepth | initialized to -FLT_MAX (0xFF7FFFFF); max over AddDepthSpan |
| +0x38 | CModelIterator (CModelWalker, 64 bytes) | m_walker | the 3D walker (CModelWalker.md) |
| +0x78 | CMILLightData* | m_lightData | the scene's light accumulator (set per call) |

## Methods
### 0x7FF4E0E7990 CPrerenderWalker()
Constructs the matrix stack (+0x10) and the walker (+0x38); m_minDepth = FLT_MAX, m_maxDepth = -FLT_MAX.

### 0x7FF4E0E79D4 RenderLightsAndPossiblyComputeDepthSpan(CMilModel3DDuce *scene, const CMILMatrix *base, const CMILMatrix &world, CMILLightData *lights, bool computeDepth)
1. `m_lightData = lights`; the matrix stack's frame stack is cleared.
2. `CBaseMatrixStack::Push(world, multiply=1)` (the scene's world transform).
3. `m_computeDepthSpan = computeDepth`.
4. `CModelIterator::Walk(&m_walker, scene, this)`.
(The `base` argument is not used in this pseudocode: LTCG-specialized, see open question 1.)

### 0x7FF4E0E8928 PreSubgraph(CMilModel3DDuce *node, bool *descend)
1. `*descend = 1`.
2. If the node has a transform object (`node->vt[9]()` non-NULL): `transform->vt[9](matrix)` (the node's local matrix; line 127) and `CBaseMatrixStack::Push(matrix, 1)` (line 128); descend continues.
3. Else if `m_computeDepthSpan`: `AddDepthSpan(node)` (line 133).
4. Otherwise: `top = CBaseMatrixStack::Top()`; `node->vt[10](this, top)` (PreRender: lights and other pre-render hooks; line 140).

### 0x7FF4E0E89D0 PostSubgraph(CMilModel3DDuce *node)
If `node->vt[9]()` (the node had a transform): `CBaseMatrixStack::Pop()`. Returns S_OK.

### 0x7FF4E153C50 AddDepthSpan(CMilModel3DDuce *node)
`top = Top()`; `node->vt[13](top, &min, &max)` (GetDepthSpan, line 104 in the node's vtable); if OK: `m_minDepth = min(m_minDepth, min)`, `m_maxDepth = max(m_maxDepth, max)`.

## Relationships
- Walker: CModelIterator / CModelWalker. Matrix stack: CBaseMatrixStack (CBaseMatrixStack.md).
- Light: CMILLightData (CMILLightData.md), CMilAmbientLightDuce (group 3, vtable slot 10 PreRender).
- Scene: CMilScene3DDuce (group 3) calls RenderLightsAndPossiblyComputeDepthSpan.

## Open questions
1. The `base` matrix argument of RenderLightsAndPossiblyComputeDepthSpan is not stored or used in the shown code. Check the asm (0x7FF4E0E79D4) for a use.
2. The node vtable slots used: 9 (transform), 10 (PreRender), 13 (GetDepthSpan). Their names are from vtables of CMilModel3DGroupDuce / CMilAmbientLightDuce; confirm in group 3.
3. The order of the tail of PreSubgraph is not fully clear for nodes that have a transform (the code jumps to a shared label before the depth-span/PreRender step). Check the asm around 0x7FF4E0E8928 before re-implementing the ordering.

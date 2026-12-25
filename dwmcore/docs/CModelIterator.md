# CModelIterator

**Base:** `CModelWalker` (at +0; no members of its own) · **Implements:** none · **Size:** 0x40 bytes (64)
**Source:** export/classes/CModelIterator.c (1 function: `Walk`)

## Purpose
The depth-first driver over a CMilModel3DDuce tree; the 3D twin of CGraphIterator. `Walk(root, sink)` calls the sink's
PreSubgraph (`IModelIteratorSink::PreSubgraph(node, bool *descend)`) before a node's children, descends into groups when
asked, calls PostSubgraph after the children, and moves between siblings and parents. Used by CPrerenderWalker
(lights and depth span pass) and CModelRenderWalker (the render pass of 3D scenes, from CDrawingContext::DrawScene3D).

## Methods
### 0x7FF4E0E8610 Walk(CMilModel3DDuce *root, IModelIteratorSink *sink)
Same control flow as CGraphIterator::Walk (see CGraphIterator.md), with these differences:
- The enter test uses the node's enter counter at node+0x18 (bits 1-2): `state = state ^ ((state ^ ((state & ~1) + 2)) & 6)`, and the node is entered when `(state & 6) == 2` (the first entry). Otherwise the node is skipped and its LeaveNode-equivalent is still applied.
- Leave: `state ^= (state ^ (2*(state>>1) - 2)) & 6` (decrement).
- Descend decision: `sink->vt[0](node, &descend)` (error line 241); children by GotoFirstChild (line 247); post callback `sink->vt[1](node)` (line 276); GotoSibling (no error line, returns 1 for none); GotoParent (line 295).
- Error unwinding: for each frame up to the root, the leave step is applied to nodes whose state is still entered, then GotoParent.
- Returns S_OK (1 is mapped to 0) or the error; the walker is ended with `EndWalk`.

Error lines: 241 (PreSubgraph), 247 (GotoFirstChild), 276 (PostSubgraph), 286 (generic), 295 (GotoParent).

## Relationships
- Walker: CModelWalker (CModelWalker.md). Sink: CPrerenderWalker (its own PreSubgraph/PostSubgraph) or CModelRenderWalker.
- Nodes: CMilModel3DDuce and its group subclasses (group 3).

## Open questions
1. The `state` bit-field at node+0x18 is shared with CMilVisual's IGraphNode state (CMilVisual+0x18). Confirm that the 3D model nodes are not in the same walk as visuals (they are not in group 4 code).

# CGraphIterator

**Base:** `CGraphWalker` (at +0; no members of its own) · **Implements:** none · **Size:** 0x40 bytes (64)
**Source:** export/classes/CGraphIterator.c (1 function: `Walk`)

## Purpose
The depth-first driver over an IGraphNode tree. `Walk(root, sink)` runs the enter/exit protocol for every node
reachable from the root: it calls the sink's PreSubgraph before a node's children, decides whether to descend, calls
PostSubgraph after the children, and calls the node's LeaveNode, then moves to the next sibling or back to the parent.
It is used by CPreComputeContext (PreCompute), CDrawingContext (the draw pass) and COcclusionContext, with the context
itself as the sink (each class has `IGraphIteratorSink` as a vtable, slot 0 PreSubgraph, slot 1 PostSubgraph).
Not re-entrant: the walker state lives in the object (CGraphWalker.md).

## Field layout
Same as CGraphWalker (the object is a CGraphWalker; the iterator adds nothing).

## Vtable
None (the sink and the nodes are the virtual objects).

## Interfaces used
- `IGraphIteratorSink` (sink; the object passed to Walk):
  - slot 0: `HRESULT PreSubgraph(BOOL *descend)`: called when the node has been entered; sets *descend to true to walk its children.
  - slot 1: `HRESULT PostSubgraph()`: called after the children (or immediately if not descending).
- `IGraphNode` (CMilVisual+0x20): slot 0 GetChildrenCount, slot 1 GetChildAt, slot 2 EnterNode (bool), slot 3 LeaveNode, slot 4 CanEnterNode (bool). See CGraphWalker.md.

## Methods
### 0x7FF4E0B6570 Walk(IGraphNode *root, IGraphIteratorSink *sink)
Protocol, with `node` the current node:

```
BeginWalk(root)                                  // node = root, depth 0
loop:
  if (!node.EnterNode()) skipSink = true  else { skipSink = false
      hr = sink.PreSubgraph(&descend);  if (hr < 0) -> error (line 303)
      if (descend) { hr = GotoFirstChild(&child);  if (hr < 0) -> error (line 309)
                     if (child) { node = child; continue loop } }
  }
  // exit this node (no children left, or not descending, or not entered)
  if (!skipSink) { hr = sink.PostSubgraph();  if (hr < 0) -> error (line 338) }
  node.LeaveNode()
  if (GotoSibling(&sib) fails with <0) -> error (line 349)
  if (sib) { node = sib; continue loop }
  GotoParent(&par)                              // becomes the current node, then its exit runs
  if (!par) break (done)
  node = par; skipSink = false; goto exit-this-node
```

- Note the mirror of the pseudocode: after GotoParent the parent is treated as entered and gets PostSubgraph and LeaveNode.
- `EnterNode()` returning false means the node is already entered in this walk (the visual is reached again): the subtree is skipped, but LeaveNode is still called to balance the counter.
- Return value: S_OK on normal completion (the internal S_FALSE from GotoSibling is mapped to 0).
- Error unwinding (any negative hr): `DoStackCapture(hr, line)`, then, for the current node and every frame up to the root, call `LeaveNode` on each node whose `CanEnterNode()` is false (i.e. still entered), and GotoParent. Finally `EndWalk()` (the walker is reset and its frame stack optimized).

Error lines: 303 (PreSubgraph), 309 (GotoFirstChild), 338 (PostSubgraph), 349 (GotoSibling).

## Constants
- Lines above; no flags.

## Relationships
- Calls: CGraphWalker::BeginWalk / GotoFirstChild / GotoSibling / GotoParent / EndWalk; IGraphIteratorSink; IGraphNode.
- Callers: CPreComputeContext::PreCompute (`*(this+952)->Walk(root+32, this)`), CDrawingContext (draw pass, see CDrawingContext.md), COcclusionContext::Compute.

## Open questions
1. In the pseudocode `Walk` reads the current node from `v5+8` where `v5` is never assigned (Hex-Rays lost `this`); the intended read is `this->m_node` set by BeginWalk. Confirm in asm. Address 0x7FF4E0B6570.
2. Whether a visual skipped by EnterNode still has its PostSubgraph skipped in all callers: yes in this code (skipSink). Confirm with the CMilVisual enter/leave owner (group 3).

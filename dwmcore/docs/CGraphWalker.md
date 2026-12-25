# CGraphWalker

**Base:** none (no vptr) · **Implements:** none · **Size:** 0x40 bytes (64); allocated as 64 bytes in CPreComputeContext::Create (0x7FF4E0E4BF0), CDrawingContext::Initialize (line 3589) and COcclusionContext::Initialize
**Source:** export/classes/CGraphWalker.c (7 functions); the iterator driver is CGraphIterator (own file)

## Purpose
Explicit-stack depth-first cursor over a tree of `IGraphNode` objects. It is the cursor used by the render passes:
the walker keeps the current node, its parent and its position among the parent's children, and a stack of
(parent, index) frames to climb back. It does not call the visitor itself; `CGraphIterator::Walk` (CGraphIterator.md)
drives it with the enter/exit protocol described below. The node type is CMilVisual through its `IGraphNode`
sub-object at CMilVisual+0x20.

Three walkers exist in the render path:
| Owner | Direction value | Visit order |
|-------|-----------------|-------------|
| CPreComputeContext (+952) | DirectionEncrypt (= 1, guess) | children first index 0 .. n-1 (painter's order) |
| CDrawingContext (its walker) | DirectionEncrypt (= 1, guess) | painter's order |
| COcclusionContext | 0 | children n-1 .. 0 (front to back, so that occluders are seen first) |

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | 8 bytes | (unused) | never written |
| +0x04 | uint32 | m_depth | number of frames on the stack (`GotoParent` decrements, `GotoFirstChild` increments) |
| +0x08 | IGraphNode* | m_node | the current node |
| +0x10 | IGraphNode* | m_parent | parent of the current node (the node whose child list we are in); NULL at the root |
| +0x18 | uint32 | m_index | index of the current node in its parent's child list |
| +0x1C | uint32 | m_direction | 1 = forward (first child is index 0, sibling = index+1); any other value = backward (first child is n-1, sibling = index-1) |
| +0x20 | CWatermarkStack<CFrame,64,2,10> | m_frames | stack of CFrame {IGraphNode *parent; uint32 index; pad} (16 bytes each) |

## Vtable
None. The IGraphNode methods it calls are on the node (CMilVisual::IGraphNode):
| Slot | Method (CMilVisual) | Used by the walker as |
|------|--------------------|-----------------------|
| 0 | GetChildrenCount() (0x7FF4E0B83B0) | child count of the current node (for GotoFirstChild and GotoSibling) |
| 1 | GetChildAt(uint) (0x7FF4E0B8480) | child by index |
| 2 | EnterNode() (0x7FF4E0B6488) | returns true only for the outermost entry (see below) |
| 3 | LeaveNode() (0x7FF4E0B64B0) | pairs with EnterNode |
| 4 | CanEnterNode() (0x7FF4E14DB70) | used in error unwinding: true when the node is not entered |

EnterNode/LeaveNode/CanEnterNode operate on a dword at node-8 (= CMilVisual+0x18): a 2-bit field in bits 1..2 that counts
nested entries (+2 per enter, -2 per leave). EnterNode returns true when the field goes 0 -> 1 (first entry), so a
visual reachable twice in one walk has its subtree and callbacks processed once.

## Methods
### 0x7FF4E0B63EC BeginWalk(IGraphNode *root)
`m_node = root; m_depth = 0; m_parent = NULL; m_index = 0`.

### 0x7FF4E0B6720 Initialize()
`m_depth = 0; m_node = NULL; m_parent = NULL;` and `m_frames.Clear()`.

### 0x7FF4E0B8530 GotoFirstChild(IGraphNode **out)  (returns HRESULT; S_FALSE 1 = no child)
1. `n = m_node->GetChildrenCount()`. If n == 0: `*out = NULL`, return 1.
2. Push frame {m_parent, m_index} (CWatermarkStack::Push, failure line 121 = 0x79).
3. `m_index = (m_direction == 1) ? 0 : n - 1`.
4. `child = m_node->GetChildAt(m_index)`; `m_depth++`; `m_parent = m_node`; `m_node = child`; `*out = child`.

### 0x7FF4E0B6410 GotoSibling(IGraphNode **out)  (returns 0, or 1 = no sibling)
`p = m_parent`; if p is NULL → no sibling. Else `n = p->GetChildrenCount()`; for forward (m_direction == 1): the sibling exists when `m_index != -1` and `m_index + 1 < n`; for backward: when `m_index != 0`. If it exists: `m_index += +1 or -1`, `m_node = p->GetChildAt(m_index)`, `*out = m_node`, return 0. Else `*out = NULL` and return 1.

### 0x7FF4E0B674C GotoParent(IGraphNode **out)
If m_depth == 0 → `*out = NULL`. Else pop a frame {parent, index}: `m_node = m_parent` (the old parent becomes current), `m_parent = frame.parent`, `m_index = frame.index`, `m_depth--`, `*out = m_node`.

### 0x7FF4E0B66A4 EndWalk()
`Initialize(); m_frames.Optimize()` (the stack shrink check runs at the end of a walk).

### 0x7FF4E0E4E60 CGraphWalker(Direction d)
Constructs the frame stack (CWatermarkStack ctor), stores `m_direction = d`, calls Initialize.

### IsOnPath(const IGraphNode *node) (OpenDWM)
Whether `node` is an ancestor of the current node in this walk: `m_parent`, or a frame's parent. A visual's transform
parent counts only inside the walked tree (`CMilVisual.md`, "OpenDWM's transform parent"; `../../docs/dcomp-plan.md`
§10, "D5c, the All apps letters").

## Constants
- Direction values: 1 = forward (guess; the name `DirectionEncrypt` is taken from the PDB and is misleading), 0 = backward (COcclusionContext).
- Frame push failure line: 121 (0x79, GotoFirstChild).
- GotoSibling returns 1 for "no sibling"; GotoFirstChild returns 1 for "no children". Only negative values are errors.

## Relationships
- Driven by CGraphIterator::Walk (the walk protocol is in CGraphIterator.md).
- Node type: CMilVisual (IGraphNode at +0x20, group 3). Frame stack: CWatermarkStack<CGraphWalker::CFrame> (CWatermarkStack.md).
- Owned by CPreComputeContext (+952), CDrawingContext, COcclusionContext.

## Open questions
1. The direction enum's name and numeric values (`DirectionEncrypt`, `(enum Direction)0`). Only the test `== 1` is visible in the code. Addresses: 0x7FF4E0E4E60, 0x7FF4E0B8530.
2. The IGraphNode interface name is not in the export (it is inferred from the CMilVisual vtable `{for IGraphNode}` at 0x7FF4E17A448). Group 3 should name it in CMilVisual.md.
3. GotoSibling's forward test includes `m_index != -1`, which can never be true for a valid index; the intent may be a guard for the initial state. Address 0x7FF4E0B6410.

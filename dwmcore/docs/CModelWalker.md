# CModelWalker

**Base:** none (no vptr) · **Implements:** none · **Size:** 0x40 bytes (64); embedded as the walker of CPrerenderWalker (+0x38) and CModelRenderWalker
**Source:** export/classes/CModelWalker.c (6 functions)

## Purpose
The 3D counterpart of CGraphWalker: an explicit-stack cursor over a `CMilModel3DDuce` tree (groups of 3D models,
CMilModel3DGroupDuce). It has the same shape as CGraphWalker but is forward-only (children visited in index order)
and its node interface is the 3D model's: child count and child access through the group object, and the same
per-node enter/leave counter that CMilVisual uses (node dword at +0x18). It is driven by CModelIterator::Walk
(CModelIterator.md) for the pre-render pass (CPrerenderWalker) and the render pass (CModelRenderWalker).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | int32 | m_depth | number of frames; -1 = not walking (ctor) |
| +0x08 | CMilModel3DDuce* | m_node | current node |
| +0x10 | CMilModel3DGroupDuce* | m_parent | parent group of the current node (NULL at the root) |
| +0x18 | uint32 | m_index | index of the current node in its parent's children |
| +0x20 | CWatermarkStack<CFrame,64,2,10> (32 bytes) | m_frames | (parent, index) frames, 16 bytes each |

Group object (CMilModel3DGroupDuce) layout used here: +0x28 (40) child count, +0x30 (48) child pointer array. Node
type test: `node->vt[6](5)` (IsOfType 5 = group). Node enter/leave state: dword at node+0x18 (bits 1-2), as CMilVisual.

## Methods
### 0x7FF4E0E8EB0 CModelWalker()
Constructs the frame stack; m_depth = -1; m_node = m_parent = NULL; m_index = 0.

### 0x7FF4E0E7AB0 BeginWalk(CMilModel3DDuce *root)
`m_depth = 0; m_parent = NULL; m_index = -1; m_node = root`. (The index -1 is the "before first child" value used by GotoSibling.)

### 0x7FF4E0E8808 GotoFirstChild(CMilModel3DDuce **out)
1. If the node is not a group (`IsOfType(5)` false): `*out = NULL`, return E_FAIL-style -2147024890 (E_INVALIDARG-like code `0x80070006`?; the pseudocode uses -2147024890 = 0x80070006 ERROR_INVALID_HANDLE) at line 100.
2. If the group has no children: `*out = NULL`, return 1 (S_FALSE).
3. Push the frame {m_parent, m_index} (line 103 on failure).
4. `m_index = 0; m_depth++; m_parent = m_node; m_node = child0; *out = child0`.

### 0x7FF4E0E7AC8 GotoSibling(CMilModel3DDuce **out)
If there is a parent and `m_index + 1 < parent.count`: `m_index++`, `m_node = parent.children[m_index]`, `*out = m_node`, return 0. Otherwise `*out = NULL`, return 1.

### 0x7FF4E0E8868 GotoParent(CMilModel3DGroupDuce **out)
If m_depth == 0: `*out = NULL`, return 1. Else pop a frame: `m_node = m_parent` (old parent becomes current), `m_parent = frame.parent`, `m_index = frame.index`, `m_depth--`, `*out = m_node`. A failed pop returns E_FAIL (-2147467259).

### 0x7FF4E0E8774 EndWalk()
`m_depth = -1`; node/parent/index cleared; the frame stack is cleared and optimized.

## Relationships
- Driven by CModelIterator::Walk; used by CPrerenderWalker and CModelRenderWalker.
- Node objects: CMilModel3DDuce / CMilModel3DGroupDuce / CMilGeometryModel3DDuce (group 3).

## Open questions
1. The error codes used for "not a group" (-2147024890, 0x80070006) are the pseudocode's constants; confirm their meaning (they may be E_INVALIDARG 0x80070057 in the source). Address 0x7FF4E0E8808, line 100.
2. The walker's `m_index` starts at -1 in BeginWalk; the forward test (`m_index + 1 < count`) relies on unsigned wrap. Confirm in the asm at 0x7FF4E0E7AC8.

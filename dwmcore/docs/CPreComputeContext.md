# CPreComputeContext

**Base:** none · **Implements:** `IGraphIteratorSink` (vtable `CPreComputeContext::vftable` @ 0x7FF4E17B4D8, slots 0 PreSubgraph / 1 PostSubgraph) · **Size:** 0x3C8 bytes (968), from `CPreComputeContext::Create` (`g_pProcessHeap->Alloc(968)`, 0x7FF4E0E4BF0)
**Source:** export/classes/CPreComputeContext.c (7 functions)

## Purpose
First of the two passes of a frame's render work (the second is `CDrawingContext`, see CDrawingContext.md). The pre-compute
pass walks the visual tree (`CGraphIterator::Walk` over the CMilVisual IGraphNode interface, see CGraphWalker.md) and,
for every visual that changed, computes in top-down/bottom-up order:
- the **world-space transform** and **clip** the visual is drawn with (matrix stack and clip stack, in PageInPixels),
- the **content bounds** of each visual (`CMilVisual::GetContentBounds`, via CContentBounder), propagated up the tree,
- the **dirty region** of the frame: every changed visual adds its old and new bounds to CDirtyRegion2, with
  per-visual annotations, so the draw pass can clip and occlude,
- whether a visual or its subtree has anything to draw (bits 5 and 6 of the visual's flag byte).

It keeps no per-visual state beyond the flag bits and bounds stored in each CMilVisual. The per-frame result that
the draw pass needs is therefore: the dirty region (this+0x28, CDirtyRegion2), the bounds and flags on each visual,
and the transform/clip of each visual as recomputed during the walk (the draw pass recomputes them again on its own
stacks). Created once per CComposition; used by the composition thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | void* | vptr | `CPreComputeContext::vftable` (IGraphIteratorSink) |
| +0x008 | CWatermarkStack<MilBitmapInterpolationMode::Enum,64,2,10> | m_interpStack | interpolation mode per visual with render options; see CWatermarkStack.md |
| +0x028 | CDirtyRegion2 | m_dirtyRegion | 840 bytes, see CDirtyRegion2.md. Disable count at +0x350 |
| +0x370 | CBaseMatrixStack (CWatermarkStack<CBaseMatrix>) | m_matrixStack | world matrices (PageInPixels) |
| +0x390 | CBaseClipStack | m_clipStack | vptr at +0x390, stack at +0x398; clip rects in PageInPixels |
| +0x3B8 | CGraphIterator* | m_walker | 64-byte CGraphIterator (see CGraphWalker.md), allocated in Create |
| +0x3C0 | CContentBounder* | m_contentBounder | created with `CContentBounder::Create(composition)` |
| +0x3C8 | - | (end) | |

Offsets in the pseudocode are DWORD/QWORD indices: `this+8` (interp stack, `(unsigned int*)this+2`), `this+40` (dirty
region), `this+880` (= index 220 DWORD, matrix stack), `this+912` (= index 114 QWORD, clip stack vptr), `this+920`
(= index 230 DWORD, clip-stack watermark), `this+952` (QWORD index 119, walker), `this+960` (QWORD index 120, content
bounder), `this+848` (DWORD index 212, dirty region disable count).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF4E0B611C | `IGraphIteratorSink::PreSubgraph(int *descend)` |
| 1 | +0x08 | 0x7FF4E0B61E0 | `IGraphIteratorSink::PostSubgraph()` |

## Visual flag bits used by this pass (CMilVisual; the CMilVisual doc owns these, listed here as used)
| Visual offset | Name used here | Bits and meaning (as used in this class) |
|---------------|----------------|-----------------------------------------|
| +0x18 | walk state | dword; the IGraphNode enter counter (bits 1-2, see CMilVisual::EnterNode) |
| +0x38 | m_bounds | MilRectF, the visual's bounds. Inner (local) bounds before PostSubgraph, outer (device) after |
| +0x48 | m_flags | byte: 0x01 self needs bounds (content changed); 0x02 subtree needs visiting; 0x04 dirty-region root (isolates its subtree); 0x10 has transform / offset / geometry clip; 0x20 own content is non-empty (result of GetContentBounds); 0x40 this visual or its subtree has content; 0x08 and 0x80 preserved and not used here |
| +0x49 | m_flags2 | byte; 0x01 set in PreSubgraph when the dirty region is enabled (visual visited in this pass) |
| +0x4C | m_renderOptions | dword; 0x10 interpolation override present (pushed to the interp stack), bits 9..11 = MilBitmapInterpolationMode |
| +0x60 | m_transform | CMilTransformDuce* (may be NULL); GetMatrix gives the local matrix |
| +0x68 | m_clipGeometry | CMilGeometryDuce* (may be NULL); GetBoundsSafe gives its bounds |
| +0x90 | m_offsetX | float |
| +0x94 | m_offsetY | float |
| +0x98 | m_id | dword; read by CDirtyRegion2 / COcclusionContext as the visual's occlusion id (guess: z-order) |
| vt+0x80 | GetContentBounds(CContentBounder*, MilRectF*, bool*) | virtual; sets the visual's content bounds and whether it has content |
| vt+0x98 | CollectAdditionalDirtyRegion(CDirtyRegion2*, const CMatrix*, interp, clip) | virtual; lets a visual add extra dirty area (e.g. glass or a window node) |

## Methods

### 0x7FF4E0B611C PreSubgraph(int *descend) (sink slot 0, called when a visual is entered)
Let `C` be the visual (walker's current node - 32), `flags = C.+0x48`.
1. Interpolation: if `(C.+0x4C & 0x10)` → push `(C.+0x4C >> 9) & 7` on the interp stack (failure line 176 = 0xB0).
2. If `m_suppressCount == 0` (the dirty region is enabled, `this+848 == 0`): set `C.+0x49 |= 1`.
3. `descend = (flags & 0x03) != 0`; if descend: `flags &= ~0x40` (the subtree-content bit is recomputed). OpenDWM: and
   `m_backdropFlags &= ~0x02` (`CMilVisual.md`, +0x4A).
4. If `flags & 0x04` (dirty-region root):
   - if `flags & 0x01` and not suppressed: `AddToDirtyRegion(C, C.bounds)` (old bounds; failure line 209 = 0xD1).
   - `m_dirtyRegion.Disable()` (children add nothing directly).
5. If `(flags & 0x12)` (`0x02 | 0x10`) and not suppressed:
   - if `(offsetX, offsetY) != (0,0)`: `m_matrixStack.PushOffset(offsetX, offsetY)` (line 225).
   - if `C.transform` non-null: `GetMatrix` → `m_matrixStack.Push(m, multiply=1)` (lines 231, 232).
   - if `C.clipGeometry` non-null: `GetBoundsSafe` → `top = m_matrixStack.Top()`; `r = Transform2DBounds(top, bounds)`; `m_clipStack.Push(r)` (lines 238, 250).
6. If `flags & 0x01`: `hr = C->GetContentBounds(m_contentBounder, C.bounds, &has)` (vt+0x80, failure line 270); then `flags &= ~0x20; flags |= has << 5`. OpenDWM: `m_backdropFlags` bit 0x01 = `C->HasWindowBackdropContent()` (`../../docs/accent-plan.md` §10).
Result: `*descend` and HRESULT. A failure returns immediately with the line number.

### 0x7FF4E0B61E0 PostSubgraph() (sink slot 1, called after a visual's children)
Let `C` = the current visual, `P` = its parent visual (walker parent - 32; NULL at the root).
1. If `C.flags & 0x01`: `ConvertInnerToOuterBounds(C, C.bounds)` (failure line 303).
2. If `P` non-null:
   - `P.flags.bit6 = P.bit6 || C.bit6 || C.bit5` (the parent learns that its subtree has content). OpenDWM: likewise
     `P.m_backdropFlags |= 0x02` when `C.m_backdropFlags` is not 0.
   - if `P.flags & 0x01`: `P.bounds = Union(P.bounds, C.bounds)`.
3. Steps for `C` itself:
   - if `C.flags & 0x10`: `top = m_matrixStack.Top()`; `clip = m_clipStack.IsEmpty() ? NULL : m_clipStack.Top()`; `interp = m_interpStack.Top()` (failure line 346); then `C->CollectAdditionalDirtyRegion(&m_dirtyRegion, top, interp, clip)` (vt+0x98; failure line 347).
4. If `(C.flags & 0x12)` and not suppressed: undo the PreSubgraph pushes: pop matrix if transform, pop clip if geometry, pop matrix if offset non-zero.
5. If `C.flags & 0x04`: `m_dirtyRegion.Enable()`; `AddToDirtyRegion(C, C.bounds)` with the new (outer) bounds (failure line 382).
6. If `(C.+0x4C & 0x10)`: pop the interpolation stack.
7. `C.flags &= 0xE8` (clears bits 0,1,2,4; keeps 3,5,6,7).

### 0x7FF4E0B6E70 PreCompute(CMilVisual *root, const CMatrix *base, const MilRectF *initial, uint dirtyCount, const MilRectF *dirty, float threshold, MilBitmapInterpolationMode interp (ignored), int)
Entry point of the pre-compute pass (called by CComposition's frame code, with the frame's dirty list):
1. `interp` is overwritten with 1 (MilBitmapInterpolationMode 1, Linear (WPF)) at entry; the argument is effectively ignored (LTCG).
2. If `initial == NULL` → E_FAIL 0x80004005 (line 88).
3. Clear the interp stack and push 1 (line 92).
4. `m_dirtyRegion.Initialize(initial, threshold)` (resets the disable count).
5. For each rectangle in `dirty[0..dirtyCount-1]`: `m_dirtyRegion.Add(NULL, rect)` (line 105).
6. If `base` non-null: `m_matrixStack.Push(base, 1)` (line 115).
7. `hr = m_walker->Walk(root + 32, this)` (CGraphIterator::Walk, line 127). The walk calls PreSubgraph/PostSubgraph on every visual reached.
8. If base: `m_matrixStack.Pop()`; `m_interpStack.Pop()`; `m_interpStack.Optimize()`.
9. Finally `m_matrixStack.Clear()` (the pseudocode clears index 220, i.e. +880; the clip stack is not cleared here).
Returns `hr`.

### 0x7FF4E0D94B8 ConvertInnerToOuterBounds(CMilVisual *C, MilRectF *r)
1. If `C.clipGeometry`: `GetBoundsSafe` → `r = Intersect(r, geomBounds)` (failure line 461).
2. If `C.transform`: `GetMatrix(&m)`; `r = Transform2DBounds(m, r)` (failure line 475).
3. `r.left += offsetX; r.right += offsetX; r.top += offsetY; r.bottom += offsetY`.
4. If `r.right < r.left` or `r.bottom < r.top`: r = sc_rcInfinite.

### OpenDWM: 3D, visual modes and filter effects (`../../docs/dcomp-plan.md` D4, D7d)
- `PreSubgraph` first brings the visual's modes in force up to date (`CMilVisual::UpdateEffectiveModes`).
- A visual whose filter effect spreads pixels (a blur, a shadow or an affine transform anywhere in its graph,
  `CMilFilterEffectDuce::SpreadsPixels`) is redrawn whole when anything under it changed (flags `0x02` or `0x10`): bit
  `0x04` is set before step 4, so its old and new bounds go to the dirty region and its subtree adds nothing. What it
  draws anywhere depends on what is drawn around it; 10240 grows its subtree's dirty rectangles by the blur's reach
  instead (`CFilterEffect::CalcInversedWorldInputBoundsFromVisibleWorldOutputBounds`).
- The offset with a z and a 3D transform are pushed projectively (`CBaseMatrixStack::PushProjective`, `Matrix3D.md`);
  the pops follow `HasOffset` and `HasTransform`. A clip's and a dirty rectangle's bounds under a projective top are
  `Matrix3D::TransformBounds`.
- `PostSubgraph`, step 1: a visual with a filter effect keeps its inner bounds as its effect's input
  (`m_rcFilterInput`) and takes its effect's output bounds instead (`CMilVisual::GetFilterBounds`, in effect space)
  before `ConvertInnerToOuterBounds`.
- `ConvertInnerToOuterBounds`: through an effect's 3D transform first (`GetEffectTransform3D`, line 41012), then the
  clip as before; with a 3D transform or a z offset of its own (`ConvertInnerToOuterBounds3D`, line 41011), then
  through the visual's 4x4 (`GetOwnTransform3D` then `GetOffset3D`). Each 4x4 gives projected bounds when it keeps the
  plane in itself (`Matrix3D::KeepsPlane`), else infinite (where they land depends on a perspective above).

### OpenDWM: transform parents (`../../docs/dcomp-plan.md` §10, "D5c, the All apps letters")
- With the offset and transform, a visual with a transform parent pushes its correction first
  (`CMilVisual::GetTransformParentCorrection`, line 41751) and pops it last.
- `ConvertInnerToOuterBounds` of such a visual: the clip as before, then infinite unless empty (its place in the parent's
  space depends on the transforms of the visuals up to its transform parent).

### 0x7FF4E0D95C8 AddToDirtyRegion(CMilVisual *C, const MilRectF *r)
`top = m_matrixStack.Top()`; `r' = Transform2DBoundsConservative(top, r)`; if the clip stack is non-empty: `r' = Intersect(r', m_clipStack.Top())`; `m_dirtyRegion.Add(C, r')` (failure line 438 = 0x1B6). The matrix stack is the world matrix stack at this point.

### 0x7FF4E0E4BF0 Create(CComposition *comp, CPreComputeContext **out) (static)
Allocates 968 bytes and calls the constructors of the members in order (interp stack at +8, dirty region at +40, matrix stack at +880, clip stack at +912 with its vptr, watermark at +920). Sets the walker pointer and content bounder pointer to NULL first. Then allocates the walker (64 bytes, `CGraphWalker(DirectionEncrypt)`; see CGraphWalker.md) and `CContentBounder::Create(comp, &m_contentBounder)`. Errors: E_OUTOFMEMORY 0x8007000E (lines 33, 37 for the walker; line 40 for the content bounder). On error, the partial object is destroyed.

### 0x7FF4E0E53DC ~CPreComputeContext()
Destroys the walker (its frame stack), the content bounder (virtual dtor, then free), the clip stack, the two matrix/clip watermarks, the dirty region, and the interp stack; frees the walker and content bounder with the process heap.

## Constants
- Flags on CMilVisual: see the table above. Visual bit values: 0x01, 0x02, 0x04, 0x10, 0x20, 0x40 (+0x48); 0x10 (+0x4C); interpolation field mask 7 at bit 9.
- MilBitmapInterpolationMode (WPF enum, verified for 4/5 by DoesUseMipMapping): NearestNeighbor 0, Linear 1, HighQualityCubic 2, Fant 3, MipLinear 4, MipHighQualityCubic 5 (WPF).
- Errors: E_FAIL 0x80004005 (PreCompute with NULL rect), E_OUTOFMEMORY 0x8007000E (Create).
- Line numbers: 88, 92, 105, 115, 127 (PreCompute); 176, 209, 225, 231, 232, 238, 250, 270 (PreSubgraph); 303, 346, 347, 382 (PostSubgraph); 438 (AddToDirtyRegion); 461, 475 (ConvertInnerToOuterBounds).

## Relationships
- Calls: CGraphIterator::Walk (walker), CMilVisual::GetContentBounds / CollectAdditionalDirtyRegion / EnterNode / LeaveNode (through the IGraphNode interface), CMilTransformDuce::GetMatrix, CMilGeometryDuce::GetBoundsSafe, CBaseMatrix::Transform2DBounds / Transform2DBoundsConservative, CBaseMatrixStack, CBaseClipStack, CDirtyRegion2, CContentBounder.
- Called by: the composition's frame code (CComposition, group 2) before CDrawingContext::PreCompute/Render.
- Shares its tree walk and flag protocol with CDrawingContext (PreSubgraph/PostSubgraph of the draw pass; see CDrawingContext.md) and with COcclusionContext (same IGraphIteratorSink shape).

## Open questions
1. Where the suppression count `this+848` is incremented apart from CDirtyRegion2::Disable (it is the dirty region's disable count). Confirm that nothing else in this class writes it. Address 0x7FF4E0B611C.
2. CMilVisual+0x98 meaning (occlusion id / z-order). Address 0x7FF4E0C2130 (used by CDirtyRegion2).
3. Bit 0x08 and 0x80 of CMilVisual+0x48 are never touched here; find their users (group 3). Address 0x7FF4E0B61E0.
4. PostSubgraph step 3 (CollectAdditionalDirtyRegion) runs before the pops (step 4): confirm the matrix passed is the visual's parent world matrix, not the visual's own. Address 0x7FF4E0B61E0 line 346.

# COcclusionContext

**Base:** none · **Implements:** `IGraphIteratorSink` (primary vtable at +0x00: slot 0 PreSubgraph(int*), slot 1 PostSubgraph) and `IDrawingContext` (sub-object at +0x08; the methods receive `this = obj+8`, so the object is `this-8`) · **Size:** 0x1A0 bytes (416), from `COcclusionContext::Create` (`Alloc(416)`, 0x7FF4E0F6B48)
**Source:** export/classes/COcclusionContext.c (32 functions)

## Purpose
The occlusion pre-pass of a frame. Before the draw pass (CDrawingContext), the composition walks the same visual tree
in reverse order (topmost first) with this object as the drawing sink. Every visual that is opaque on screen reports
its opaque rectangles to the object through the `IDrawingContext` interface (the same calls the draw pass makes:
`DrawRectangle`, `DrawImage`, `DrawGlass`, `DrawOcclusionRectangle`, `PushTransform`, `PushClip`, `PushOpacity`, `Pop`).
The rectangles are collected in a queue, flushed into two coverage sets (opaque and glass), and tagged with a z-id.
The draw pass then asks the sets whether a rectangle is hidden by a higher visual (`IsOccluded`, `IsGlassOnTop`,
`IsGlassIntersectingOccluded`, and CDirtyRegion2::GetOccludedDirtyRegion) so it can skip or clip work.

The walk assigns each visual an occlusion id (z-order) from a counter that goes up by 2 per visual (+0x16C). Visuals
with translucency (opacity < 1), non-axis-aligned transforms, or non-rectangular clips disable collection for their
subtree; the visual itself is still given an id.

Created once per composition. Render thread only. The draw pass uses a second instance of the same protocol
(CDrawingContext) for the actual drawing.

## Field layout (offsets from the main object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | (IGraphIteratorSink) | `COcclusionContext::vftable {for IGraphIteratorSink}` |
| +0x008 | vptr | (IDrawingContext) | `COcclusionContext::vftable {for IDrawingContext}`; the sub-object `this` for those methods |
| +0x010 | CBaseMatrixStack (CWatermarkStack<CBaseMatrix>, 32 bytes) | m_matrixStack | world matrix stack, PageInPixels |
| +0x038 | vptr + CBaseClipStack (40 bytes) | m_clipStack | vptr at +0x38 (`CClipStack<PageInPixels>`), stack at +0x40..+0x60 |
| +0x060 | ICoverageSet* | m_occluders | CArrayBasedCoverageSet for opaque rectangles (AddRef/Release by hand) |
| +0x068 | ICoverageSet* | m_glass | CArrayBasedCoverageSet for glass geometry |
| +0x070 | DynArrayImpl<0> (0x20 bytes) | m_queue | pending rectangles: data ptr +0x70, capacity +0x84, count +0x88, inline storage at +0x90 (capacity 10). Element 20 bytes: MilRectF rect (+0), int flag (+16) (0 = glass, 1 = opaque) |
| +0x030 | CGraphWalker* | m_walker | walker (64 bytes), direction 0 (reverse, topmost first) |
| +0x158 | float | m_viewportArea | area of the viewport rectangle (set in Compute) |
| +0x15C | MilRectF | m_viewport | viewport rectangle passed to Compute (page pixels) |
| +0x16C | uint32 | m_nextOcclusionId | counter for visual ids; +2 per visual, reset to 0 in Compute |
| +0x170 | - | (pad) | |
| +0x174 | uint32 | m_hasOccluders | set to 1 when a rectangle was queued (CollectRectangleForOcclusion) |
| +0x178 | float | m_glassInflate | inflate amount for glass rectangles (Compute's float argument) |
| +0x17C | int32 | m_disableCount | Disable/Enable counter; collection is off while non-zero |
| +0x180 | CWatermarkStack<StackStateType> (32 bytes) | m_stateStack | one entry per pushed transform (1) or clip (0) |
| +0x1A0 | - | (end) | |

Offsets used in the pseudocode are relative to the sub-object (`this` = obj+8 in the IDrawingContext methods): the
counter is `this[93]` = obj+0x17C, the state stack is `this+376` = obj+0x180.

## Vtables
**IGraphIteratorSink** (`COcclusionContext::vftable {for IGraphIteratorSink}` @ 0x7FF4E179BD0): 0 PreSubgraph (0x7FF4E0B85EC), 1 PostSubgraph (0x7FF4E0B884C).

**IDrawingContext** (`{for IDrawingContext}` @ 0x7FF4E17A790; the slots are the ones the visuals call):
| Slot | Offset | Method | Notes |
|------|--------|--------|-------|
| 0 | +0x00 | DrawRectangle(rect, brush, res) (0x7FF4E0BA1F0) | opaque solid rectangle |
| 1 | +0x08 | DrawGlass(4 geometries, glass params) (0x7FF4E0B9990) | glass |
| 2 | +0x10 | (not overridden: COMDAT-folded no-op) | DrawGeometry |
| 3 | +0x18 | DrawImage(res, rect, res) (0x7FF4E11B150) | |
| 4-8 | +0x20..+0x40 | (not overridden: no-op stubs) | DrawGlyphRun, DrawBitmap, DrawScene3D, DrawMesh2D, DrawVisual |
| 9 | +0x48 | DrawOcclusionRectangle(rect) (0x7FF4E14AED0) | explicit occluder hint |
| 10 | +0x50 | PushClip(geometry) (0x7FF4E14AFA8) | |
| 11 | +0x58 | Pop() (0x7FF4E10F8F0) | pops a clip, transform, or re-enables collection |
| 12 | +0x60 | PushOpacity(opacity, res) (0x7FF4E14B240) | disables collection for the subtree |
| 13 | +0x68 | PushTransform(transform) (0x7FF4E14AF14) | |
| 14-15 | +0x70, +0x78 | (folded no-ops) | IsBounding / ApplyRenderState in CDrawingContext |

**ICoverageSet** (the objects at +0x60 / +0x68; CArrayBasedCoverageSet, group 8): slot 3 Add(rect, id), 4 Clear(), 5 IsFullyCovered(rect, id), 6 IsPartiallyCovered(rect, id), 7 IsIntersectionOccluded(rect, ICoverageSet*, float), 8 ComputeVisibleRegion, 9 ComputeVisibleGlassRegion.

## Methods

### Pass control
#### 0x7FF4E0B9200 Compute(CMilVisual *root, const CMatrix *base, const MilRectF *viewport, float glassInflate)
1. `m_glassInflate = glassInflate`. Clear both coverage sets (slot 4). `m_nextOcclusionId = 0`.
2. `m_viewport = *viewport`; `m_viewportArea = (bottom - top) * (right - left)`.
3. If `|m_viewportArea| < 1.19e-6` → skip the walk (goes to the cleanup).
4. If base: `m_matrixStack.Push(base, multiply=1)` (line 125).
5. `m_walker.Walk(root + 0x20, this)` (line 129; the walker's direction is 0, reverse).
6. If base: `m_matrixStack.Pop()`.
7. Cleanup: clear the matrix stack and the clip stack.
Returns the HRESULT of the walk.

#### 0x7FF4E0F6B48 Create(COcclusionContext **out) (static)
Allocates 416 bytes; sets both vtables; constructs the matrix stack (+0x10), the clip stack (+0x38, vptr `CClipStack<PageInPixels>`), the queue (`DynArrayImpl<0>` with inline capacity 10), and the state stack (+0x180); zeroes m_walker, m_disableCount, m_viewportArea, m_nextOcclusionId, m_glassInflate, m_hasOccluders; `Initialize()`. Errors: E_OUTOFMEMORY at line 64 (0x40, alloc) or 66 (0x42, Initialize).

#### 0x7FF4E0F6C7C Initialize()
Walker: `CGraphWalker(direction 0)` (64 bytes; failure line 35 = 0x23); m_occluders = `CArrayBasedCoverageSet::Create` (line 37); m_glass = same (line 38). Each coverage set is then Clear()ed (slot 4).

#### 0x7FF4E10C274 ~COcclusionContext()
Releases both coverage sets (vt[2]), destroys the walker (watermark dtor + free), the state stack, the queue (`DynArrayImpl<1>` dtor), the clip stack, the matrix stack.

### Visual walk (sink)
#### 0x7FF4E0B85EC PreSubgraph(int *descend)
Let `C` be the walker's current visual (node - 32).
1. `descend = 1` **only when collection is enabled** (see open question 1). `C.flags48 &= ~0x80` (clear "culled").
2. If collection is enabled and `!(C.flags49 & 1)`: compute the visual's device bounds: `r = Transform2DBounds(matrixStack.Top(), C.bounds)`, `r = Intersect(r, clipStack.Top())`, `r = Intersect(r, m_viewport)`. If `r` is empty: `descend = 0`, `C.flags48 |= 0x80` (culled), disable collection (counter++), go to 6.
3. If `C.opacity` (double at C+0x70) is not 1: clamp to [0,1]; if < 1 → disable collection (the visual is translucent) and go to 6.
4. If `C.transform` (C+0x60): `CheckTransformAllowsOcclusion` (matrix is 2D axis-aligned-preserving). If not allowed → go to 6 (no push, disable).
5. If `C.clipGeometry` (C+0x68): `CheckClipAllowsOcclusion` (the clip shape's vt[7] reports it is a rectangle). If not → go to 6.
6. Pushes (only when steps 4-5 allowed collection): offset (`matrixStack.PushOffset`), transform (`PushTransformInternal`), clip (`PushClipInternal`). Failure line numbers: 298 (CheckTransformAllowsOcclusion), 307 (CheckClipAllowsOcclusion), 327 (offset), 332 (transform), 337 (clip).
7. If collection was disabled in step 2, 3, 4 or 5 (the disable path, "LABEL_18"), `counter++`.
8. `C->SetOcclusionId(m_nextOcclusionId)` (CMilVisual vt+0x70 = slot 14; the id is stored at C+0x98) and `C.flags49 &= ~1`.

Ours, before step 8 (BUG FIX): a visual that disables collection and has a blur in it (`flags48 & 0x60`) is counted as glass, its whole outer bounds (`CollectGlassRectangle`, `AddCollected`; failure line 41907). The original collects no glass in such a subtree, so a partial redraw over it had no blur margin (`CDirtyRegion2::GetOccludedDirtyRegion`'s flag) and blurred in the last frame's picture.

Note: the id is the current counter value, and the counter is *not* advanced here; advancing happens per queued rectangle in CollectOcclusion.

#### 0x7FF4E0B884C PostSubgraph()
1. If the counter is non-zero: `counter--` (this balances the disable of the matching PreSubgraph) and nothing else.
2. Else if `C.flags48 >= 0` (bit 7 clear, not culled): `CollectOcclusion(C)` (line 390 on failure); then if C has a clip: `Pop()` through the IDrawingContext vtable (slot 11; line 397), if C has a transform: `Pop()` again (line 407), if C has a non-zero offset: `matrixStack.Pop()`.

#### 0x7FF4E0B8AD4 CollectOcclusion(CMilVisual *C)
1. `C->CollectOcclusion(this)` (CMilVisual vt+0x88 = slot 17): the visual reports its opaque rectangles through the IDrawingContext methods (queued); failure line 470.
2. Flush the queue: for each entry (count `m_queue.count`), `id = m_nextOcclusionId; m_nextOcclusionId += 2`; if entry.flag == 1 → `m_occluders->Add(entry.rect, id)` (vt[3], failure line 506); else → `m_glass->Add(entry.rect, id)` (failure line 502). Then `m_queue.count = 0` and the queue is shrunk to its inline capacity (`ShrinkToSize(20)`).
Ours: step 2 is `AddCollected()`, which PreSubgraph uses too.

### Queueing rectangles (IDrawingContext implementations)
#### 0x7FF4E0BA1F0 DrawRectangle(rect, brush, res) (slot 0)
If collection is enabled and `res == NULL` and `brush != NULL` and `brush->vt[12]()` (opaque brush test) → `CollectRectangleForOcclusion(rect)`. Failure line 783 (0x30F).

#### 0x7FF4E11B150 DrawImage(res, rect, res2) (slot 3)
If collection is enabled and `res2 == NULL`: `DoesImageOcclude(res, flags=0)`; if true → `CollectRectangleForOcclusion(rect)`. Failure line 599 (0x257).

#### 0x7FF4E0B8134 DrawImage(res, rect, flags) (the internal form)
If collection is enabled: `DoesImageOcclude(res, flags, &occ)`; if `occ` → `CollectRectangleForOcclusion(rect)`. Failure lines 685, 691.

#### 0x7FF4E0B75F4 DoesImageOcclude(res, flags, bool *occ)
- If `res` is a bitmap of type 54 (`res->vt[6](54)`): `fmt = res->bitmap->GetPixelFormat()` (failure line 638 = 0x27E); if the format has no alpha → `occ = (flags & 2) == 0`.
- Otherwise, or if the format has alpha: if `(flags & 1)` → `occ = (flags & 2) == 0`, else `occ = 0`.
(flags bit 0 = "source is declared opaque", bit 1 = "source is modified" (MilSourceModification::FlagsEnum); guessed names.)

#### 0x7FF4E0B81A8 / 0x7FF4E0B81FC CollectRectangleForOcclusion
- `0x7FF4E0B81A8`, overload for `MilPointAndSizeD`: converts to a float rect (x, y, x+w, y+h) and forwards.
- `0x7FF4E0B81FC`, overload for `MilRectF`: if the rect is non-empty: `r = Transform2DBounds(matrixStack.Top(), rect)`, `r = Intersect(r, clipStack.Top())`; if `area(r) > m_viewportArea * 0.25` (the rectangle covers more than a quarter of the viewport) → append `{r, flag=1}` to the queue (line 1238 = 0x4D6 on error) and `m_hasOccluders = 1`.
Note: small rectangles are not occluders; the 1/4 threshold is a cost filter.

#### 0x7FF4E0B9990 DrawGlass(g0, g1, g2, g3, glassParams) (slot 1)
If `!glassParams.IsGlassFullyOpaque()`: `CollectGlassGeometryForOcclusion(g_i)` for the four geometries in order (lines 817-820). Glass is queued with flag 0 (glass set).

#### 0x7FF4E0B9A34 CollectGlassGeometryForOcclusion(CMilGeometryDuce *g)
`GetGeometryCurrentValue(g, &shape)` (line 1276); if no shape → done. `CShapeBase::GetCachedBounds(shape)` (line 1280); transform by the matrix top; intersect with the clip top; if non-empty: inflate by `m_glassInflate` (left/top −inflate, right/bottom +inflate), append `{r, flag=0}` (lines 1295, 187, 176). `m_hasOccluders` is not set here.
Ours: from the transform on it is `CollectGlassRectangle(rect)`, which `CMilVisual::CollectOcclusion` also calls for a backdrop or acrylic brush.

#### 0x7FF4E14AED0 DrawOcclusionRectangle(MilPointAndSizeD) (slot 9)
If collection is enabled and `g_fOcclusionSupport_DisableOcclusionHint` is zero → `CollectRectangleForOcclusion(rect)` (line 849 = 0x351).

#### 0x7FF4E11DFA0 DrawClippedImage(res, rect, shape, flags) (not in the vtable; called directly)
If collection is enabled and `DoesImageOcclude(res, flags)`: for each item of the clip shape list (`shape->vt[4]()` count, `shape->vt[5](i)` item): if `item->vt[10]()` (rectangular item) → `item->vt[12](tmp)` (its bounds), `tmp = Intersect(tmp, rect)`, `CollectRectangleForOcclusion(tmp)`. Failure line 744 (0x2E8).

### Transform, clip and opacity (IDrawingContext)
#### 0x7FF4E14AF14 PushTransform(CMilTransformDuce *t) (slot 13)
If collection is disabled, or `t` is NULL: disable (counter++). Else `CheckTransformAllowsOcclusion(t, &ok)` (line 878); if !ok → disable; else `PushTransformInternal(t)` (line 882).

#### 0x7FF4E10F870 PushTransformInternal(CMilTransformDuce *t)
`matrix = t->GetMatrix()` (line 944); `matrixStack.Push(matrix, 1)` (line 946); `m_stateStack.Push(1)` (line 947).

#### 0x7FF4E14AFA8 PushClip(CMilGeometryDuce *g) (slot 10)
Same shape as PushTransform: disable if collection is off or g is NULL or `CheckClipAllowsOcclusion` fails (line 995, 999 on error); else `PushClipInternal(g)`.

#### 0x7FF4E14B094 PushClipInternal(CMilGeometryDuce *g)
`shape = g->GetShapeData()` (line 1077); `m = matrixStack.Top()`; the shape's bounds `b = shape->vt[5](0)->vt[12]()` (its bounding object's rect); `r = Transform2DBounds(m, b)`; `clipStack.Push(r)` (line 1088); `m_stateStack.Push(0)` (line 1089).

#### 0x7FF4E10F7B8 CheckTransformAllowsOcclusion(CMilTransformDuce *t, bool *ok)
`GetMatrix` (line 917 = 0x395 on error); `*ok = Is2DAxisAlignedPreserving(matrix)`.

#### 0x7FF4E14B040 CheckClipAllowsOcclusion(CMilGeometryDuce *g, bool *ok)
`GetShapeData(g, &shape)` (line 1034 = 0x40A on error); `*ok = shape->vt[7]()` (CShapeBase slot 7, a "rectangle" test).

#### 0x7FF4E10F8F0 Pop() (IDrawingContext slot 11)
If the counter is non-zero: `counter--` (ends a disabled scope; no stack change). Else: `top = m_stateStack.Top()` (line 1148 = 0x47C on error); if top != 0 → `PopTransform()`, else `PopClip()`.

#### 0x7FF4E10F950 PopTransform()
`m_stateStack.Pop()`; `matrixStack.Pop()`.

#### 0x7FF4E14B168 PopClip()
`m_stateStack.Pop()`; `clipStack.Pop()`.

#### 0x7FF4E14B240 PushOpacity(double &opacity, res) (slot 12)
`DisableOcclusionCollection()` (counter++); returns 0. The opacity value is not inspected here; any opacity push disables collection for the scope (the matching Pop re-enables).

#### 0x7FF4E0B7688 DisableOcclusionCollection() / 0x7FF4E0B88FC EnableOcclusionCollection()
`counter++` / `counter--`.

### Queries used by the draw pass
(Layer 2 implements these three queries in `src/COcclusionContext.cpp`: IsOccluded = empty (`!(l < r)` or `!(t < b)`) or
`m_occluders->IsFullyCovered(r, id)`; IsGlassOnTop = `m_glass->IsPartiallyCovered(r, id)`; IsGlassIntersectingOccluded =
`m_glass->IsIntersectionOccluded(r, m_occluders, m_glassInflate)`. The rest of the header is padding until layer 9.)

#### 0x7FF4E0B75BC IsOccluded(const MilRectF *r, int id)
If r is empty → true. Else `m_occluders->IsFullyCovered(r, id)` (ICoverageSet slot 5). Returns "fully hidden by opaque occluders with a higher id".

#### 0x7FF4E0C20C0 IsGlassOnTop(const MilRectF *r, int id)
`m_glass->IsPartiallyCovered(r, id)` (slot 6 of the glass set). Returns true when glass above id covers part of r.

#### 0x7FF4E0C22C0 IsGlassIntersectingOccluded(const MilRectF *r)
`m_glass->IsIntersectionOccluded(r, m_occluders, ...)` (slot 7 of the glass set).

## OpenDWM (`../../docs/dcomp-plan.md` D4)
`PreSubgraph`: a visual with a 3D transform, a z offset or a filter effect disables occlusion collection for its subtree
(`DisableOcclusionCollection`): what it draws is neither in its 2D bounds nor opaque where its content is. Its 2D
transform is pushed and popped as the original's (`m_pTransform`). So does a visual with a transform parent
(`CMilVisual.md`, "OpenDWM's transform parent"), whose place this pass does not follow.

## Constants
- Visual flag bits (CMilVisual+0x48, used here): 0x80 "culled by occlusion" (set in PreSubgraph, cleared on entry), 0x01 in +0x49 (see the open question 2).
- Id increment: 2 per queued rectangle. Viewport area factor: 0.25 (rectangles below a quarter of the viewport area are not occluders). Degenerate viewport threshold: 1.19209e-6 (≈ 10 × FLT_EPSILON).
- Walk direction: 0 (reverse).
- E_OUTOFMEMORY 0x8007000E (Create/Initialize; line 64, 66, 35, 37, 38, 176, 187).
- The sink and the IDrawingContext share this object: `this - 8` converts an IDrawingContext pointer back.

## Relationships
- Walker: CGraphIterator / CGraphWalker (direction 0). Visual: CMilVisual (IGraphNode at +0x20, vt+0x88 CollectOcclusion, vt+0x70 SetOcclusionId).
- Coverage: CArrayBasedCoverageSet (group 8). Shapes/geometry: CMilGeometryDuce, CShapeBase (group 3/8). Bitmap: CMilSlaveBitmap (`GetPixelFormat`, `HasPremultipliedAlpha`, type 54).
- Glass parameters: CCapturedGlassColorizationParameters (IsGlassFullyOpaque).
- Consumers: CDrawingContext's occlusion decisions, CDirtyRegion2::GetOccludedDirtyRegion, CComposeTop (through the occlusion queries).
- Created by the composition (group 2); called from the frame code before the draw.

## Open questions
1. PreSubgraph (0x7FF4E0B85EC, lines 235-237): when collection is already disabled the function jumps past `*a2 = 1`, so the walker reads an indeterminate descend flag. Either the asm sets it elsewhere or the children are skipped by accident. Check the asm of 0x7FF4E0B85EC before re-implementing; the safe choice is `descend = 1`.
2. The occlusion-bounds test in PreSubgraph is run only when `C.flags49 & 1` is clear, but CPreComputeContext sets that bit for every visited (in-region) visual. Confirm the polarity of the bit in the asm (0x7FF4E0B85EC line 239).
3. The comparison direction in ICoverageSet::IsFullyCovered (ids ascending with walk order, topmost first): which ids count as "above". See CArrayBasedCoverageSet (group 8), 0x7FF4E0B83D4.
4. m_viewportArea and the 0.25 factor: the area test uses `m_viewportArea * 0.25`; confirm this is the intent (rather than a fixed pixel threshold) against callers.
5. CMilVisual+0x98 is set to the occlusion id by SetOcclusionId (vt+0x70). CDirtyRegion2 reads it as the same id. Confirm in group 3 (CMilVisual).
6. The IDrawingContext slots 2, 4-8, 14, 15 are folded no-op stubs in this class; confirm they are no-ops rather than missing overrides (0x7FF4E0B44A8, 0x7FF4E0B44CC).

# CDrawingContext

**Base:** `CMilSlaveResource` (CMILCOMBase sub-object at +0x08; resource type 22, `IsOfType(22)`) · **Implements:** `IDrawingContext` (primary vtable at +0x00, `{for IDrawingContext}` @ 0x7FF4E17A710), `IGraphIteratorSink` (sub-object at +0x28, `{for IGraphIteratorSink}` @ 0x7FF4E17B110: PreSubgraph 0x7FF4E0BC0E8, PostSubgraph 0x7FF4E0BC8A8) · **Size:** 0x6D0 bytes (1744), from `CDrawingContext::Create` (`g_pProcessHeap->Alloc(1744)`, 0x7FF4E0E4E98); 0x760 in ours ("OpenDWM" below)
**Source:** export/classes/CDrawingContext.c (79 functions; 5165 pseudocode lines, ~1000 of them are ETW trace blocks)

## Purpose
The drawing context of the composition: it turns a visual tree into drawing calls on an `IRenderTargetInternal`
(the render target of the frame, or a temporary layer). One instance per CComposition (created in
`CDrawingContext::Create`, and a second one per `DrawVisual` / layer / bounds measurement). It owns:
- the current **render state** (`CContextState` at +0xA8: world transform, aliased clip, light data, display settings),
- the **state stacks**: a kind stack (clip / transform / layer / render-options records), the world-matrix stack, the
  clip stack, the layer stack, and a stack of render-option save records,
- the **render-option flags** (+0x6BC, +0x6BD, +0x94, +0x98, +0xA0), set by the render options of each visual,
- the per-frame **pre-compute** (CPreComputeContext, +0x618) and **occlusion** (COcclusionContext, +0x6B0) objects,
- the output **dirty rectangles** of the frame (+0x628, count +0x6A8), which the caller presents or copies.

Frame use (see "Frame protocol"): BeginFrame → Render (PreCompute, optional occlusion, DrawVisualTree per dirty rectangle, copy-forward) → EndFrame. Visuals drive it through the IDrawingContext methods during `CMilVisual::RenderContent` (vt+0x90) and through the IGraphIteratorSink callbacks during the walk. Render thread only.

## Field layout (byte offsets of the object; see the note on Initialize below)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | (IDrawingContext) | `CDrawingContext::vftable {for IDrawingContext}` |
| +0x008 | CMILCOMBase / CMilSlaveResource | (base) | vptr `{for CMilSlaveResource}` (0x7FF4E176B40), refcount and handle at +0x10/+0x18 |
| +0x028 | vptr | (IGraphIteratorSink) | the walker sink; the object is `this-0x28` in PreSubgraph/PostSubgraph |
| +0x030 | CComposition* | m_composition | the owner |
| +0x038 | object* | m_device | AddRef'd object from CComposition+0x90 (device-level resource; role not identified, guess) |
| +0x040 | uint32 | m_f40 | flags; bit0 cleared in ctor; 0 |
| +0x044 | CBaseMatrix | m_matrix44 | identity (unused in the pseudocode) |
| +0x094 | uint32 | m_interpMode | current bitmap interpolation / quality mode; ctor 1 (Linear). Set by render options (bit 4 of the visual dword) and by BeginFrame's stack |
| +0x098 | byte | m_nearestFlag | ctor 1; set from render option +152 (`opts[3] != 1`) |
| +0x09C | float | m_f9C | ctor 1.4f (0x3FB33333) |
| +0x0A0 | uint32 | m_optionU32 | ctor 0; set from render option bit 5 (`opts[2]`) |
| +0x0A8 | CContextState | m_state | embedded; the state handed to render-target draw calls as `ctx` (+0x0A8 is `this+168`). See CContextState.md. Its m_transform3D (CContextState+0x168 = obj+0x210) is the cached world transform; its aliased clip (CContextState+0x14C = obj+0x1F4) the cached clip |
| +0x330 | CWatermarkStack<StackKind> (4-byte) | m_kindStack | kind of each pushed state entry: 0 clip, 1 transform, 2 bitmap layer, 3 layer, 4 render-options record, 5 no-modification layer |
| +0x350 | CBaseMatrixStack | m_matrixStack | world matrix stack (PageInPixels); Top() is the current world transform |
| +0x370 | CWatermarkStack<CLayer> (72-byte) | m_layers | layer records (saved render target, surface, opacity state); see PushLayer |
| +0x390 | CWatermarkStack<16-byte record> | m_optionStack | render-option save records (saved +0x98, +0x94, +0xA0, flags) |
| +0x3B0 | CBaseClipStack (vptr + stack, 0x28 bytes) | m_clipStack | clip rectangle stack (PageInPixels), stack at +0x3B8 |
| +0x3E0 | CBrushRealizer* | m_nullBrush | `CBrushRealizer::CreateNullBrush` (used when the render target is a bounds target) |
| +0x3E8 | CGraphIterator* | m_walker | 64-byte walker, forward direction (see CGraphWalker.md) |
| +0x3F0 | CBaseMatrix | m_baseTransform | base transform of the frame (identity, times the BeginFrame matrix) |
| +0x430 | BrushContext | m_brushCtx | per-draw brush context passed to the realizers (`CBrushRealizer` / `GetBrushRealizer`) |
| +0x4B8 | 32 bytes | m_drawParams | copy of the MilPointAndSizeD argument of FillOrStrokeShape |
| +0x4D8 | MilRectF | m_drawBounds | bounds of the current FillOrStroke operation |
| +0x520 | BrushContext-like (0x40+) | m_3dBrushCtx | returned by Get3DBrushContext (`this+1312`) |
| +0x610 | CContentBounder* | m_contentBounder | created in Initialize with the composition |
| +0x618 | CPreComputeContext* | m_preCompute | created lazily by PreCompute |
| +0x628 | MilRectF[8] | m_outRects | output (rendered) dirty rectangles of the last Render; count in m_outCount |
| +0x6A8 | uint32 | m_outCount | number of entries of m_outRects |
| +0x6B0 | COcclusionContext* | m_occlusion | created lazily by CalculateOcclusion |
| +0x6B8 | uint32 | m_occlusionId | current occlusion id (set from visual+0x98 in PreSubgraph; used by DrawImage/DrawBitmap/IsOccluded) |
| +0x6BC | byte | m_flags1724 | see Flags below |
| +0x6BD | byte | m_flags1725 | see Flags below |
| +0x6C0 | MilRectF | m_renderRect | copy of the rect given to Render |

Offsets from the pseudocode are DWORD/QWORD indices. Note: `Initialize()` is called through the CMilSlaveResource
sub-object (vt[5] of the `{for CMilSlaveResource}` vtable, obj+0x08), so the `this[k]` indices inside Initialize are
relative to obj+0x08: NullBrush `this[123]` = obj+0x3E0, walker `this[124]` = obj+0x3E8, content bounder
`this[193]` = obj+0x610, render target `this[100]` (released on failure) = obj+0x328.

### Flags
`m_flags1724` (obj+0x6BC):
| Bit | Mask | Meaning |
|-----|------|---------|
| 0 | 0x01 | world matrix changed: ApplyRenderState copies Top(matrixStack) into CContextState.m_transform3D |
| 1 | 0x02 | clip changed: ApplyRenderState copies the clip top into CContextState's aliased clip |
| 2 | 0x04 | occlusion enabled for this pass (set by Render when the occlusion pass ran) |
| 3 | 0x08 | set/restored by DrawVisualTree (its `bool` argument); suppresses render-option writes |
| 4 | 0x10 | layer intermediate in use (saved/restored by the bitmap-layer workers) |
| 5 | 0x20 | render option 0x02 (set by PushRenderOptions, restored by PopRenderOptions) |
| 6 | 0x40 | render option 0x40 |
| 7 | 0x80 | render option 0x04 (restored from the option record) |

`m_flags1725` (obj+0x6BD): bit0 = default flag ("no modification" option; set in ctor, cleared by BeginFrame's `& 0xF3`
only for bits 2-3 and by PushRenderOptions when option 0x08 is set), bit1 = copy-front-to-back requested (set by ChangeRenderTarget and clip/transform changes, see Render), bit2 (0x04) = layer requires a copy, bit3 (0x08) = a protected image brush was drawn (CheckForDrawingWithProtectedImageBrush, propagated to the parent context), bit4 (0x10) = "bitmap layer" marker read by PushLayer.

## Vtables
**IDrawingContext** (`{for IDrawingContext}` @ 0x7FF4E17A710), used by visuals' RenderContent and by the walkers:
| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | DrawRectangle(MilPointAndSizeD, brush, res) (0x7FF4E0D67A0) |
| 1 | +0x08 | DrawGlass(g0, g1, g2, g3, glassParams) (0x7FF4E0C8EE0) |
| 2 | +0x10 | DrawGeometry(brush, geometry) (0x7FF4E0D86E0) |
| 3 | +0x18 | DrawImage(res, MilPointAndSizeD, rectRes) (0x7FF4E11B000) |
| 4 | +0x20 | DrawGlyphRun(brush, glyphRun) (0x7FF4E0D4C70) |
| 5 | +0x28 | DrawBitmap(res) (0x7FF4E148F30) |
| 6 | +0x30 | DrawScene3D(scene) (0x7FF4E0E8B0C) |
| 7 | +0x38 | DrawMesh2D(mesh2d, imageSource) (0x7FF4E0D3C94) |
| 8 | +0x40 | DrawVisual(visual) (0x7FF4E112458) |
| 9 | +0x48 | (COMDAT-folded no-op; the occlusion context implements DrawOcclusionRectangle here) |
| 10 | +0x50 | PushClip(geometry) (0x7FF4E1490E8) |
| 11 | +0x58 | Pop() (0x7FF4E149560) |
| 12 | +0x60 | PushOpacity(double, res) (0x7FF4E149134) |
| 13 | +0x68 | PushTransform(transform) (0x7FF4E1491B8) |
| 14 | +0x70 | IsBounding() (0x7FF4E0BADB0): `(caps & 0x100) != 0` |
| 15 | +0x78 | ApplyRenderState() (0x7FF4E0BDCC0) |

**IGraphIteratorSink** (sub-object at +0x28): slot 0 PreSubgraph(BOOL *descend) (0x7FF4E0BC0E8), slot 1 PostSubgraph() (0x7FF4E0BC8A8).

**CMilSlaveResource** (at +0x08): slot 5 (+0x28) Initialize() (0x7FF4E0E4D98), slot 6 (+0x30) IsOfType(res type) (0x7FF4E149B40): true for type 22; slot 9 (+0x48) CMilSlaveResource draw helpers (folded); CDrawingContext::Uninitialize at 0x7FF4E0E5300.

## Frame protocol (the order of a frame's render work)
1. **BeginFrame(rt, mode, matrix)** (0x7FF4E0B70AC): `QueryInterface(IID_IRenderTargetInternal)` on the render target; `ChangeRenderTarget` (sets +0x6BC bit1, stores the target at +0x328, reads its caps into +0x3D8); m_baseTransform = identity × matrix; `m_interpMode (+0x94) = 1`; `m_nearestFlag (+0x98) = (mode == 0)`; +0x208 = this+0x40 (self pointer); +0x250 = composition DWORD at +0xA8 (frame stamp); flags1725 &= 0xF3.
2. **Render(root, rt, clearColor, rect, force, dirtyCount, dirtyRects, *outFlag, ..., occlusionFlag, copyFlags, scratchRect, prevRects)** (0x7FF4E0B6800, see its detailed steps below).
   - `Render` calls `PreCompute` (CPreComputeContext over the tree; fills the dirty region, +0x618).
   - If `force` or dirty region disabled: `DrawVisualTree(root...)` once with the whole rect; output rectangle = rect.
   - Otherwise, for every dirty rectangle R of the pre-compute dirty region (CDirtyRegion2 at pc+0x28), clipped to rect:
     a. with occlusion enabled: `CalculateOcclusion(root, base, R shrunk by 2*inflate, inflate)` (COcclusionContext::Compute, 0x7FF4E0B9200), then `GetOccludedDirtyRegion` (per cluster) gives the visible part V of R;
     b. optional copy-forward from the previous frame (`CopyFrontToBackBuffer`, see below);
     c. `DrawVisualTree(root, inflate, ...)`;
     d. optional debug overlay (`DrawRectangleOverlay`, colors cycling through `g_DirtyRegionColors`);
     e. V (or R) is appended to the output list (+0x628, count +0x6A8).
   - Finally `CopyFrontToBackBufferHelper` for the remaining previous rectangles, then the previous-rectangle list (`prevRects`, the caller's DynArray) is cleared.
   - `*outFlag` = 1 unless the dirty region is enabled and the back buffer is not cleared (then 0).
3. **EndFrame(keep)** (0x7FF4E0B71F8): clears and optimizes the stacks (+0x350 matrix, +0x3B0 clip, +0x330 kind, +0x370 layers after `ReleaseLayers`, +0x390 records); if the render target is set and `keep == 0`: `rt->vt[24]()` (end-of-target notification).
4. **Initialize / Uninitialize** create or drop the per-context objects (NullBrush, walker, content bounder).

The per-visual part of the walk is the sink pair PreSubgraph/PostSubgraph (below), which calls the visual's
`RenderContent(this)` (vt+0x90) between them.

### DrawVisualTree(root, clearColor, rect, inflate, bool suppress)  (0x7FF4E0BE990)
- Saves and sets `m_flags1724 bit3 = suppress`.
- If inflate > 0: builds a CShape of `rect` grown by 4 × inflate and calls `rt->vt[22]` (fill of the margin: `(rt, rect, shape, 0, 1.0f, 0, 0)`), (line 3978/3993).
- `PushTransform(&m_baseTransform, multiply=1)` (line 4006), `PushClipRect(rect)` (line 4014).
- If `clearColor != NULL`: if occlusion is enabled and the bounds of the render target (`rt->vt[8]` = GetBounds) intersected with the clip are fully occluded (COcclusionContext::IsOccluded with `m_occlusionId`), no clear is done. Otherwise `rt->vt[9](rect, color, &flags)` (line 4073). With `clearColor == NULL` and the debug flag `g_fUseDebugClearColorIfNoClear`, a debug colour is used (line 4069).
- Walks the tree: `m_walker->Walk(root + 0x20, this + 0x28)` (line 4087) with `m_inflate (+0x6AC) = inflate` and `m_occlusionId = 0`.
- `PopClip(1)` and `PopTransform()`. If inflate > 0: `rt->vt[23]()` (end of the margin fill, line 4102).
- Restores bit3. Returns the HRESULT (errors at lines 3978, 3993, 4006, 4014, 4069, 4073, 4087, 4102).

## Walk callbacks

### PreSubgraph(BOOL *descend)  (0x7FF4E0BC0E8)
`v = GetCurrentVisual()` (walker current node - 0x20).
1. `v.+0x50 = 1` (byte; "drawing" flag, cleared at the end of PreSubgraph). `m_f1685.bit2 = v.+0x49 bit1` (copies the visual's subtree-visit bit into the context).
2. `*descend = 1` (always descend).
3. `v.+0x48 &= ~0x08` (clear "culled").
4. For each entry of the visual's render-parameter array (`v.+0xC0` count, 40-byte `MilVisualRenderParameter` items at `v.+0xA8`): push the item pointer on the stack at `m_stackBase + 32 * item.index` (stacks at +0x290 + 32·index, CWatermarkStack<MilVisualRenderParameter*,8,2,4>); failure line 4412.
5. `m_state` effective alpha: `GetEffectiveAlpha(v)` (below).
6. If `v.+0x4C & 0x7F`: `PushRenderOptions(options)` (decoded from the visual dword: bits 0-6 presence flags, 7-8 → opts[3], 9-11 → opts[1] (interpolation), 12-15 → opts[2]); failure line 4432.
7. `bounds = GetClippedWorldSpaceBounds(v.+0x38)` (device space; intersected with the clip top).
8. Culling (`v.+0x48 |= 0x08`, `*descend = 0`, skip everything else):
   - bounds empty and `g_fDirtyRegion_Enabled`;
   - occlusion enabled (`m_flags1724 & 4`, occlusion object present) and `COcclusionContext::IsOccluded(occ, bounds, m_occlusionId)`;
   - effective alpha ≈ 0.
   The occlusion id is set from `v.+0x98` first when it is not 0x80000000.
9. Otherwise, in this order: if `HasEffects(v, alpha)`: `PushClipRect(bounds)` (line 4515); if the offset is non-zero: `PushOffset(x, y)` (line 4525); if `v.+0x60` (transform): `GetMatrix`, `PushTransform(matrix, 1)` (4531, 4532); if HasEffects: `PushEffects(alpha, v.+0x68 clip geometry, bounds, v.+0x58 effect list)` (4541); then `v->RenderContent(this)` (vt+0x90; line 4547).
10. `v.+0x50 = 0`.

### PostSubgraph()  (0x7FF4E0BC8A8)
`v = GetCurrentVisual()`; `m_f1685.bit2 = v.+0x49 bit1` again.
If the visual is not culled (`v.+0x48 & 8 == 0`):
- if HasEffects: `PopEffects()` (line 4592);
- if transform: `PopTransform()`; if offset: `PopTransform()` (the offset is a matrix push too);
- if HasEffects: `PopClip(1)`.
Always: pop the render-parameter stacks for `v`'s entries (line 4621 on underflow), and if `v.+0x4C & 0x7F`: `PopRenderOptions()`.

### GetEffectiveAlpha(v)
`a = clamp(v.opacity (double @ +0x70), 0, 1)`. If `v.+0x49 & 4` is clear: multiply by the clamped `double @ +8` of the top of the render-parameter stack (the parameter overrides from ancestors). Otherwise the render parameter of kind 2 is looked up with `CMilVisual::FindRenderParameter(v, 2)` (guarded by visual vt+0x78 and parameter flags). A result within 1.19e-6 of 0 is returned as 1.0 in the branch that uses the stack top.

### HasEffects(v, alpha)  (0x7FF4E0BACC0)
True if `alpha < 1` (by more than 1.19e-6), or `v.+0x68` (clip geometry) is set, or `v.+0x58` (effect list) is set.

## Render state: stacks, kinds, render options

### The kind stack (obj+0x330, 4-byte entries)
| Kind | Pushed by | Popped by | Effect |
|------|-----------|-----------|--------|
| 0 | PushClipRect / PushClipStackState | PopClip (kind pop = arg 1) | clip stack entry |
| 1 | PushTransform, PushOffset, PushTransformPostOffset (via PushTransformStackStateAndInvalidate) | PopTransform / Pop | matrix stack entry |
| 2 | PushLayer (bitmap layer, PushBitmapLayerWorker) | PopLayer → PopBitmapLayerWorker | intermediate render target |
| 3 | PushLayer (generic) | PopLayer | layer |
| 4 | PushRenderOptions | PopRenderOptions (Pop dispatches to it) | render-option state (saved in m_optionStack) |
| 5 | PushNoModificationLayer | Pop (kind pop only) | a no-op layer (keeps nesting balanced) |

`Pop()` (0x7FF4E149560, IDrawingContext slot 11) dispatches on the top kind: 0 → PopClip(1); 1 → PopTransform; 2..3 → layer pops (PopLayer); 4 → PopRenderOptions; 5 → only the kind is popped.

### PushRenderOptions(const MilRenderOptions *o) / PopRenderOptions()  (0x7FF4E0BDAB4 / 0x7FF4E0BC998)
Push: pushes kind 4, then a 16-byte record { byte saved+0x98 (`m_nearestFlag`), byte (flags1724 & 0x20 != 0), byte (flags1724 & 0x40 != 0), byte (flags1724 >> 7), byte (flags1725 & 1), DWORD saved+0x94 (interp), DWORD saved+0xA0 }. Then applies `o`: flags bit0 → `m_nearestFlag = (o[3] != 1)`; bit4 (and not `m_flags1724 & 8` and `m_interpMode != 6`) → `m_interpMode = o[1]`; bit5 → `m_optionU32 = o[2]`; bit1 → flags1724 |= 0x20; bit6 → |= 0x40; bit2 → |= 0x80; bit3 → flags1725 &= ~1.
Pop: pops kind 4 and the record; `flags1724 &= 0x1F`; restores +0x98, +0x94, +0xA0, flags1725 bit0 and the bits 5-7 of flags1724 from the record.

### ApplyRenderState()  (0x7FF4E0BDCC0)
If flags1724 bit0: `m_state.m_transform3D = Top(m_matrixStack)`; clear bit0. If flags1724 bit1: `m_state.aliasedClip = {0, Top(m_clipStack)}`; clear bit1. Called (guess: "if (!IsBounding()) ApplyRenderState()") before every draw operation, so the render target always sees the current transform and clip.

### Matrix and clip operations
- `PushTransform(const CMILMatrix *m, bool multiply)` (0x7FF4E0BE8F0): `m_matrixStack.Push(m, multiply)` (line 2500); kind 1 (line 2503); flags1724 |= 1.
- `PushOffset(dx, dy)` (0x7FF4E0C12F8): `m_matrixStack.PushOffset` (line 3717); kind 1 (3720).
- `PushTransformPostOffset(dx, dy)` (0x7FF4E149240): `m_matrixStack.PushPostOffset` (2547); kind 1 (2550).
- `PopTransform()` (0x7FF4E0BEC38): kind pop; `m_matrixStack.Pop()`; flags1724 |= 1.
- `PushClipRect(const MilRectF &r)` (0x7FF4E0BE6FC): `m_clipStack.Push(r)` (intersection with the top, line 2262); kind 0 (2274); flags1724 |= 2.
- `PushExactClip(const MilRectF &r, int exact)` (0x7FF4E11D670): like PushClipRect but `CBaseClipStack::PushExact` when exact != 0; flags1724 |= 2.
- OpenDWM (`../../docs/dcomp-plan.md` D2d, D4): `PushPrimitiveClip(rc, matrix)`: `rc` under `matrix` and then the world transform. Axis-aligned in the world (or in the bounds pass) it is a clip rectangle (`PushClipRect`); turned, a layer whose clip is that shape (`PushLayer`, which copies it; lines 41251-41252), as a visual's clip geometry. `PopPrimitiveClip` pops what the state stack's top says: `PopClip(1)` or `PopEffects`. A primitive group's clip states use them (`CMilPrimitiveGroupDuce.md`).
- `PushClip(CMilGeometryDuce *g)` (0x7FF4E1490E8): `GetMatrixCurrentValue`-style geometry clip: the geometry's bounds in device space are pushed as a clip rectangle when the geometry is axis aligned, otherwise a PushNoModificationLayer.
- `PopClip(bool popKind)` (0x7FF4E0BE898): kind pop when requested; `m_clipStack.Pop()`; flags1724 |= 2.
- `TemporarilySetWorldTransform(m)` (0x7FF4E148EEC): sets the matrix used by DrawLayer for the duration of a layer draw.

### Opacity and effects
- `PushOpacity(double *o, res)` (0x7FF4E149134): `GetCurrentValue<double,…,28>` (animated opacity), then `PushEffects(o, null, null, null)` (the alpha only).
- `PushEffects(double alpha, CMilGeometryDuce *clip, const CRectF *bounds, TMilSlaveValue<MilColorTransform,34> *colorTransform)` (0x7FF4E11D324): clamps alpha. If a clip geometry exists: the clip is pushed as a rectangle (`PushClipRect` of its bounds under the current matrix); if its bounds are not representable, `PushExactClip(empty, 1)` (error 0x...-2003304438 is accepted). Without a clip: `PushNoModificationLayer()`. If alpha differs from 1 (by > 1.19e-6), or the colour transform is set, or the effects flag is set: `PushLayer(&layer)` (line 2541 path); otherwise `PushNoModificationLayer()`.
- `PopEffects()` (0x7FF4E11D724): pops the layer (PopLayer) and the clip/transform as pushed.
- `PushNoModificationLayer()` (0x7FF4E149294): pushes kind 5.

### Layers
- `PushLayer(CLayer *layer, const CRectF *bounds, bool)` (0x7FF4E11D450): intersects the bounds with the clip top; if empty, nothing is pushed (returns success). Otherwise it creates an intermediate render target through the render target's IRenderTargetCreator sub-object (`rt+8`; the layer size = bounds in pixels, format from the state), records the previous render target in `layer.+0` (CLayer+0 is restored by ReleaseLayers and PopLayer), the new target in `layer.+0x28`, the layer offset in `layer.+0x10/+0x14`, and pushes the layer on `m_layers` (`PushBitmapLayerWorker`, kind 2). `ChangeRenderTarget` makes the layer target current (flags1724 bit1).
- `PopLayer(CLayer *layer)` (0x7FF4E11D7E8): `PopBitmapLayerWorker` for kind 2, pops the clip/transform the layer pushed, and calls `DrawLayer` to composite the layer's target onto the previous one with the layer's effects (colour transform, alpha scale).
- `DrawLayer(const CLayer *layer, IMILEffectList *effects)` (0x7FF4E1492BC): builds a CMILBrushBitmap from the layer's bitmap source, places it at (layer.+0x10, +0x14) with an identity world transform (`TemporarilySetWorldTransform`), draws the layer's parallelogram with an immediate brush realizer (`rt->vt[15]`, DrawPath) and the effect list.
- `PushBitmapLayerWorker(CLayer *)` / `PopBitmapLayerWorker(CLayer *)` (0x7FF4E149614 / 0x7FF4E149720): save and restore flags1724 bits 2 and 4 in the layer's flags (layer.+0x40 bit2 and bit4) and push/pop `m_layers`.
- `ReleaseLayers()` (0x7FF4E0B5A20): pops every layer from `m_layers`, switches back to its saved render target (ChangeRenderTarget with layer.+0), and releases the layer's objects.

### CopyFrontToBackBuffer machinery (copy-forward of unchanged pixels)
- `CopyFrontToBackBuffer(rt, prevRects (DynArray), region, flags)` (0x7FF4E0C3794): only when flags has bit 10 (0x400) and bit 3 (0x8) and !g_fDirtyRegion_ClearBackBuffer. For each previously dirty rectangle P of `prevRects` that intersects `region`, the parts of P outside `region` (up to four rectangles, `UpdateInvalidRegion`, 0x7FF4E0C74EC) are collected, and P is removed from `prevRects` (the entry is compacted out). The collected pieces are copied with `CopyFrontToBackBufferHelper` (0x7FF4E0C6FB8), which calls `rt->vt[18]` (the copy call, 0x90 slot of the target, pseudocode line 0x145D error) in groups of up to four rectangles (MilRectF-sized list).
- `CopyFrontToBackBufferHelper(rt, rects, flags)`: copies the list as above when flags have bits 10 and 3 and !ClearBackBuffer.
- `UpdateInvalidRegion(P, I)`: the set difference P \ I, as up to four rectangles; if the area of the difference is at most the area of P × 0.2 (or 0 when only one side differs) the whole P is returned instead.

## Draw operations

Common pattern (all draw calls, guess from the code): if the render target is a bounds target (`IsBounding()`), the operation is
redirected to the bounds-only path (`FillAndStrokeShapeForBounds` for shapes, which passes the shape to the target without a brush
realization); otherwise `ApplyRenderState` runs and the operation is realized and sent. `GetBrushRealizer(res, brush, &realizer)`
returns the NullBrush (+0x3E0) for bounds targets and otherwise `brush->vt[9](brushCtx, &realizer)` (GetTypeSpecificResource<CMilBrushDuce>, type 47).
Errors: `0x80070057`-style propagation with DoStackCapture; `-2003304438` (0x88980... `MILERR_NOTHING_TO_RENDER`, "nothing to draw") is converted to success in DrawShape and DrawGeometry.

- **DrawRectangle(MilPointAndSizeD, brush, res)** (0x7FF4E0D67A0): current value of the rectangle (`GetCurrentValue<…,31>`, animation); if w and h >= 0: builds the float rectangle, `DrawShape(shape of rectangle, brush)`.
- **DrawRectangle(_D3DCOLORVALUE *colour, MilPointAndSizeF *r)** (0x7FF4E1497EC): creates a CShape of the rectangle and a solid-colour immediate realizer (`SetSolidColorBrush`), then `rt->vt[15]` (DrawPath) with (ctx, null brush, shape, realizer).
- **DrawRectangleOverlay(rect)** (0x7FF4E149904): debug overlay in colour `g_DirtyRegionColors[g_DirtyRegionColor]`, then the colour index advances modulo 3.
- **DrawGeometry(brush, geometry)** (0x7FF4E0D86E0): `GetGeometryCurrentValue(geometry)` → CShapeBase → `DrawShape(shape, brush)`.
- **DrawShape(shape, brush)** (0x7FF4E0CBF44): bounds mode → FillAndStrokeShapeForBounds. Translucent-shape debug option (`g_fTranslucent_DrawShape`) wraps the draw in an opacity push of 0.5 (`vt[12]`, PopOpacity via `vt[11]`). If the brush reports a bounded region (`brush->vt[13]`, CMilBrushDuce IsDrawable test): tight bounds (`CShapeBase::GetTightBoundsNoBadNumber`), then `FillOrStrokeShape(bounds, brush)`.
- **FillOrStrokeShape(int, shape, MilPointAndSizeD *params, MilRectF *bounds, res)** (0x7FF4E0CC080): if the bounds are non-empty: `GetBrushRealizer`, copies the params into `m_drawParams` (+0x4B8) and the bounds into `m_drawBounds` (+0x4D8), then `rt->vt[15](ctx, brushCtx, shape, realizer, NULL)` (DrawPath) (lines 1182, 1197), `CheckForDrawingWithProtectedImageBrush(res)`, and releases the realizer (`vt[5]` FreeRealizationResources, `vt[1]` Release).
- **FillAndStrokeShapeForBounds(shape, brush)** (0x7FF4E0E3170): realizer → `rt->vt[15](ctx, NULL, shape, realizer, NULL)` (DrawPath) (lines 1066/...).
- **DrawMesh2D(mesh2d, imageSource)** (0x7FF4E0D3C94): when both are present and bounds-or-not: `rt->vt[18](ctx, mesh2d, imageSource)` (DrawMesh2D of the target; the mesh is turned into a `CMesh2DGeometryGenerator` by the pipeline, see CMesh2DGeometryGenerator.md).
- **DrawGlyphRun(brush, glyphRun)** (0x7FF4E0D4C70): if the run has glyphs: bounds of the run (`CGlyphRunResource::GetBounds(run, &rect, m_matrix?)`), transform by m_transform3D, realizer from the brush, params {ctx, brushCtx, run, realizer, origin, size} and `rt->vt[19](params)` (DrawGlyphs), if the transformed bounds intersect the clip.
- **DrawImage(res, MilPointAndSizeD rect, rectRes)** (0x7FF4E11B000): current rectangle value; `GetBitmapSource(res, &rect, &source)`; `DrawBitmap(source, rect, [rect], m_occlusionId, 0)`.
- **DrawBitmap(res)** (0x7FF4E148F30 → 0x7FF4E148F3C with wrap mode): bitmap resource draw with wrap mode.
- **DrawBitmap(IMILBitmapSource *src, const MilRectF *dest, const MilRectF *srcRect, int occlusionId, flags)** (0x7FF4E0C411C): dest must have positive width and height (2.22e-16 test). If `g_fTranslucent_DrawBitmap`: an effect list with `CLSID_MILEffectAlphaScale` (scale `g_fTranslucent_Draw_Scale`) is created with MILCreateEffectList (errors 1380, 1388). Then `DrawBitmapWithPartialOcclusion`.
- **DrawBitmapWithPartialOcclusion(src, dest, srcRect, effects, occlusionId, flags)** (0x7FF4E0C4214): builds the affine transform from srcRect to dest (`CBaseMatrix::InferAffineMatrix`). If occlusion is enabled and the cached transform is 2D axis-aligned (`Is2DAxisAlignedPreserving`): the visible part is computed with the occluder coverage set (`occ->coverage(+0x60)->vt[8]`, ComputeVisibleRegion, line 0x5FD) but the draw below uses the whole parallelogram. `FillShapeWithBitmap(src, affine, parallelogram(dest), effects, flags)` (line 0x637).
- **FillShapeWithBitmap(src, affine, shape, effects, flags, ...)** (0x7FF4E0BE4B4): creates the bitmap brush (`CMILBrushBitmap`, stored at +0x620), a `CMILBrushBitmapLocalSetterWrapper` for it, an immediate brush realizer, and `rt->vt[15]` (DrawPath) with the bitmap brush (line 0x70E); bounds mode handled like the other draw calls (line 0x6F2).
- **DrawGlass(g0, g1, g2, g3, glass)** (0x7FF4E0C8EE0): four geometries (the glass sheet shapes). Skipped for bounds targets. Glass drawing:
  - the four geometries are resolved to shapes (lines 764-767);
  - if the glass is fully opaque (`IsGlassFullyOpaque`) or `m_flags1724 & 0x10` is set: colour path: an immediate solid-colour realizer with the effective colour (`GetEffectivescRGBBlendColor`), the four shapes as a compound (`CCompoundShapeNoRef::SetShapeDatasNoRef`), and `rt->vt[15]` (DrawPath, line 948/956);
  - else (blur path): for each shape, if occlusion is enabled with a 2D axis-aligned transform: `COcclusionContext` coverage `ComputeVisibleGlassRegion(shape, m_occlusionId, matrix, ..., glassInflate, ...)` splits the shape into visible parallelograms; each visible piece (up to 6 per shape) is sent to `rt->vt[17]` (BlurShapes(ctx, s0, s1, s2, s3, glass)) (line 0x365); otherwise the four original shapes go to `rt->vt[17]` (line 0x392); error lines 0x37B, 0x387.
  - the transform is set to identity with `PushTransform(&IdentityMatrix, 0)` for the glass pass and popped at the end (`PopTransform` if pushed).
- **DrawVisual(CMilVisual *v)** (0x7FF4E112458): draws a visual through a temporary CDrawingContext (a fresh object created by `CDrawingContext::Create`, and a temporary CPreComputeContext): copies this context's render options (+0x98, +0x94, +0xA0, flags bits), sets the base to the current world matrix (`CBaseMatrixStack::Top(m_matrixStack)`), computes the device bounds of `v`, pre-computes `v`'s subtree, walks it with the child context, calls `EndFrame(keep=1)` on the child, and propagates the protected-brush flag (+0x6BD bit3) to the parent. Error line 0x86A (2154).
- **DrawScene3D(scene)** (0x7FF4E0E8B0C): `CMilScene3DDuce::Draw(scene, this, rt, ctx)` (3D scene path; see the scene and model walkers).
- **Begin3D(bounds, cameraBounds)** (0x7FF4E0E8A04): transform the 3D bounds through the matrix top; `ApplyRenderState`; `CalcHomogeneousClipTo2D(…, m_state+0x168)`; resets the light data (CMILLightData at obj+0x260 = CContextState+440); sets obj+0x1E9 = 1 and obj+0x1EC = 4 and identity at obj+0xE8 (3D state). Otherwise (bounds target) only the flags are set.
- **End3D()** (0x7FF4E0E75BC): clears obj+0x1E9.
- **Get3DBrushContext(bounds, matrix, &brushCtx)** (0x7FF4E0EB1E0): fills the 3D brush context at obj+0x520 (a 0x40-byte matrix copy, bounds, size) and returns it.
- **IsOfType(type)** (0x7FF4E149B40): true only for 22 (CDrawingContext).

## Render-target calls (IRenderTargetInternal / IMILRenderTarget slots used here)
| Vtable offset (slot) | Call | Use |
|----------------------|------|-----|
| +0x00 / +0x08 / +0x10 | QueryInterface / AddRef / Release | target lifetime |
| +0x40 (8) | GetBounds(MilRectF *) | bounds of the target |
| +0x48 (9) | Clear / BeginRegion (rect, colour, flags*) | clears a region before drawing |
| +0x58 (11) | (folded) | |
| +0x68 (13) | DrawBitmap(ctx, src, ...) | bitmap draws |
| +0x70 (14) | DrawMesh3D(ctx, brushCtx, mesh, realizer, effects) | 3D meshes |
| +0x78 (15) | DrawPath(ctx, brushCtx, shape, fill, stroke) | every fill/stroke, glass colour path, layer composite |
| +0x80 (16) | (see DrawPath helpers) | |
| +0x88 (17) | BlurShapes(ctx, s0, s1, s2, s3, glass) | glass blur |
| +0x90 (18) | DrawMesh2D(ctx, mesh2d, imageSource); copy-forward helper | 2D meshes; copy-forward |
| +0x98 (19) | DrawGlyphs(DrawGlyphsParameters &) | glyph runs |
| +0xB0 (22) | fill of inflated margin (rect, shape, ...) | inflate pre-pass |
| +0xB8 (23) | end of margin fill | |
| +0xC0 (24) | end of frame / unbind | EndFrame(keep = 0) |
| +0xC8 (25) | (GetBits-like) | |
| +0xD0 (26) | GetCaps() (DWORD; bit 0x100 = bounds target) | ChangeRenderTarget |

Each call takes the render target's `ctx` = `&m_state` (obj+0xA8), the brush context = `&m_brushCtx` (obj+0x430) and the realizer.

## Constants
- Flag masks: flags1724 0x01 (matrix dirty), 0x02 (clip dirty), 0x04 (occlusion on), 0x08 (suppress), 0x10 (layer), 0x20/0x40/0x80 (render options). flags1725 bit0 (no-modification default), bit1 (copy front), bit3 (protected brush drawn), bit4 (bitmap layer marker).
- Render option bits (visual dword +0x4C): 0x01 (+0x98 from opts[3]), 0x02 (flags1724 |= 0x20), 0x04 (|= 0x80), 0x08 (flags1725 &= ~1), 0x10 (interp mode → +0x94), 0x20 (+0xA0 from opts[2]), 0x40 (flags1724 |= 0x40); interp bits 9-11; opts[2] bits 12-15.
- Kinds: 0 clip, 1 transform, 2 bitmap layer, 3 layer, 4 render options, 5 no-modification.
- Inflate for effects: `ceil(6.8999996) = 7` when the root visual has flags 0x40 or 0x20 (blur/glass margin). Dirty region threshold for PreCompute: 50000.0f (`FLOAT_50000_0`). Copy-forward area ratio: 0.4 (`0.40000001`).
- Debug globals (media control, read by DbgReadControlFlags): `g_fDirtyRegion_ShowDirtyRegions`, `g_fDirtyRegion_ClearBackBuffer`, `g_fDirtyRegion_Enabled`, `g_fTranslucent_DrawBitmap`, `g_fTranslucent_Draw_Scale`, `g_fTranslucent_DrawShape`, `g_fUseDebugClearColorIfNoClear`, `g_LockAndReadLayer`, `g_DirtyRegionColors`, `g_DirtyRegionColor`.
- ETW trace points (Microsoft_Windows_Dwm_Core): PRECOMPUTEEVENT, RENDEREVENT, OCCLUSIONEVENT (ignored in this doc).
- Line numbers for DoStackCapture (selection): Render 5313-5568 and 5371; PreCompute 4867, 4872; CalculateOcclusion 4909, 4914; PushRenderOptions 0xE9D (3741), 0xEAC; PushLayer 0x...; DrawVisualTree 3978-4102; PreSubgraph 4412-4547; PostSubgraph 4592-4621; DrawGlass 764-967; DrawBitmapWithPartialOcclusion 0x5FD, 0x637; FillShapeWithBitmap 0x6F2, 0x70E; FillOrStrokeShape 1182, 1197; DrawShape 1066-1103; DrawVisual 0x86A.

## Relationships
- Walker: CGraphIterator (+0x3E8) with the sink sub-object (+0x28). Pre-compute: CPreComputeContext (+0x618). Occlusion: COcclusionContext (+0x6B0). Content bounds: CContentBounder (+0x610).
- State: CContextState (+0xA8), CBaseMatrixStack (+0x350), CBaseClipStack (+0x3B0), CWatermarkStack instances (+0x330, +0x370, +0x390), CMILBrushBitmap (fill of bitmaps), CMILBrushBitmapLocalSetterWrapper, CImmediateBrushRealizer, CBrushRealizer (`GetBrushRealizer`), CShapeBase / CShape (shapes), CCompoundShapeNoRef, CParallelogram, CMesh2DGeometryGenerator, CGlyphRunResource, CMilScene3DDuce.
- Effects: CEffectList (`MILCreateEffectList`, CLSIDs MILEffectAlphaScale, MILEffectColorTransform), CBlurEffect (glass blur, via the target's BlurShapes).
- Visuals: CMilVisual (RenderContent vt+0x90, GetContentBounds vt+0x80, FindRenderParameter, GetEffectiveAlpha inputs), CWindowNode, CMilSlaveBitmap, CFlipChain, CMilCachedVisualImageDuce, CMilSlaveRenderData.
- Render targets: IRenderTargetInternal implementations (CSwRenderTargetGetBounds, CHwRenderTargetLayer..., group 5). Layer intermediates come from the target's IRenderTargetCreator sub-object.
- Called by: CComposition (frame code: Render/BeginFrame/EndFrame), CMilVisual subclasses (RenderContent), CContentBounder (BeginFrame/Draw/EndFrame for the dry run), CDrawingContext::DrawVisual (nested contexts).

## OpenDWM (`../../docs/dcomp-plan.md` D4)
Not in the original.

**Layout.** `m_rContentOpacity` (+0x6D0, float, 1 at the start and end of a frame) and `m_contentOpacityStack` (+0x6D8,
`CWatermarkStack<float, 64, 2, 10>`); `m_heatMapColors` (+0x6F8) and `m_prcRedrawRegionDirty` (+0x718) below;
`m_backdropStack` (+0x720, `CWatermarkStack<BackdropScope, 4, 2, 2>`) and `m_backdropBase` (+0x740, Backdrops below);
primitive batch pointers (`+0x748..+0x758`); `m_pContentVisual` (+0x760, the visual whose content is being drawn:
`GetContentVisual`): sizeof 0x768. `m_contentOpacityStack` is `m_subgraphStates` now, `{rContentOpacity, fFacing}`, with
`m_fFacing` (+0x6D4): whether the plane faces the viewer. `CLayer` is 0x50 bytes (0x48 in the original): `pFilter` (+0x30, the
visual's filter effect), `pLayerVisual` (+0x38, the visual whose layer effects it gets, `LayerEffects.md`), `pUnder` (+0x40,
soft clips below), and its flags at +0x48.

**Soft clips** (`../../docs/dcomp-plan.md` §11.4, 2026-12-22). Windows antialiases a DirectComposition visual's clip that is
not an upright rectangle in the visual's own space, unless the visual's borders are hard (10240's
`CDrawingContext::UseAntialiasingForCpuClipping` 0x18003CB2C, 19041 alike); an upright one that a transform turns is
aliased. Windows 7 clips a layer in whole pixels: it puts back what was under the layer outside the clip.
- `IsSoftClip(clip)`: the rule above. Windows 7's visuals have hard borders, so none of theirs is soft. `PushEffects` marks
  the layer (flag 0x20).
- A layer on the target (stack state 6, `StackState_SoftClipLayer`): `CaptureUnderClip` copies what is under it, the content is
  drawn unclipped, and `EndSoftClip` multiplies the target by the clip's coverage (`VectorShape::CreateCoverage`) and adds
  what was there times the rest (45072-45081). A layer on an intermediate does the same when it is shown.
- Without the copy (no memory, a meta target) the clip is Windows 7's.

**Contents alone** (`LayerEffects.md`, `CMilVisualSurfaceDuce.md`). `DrawVisualContents(pVisual)` draws a visual as the root of
its own tree, for redirect visuals and visual surfaces: its content and children, in its clip and with its effects, without
its own offset, transforms and opacity (19041's `CRedirectedVisualContent::Draw` 0x1800DC29C).

**Backdrops** (`../../docs/win10-19041-plan.md` §4 decision 2, `../../docs/accent-plan.md` §9). 19041's acrylic
(`CMilBackdropBrushDuce`, `CMilEffectBrushDuce` with a backdrop input) is drawn by `DrawBackdropBlur(rc, pTint,
rOpacity, fWindow)` as udwm draws an accent of state 3, without its environment map: Windows 7's glass over `rc`. Tinted, the
glass colour is the tint (sRGB to scRGB) at its alpha, or opaque when udwm's last `COMPOSITION_SETBACKDROPGLASS` (`0x4F79`,
`CComposition::GetBackdropGlass`) says the opaque blend is on: state 3 with flag 2. Untinted, the command's colours and
balances: an active window's glass in the user's colorization. Before any command, untinted is a quarter of dark grey
(`{0.1, 0.1, 0.1}`, weight 0.25). Balances are clamped to 0..1.2 as `CMilSlaveRenderData::DrawGlass` clamps a record's;
`rOpacity` (the content's) scales the colour and afterglow weights and gives the rest to the blur. Fully opaque glass,
the bounds pass and a layer fill the rectangle with the effective colour (`DrawGlass`'s colour path); otherwise
`BlurShapes` (Windows 7's blur: deviation 3, taps out to 7 pixels). Lines 44331-44333.

*Window backdrops* (`../../docs/accent-plan.md` §10): 19041's host backdrop brush (`CMilWindowBackdropBrushDuce`, or an
effect, mask or nine-grid brush over one: `HasWindowBackdrop`) passes `fWindow`; its blur is of what lies behind its
window or nearest visual with `VISUAL_SETWINDOWBACKGROUNDTREATMENT` (`0x1B3`, `CMilVisual::m_pBackgroundTreatment`).
`PreSubgraph`, entering a visual with `m_backdropFlags` set (not in the bounds pass) that either has a window
background treatment or is the outermost `TYPE_WINDOWNODE` of the current walk (`m_backdropStack.GetCount() ==
m_backdropBase`), pushes a `BackdropScope { pVisual, fCaptured }` onto `m_backdropStack`; when `!fTreated ||
m_pBackgroundTreatment->HasBackdropBlur()`, it first flushes the primitive batch and opens a capture layer on the
target (`BeginLayer(rcWorld, no clip, opacity 1, c_uWindowBackdropLayer)`, line 41905) before the visual's own effects.
`PostSubgraph` pops the scope when it matches `pVisual`, flushing and ending the capture layer if `fCaptured` (line
41906). `DrawBackdropBlur` inspects the top scope above `m_backdropBase`: if `fCaptured`, it sets
`m_contextState.m_fWindowBackdrop` around `BlurShapes` so the blur samples the innermost capture layer
(`CHwSurfaceRenderTarget::GetHwDestinationTexture`); if `!fCaptured` and the treatment is a `TYPE_COLORBRUSH`, it blends
the tint/glass colour over `CMilColorBrushDuce::m_color` directly. `DrawVisualTree` saves and restores `m_backdropBase`
across its walk (a walk into an intermediate has its own) and pops leftover scopes after a failed walk, whose capture
layers `EndFrame` drops with the rest.

**Transform parents** (`../../docs/dcomp-plan.md` §10, "D5c, the All apps letters"). Before its offset, a visual with a
transform parent pushes its correction (`CMilVisual::GetTransformParentCorrection` with the walker, `PushTransform`, line
41752); `PostSubgraph` pops it after the offset.

**3D.** A visual's offset with a z and its 3D transform are pushed projectively (`PushTransform3D`, lines 41201-41202;
`CBaseMatrixStack::PushProjective`). A visual whose plane the top sees in perspective (`IsTopProjective`) has its content
drawn by `RenderProjectedContent`: into an intermediate in its own plane, at about the pixel density it gets on the target
(`RenderContentToIntermediate`, scaled within 1/16 to 4 and at most 2048 a side), then as the plane's quadrilateral through
Windows 7's 3D mesh path, Flip3D's (`DrawProjectedBitmap`: `Begin3D`, the world as the mesh's, a projection from the
target to clip space, culling off), which divides by w for each pixel (lines 41203-41233). The context's 3D world,
view and projection matrices and cull mode are put back after: Windows 7's scenes (Flip3D, the window animations) start
from them (`CModelWalker` takes the world matrix, which Windows 7 leaves at the identity, as the scene's base). Its
children decide for themselves. `GetClippedWorldSpaceBounds`, `DrawVisual`'s bounds and `PushLayer`'s clip (`Matrix3D::ProjectShape`) take the
projection.

**Visual modes** (`CMilVisual.md`). A visual of multiply opacity pushes `m_rContentOpacity` (41241) and multiplies it by
its opacity, and draws no layer for its opacity (`PreSubgraph`'s and `PostSubgraph`'s layer alpha is 1); a DirectComposition
content draws at `GetContentOpacity()` (`CMilPrimitiveGroupDuce`, `CMilCompositionSurfaceBitmapDuce`). A visual whose back
face shows (`IsBackfaced`) with a hidden backface visibility draws no content.

**Filter effects** (D7d; `FilterEffects.md` has the whole design, `CMilFilterEffectDuce.md`,
`CFilterEffectRenderer.md`). `HasEffects` is true for a visual with a filter effect; `PreSubgraph` passes it to
`PushEffects(..., pFilter)`, which keeps it in the layer. `PushLayer` draws such a layer on an intermediate (never
`BeginLayer`) over `GetFilterEffectLayerRect`'s rectangle: what the effect's graph reads of the visual's drawing for the
pixels that show (`CMilFilterEffectDuce::GetContentNeeded`), within where it drew, at least one pixel (a graph that reads
none of it, a flood, still needs the layer's record). `PopEffects` has `RenderFilterEffect` evaluate the graph on the
layer (`CFilterEffectRenderer`) and draws its output in the layer's place, with the layer's clip and opacity; a graph
that cannot be drawn draws nothing, as 10240's.
- `GetFilterEffectSpace`: effect space is the target's pixels, its origin the visual's origin there in whole pixels (the
  matrix stack's translation; 10240 draws an effect under the identity, `CDrawingContext::FillEffect` 0x1800095E0); the
  visual's drawing (`CMilVisual::m_rcFilterInput`) in it through the matrix stack's top.
- `CreateIntermediate` (41481-41482): a new cleared intermediate of the target's format or the one asked for, for `RenderContentToIntermediate`,
  `FillMeshWithBitmapThroughMask` and the effect passes (`CFilterEffectRenderer`, a friend).
- D4's blur of weighted, shifted copies (`BlurLayerBitmap`, `DrawCopies`) and its fold of a chain into one blur and one
  colour transform are gone: the shaders draw every effect (`CHwFilterEffectShaders.md`). D4 scaled a blur's deviation
  by the world transform; 10240 does not (effect space is device pixels), nor does D7d.

**DirectComposition's sampling** (`../../docs/dcomp-plan.md` D7c). A primitive's `MilBitmapSampling` is its
interpolation mode, put in the render options for the fill (the bitmap brush's realization reads it there; the
context's mode is put back after), and its extend modes as the brush's wrap mode (`FillPrimitiveMesh`;
`FillShapeWithBitmapSampled`, line 41993, did it for shapes until D7c-edges). `GetInterpolationMode` is the render
options' (a visual's `VISUAL_SETRENDEROPTIONS`), which a primitive group's states give way to when it is
nearest-neighbour. `FillMeshWithBitmapThroughMask` samples its bitmap and its mask each as given.

**DirectComposition's primitive meshes** (`../../docs/dcomp-plan.md` D7c-edges, `PrimitiveMesh.md`).
- `GetWorldToDevice`: the matrix stack's top, the transform a primitive's mesh is built for (its half-pixel offsets);
  `ApplyRenderState` gives the target the same.
- `HasHardBorders`: whether the visual the walk is at has hard borders in force (`CMilVisual::HasHardBorders`), so that
  its primitives draw aliased; false outside a walk.
- `FillPrimitiveMesh` (42531-42535): a mesh filled with a bitmap at its vertices' texture coordinates (the scratch
  bitmap brush, `m_pBitmapBrush`, with the identity matrix in world space, the sampling's wrap mode, and its
  interpolation in the render options for the fill), through the given effects, or with a solid colour; either times
  the vertices' coverage, through the free `FillPrimitiveMesh` on the render target. A bounding context fills the
  mesh's world bounds as a rectangle (`DrawPath`).

**A surface through a mask** (`../../docs/dcomp-plan.md` §10, "Start's account picture"). `FillMeshWithBitmapThroughMask`
(41762-41767) draws a primitive group's primitive whose surface and mask both vary over it (`CMilPrimitiveGroupDuce.md`):
a mesh filled with one bitmap (with its effects) times a second bitmap's alpha, the second given as the same mesh at the
mask's texture coordinates. 10240's compositor samples both in one pass; Windows 7's pipeline samples one texture a
pass and its layers refuse an alpha mask (`CHwSurfaceRenderTarget::BeginLayerInternal`). So: the target pixels the mesh
covers (its bounds under the top transform, within the clip, out to whole pixels; at most 2048 a side, else nothing is
drawn) get a cleared intermediate (`CreateIntermediate`); the mesh is filled into it under the top transform moved by
the whole-pixel offset (the same place in the pixel grid, SourceOver); the mask's mesh, its coverage full
(`PrimitiveMesh::SetCoverageFull`), is drawn over it with SourceAlphaMultiply (`g_pBlendModes`' AlphaMask, ZERO and
SRC_ALPHA: each pixel times the mask's alpha, so the fill's edge coverage stays as it was; outside the mesh the
intermediate is clear already); the intermediate is drawn onto the target at that offset with the context's own render
options. The target, transform, clip and render options are as before after it. A bounding context fills the mesh
alone. (Until D7c-edges it took a rectangle and two bitmap matrices: `FillRectWithBitmapThroughMask`, line 41761 gone.)

**OpenDWM's heat map and redraw regions** (`../../docs/dcomp-plan.md` D7b; `CMilVisual.md`, "OpenDWM's options and
diagnostics"), as 10240's drawing context draws them.
- Heat map: `PreSubgraph` pushes a heat-mapped visual's colour on `m_heatMapColors` (`CWatermarkStack<D3DCOLORVALUE, 2, 2,
  2>`, 41903; 10240: `PreSubgraph` 0x180034000, on its composition's +1040) and `PostSubgraph` pops it.
  `GetHeatMapColor()` is the top colour, or NULL: a primitive group below draws each of its primitives but the clips' as a
  rectangle of it, its surfaces and masks left out (`CMilPrimitiveGroupDuce.md`; 10240: `CPrimitiveGroup::BuildHeatMap`
  0x18010C3CC). Its alpha applies, so heat maps that overlap add up. A walk that fails between a visual's
  `PreSubgraph` and `PostSubgraph` leaves no colour behind: `DrawVisualTree` pops the stack back to its count before the
  walk.
- Redraw regions: while `Render` walks the tree for a dirty rectangle of the frame (each `DrawVisualTree` of its dirty
  rectangles, or of the whole target), `m_prcRedrawRegionDirty` points at it; other walks (`DrawVisual`, intermediates)
  leave it NULL. Last in `PostSubgraph`, after the visual's own state is popped, a visual of redraw-region mode gets
  `DrawRedrawRegion` (41901-41904; 10240: `RedrawVisual` 0x1800F5304, from `PostSubgraph` 0x1800DC4F0): its bounds
  (`m_rcBounds`, its parent's space) under the top transform and within the clip (`GetClippedWorldSpaceBounds`), rounded out
  to whole pixels, within the dirty rectangle, filled with the frame's colour (`CComposition::CurrentRedrawRegionColor`:
  D2D's blue, yellow, green and purple at alpha 0.4, the next with each new frame), converted to scRGB
  (`Convert_MilColorF_sRGB_To_MilColorF_scRGB`), under an identity transform. What is not redrawn keeps the colour of
  the frame that last drew it. 10240 rounds in the space before its base matrix and fills each of its eight dirty
  rectangles in one walk; OpenDWM walks once per dirty rectangle and rounds in the target's pixels, the same for
  OpenDWM's base matrices (`BeginFrame`: the identity, or a display's rotation by quarter turns with a whole-pixel
  translation).

## Open questions
1. The `IsBounding()` pattern before and after the draw operations (`if (!IsBounding()) ApplyRenderState()` vs. the reverse): the pseudocode lines that call vt+0x70/vt+0x78 are partly stripped by Hex-Rays; confirm in the asm of DrawRectangle (0x7FF4E0D67A0) and DrawShape (0x7FF4E0CBF44).
2. `Initialize` runs through the CMilSlaveResource sub-object (obj+0x08). Confirm that no caller passes obj+0x00 (`this[k]` would then be off by 8). Address 0x7FF4E0E4D98.
3. The meaning of the render-parameter stacks at +0x290 + 32·index (`CWatermarkStack<MilVisualRenderParameter*,8,2,4>`): the index comes from the first DWORD of each 40-byte MilVisualRenderParameter. Name and the list of indices (0..N) need the group 3 owner (CMilVisual, FindRenderParameter). Addresses 0x7FF4E0BC0E8 (PreSubgraph), 0x7FF4E0BACA0.
4. `DrawBitmap`'s fourth argument is the occlusion id (read from obj+0x6B8) in DrawImage, but the name in the header is `int a5`; check whether the layer/effect paths use it as an interpolation mode elsewhere (0x7FF4E0C411C, 0x7FF4E11B000).
5. `CopyFrontToBackBuffer` / `CopyFrontToBackBufferHelper` call the target's vt+0x90 (DrawMesh2D slot) with four rectangles; this is a guess from the argument shape. Confirm the target slot used for copying (0x7FF4E0C6FB8, line 0x145D).
6. `DrawGlass` blur path: the loop that splits a glass shape into visible parallelograms (ComputeVisibleGlassRegion) has up to six pieces per shape; confirm the constant and the buffer size (0x7FF4E0C8EE0, lines 1900-2165 of the export).
7. `PushLayer`: the layer's offset is stored as two ints at layer+0x10/+0x14 and its render target at layer+0x28 (guess). Confirm the CLayer layout in the asm (0x7FF4E11D450).
8. The purpose of the float 1.4 at +0x9C and of +0xA0 (DWORD) is unknown (possibly sharpness/mip bias and an extra render option).
9. `DrawVisual` allocates a second CDrawingContext per visual; confirm whether it is cached or created per call (0x7FF4E112458).
10. The "device" object at +0x38 (CComposition+0x90): role unknown.

## Re-implementation (layer 9)
Authoritative over the first-pass text above where they differ.

- Bases: `IDrawingContext` (+0, 16 slots), `CMilSlaveResource` (+8), `IGraphIteratorSink` (+0x28). Size 0x6D0 (ours 0x720). `BitmapRenderOptions` at +0x40, `CContextState` at +0xA8, two `BrushContext`s (0xF0 each) at +0x430 and +0x520. `CLayer` is 0x48 bytes.
- `0x8898000A` means nothing to draw, `0x88982F04` an unbounded layer.
- `DrawPath` uses a tolerance of 0.001. The bounds in `PushEffects` and `CComposeTop::RenderWorker` are `GetTightBounds(rc, matrix, 0.0, false, true)`; the first-pass arguments were lost by LTCG. `BlurShapes` passes the realizer as the fill.
- The dirty-region mode needs a `Present` after `Render` before the next partial frame (`m_fNeedsFullRender`).
- A cached visual image draws only when the target is a desktop target (`TYPE_DESKTOPRENDERTARGET`).
- `g_fDirtyRegion_Enabled` starts at 1.

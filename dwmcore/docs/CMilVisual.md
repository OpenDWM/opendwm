# CMilVisual

**Base:** `CMilSlaveResource` (primary, at +0x00; refcount, vptr, notifier list, flags) · **Implements:** `IGraphNode` (secondary base at +0x20; `GetChildrenCount`, `GetChildAt`, `EnterNode`, `LeaveNode`, `CanEnterNode`) · **Size:** 0xE8 bytes (232) in the original (`CResourceFactory::Create`, type 0x12, `AllocClear(232)`, 0x7FF4E0E23F4 → `CMilVisual::CMilVisual(CComposition*)` at 0x7FF4E0E1AAC); 0x180 in ours, which adds OpenDWM's state at +0xE8 ("OpenDWM's layout", "OpenDWM's 3D transform and effect" and "OpenDWM's transform parent" below)
**Source:** export/classes/CMilVisual.c (47 functions). Related: `VisualCollection`-style children list (inline, +0x88), `TMilSlaveValue.md` (opacity is inline, not a resource), `CMilSlaveRenderData.md` (content), `CMilVisualGroupDuce.md`, `CWindowNode.md`.

## Purpose
`CMilVisual` is dwmcore's server-side visual: a node of the composition tree. udwm's `CVisual` (see `udwm/docs/CVisual.md`) mirrors each of its visuals into one of these (resource type 0x12). A visual carries:
- a parent link and an ordered list of children (`IGraphNode` walk),
- an offset (two floats), an opacity (double, default 1.0), a Z order, render options,
- up to three resource references: a colour transform (type 34), a transform (type 0x26 category, see Open question 2), a clip geometry (type 0x2B category), and
- its content, a `CMilSlaveRenderData` (type 0x15) that holds the render-instruction stream,
- a list of render parameters (`MilVisualRenderParameter`, 40 bytes each; contextualized opacity is type 2), and
- the list of `CMilVisualGroupDuce` objects (magnifier filter lists) that include it.

Life cycle: created by the factory (refcount 1, owned by the handle table; udwm `CVisual::Create` → `MilResource_CreateOrAddRefOnChannel`), attached with `INSERTCHILDAT` (opcode 36), detached with `REMOVECHILD` (35) / `REMOVEALLCHILDREN` (34), and destroyed when its handle is released (`CVisual::~CVisual` on the udwm side → `MilResource_ReleaseOnChannel`). The children list owns one reference to each child; the parent pointer is non-owning.

Invalidation: nothing is re-rendered directly by a command. Every setter that changes state calls `PropagateFlags`, which marks the visual and its ancestors dirty in the flag byte at +0x48 and notifies visual-tree listeners (the dependents list). The render walkers (`CDesktopManager`/`CComposition` frame loop, `CDrawingContext`, `COcclusionContext`) read those bits (see "Flags").

Threads: composition (render) thread only.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | `CMilVisual::vftable{for CMilSlaveResource}` (0x7FF4E176980) |
| +0x08 | `LONG` | m_cRef | `CMILCOMBase` refcount |
| +0x10 | `CPtrArrayBase` | m_dependents | visual-tree listeners (resources registered as dependents of this visual). `NotifyVisualTreeListeners` notifies all of them except the parent (`+0x80`). |
| +0x18 | `DWORD` | m_flags | base flags; bits 1-2 are the `EnterNode`/`LeaveNode` re-entrancy counter (see Methods) |
| +0x20 | `void*` | IGraphNode vptr | secondary vptr `CMilVisual::vftable{for IGraphNode}` (0x7FF4E17A448); the `IGraphNode` subobject starts here, so IGraphNode methods receive `this = visual + 0x20` |
| +0x28 | `CComposition*` | m_pComposition | set by the ctor (`a2`); used to reach `CMilScheduleManager` (+152) |
| +0x30 | `CMilScheduleRecord*` | m_pScheduleRecord | timer/schedule record; `Unschedule` is called on it in the dtor if non-null (set outside this class) |
| +0x38 | `MilRectF` (4 floats) | m_bounds | `left, top, right, bottom` (guess; never written in this class; `ProcessRemoveChild` reads it as the child's dirty rectangle) |
| +0x48 | `BYTE` | m_flags (dirty) | see "Flags" |
| +0x49 | `BYTE` | m_flags2 | bit1 colour-transform root, bit2 contextualized opacity present, bit3 render-for-capture (ctor sets it, so default is 1); bit0, bits 4-7 not used in this class |
| +0x4A | `BYTE` | m_backdropFlags | OpenDWM (padding in the original): `MilVisualBackdropFlags`, 0x01 the content draws its window's backdrop (`HasWindowBackdropContent`), 0x02 a child's content or subtree does; the pre-compute walk sets them as it sets the blur bits (`CPreComputeContext.md`, `../../docs/accent-plan.md` §10) |
| +0x4B | `bool` | m_fSpotLit | OpenDWM: drawn in a spot light (`Lighting.md`) |
| +0x4C | `DWORD` | m_renderOptions | bitfield, see "Constants" (written by `ProcessSetRenderOptions`) |
| +0x50 | | (unused here) | |
| +0x58 | `CMilSlaveResource*` | m_pColorTransformRes | colour transform resource (type 34), registered; see Open question 1 (not unregistered in the dtor) |
| +0x60 | `CMilSlaveResource*` | m_pTransformRes | transform resource (category type 0x26), registered |
| +0x68 | `CMilSlaveResource*` | m_pClipRes | clip geometry (category type 0x2B; `CMilGeometryDuce`), registered |
| +0x70 | `double` | m_opacity | init 1.0 (0x3FF0000000000000); written raw by `ProcessSetAlpha` |
| +0x78 | `CMilSlaveRenderData*` | m_pRenderData | content (type 0x15), registered; released in the dtor. Ours: `m_pContent`, render data or a primitive group ("OpenDWM's content") |
| +0x80 | `CMilVisual*` | m_pParent | non-owning parent link; set by `SetParent` |
| +0x88 | `CPtrArrayBase` | m_children | children (owned: each child holds one reference); `GetChildrenCount`/`GetChildAt` read it through the IGraphNode subobject at +0x68 |
| +0x90 | `float` | m_offsetX | init 0; written by `SetOffset` |
| +0x94 | `float` | m_offsetY | init 0 |
| +0x98 | `int` | m_zOrder | the occlusion order: init `0x80000000` (INT_MIN); `SetZ` (vtable +0x70) |
| +0xA0 | `DynArray<MilRectF,1>*` | m_pAdditionalDirtyRects | heap-allocated (pointer only, 0 when absent) list of up to 4 extra dirty rectangles added by removed children; freed when bit2 of the flag byte is set or after `CollectAdditionalDirtyRegion` |
| +0xA8 | `DynArrayImpl<0>` (0x20 bytes) | m_renderParams | `MilVisualRenderParameter` array: data `+0xA8`, inline `+0xB0`, cInline `+0xB8`, capacity `+0xBC`, count `+0xC0`; element size 0x28 |
| +0xC8 | `DynArrayImpl<0>` (0x20 bytes) | m_visualGroups | `CMilVisualGroupDuce*` array (8-byte elements): data `+0xC8`, cap `+0xDC`, count `+0xE0` |
| +0xE8 | | (end) | sizeof = 0xE8 in the original |
| +0xE8 | `MilVisualLayout` (0x2C bytes) | m_layout | OpenDWM's layout (below) |
| +0x118 | `CMilTransform3DDuce*` | m_pTransform3D | OpenDWM: a 3D transform `VISUAL_SETTRANSFORM` set (registered); `m_pTransform` is then NULL |
| +0x120 | `CMilSlaveResource*` | m_pEffect | OpenDWM: `VISUAL_SETEFFECT`'s effect group, 3D transform or filter effect (registered) |
| +0x128 | `MilVisualModes` (6 bytes) | m_modes | OpenDWM: the opacity, backface and transform modes, set and in force ("OpenDWM's visual modes") |
| +0x12E | BYTE | m_options | OpenDWM: `MilVisualOptions` ("OpenDWM's options and diagnostics") |
| +0x12F | `MilVisualBorderModes` (1 byte) | m_borderModes | OpenDWM: the border mode, set (low nibble; 0xF the parent's) and in force (high nibble) ("OpenDWM's visual modes") |
| +0x130 | `CMilVisual*` | m_pTransformParent | OpenDWM: the transform parent, no reference ("OpenDWM's transform parent") |
| +0x138 | `DynArray<CMilVisual*>*` | m_pTransformChildren | OpenDWM: the visuals whose transform parent this is, or NULL |
| +0x140 | `D3DCOLORVALUE` | m_heatMapColor | OpenDWM: `VISUAL_SETHEATMAPMODE`'s colour |
| +0x150 | `CMilRectF` | m_rcFilterInput | OpenDWM (D7d): the drawing of a visual with a filter effect and its children's, in its space, before the effect (`GetFilterBounds`) |
| +0x160 | `CMilNotifier` (0x10 bytes) | m_notifier | OpenDWM (D7e4): the application's callback id and its channel (`CMilNotifier.md`) |
| +0x170 | UINT | m_propertyChangeMask | OpenDWM (D7e4): bit n, the application hears of property n's changes |
| +0x178 | `CMilCompositionBrushDuce*` | m_pBackgroundTreatment | OpenDWM (`../../docs/accent-plan.md` §10): `VISUAL_SETWINDOWBACKGROUNDTREATMENT` (19041's `0x1B3`), registered; scopes descendant `TYPE_WINDOWBACKDROPBRUSH` draws to what lies under this visual |
| +0x180 | `CMilNode*` | m_pNode | OpenDWM: 19041's state of a visual (`CMilNode.md`: its kind, shadow, light lists, layer effect, source), made when a command first needs it (`GetMilNode`), or NULL; sizeof = 0x188 in ours |

Notes on the list layout: the two `DynArrayImpl` headers are embedded (`DynArrayImpl.md`), so the count of the visual-group list is at +0xE0 and the count of the render-parameter list at +0xC0. The ctor passes NULL inline buffers.

## Vtable
Primary vtable `CMilVisual::vftable{for CMilSlaveResource}` @ 0x7FF4E176980 (20 slots, ends at +0x98). Slots 0-8 are the `CMilSlaveResource` slots; slots 9-19 are CMilVisual's own virtuals. Some entries have folded names in `vtables.txt`; the table below uses the bodies.

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | (thunk) | `QueryInterface` (CMILCOMBase) |
| 1 | +0x08 | (thunk) | `AddRef` |
| 2 | +0x10 | (thunk) | `Release` |
| 3 | +0x18 | 0x7FF4E0F0BA0 | `vector deleting destructor` (`~CMilVisual`, then `Free` if flag bit0) |
| 4 | +0x20 | 0x7FF4E155628 | `ProcessSection` (base, `E_NOTIMPL`) |
| 5 | +0x28 | 0x7FF4E0B44A8 | base, returns 0 |
| 6 | +0x30 | 0x7FF4E0B5AB0 | `IsOfType(t)`: `t == 18` (0x12) |
| 7 | +0x38 | 0x7FF4E0B44CC | base no-op |
| 8 | +0x40 | 0x7FF4E0D72A0 | `OnChanged(flags)`: `PropagateFlags(this, 1, 1, 0)`, returns 0 (see Methods) |
| 9 | +0x48 | 0x7FF4E0E2330 | `ProcessSetContent(handles, cmd)` (opcode 33). Called through the vtable by the dispatcher (CComposition, `vt+0x48`). |
| 10 | +0x50 | 0x7FF4E0F1464 | `ProcessRemoveAllChildren(handles, cmd)` (opcode 34), `vt+0x50` |
| 11 | +0x58 | 0x7FF4E0F04C8 | `ProcessRemoveChild(handles, cmd)` (opcode 35), `vt+0x58` |
| 12 | +0x60 | 0x7FF4E0DB798 | `ProcessInsertChildAt(handles, cmd)` (opcode 36), `vt+0x60` |
| 13 | +0x68 | 0x7FF4E14DC58 | `ProcessSetColorTransform(handles, cmd)` (opcode 37), `vt+0x68` |
| 14 | +0x70 | 0x7FF4E0B7380 | `SetZ(int)` |
| 15 | +0x78 | 0x7FF4E0BAC90 | `IsRenderForCapture()` (bit3 of +0x49) |
| 16 | +0x80 | 0x7FF4E0D92F8 | `GetContentBounds(CContentBounder*, MilRectF*, bool*)`: `CContentBounder::GetContentBounds(…, content, …)` |
| 17 | +0x88 | 0x7FF4E0B890C | `CollectOcclusion(COcclusionContext*)` |
| 18 | +0x90 | 0x7FF4E0BEEEC | `RenderContent(CDrawingContext*)` |
| 19 | +0x98 | 0x7FF4E0B96B0 | `CollectAdditionalDirtyRegion(CDirtyRegion2*, matrix, interpolation, clip)` |

Other opcodes in the table below (30, 31, 32, 38, 39, 40, 41, 42, 28, 29) are dispatched directly (`CMilVisual::ProcessSetX(this, handles, cmd)` calls in CComposition), not through the vtable.

IGraphNode vtable `CMilVisual::vftable{for IGraphNode}` @ 0x7FF4E17A448 (secondary, at object +0x20; the PDB name `CWindowNode::vftable{for IGraphNode}` is the folded name):

| Slot | Method | Address |
|---|---|---|
| 0 | `GetChildrenCount()` | 0x7FF4E0B83B0 |
| 1 | `GetChildAt(UINT)` | 0x7FF4E0B8480 |
| 2 | `EnterNode()` | 0x7FF4E0B6488 |
| 3 | `LeaveNode()` | 0x7FF4E0B64B0 |
| 4 | `CanEnterNode()` | 0x7FF4E14DB70 |

## Flags
**Dirty byte at +0x48** (set by `PropagateFlags`). Derived from the code, the names are guesses from usage:
- bit0 (0x01): subtree-dirty. Set on a visual and propagated upward while the walk is in progress (`a2`).
- bit1 (0x02): changed-below (propagation marker). Set on ancestors when `a3 || a4`; stops further upward walks once set.
- bit2 (0x04): this visual's own geometry/transform changed (`a3`). Accumulates. When set, the additional-dirty-rectangle list at +0xA0 is freed and `ProcessRemoveChild` skips adding the child's rectangle.
- bit4 (0x10): render content changed (`a4`). Accumulates.
- bits 5 and 6 (0x20, 0x40): read by `ProcessRemoveChild` on the parent (effect present → inflate the child's dirty rectangle by 7 pixels). Nothing in this class sets them (Open question 4).

**Byte at +0x49**: bit1 (0x02) colour-transform root, bit2 (0x04) contextualized opacity present, bit3 (0x08) render-for-capture (default 1).

## Methods

### 0x7FF4E0E1AAC `CMilVisual::CMilVisual(CComposition *comp)` (ctor)
1. `CMILCOMBase::CMILCOMBase`; `+0x10 = 0`, `+0x18 = 0`; primary vptr; IGraphNode vptr at +0x20; `+0x88 = 0` (children list empty).
2. `DynArrayImpl<0>` constructors (inline NULL, cInline 0) on +0xA8 and +0xC8.
3. `+0x30 = 0`; `+0x49`: clear bit1, set bit3 (`|= 8`); `+0x70 = 1.0`; `+0x28 = comp`; `+0x98 = 0x80000000`.
(Other fields are left as the factory's zeroing, which is `AllocClear`.)

### 0x7FF4E0F0D20 `~CMilVisual()` (vector deleting dtor at +0x18 calls it)
1. Sets the primary vptr and the IGraphNode vptr.
2. `UnregisterVisualGroups()` (for each group in +0xC8, `CMilVisualGroupDuce::RemoveVisual(group, this)`).
3. `RemoveAllChildren()`.
4. `UnRegisterNotifierInternal` for render data (+0x78, sets it to NULL), transform (+0x60), clip (+0x68). **The colour transform (+0x58) is not unregistered** (Open question 1).
5. Frees the additional-dirty-rect array (+0xA0) if present (`~DynArrayImpl<1>` + `Free`).
6. If `+0x30` (schedule record) is non-null: `CMilScheduleManager::Unschedule(comp + 152, &m_pScheduleRecord)`.
7. `~DynArrayImpl` on +0xC8 and +0xA8; `CPtrArrayBase::Clear(+0x88)`; `CMilSlaveResource::~CMilSlaveResource`.

### 0x7FF4E0B4250 `NotifyVisualTreeListeners()` (private)
For each entry `d` of `m_dependents` (+0x10): if `d != m_pParent` (+0x80): `CMilSlaveResource::NotifyOnChanged(d, 0)`.

### 0x7FF4E0B42A0 `static PropagateFlags(CMilVisual *v, int a2, int a3, int a4)`
`a2` = "subtree dirty", `a3` = "geometry changed", `a4` = "content changed" (callers: `OnChanged` passes `(1,1,0)`; `SetOffset`/`SetClip`/`SetTransform`/`SetContent` pass `(1,1,0)`; `SetColorTransform`/`SetAlpha`/`ProcessSetRenderOptions` pass `(0,1,0)`; `ProcessInsertChildAt` passes `(1,0,0)` on the parent and `(0,1,0)` on the child; `AddAdditionalDirtyRects` passes `(0,0,1)` (append) or `(0,1,0)` (overflow)).
1. `v->NotifyVisualTreeListeners()`.
2. Walk the ancestors `p = v->m_pParent`, `p = p->m_pParent`, ... while `p != NULL`:
   ```
   if (!a2 || (p.bit0)) {          // ancestor already subtree-dirty, or no subtree request
       if (!(a3 || a4)) break;      // nothing to propagate
       if (p.bit1) break;           // already marked: stop
   }
   p.bit0 = a2 || p.bit0;           // (equivalent to the pseudocode's LABEL_32 logic)
   p.bit1 = p.bit1 || (a3 || a4);
   p->NotifyVisualTreeListeners();
   ```
   (The pseudocode's `goto LABEL_32` / `v13` juggling reduces to the two assignments above.)
3. On `v` itself: `bit0 := bit0 || a2`; `bit2 := bit2 || a3`; `bit4 := bit4 || a4`. If the new bit2 is set, free the additional-dirty list (+0xA0).

### 0x7FF4E0B43F4 `GetParent()`, 0x7FF4E0DB680 `SetParent(p)`
`GetParent` returns `+0x80`; `SetParent` stores `+0x80` (no reference).

### 0x7FF4E0B5AB0 `IsOfType(t)` / 0x7FF4E0B6488 `EnterNode` / 0x7FF4E0B64B0 `LeaveNode` / 0x7FF4E14DB70 `CanEnterNode`
- `IsOfType(t)`: `t == 18`.
- `EnterNode` (IGraphNode subobject, `this = visual+0x20`): increments the counter in bits 1-2 of `visual.flags` (mod 4) and returns `counter == 1` (true for the outermost entry).
- `LeaveNode`: decrements it (mod 4).
- `CanEnterNode`: `(flags & 6) == 0`, i.e. nobody is inside this node.
A tree walk therefore visits a visual once per entry even if the tree has cycles (same guard as `NotifyOnChanged`).

### 0x7FF4E0B83B0 `GetChildrenCount()`, 0x7FF4E0B8480 `GetChildAt(i)`
Count is the tagged-word count of `+0x88`. `GetChildAt(i)`: `c = m_children[i]` (NULL if `i >= count`), returns `c + 0x20` (the child's IGraphNode subobject), or NULL.

### 0x7FF4E0B7380 `SetZ(int z)`: `+0x98 = z`. No propagation.

### 0x7FF4E0BAC90 `IsRenderForCapture()`: returns bit3 of +0x49.

### 0x7FF4E0D92F8 `GetContentBounds(bounder, out, bool *)` (slot 16)
Returns `CContentBounder::GetContentBounds(bounder, m_pRenderData, out, flag)`. Content bounds are the render data's bounds only (children are not included here).
Ours: a primitive group's are its bounds rectangle (`CMilPrimitiveGroupDuce::GetBounds`), with the flag false; see "OpenDWM's content".

### 0x7FF4E0B890C `CollectOcclusion(COcclusionContext *ctx)` (slot 17)
If `m_pRenderData` is set and `m_pRenderData->IsOfType(21)` (vtable +0x30, render data type 0x15): `hr = CMilSlaveRenderData::Draw(rd, ctx + 8)`; on failure `DoStackCapture(hr, 0x43C)`. Returns `hr` (0 when there is no content).

### 0x7FF4E0BEEEC `RenderContent(CDrawingContext *ctx)` (slot 18)
If `m_pRenderData` is set: `hr = CMilSlaveRenderData::Draw(rd, ctx)`; on failure `DoStackCapture(hr, 0x456)`. Returns `hr`. (Children are not drawn here; the walker recurses.)
Ours: a primitive group draws through `CMilPrimitiveGroupDuce::Draw(ctx)`, under the same line. `CollectOcclusion` still takes render data only: a group adds no occluders. A composition brush with a backdrop blur (`HasBackdropBlur`) is counted as glass, the visual's size (`COcclusionContext::CollectGlassRectangle`, line 41908).

### 0x7FF4E0B96B0 `CollectAdditionalDirtyRegion(region, matrix, interp, clip)` (slot 19)
For each rectangle `r` in the additional-dirty list (+0xA0): `Transform2DBoundsConservative(matrix, r)`; if `clip` non-NULL intersect with it; `hr = CDirtyRegion2::Add(region, this, rect)`; on failure `DoStackCapture(hr, 0x40A)` and stop. Afterwards the list is freed (dtor of the DynArray, `Free`, `+0xA0 = 0`). Returns the last `hr` (0 when the list is empty).

### 0x7FF4E0D72A0 `OnChanged(flags)` (slot 8)
`PropagateFlags(this, 1, 1, 0)`; returns 0. Returning 0 stops `NotifyOnChanged` from recursing into this visual's own dependents (the walk is done by `PropagateFlags`).

### 0x7FF4E0E2110 `ProcessSetOffset(handles, cmd)` (opcode 28)
`x = (float)*(double*)(cmd+8)`; `y = (float)*(double*)(cmd+16)`; `SetOffset(x, y)`; return 0.
`SetOffset(x, y)`: if `x != +0x90 || y != +0x94` (exact float compare; a NaN always differs, `ucomiss`/`jp`): store both
and `PropagateFlags(this, 1, 1, 0)`.

Ours takes OpenDWM's extended command, with z at `cmd+24`, and keeps the offset in the layout ("OpenDWM's layout"):
`SetOffset(x, y, z)` stores it when x, y or z changed, then recomputes +0x90/+0x94, which propagates as above when they
changed; a change of z alone propagates too (10240's `CVisual::SetOffset` 0x18002B434). Without a relative offset
+0x90/+0x94 are x and y, so a Windows 7 sender (z = 0) sees the original's behaviour (`Diff_VisualSetOffsetExtended`).

## OpenDWM's content
Not in the original (`../../docs/dcomp-plan.md` D2d, D2e). `+0x78` is a `CMilSlaveResource*`: render data (0x15), a
primitive group (0x4F05, `CMilPrimitiveGroupDuce`) or a composition-surface bitmap (0x4F06,
`CMilCompositionSurfaceBitmapDuce`, drawn at its buffer's size), as 10240's `CVisual::ProcessSetContent` (0x18002C220)
takes any content (its abstract type 73). `ProcessSetContent` looks the handle up as render data, then as OpenDWM's
abstract DComp content (0x4F07, which both answer; line 591 when it is neither); the dispatcher's row names both
(`optType2`). `GetContentBounds`, `CollectOcclusion` and `RenderContent` test
the type. A group's changes reach the visual as any content's do (`OnChanged`).

## OpenDWM's 3D transform and effect (+0x118)
Not in the original (`../../docs/dcomp-plan.md` D2c, D4). `ProcessSetTransform` (opcode 29) takes a 3D transform
(0x0E) as well as a 2D one (38), as 10240's does: the dispatcher's row names both (`optType2`). A 2D transform goes to
`m_pTransform` by the original's path; a 3D one to `m_pTransform3D` (registered; OpenDWM's lines 40111-40112), which
clears the other. `ProcessSetEffect` (OpenDWM's 0x4F07) sets `m_pEffect`, an effect group (0x4F03), a 3D transform or a
filter effect (0x4F0A), which it checks itself (10240's abstract `CEffect`; lines 40121-40123).

The walkers (`CDrawingContext`, `COcclusionContext`, `CPreComputeContext`) read a visual's transform as 10240's
`CVisual::CalcEffectiveTransform` (0x18002B870) composes it: the point, then the effect's 3D transform, the visual's
transform, the offset with its z, the parent's (row vectors). The drawing and pre-compute walks push the offset, the
visual's transform, its clip, then the effect's 3D transform (lines 41753, 41754): the clip is not turned with the effect,
as Windows' DWM draws it (10240 and 19045; dcompsuite's `t3d.clip`).
- `HasTransform`: `m_pTransform` or `HasTransform3D` (`m_pTransform3D` or an effect transform); `HasOffset`: x, y or z.
- `GetEffectTransform3D(CMILMatrix*)`: the effect's 3D transform (`GetEffectTransform`: the effect when it is a 3D or 2D
  transform, an effect group's transform, none for a filter effect), without its depth (times diag(1, 1, 0, 1)) unless
  the transform mode in force keeps it (10240's default flattens; line 41101); `GetOwnTransform3D`: `m_pTransform` or
  `m_pTransform3D` (41102, 41103); `GetTransform3D`: the first times the second.
- `GetOffset3D(CMILMatrix*)`: the translation by x, y and the layout's z.
- `GetRenderOpacity`: `m_alpha`, times the effect group's `GetOpacity` when the effect is a group.

The matrix stack keeps the 4x4 products (`CBaseMatrixStack::PushProjective`, `Matrix3D.h`). A Windows 7 visual has none
of these: the walkers push its `m_pTransform` and offset by the original's paths, and read `m_alpha`.
`CSlaveOffScreenRenderTarget` sets a root's `m_pTransform3D` and z aside while it replaces its transform.

## OpenDWM's visual modes (+0x128)
Not in the original (`../../docs/dcomp-plan.md` D4): 10240's `VISUAL_SETRENDEROPTIONS` (0x2F), taken as OpenDWM's
`VISUAL_SETMODES` (0x4F1E), and `VISUAL_SETMODESTODEFAULT` (0x3C, ours 0x4F1F).
- `ProcessSetModes` (10240's `CVisual::ProcessSetRenderOptions` 0x18002C0C0): the interpolation mode goes into Windows
  7's render-option word (flag 0x10, bits 9-11) and the composite mode too (flag 0x20, bits 12-15: destination invert and
  min blend are OpenDWM's compositing modes 9 and 10, drawn with 10240's blend states 21 and 22; `CompositingModeOf`); a
  mode without its flag clears its bits, and so does composite mode 5, which the kernel sends for
  `DCOMPOSITION_COMPOSITE_MODE_INHERIT` (win32kbase `CVisualMarshaler::SetIntegerProperty` 0x1C0022770) and 10240's
  `PushRenderOptionsInternal` skips: the parent's stays in force. The opacity, backface and transform modes go to `m_modes` (`MilVisualModes`: each as set, or
  `c_inheritMode` 0xFF without its flag). The border mode (flag 0x40, `borderMode` at +0x20; D7c-edges) goes to
  `m_borderModes`: soft for 0, hard for any other value, the parent's without the flag or for 0xFFFFFFFF, as 10240's
  `CDrawingContext::PushRenderOptionsInternal` (0x180040380) takes it. `PropagateFlags(1, 1, 0)`.
- `ProcessSetModesToDefault` (0x180003FDC): linear interpolation, source over, layer opacity, hard borders (10240 writes
  the border flag with 1: its `CVisual` +204); a backface visibility the visual set is visible again; the transform mode
  stays. The kernel sends it for host visuals (`CHostVisualMarshaler::EmitUpdateCommands`; 12 to 15 a session on the d1-d3
  tapes); XAML's roots set soft (the tapes' four `VISUAL_SETRENDEROPTIONS` with flag 0x40 all carry 0).
- `UpdateEffectiveModes` (the pre-compute walk's `PreSubgraph`): each mode in force, the visual's or the parent's (0
  above the root: layer, visible, flatten; the border mode hard), as 10240 keeps its transform mode in force on the visual
  (CVisual +100); 10240 pushes the border mode on its drawing context instead (+248), which
  `CDrawingContext::BeginFrame` (0x18003ED40) sets to 1 (hard) every frame: a tree that sets no border mode draws aliased
  edges (dcompsuite's `border.default` on the VM, 2026-12-05). A new visual's mode in force is hard too.
- `HasHardBorders`: the border mode in force is hard: the primitives of the visual's content draw aliased
  (`CDrawingContext::HasHardBorders`, `PrimitiveMesh.md`).
- `IsBackfaced` (10240's `CVisual::IsBackfaced` 0x1801048AC): the effect's 3D transform does not face the viewer.

The drawing walk (`CDrawingContext.md`): a visual of multiply opacity has no layer for its opacity; its contents draw at
the opacity of the multiply-opacity visuals above them (`GetContentOpacity`). A hidden back face draws no content.

## OpenDWM's transform parent (+0x130)
Not in the original (`../../docs/dcomp-plan.md` §10, "D5c, the All apps letters"; 19041 `CVisual::ProcessSetTransformParent`
0x1800D5650 and `CTransformParentPreComputeHelper`): 10240's `VISUAL_SETTRANSFORMPARENT` (0x2C) and 19041's (0x1B1, with
`CVisualReferenceController` and byte +12 `fAllowNonAncestor`), ours 0x4F28 (`ProcessSetTransformParent`, 16 bytes). The
visual is placed in its transform parent's world space while keeping its tree parent's clip, opacity, and z-order:
- When `fAllowNonAncestor` is 0 (10240, or 19041 byte +12 == 0), the transform parent must be an ancestor of the visual on
  the walked path (Start's All apps sticky headers).
- When `fAllowNonAncestor` is non-zero (19041 byte +12 != 0), the transform parent may be any visual in the same tree
  (XAML popups and Settings dropdown menus tracking a scroll container in a sibling subtree).
- `ProcessSetTransformParent`: keeps a registered notifier on a `CMilVisualReferenceControllerDuce` in `m_pTransformLinks`
  (19041 typically sends `0x1B1` in the same batch before `0x200` populates the controller's visual); `OnChanged` syncs
  `m_pTransformParent` whenever the controller updates. The controller holds only a weak link to its target visual (cleared
  in `~CMilVisual`) to prevent reference cycles.
- `SetTransformParent`: `m_pTransformParent` holds no reference; the target lists the visual in `m_pTransformLinks->transformChildren`
  and `CComposition::m_transformParentVisuals` lists every visual with an active transform parent so `CPreComputeContext::PreCompute`
  marks it dirty whenever a visual on its transform parent's chain moves.
- `GetTransformParentCorrection(pWalker, &m)`: finds the lowest common ancestor of `m_pParent` and `m_pTransformParent`
  along their effective-parent chains and returns `M_to * M_from^-1` (reducing to `M_from^-1` for ancestor transform
  parents). Returns false for cycles, orphans, ancestor-only parents not on the walk path, intermediate filter/projective
  transforms, or non-invertible chains.
- Its bounds in its parent's space depend on its transform parent's chain, which may change without it:
  `ConvertInnerToOuterBounds` makes them infinite (unless empty), and the ancestors' clips bound them. The occlusion walk
  collects nothing under it.

## OpenDWM's filter effect and content invalidation
Not in the original (`../../docs/dcomp-plan.md` D4, D7d; `FilterEffects.md`). `GetFilterEffect`: `m_pEffect` when it is
a filter effect (`CMilFilterEffectDuce.md`). `GetLocalToRoot`: the visual's space to its tree root's, each visual's
transform (`GetTransform3D`) then offset (`GetOffset3D`) on the way up, as the walkers compose them; false under a
perspective. `GetFilterBounds(prc)`: the pre-compute walk's inner bounds (the visual's drawing and its children's) are
kept in `m_rcFilterInput`, then become the bounds of the effect's output in the visual's space: through
`GetLocalToRoot` into effect space (the root's space standing for the target's, its origin the visual's origin in whole
pixels), `CMilFilterEffectDuce::GetBounds`, and back through the inverse (infinite when the output is, a flood; empty
when the graph cannot be drawn; unchanged under a perspective, guess). The walks draw it on the visual's layer
(`CDrawingContext.md`), take these bounds and redraw the visual whole when anything under it changes if its effect
spreads pixels (`CMilFilterEffectDuce::SpreadsPixels`; `CPreComputeContext.md`), and let nothing under it occlude
(`COcclusionContext.md`).

`InvalidateContentRect(pContent, rc)` (static): part of a content changed (a primitive group's dirty rectangles, a
composition surface's dirty region). Each visual that shows it (`m_pContent`) gets rc, in its own space, as an additional
dirty rectangle (`AddAdditionalDirtyRects`: past four the visual redraws whole); every other dependent is told of a
change (`NotifyOnChanged`). 10240 keeps the region on the content for its visuals to read.

## OpenDWM's layout (+0xE8)
Not in the original: 10240's visual layout, which DirectComposition clients set (`../../docs/dcomp-plan.md` §8 5a, D2a).
10240's `CVisual` keeps it at +104..+152 and computes it in `ComputeLayoutSize` (0x180028430); ours keeps it in
`MilVisualLayout` and computes it eagerly (`UpdateLayout`).

| Offset | Field | Set by |
|---|---|---|
| +0xE8 | `offsetX`, `offsetY`, `offsetZ` | `VISUAL_SETOFFSET` (28): the visual's offset |
| +0xF4 | `relativeOffsetX`, `relativeOffsetY` | `VISUAL_SETRELATIVEOFFSET` (0x4F01): fractions of the parent's layout size |
| +0xFC | `width`, `height` | `VISUAL_SETSIZE` (0x4F00) |
| +0x104 | `relativeWidth`, `relativeHeight` | `VISUAL_SETRELATIVESIZE` (0x4F02): fractions of the parent's layout size |
| +0x10C | `layoutWidth`, `layoutHeight` | computed: size + relative size × the parent's layout size; a negative value becomes 0 (a NaN stays) |

- The offset the walkers apply, +0x90/+0x94, is offset + relative offset × the parent's layout size (10240's effective
  offset, `GetEffectiveOffset` 0x1800DD43C). Without a parent the parent's layout size is 0.
- `UpdateLayoutOffset` recomputes +0x90/+0x94 and calls `PropagateFlags(this, 1, 1, 0)` when they changed.
  `UpdateLayoutSize` recomputes the layout size; when it changed, `PropagateFlags(this, 1, 1, 0)` (content may be laid
  out by it) and every child's `UpdateLayout`. `InsertChildAt`, `RemoveChild` and `RemoveAllChildren` call the child's
  `UpdateLayout` after its parent changed.
- Everything starts at 0. Windows 7's senders set only the offset (z = 0), so their visuals render as in the
  original.

### 0x7FF4E0E2258 `ProcessSetRenderOptions(handles, cmd)` (opcode 32)
`VisualRenderOptions` is read from `cmd+8` as five DWORDs (see Constants). The flag word +0x4C is updated by bit ranges: bits 0-6 from `cmd+8` (low 7 bits), bits 9-11 from `cmd+12` (3 bits, shifted left 9), bits 12-15 from `cmd+16` (4 bits, shifted left 12), bits 7-8 from `cmd+20` (2 bits, shifted left 7). Then `PropagateFlags(this, 0, 1, 0)`; return 0. (`cmd+24` is not read.)

### 0x7FF4E0E2330 `ProcessSetContent(handles, cmd)` (opcode 33, slot 9)
`h = cmd+8`. If `h != 0`: `rd = GetResource(handles, h, 21)` (type 0x15); if NULL: `hr = 0x88980403`, `DoStackCapture(hr, 591)`, return `hr`. Else `rd = NULL`. Then `SetContent(this, rd)`; on failure `DoStackCapture(hr, 595)`.

### 0x7FF4E0E2380 `SetContent(rd)`
If `rd != m_pRenderData`: `hr = RegisterNotifier(this, rd)` (this depends on `rd`; `rd` gets an AddRef); failure → `DoStackCapture(hr, 0xE1)`. Success: `UnRegisterNotifierInternal(this, old)` (Release old), store `rd`, `PropagateFlags(this, 1, 1, 0)`.

### 0x7FF4E0F1464 `ProcessRemoveAllChildren(handles, cmd)` (opcode 34, slot 10)
`RemoveAllChildren()`; `PropagateFlags(this, 1, 1, 0)`; return 0.
### 0x7FF4E0F0DDC `RemoveAllChildren()`
For each child `c` (count from `+0x88`): `c->SetParent(NULL)`; `c->Release()` (vtable +0x10). Then `CPtrArrayBase::Clear(+0x88)`.

### 0x7FF4E0F04C8 `ProcessRemoveChild(handles, cmd)` (opcode 35, slot 11)
1. `c = GetResource(handles, cmd+8, 18)` (type 0x12); NULL → `0x88980403`, line 629.
2. If `(this.flags & 4) == 0` (no full-change pending on the parent): take the child's bounds `r = c.m_bounds` (`+0x38`). If `r.right > r.left && r.bottom > r.top` (non-empty) and `(this.flags & 0x60) != 0`: inflate by 7 (`ceilf(6.9) = 7`): `left -= 7, top -= 7, right += 7, bottom += 7`. Then `AddAdditionalDirtyRects(this, r)`; failure → line 683.
3. `RemoveChild(this, c)`; failure → line 689.
4. `PropagateFlags(this, 1, 0, 0)`; return 0.

Ours: steps 2-4 are `RemoveChildAndInvalidate(c)`, which OpenDWM's `INSERTCHILDAT` reuses. **OpenDWM's REMOVECHILD of a
visual that is not a child does nothing** and succeeds, as 10240's `CVisual::RemoveChild` (0x18002B204) does; the
original adds its rectangle, then fails at line 299 (`RemoveChild`). The DirectComposition stream sends such removals.

### 0x7FF4E0F0618 `RemoveChild(c)`
`CPtrArrayBase::Remove(+0x88, c)`. If removed: `c->SetParent(NULL)` and `c->Release()`. Not found → `E_INVALIDARG` (0x80070057), line 0x12B.

### 0x7FF4E0F0660 `AddAdditionalDirtyRects(const MilRectF *r)`
Ignored unless `r.right > r.left && r.bottom > r.top`. Creates the list (`g_pProcessHeap->Alloc(32)` then `DynArrayImpl<0>` ctor) on demand; failure → `E_OUTOFMEMORY` (line 726). If the list already has 4 entries: free it (`+0xA0 = 0`) and `PropagateFlags(this, 0, 1, 0)` (overflow means "redraw everything"). Else append (16-byte element: `left, top, right, bottom`), `PropagateFlags(this, 0, 0, 1)`. Append overflow → `E_INVALIDARG`/`0x80070216` path (lines 176/187/744 in the pseudocode; treat as errors).

### 0x7FF4E0F0CE0 `UnregisterVisualGroups()`
For each group pointer in `+0xC8` (count `+0xE0`): `CMilVisualGroupDuce::RemoveVisual(group, this)`.
### 0x7FF4E14DE74 `RegisterVisualGroup(g)` / 0x7FF4E14DF24 `UnregisterVisualGroup(g)`
Raw pointer list `+0xC8` (no AddRef). `Register`: if not present, append (`AddMultipleAndSet` on overflow, line 0x48B on error path). `Unregister`: remove by shifting; always returns 0.

### 0x7FF4E0DB798 `ProcessInsertChildAt(handles, cmd)` (opcode 36, slot 12)
`child = GetResource(handles, cmd+8, 18)` (NULL → `0x88980403`, line 780); `index = cmd+12`. `InsertChildAt(this, child, index)` (failure → line 783). Then `PropagateFlags(this, 1, 0, 0)` and `PropagateFlags(child, 0, 1, 0)`; return 0.

**OpenDWM's INSERTCHILDAT moves a child that has another parent**: the old parent's `RemoveChildAndInvalidate(child)`
first (failure: OpenDWM's line 40101), as 10240's `CVisual::InsertChildAt` (0x18002AF60) does. The original fails it in
`InsertChildAt` (line 274). A child of this visual still fails there, as in both originals. PORT10: a window node's index
goes through `CWindowNode::GetChildIndex`, which keeps its DirectComposition targets out of its clients' indices.
### 0x7FF4E0DB830 `InsertChildAt(parent, child, index)`
If `child->m_pParent != NULL` → `E_INVALIDARG` (line 274). Else `CPtrArrayBase::InsertAt(+0x88, child, index)` (failure → line 277). On success `child->AddRef()` and `child->SetParent(parent)`.

### 0x7FF4E14DC58 `ProcessSetColorTransform(handles, cmd)` (opcode 37, slot 13)
`h = cmd+8`; `ct = GetResource(h, 34)` if `h != 0` (NULL → `0x88980403`, line 811). If `ct != m_pColorTransformRes`: `RegisterNotifier(this, ct)` (failure → line 818), `UnRegisterNotifierInternal(this, old)`, store, `PropagateFlags(this, 0, 1, 0)`.

### 0x7FF4E10BB9C `ProcessSetAlpha(handles, cmd)` (opcode 31)
`m_opacity = *(double*)(cmd+8)`; `PropagateFlags(this, 0, 1, 0)`; return 0.

### 0x7FF4E10F060 `ProcessSetTransform(handles, cmd)` (opcode 29)
`h = cmd+8`; if non-zero: `t = GetResource(h, 38)` (category 0x26; NULL → `0x88980403`, line 447). If `t != m_pTransformRes`: `RegisterNotifier(this, t)` (failure → line 454), `UnRegisterNotifierInternal(old)`, store, `PropagateFlags(this, 1, 1, 0)`.

### 0x7FF4E14DB80 `ProcessSetClip(handles, cmd)` (opcode 30) / 0x7FF4E14DBE0 `SetClip(g)`
`g = GetResource(h, 43)` (category 0x2B; NULL → `0x88980403`, line 504). `SetClip(g)`: if `g != m_pClipRes`: register (failure → line 0x20C), unregister old, store, `PropagateFlags(this, 1, 1, 0)`. Errors line 508 on the outer path.

### 0x7FF4E1021E4 `ProcessSetColorTransformRoot(handles, cmd)` (opcode 41)
`bit1 of +0x49 = (cmd+8 != 0)`. No propagation.

### 0x7FF4E116A58 `ProcessSetRenderForCapture(handles, cmd)` (opcode 42): `bit3 of +0x49 = (cmd+8 != 0)`. No propagation.
### 0x7FF4E116AC4 `ProcessSetContextualizedOpacity(handles, cmd)` (opcode 40): `bit2 of +0x49 = (cmd+8 != 0)`. No propagation.

### 0x7FF4E116958 `ProcessAddRenderParameter(handles, cmd)` (opcode 38)
Element payload = `cmd+8`, 0x28 bytes (`MilVisualRenderParameter`). If an element with the same type (`FindRenderParameter(type)` at element +0) exists: overwrite it. Else append (`DynArrayImpl` overflow → `AddMultipleAndSet`). Failure of the append: `DoStackCapture(hr, 0x35D)`; a count overflow gives `0x80070216` (line 176 in the pseudocode, `DoStackCapture(hr, 187)` for the allocation path). No `PropagateFlags`.
### 0x7FF4E14DD00 `AddRenderParameter(const MilVisualRenderParameter *p)`: same as above, reading `p` (40 bytes, type at +0). Error line 0x381.
### 0x7FF4E1169E8 `FindRenderParameter(type, uint *index)`: linear search of the array for element type == `type`; returns the element and its index.
### 0x7FF4E14DDD0 `ProcessRemoveRenderParameter(handles, cmd)` (opcode 39)
Find `cmd+8` type; if found `DynArray::RemoveAt(index)`; returns 0. **Not found: returns 1** (positive, not an error). No propagation. Error line 0x3A2.
### 0x7FF4E14DE24 `RemoveRenderParameter(p)`: same, keyed by `p->type`; not found → 1; removal error line 0x3C1.

### 0x7FF4E0E1AAC / 0x7FF4E0B5AB0 ... (see above)

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: an animation's value (`CMilAnimationDuce.md`), 10240's `CVisual::SetProperty`
(0x1801050B0) for a float: offset x, y, z (0-2, `SetOffset` with the other two kept), size (20-21), opacity (22,
`SetOpacity`: `m_alpha`, propagated as `VISUAL_SETALPHA` is; 10240's `SetOpacity` 0x180105068), relative offset (26-27)
and relative size (28-29). Another id: `E_INVALIDARG` (trace 40941).

D7e1 (`MilProperties.md`): `SetProperty(property, valueType, pValue)` takes a float as above, the offset (24) as a
vector3 (`SetOffset`) and the size (25) as a vector2 (`SetSize`); another id or type: `E_INVALIDARG` (40942).
`GetSourcePropertyValue` gives the opacity (22, `m_alpha` as a float), the offset (24) and the size (25); another id:
40943.

## OpenDWM: property-change notifications (`../../docs/dcomp-plan.md` D7e4)
10240's visual is a `CPropertyChangeResource`, a notification resource: `IsOfType` also answers 0x4F25
(`TYPE_NOTIFICATIONRESOURCE`). `ProcessSetCallbackId` (`NOTIFICATIONRESOURCE_SETCALLBACKID`, 10240's
`CNotificationResource::ProcessSetCallbackId` 0x180111AA8) sets `m_notifier`; `ProcessSetPropertyChangeMask`
(`VISUAL_SETPROPERTYCHANGEMASK`, 10240's inline handler: `CPropertyChangeResource` +48) sets `m_propertyChangeMask`.
When `SetOffset` changes the offset, or `SetSize` the size, and the application has a callback with that property's
bit (10240's `ShouldNotify` 0x1800839B8), it hears `MilMessageClass::PropertyChange {callbackId, property, valueType,
floats}`: the offset (24) as a vector3 (`NotifyVector3PropertyChanged` 0x1800839DC), the size (25) as a vector2
(`NotifyVector2PropertyChanged` 0x180083A0C), whatever set them (a command, an animation, an expression).

## OpenDWM's options and diagnostics (`../../docs/dcomp-plan.md` D7b)
10240's visual commands of `VISUAL_SETOPTIONS`, `VISUAL_SETOPACITY` and dcomp's `IDCompositionVisualDebug`, kept in
`m_options` (+0x12E, `MilVisualOptions`) and `m_heatMapColor` (+0x140):

| Bit | Name | Set by | 10240 |
|---|---|---|---|
| 0x01 | `TransparentForInput` | `VISUAL_SETOPTIONS` +0x08 | +90 bit 0x04: the compositor's hit test passes over the visual. Kept for D6-input; nothing reads it yet |
| 0x02 | `PixelSnapping` | `VISUAL_SETOPTIONS` +0x0C | +90 bit 0x10: `GetWalkOffset` |
| 0x04 | `HeatMap` | `VISUAL_SETHEATMAPMODE` | +90 bit 0x01, its colour at +384 |
| 0x08 | `RedrawRegions` | `VISUAL_SETREDRAWREGIONMODE` | +89 bit 0x80 |

- `ProcessSetOpacity` (10240's `VISUAL_SETOPACITY`, `CVisual::SetOpacity` 0x180105068; dcomp sends it for
  Windows.UI.Composition's and XAML's `Opacity`, the kernel clamping it to 0..1): `SetOpacity`, the alpha
  `VISUAL_SETALPHA` sets.
- `ProcessSetOptions` (10240: 0x18002C188): both bits; a change of pixel snapping marks the visual and its parents
  dirty, as a transform change does (10240: `OnInnerTransformChanged`). XAML sends it for the shell's visuals (about
  30 with pixel snapping, 5-8 transparent for input, per session of the d1-d4 tapes).
- `ProcessSetHeatMapMode` (10240: 0x180104B48; `EnableHeatMap(colour)`, `DisableHeatMap`): on with its colour (a D2D
  colour: sRGB, not premultiplied), or off with the colour kept; the visual draws again. Under a heat-mapped visual
  the primitive groups draw in its colour (`CDrawingContext.md`, "OpenDWM's heat map and redraw regions").
- `ProcessSetRedrawRegionMode` (10240: 0x180104B94; `EnableRedrawRegions`, `DisableRedrawRegions`): the frame's
  redrawn rectangles show over the visual. (10240 also counts these visuals to turn off a dirty-region optimisation of
  its own, which OpenDWM's dirty region does not have.)
- `GetWalkOffset(pX, pY)`: the offset the walkers apply (`CDrawingContext::PreSubgraph`, `CPreComputeContext`,
  `COcclusionContext`, through `HasOffset` and `GetOffset3D`). Without pixel snapping it is the offset. With it, the
  translation of the visual's local transform (its 3D transform or effect, its transform, then its offset) is rounded
  to whole units, halves up (`CFloatFPU::RoundHalvesUp`), as 10240's `CVisual::CalcEffectiveTransform`
  (0x18002B870) does: the walkers push the transform and then the offset, so the offset is moved to
  `(round(t + w * offset) - t) / w`, `t` the transform's translation and `w` its m44; with `w` 0 the offset is kept.

## Constants
- `IsOfType` value 18 (0x12) for visuals.
- `VisualRenderOptions` (opcode 32 payload, cmd+8 onward, five DWORDs; the first four are read): `f0` bits 0-6 → +0x4C bits 0-6 (bit0 prefiltering disabled, bit1 trilinear disabled, bit2 Z-buffer disabled, bit4 interpolation mode set, bit6 anisotropic disabled, per udwm's CVisual.md); `f1` bits 0-2 → +0x4C bits 9-11; `f2` bits 0-3 → +0x4C bits 12-15; `f3` bits 0-1 → +0x4C bits 7-8. The fifth DWORD (cmd+24) is not read. Payload size checked by the dispatcher: 28 bytes (`op`, `h`, 20 bytes).
- Dispatcher payload sizes for visual opcodes (bytes, including the 8-byte header): 28 SetOffset 24 (ours: 32, with z); 29 SetTransform 12; 30 SetClip 12; 31 SetAlpha 16; 32 SetRenderOptions 28; 33 SetContent 12; 34 RemoveAllChildren 8; 35 RemoveChild 12; 36 InsertChildAt 16; 37 SetColorTransform 12; 38 AddRenderParameter 48; 39 RemoveRenderParameter 12; 40 SetContextualizedOpacity 12; 41 SetColorTransformRoot 12; 42 SetRenderForCapture 12. (Sizes for 33-42 are the `v258 !=` checks of the case labels '!' (33) through '*' (42) in `CComposition::ProcessCommandBatch`; 31 is `v258 != 16`.)
- Visual opcodes (decimal, udwm numbering, confirmed against `udwm/src/CVisual.cpp`): 28 offset, 29 transform, 30 clip, 31 alpha, 32 render options, 33 content, 34 remove all children, 35 remove child, 36 insert child at, 37 colour transform, 38 add render parameter, 39 remove render parameter, 40 contextualized opacity, 41 colour transform root, 42 render for capture.
- Resource types checked: 18 (visual, `IsOfType`), 21 (render data), 34 (colour transform), 38 (0x26, transform category), 43 (0x2B, geometry category).
- Errors: `0x88980403` (missing resource for a non-zero handle, all `ProcessSetX` paths), `E_INVALIDARG` 0x80070057 (`InsertChildAt` of an already parented child; `RemoveChild` of an unknown child), `E_OUTOFMEMORY` 0x8007000E (dirty-rect list alloc), `0x80070216` (count overflow, name guess).
- Default values: opacity 1.0, Z = INT_MIN (0x80000000), +0x49 bit3 = 1 (render for capture), offsets 0, everything else 0.

## Relationships
- Base: `CMilSlaveResource` (refcount, `NotifyOnChanged`, `RegisterNotifier`).
- Owns (through registration, AddRef'd): render data (+0x78), transform (+0x60), clip (+0x68), colour transform (+0x58, see Open question 1), children (+0x88, one reference each), visual groups (raw pointers only).
- Used by: CComposition command dispatch (`ProcessCommandBatch`), `CMilSlaveHandleTable::GetResource` (type checks), `CMilVisualGroupDuce` (`RemoveVisual`), `CMilSlaveRenderData::Draw` (content), `CDrawingContext` and `COcclusionContext` (`RenderContent`, `CollectOcclusion`), `CContentBounder` (`GetContentBounds`), `CDirtyRegion2` (`CollectAdditionalDirtyRegion`), `CMilScheduleManager` (dtor), the window node walker (`CWindowNode` uses `IGraphNode` on the same subobject layout).
- udwm side: `CVisual` (`udwm/docs/CVisual.md`) mirrors each visual via opcodes 28-42.

## Open questions
1. Colour transform (+0x58): the dtor unregisters render data, transform and clip, but not the colour transform. The visual keeps a notifier entry on the colour-transform resource after its own destruction, and the colour transform keeps one AddRef'd reference that is never released. Check whether another path releases it (e.g. the caller calls `ProcessSetColorTransform(NULL)` first), and whether the RTM build did the same. Likely a leak and a dangling dependent (use-after-free risk if the colour transform changes later). Addresses: dtor 0x7FF4E0F0D20 (lines around `UnRegisterNotifierInternal(…, this[13])`), `ProcessSetColorTransform` 0x7FF4E14DC58.
2. Transform type 38 (0x26) and clip type 43 (0x2B) are not creatable (`CResourceFactory.md`); they must be category types answered by `IsOfType` in the transform/geometry base classes (`CMilTransformDuce`, `CMilGeometryDuce`). Confirm in those docs.
3. `ProcessAddRenderParameter` / `ProcessRemoveRenderParameter` / `ProcessSetContextualizedOpacity` / `ProcessSetColorTransformRoot` / `ProcessSetRenderForCapture` do not call `PropagateFlags`. Either the renderer re-walks them every frame or this is a missing invalidation. Verify in `CComposition` or the frame walker.
4. Who sets bits 5/6 (0x20, 0x40) of the flag byte +0x48 (read by `ProcessRemoveChild` on the parent)? Not set in this class; check `CWindowNode`/`CMilVisualGroupDuce`.
5. `+0x30` (schedule record): which code creates it (`CMilScheduleManager`) and what the record's callback does, not in this class.
6. `+0x50..+0x57` and `+0x90` onwards: `+0x90/+0x94` are the offset floats; `+0x50..+0x57` are not touched anywhere in this class.
7. The `IGraphNode` secondary vtable is named `CWindowNode::vftable{for IGraphNode}` by the PDB because of COMDAT folding; the CMilVisual ctor is its only writer in this class. Check whether `CWindowNode`'s ctor writes the same table (then `CWindowNode` also implements `IGraphNode` with the same methods).

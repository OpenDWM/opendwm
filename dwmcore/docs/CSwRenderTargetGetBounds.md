# CSwRenderTargetGetBounds

**Base:** `CMILCOMBase` · **Implements:** `IMILRenderTarget` (sub-object at +0x10), `IRenderTargetCreator` (sub-object at +0x18), and the main interface at +0x00 (`HrFindInterface` answers IID_IRenderTargetInternal and GUID 4d36818f-9cea-40f4-8636-96a068566869) · **Size:** 0x78 bytes (120), from `CSwRenderTargetGetBounds::Create` (`Alloc(120)`, 0x7FF4E0EFFE0)
**Source:** export/classes/CSwRenderTargetGetBounds.c (15 functions)

## Purpose
A render target that never produces pixels. It is a "measuring" target: CContentBounder::GetContentBounds plays a
visual's render data into it (CMilSlaveRenderData::Draw on a CDrawingContext whose render target is this object),
and each draw call only grows a bounding rectangle with the device-space bounds of what would have been drawn, and
records whether anything was drawn. The result is the content bounds used by the pre-compute pass (see
CPreComputeContext.md and CContentBounder.md). It also reports its type as 256 (0x100) and an infinite GetBounds.
Owned by CContentBounder (its +0x00). Single-threaded, render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | (main) | `CSwRenderTargetGetBounds::vftable` (the CMILCOMBase-derived main interface) |
| +0x08 | - | (CMILCOMBase data) | |
| +0x10 | vptr | IMILRenderTarget sub-object | `vftable {for IMILRenderTarget}`; `this` for IMILRenderTarget methods is therefore main+0x10 |
| +0x18 | vptr | IRenderTargetCreator sub-object | `vftable {for IRenderTargetCreator}` |
| +0x20 | uint32 | m_refCount | set to 1 in the ctor (CMILCOMBase ref count); HrInit touches it |
| +0x24 | MilRectF | m_bounds | the accumulated bounds, device space (PageInPixels). Reset by the ctor and HrInit to the empty value (see Constants) |
| +0x34 | byte | m_hasContent | set to 1 when any draw call (except GetBits) added bounds. CContentBounder reads it (`obj+52`) |
| +0x38 | CBaseMatrix | m_worldMatrix | identity (set in the ctor and HrInit) |
| +0x78 | - | (end) | |

## Vtable
| Vtable | Notes |
|--------|-------|
| main (+0x00) | slots 0-1 AddRef/Release (CMILCOMBase), `HrFindInterface` (0x7FF4E0D9290), `GetType` = 256 (0x7FF4E0D92EC) |
| IMILRenderTarget (+0x10) | slot +0x40 `GetBounds(MilRectF*)` (0x7FF4E1554E0); +0x68 `DrawBitmap` (0x7FF4E1554F4); +0x70 `DrawMesh3D` (0x7FF4E0E8068); +0x78 `DrawPath` (0x7FF4E0DF2AC); +0x88 `BlurShapes` (0x7FF4E0DF32C); +0x90 `DrawMesh2D` (0x7FF4E0DFB7C); +0x98 `DrawGlyphs` (0x7FF4E0F16A8); +0xC8 `GetBits` (0x7FF4E155604); +0x? others not enumerated |

## Methods
Inside an IMILRenderTarget method, `this` is the sub-object at +0x10, so the main object is `this - 16`. The helpers
below take the main object.

### 0x7FF4E0EFED8 CSwRenderTargetGetBounds() (protected)
CMILCOMBase ctor; m_refCount = 1; installs the three vtables; m_worldMatrix = identity; m_hasContent = 0; m_bounds = the empty value (see Constants).

### 0x7FF4E0F0064 HrInit()
`refCount` handling as above (it sets 1 when the field was -1); m_worldMatrix = identity; m_hasContent = 0; m_bounds = the empty value. Returns S_OK.

### 0x7FF4E0EFFE0 Create(CSwRenderTargetGetBounds **out) (static)
Allocates 120 bytes, runs the constructor, AddRef/Release bookkeeping (Release is called on the temporary reference after HrInit succeeds), returns it through `out`. Errors: E_OUTOFMEMORY (lines 0x31 = 49 for alloc, 0x35 = 53 for HrInit). On success the caller owns one reference.

### 0x7FF4E0F0130 ~CSwRenderTargetGetBounds()
Restores the three vtables and calls `~CMILCOMBase`.

### 0x7FF4E0D9290 HrFindInterface(const GUID &iid, void **out)
If `out` is NULL → E_INVALIDARG (0x80070057). If iid == IID_IRenderTargetInternal or iid == GUID 4d36818f-9cea-40f4-8636-96a068566869: `*out = this + 0x10` and S_OK. Otherwise E_NOINTERFACE (0x80004002).

### 0x7FF4E0D92EC GetType()
Returns 256 (0x100), a render-target type code that marks "bounds only".

### 0x7FF4E0DEA30 AddBounds(main, const MilRectF &r, const CAliasedClip &clip)
- If r is non-empty (`r.right >= r.left && r.bottom >= r.top`):
  - if `clip.flag != 0` (the clip is unbounded): `rr = r`;
  - else `rr = Intersect(clip.rect, r)`;
  - `m_bounds = Union(m_bounds, rr)`.
- Does not set m_hasContent (the draw helpers below set it).
Note: the pseudocode uses `this - 16` in the callers; `AddBounds` itself receives the main object.

### 0x7FF4E0DF2AC DrawPath(CContextState *ctx, BrushContext *brush, CShapeBase *shape, CBrushRealizer *fill, CBrushRealizer *stroke)
If `fill` or `stroke` is non-null: `CShapeBase::GetTightBoundsNoBadNumber(shape, &rect, ctx + 360, …, 1, 1)` (the transform is `ctx+360`); failure → DoStackCapture line 407 (0x197). On success `AddBounds(main, rect, ctx + 332)`. (Brush-less paths with no fill/stroke add nothing.)

### 0x7FF4E0DF32C BlurShapes(CContextState *ctx, CShapeBase *s0, CShapeBase *s1, CShapeBase *s2, CShapeBase *s3, const CCapturedGlassColorizationParameters *glass)
Builds an immediate brush realizer (`CImmediateBrushRealizer`, on the stack; `LocalMILObject` vtable). For each of the four shape pointers that is non-null (in order), calls the object's DrawPath slot (vt+0x78) through the IMILRenderTarget sub-object and ORs the result into a local flag; on any success it sets `m_hasContent` (`this+36` = main+52). A failing call → DoStackCapture line 464 (0x1D0), error returned. The pseudocode drops some call arguments (open question 2).

### 0x7FF4E0DFB7C DrawMesh2D(CContextState *ctx, CMilGeometry2DDuce *mesh, IMILBitmapSource *bmp)
`mesh->vt[11](&rect)` (the geometry's bounds, vt+0x58 of CMilGeometry2DDuce, pseudocode +88); `AddBounds(main, rect, ctx + 332)`. Returns S_OK. (m_hasContent is not set here.)

### 0x7FF4E0E8068 DrawMesh3D(CContextState *ctx, BrushContext *brush, CMILMesh3D *mesh, CBrushRealizer *realizer, IMILEffectList *effects)
- `CombineContextState3DTransforms(ctx, &m)` (a 3D world matrix into a local CBaseMatrix).
- `mesh->vt[3](&bounds3d)` (the mesh's bounds in model space, failure line 362 = 0x16A).
- `CalcProjectedBounds<PageInPixels>()` projects the 3D bounds to a 2D rect; `AddBounds(main, rect, ctx + 332)`.

### 0x7FF4E0F16A8 DrawGlyphs(DrawGlyphsParameters &p)
If `p.field[3]` (glyph run pointer) is non-null: `AddBounds(main, p.rect, p.ctx + 332)`. Returns S_OK.

### 0x7FF4E1554F4 DrawBitmap(CContextState *ctx, IMILBitmapSource *bmp, IMILEffectList *effects)
- `info = ctx->+352` (a pointer to a bitmap-info record, flags byte at +0, ints at +68, +72, +76, +80). If `info.flags & 1`: the source rect is `(info.+68, info.+72, info.+68+info.+76, info.+72+info.+80)` (device rect of a sub-bitmap); else `bmp->vt[3](&w, &h)` (IMILBitmapSource::GetSize, failure line 313 = 0x139) and the rect is (0, 0, w, h).
- `Transform2DBounds(ctx + 360, rect)` → `AddBounds(main, out, ctx + 332)`.

### 0x7FF4E155604 GetBits(tagRECT*, IMILBitmap*, int, int)
Not supported: DoStackCapture line 643 (0x283) with 0x80004001 (E_NOTIMPL), returns E_NOTIMPL.

### 0x7FF4E1554E0 GetBounds(MilRectF *out)
`*out = TMilRect::sc_rcInfinite`. A bounds-only target has no bounds limit.

## Constants
- Empty bounds value (ctor/HrInit): built from CMilPointAndSizeF::sc_rcEmpty (0x7FF4E18CEF0) and float constants at 0x7FF4E18CEF4, 0x7FF4E18CEF8, 0x7FF4E18CEFC. The file holds 0.0 at these addresses; the runtime values have to be checked in a debugger (open question 1).
- sc_rcInfinite: TMilRect<float,MilRectF>::sc_rcInfinite (global; "no clip").
- HRESULTs: E_INVALIDARG 0x80070057, E_NOINTERFACE 0x80004002, E_NOTIMPL 0x80004001, E_OUTOFMEMORY 0x8007000E.
- Line numbers: 49, 53 (Create), 313 (DrawBitmap), 362 (DrawMesh3D), 407 (DrawPath), 464 (BlurShapes), 643 (GetBits).

## Relationships
- Created and owned by CContentBounder (+0x00); the drawing context used with it is a CDrawingContext (+0x08 of CContentBounder).
- Reads CContextState (+332 aliased clip, +352 bitmap info, +360 transform), see CContextState.md.
- Uses CShapeBase::GetTightBoundsNoBadNumber, CImmediateBrushRealizer, CalcProjectedBounds, CombineContextState3DTransforms.

## Open questions
1. The empty bounds value in the ctor and HrInit (0x7FF4E0EFED8, 0x7FF4E0F0064): the constants at 0x7FF4E18CEF0..CEFC are 0.0 in the file. Check with a debugger which rect results, and whether TMilRect::Union treats an empty rect as the identity (affects whether the first AddBounds keeps the origin). Addresses above.
2. BlurShapes (0x7FF4E0DF32C): the pseudocode calls the virtual at vt+0x78 with only three arguments; the real call passes (ctx, brush, shape, fill, stroke). Read the asm before relying on the per-shape order.
3. DrawMesh2D (0x7FF4E0DFB7C) does not set m_hasContent while DrawPath does; confirm whether this is intentional (a mesh-only visual would then be treated as empty).

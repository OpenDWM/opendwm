# CContentBounder

**Base:** none · **Implements:** none · **Size:** 0x18 bytes (24), from `CContentBounder::Create` (`Alloc(24)`, 0x7FF4E0E4D10)
**Source:** export/classes/CContentBounder.c (5 functions)

## Purpose
Measures the content bounds of a visual by "dry-running" its render data. `GetContentBounds(renderData, &bounds, &hasContent)`
replays the visual's render data (instructions) into a private CDrawingContext whose render target is a
CSwRenderTargetGetBounds (a target that only accumulates bounds). The result is the device-space rectangle covered by
the content, and whether anything was drawn. It is called from the per-visual virtual `CMilVisual::GetContentBounds`
(vtable slot +0x80, e.g. `CWindowNode::GetContentBounds` at 0x7FF4E0D99DC) during the pre-compute pass (see
CPreComputeContext.md, PreSubgraph step 6). One instance per CPreComputeContext, render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CSwRenderTargetGetBounds* | m_target | the bounds-only render target (main object); released in the dtor via vt[2] |
| +0x08 | CDrawingContext* | m_context | the drawing context used for the dry run; created lazily; released via its IDrawingContext sub-object (+8, vt[2]) |
| +0x10 | CComposition* | m_composition | the owning composition (passed to the constructor and to both Create calls); not referenced counted |

## Vtable
None.

## Methods
### 0x7FF4E0D930C GetContentBounds(CMilSlaveRenderData *rd, MilRectF *bounds, bool *hasContent)
1. `*bounds = {0,0,0,0}`.
2. If `rd` is NULL → nothing else (returns S_OK, bounds empty).
3. If `m_context == NULL`: `Initialize(composition)` (creates m_target and m_context; failure line 171 = 0xAB).
4. `target = m_target ? m_target + 0x10 : NULL` (the IMILRenderTarget sub-object of the bounds target). `CDrawingContext::BeginFrame(m_context, target, 0, NULL)`; failure line 186 = 0xBA.
5. `rd->vt[6](21)` (IsOfType(21) on the render data, the MIL resource type it expects): if false → E_INVALIDARG 0x80070057, line 198 (0xC6).
6. `CMilSlaveRenderData::Draw(rd, m_context)`; failure line 192 (0xC0).
7. Read the bounds of the target: `m_target+0x24` (MilRectF). If the rectangle is inverted → `sc_rcInfinite` (meaning "unknown, treat as unbounded").
8. If `hasContent` pointer non-null: `*hasContent = m_target->+0x34` (the target's has-content byte).
9. Epilogue (always): `CDrawingContext::EndFrame(m_context, 0)`; then reset the target's state: `m_target->+0x34 = 0` and its bounds to the empty value (see CSwRenderTargetGetBounds.md, Constants).
Returns the HRESULT of the first failing step (the epilogue does not change it).

### 0x7FF4E0EFF8C Initialize(CComposition *comp)
`CSwRenderTargetGetBounds::Create(&m_target)` (failure line 113 = 0x71); `CDrawingContext::Create(comp, &m_context)` (failure line 114 = 0x72). On failure, releases what was created and returns the error.

### 0x7FF4E0E4D10 Create(CComposition *comp, CContentBounder **out) (static)
Allocates 24 bytes, constructs (`CContentBounder(comp)`), returns it; failure E_OUTOFMEMORY line 77 (0x4D).

### 0x7FF4E0E4D80 CContentBounder(CComposition *comp)
m_target = NULL; m_context = NULL; m_composition = comp.

### 0x7FF4E0E53B0 ~CContentBounder()
Releases m_context (its IDrawingContext sub-object at +8, vt[2]) and m_target (vt[2]).

## Constants
- Line numbers: 77 (Create), 113, 114 (Initialize), 171, 186, 192, 198 (GetContentBounds).
- E_OUTOFMEMORY 0x8007000E, E_INVALIDARG 0x80070057.
- Empty bounds: the zero rectangle is written to the caller's bounds at step 1 (`{0,0,0,0}`), and the target's empty value after step 9.

## Relationships
- Creates/uses: CSwRenderTargetGetBounds (target), CDrawingContext (Create, BeginFrame, EndFrame), CMilSlaveRenderData (IsOfType, Draw).
- Used by: CMilVisual::GetContentBounds implementations (CWindowNode, CMilSlaveBitmap, CFlipChain, CMilCachedVisualImageDuce, CDxFlipModelSurface, CMilGdiSpriteBitmap; see the CMilVisual vtable), via CPreComputeContext (+960).

## Open questions
1. Step 1 zeroes the caller's rectangle, but the caller's stored bounds (visual+0x38) are overwritten with the result. Confirm whether a `hasContent == false` result is expected to leave the bounds as zero (the pre-compute code then uses the infinite rectangle when inverted). Address 0x7FF4E0D930C.
2. The meaning of the IsOfType(21) check is inferred (21 = the type of CMilSlaveRenderData in the MIL_RESOURCE_TYPE enum). Confirm the enum value in udwm's milcore.h. Address 0x7FF4E0D930C line 198.

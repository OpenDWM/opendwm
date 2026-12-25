# CBaseSurfaceRenderTarget&lt;CHwRenderTargetLayerData&gt;

**Base:** `CBaseRenderTarget` · **Implements:** `IMILRenderTarget` (layer part), `IRenderTargetCreator` (sub-object +0x08, pure in this class) · **Size:** 0x530 bytes (layer stack at +0x90, inline storage ends at +0x530; the base size of `CHwSurfaceRenderTarget` (0x570) continues from there)
**Source:** export/classes/CBaseSurfaceRenderTarget.c (4 functions) plus `CRenderTargetLayerStack.c` (Top/Push/Pop/dtor, 4 functions)

## Purpose
Adds the **layer stack** to `CBaseRenderTarget` for render targets that are backed by a GPU surface. A layer (`BeginLayer`/`EndLayer`) is an off-screen group: the drawing that follows goes to a temporary texture, and `EndLayer` composites it back with the saved opacity and clip. Only the template instance `CHwRenderTargetLayerData` exists in the binary. The class is abstract: `BeginLayerInternal` (+0x108) and `EndLayerInternal` (+0x110) are pure and implemented by `CHwSurfaceRenderTarget` (see that doc, GPU work), while the layer bookkeeping (rect save/restore, opacity cutoff, clip shape creation) lives here.

## Field layout (additions to CBaseRenderTarget)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x90 | `DynArrayImpl<0>` (0x20 bytes) | m_layers | Layer stack. `+0x90` data pointer (points at inline storage +0xB0 until it grows), `+0x98` inline pointer (0xB0), `+0xA0` inline capacity `16`, `+0xA4` capacity, `+0xA8` count (= nesting depth, used by `EndAndIgnoreAllLayers`). |
| +0xB0 | `CRenderTargetLayer` x16 (0x480 bytes) | m_inlineLayers | Inline storage for 16 records of 0x48 (72) bytes. The 17th push goes to the heap. |

Layer record (`CRenderTargetLayer<CMILSurfaceRect, CHwRenderTargetLayerData>`, 0x48 bytes, `Push` zero-fills it and sets opacity 1.0):
| Offset | Type | Notes |
|---|---|---|
| +0x00 | `TMilRect<int>` (L,T,R,B) | the layer's rect (intersection of the requested bounds with the surface rect); zero when the layer is empty |
| +0x10 | `TMilRect<int>` | saved surface rect (`m_surfaceRect` of the target before the layer), restored by `EndLayer` |
| +0x20 | `CShape *` | clip geometry for the layer, created only when the layer has a clip shape; released in `Pop` |
| +0x28 | `float` | layer opacity (1.0 by default, from `BeginLayer`'s `opacity`) |
| +0x30 | `CShapeBase *` | the clip given to `BeginLayer` (AddRef'd, released in `Pop`) |
| +0x38 | `UINT` | flags passed to `BeginLayer` (the `uint` argument). Nonzero: a capture, saved inflated by that many pixels (`BeginLayerInternal` passes it as the inflation) and never put back (`EndLayerInternal` returns at once); no caller in the original passes one. OpenDWM's window backdrops do (`c_uWindowBackdropLayer`, 10; `CDrawingContext.md`, Backdrops) |
| +0x40 | `CHwDestinationTexture *` | the destination texture that holds the layer's content (set by `CHwSurfaceRenderTargetSharedData::GetHwDestinationTexture`, released in `Pop`). Also `CRenderTargetLayer::m_pHwData` in the template. |

The stack is LIFO. `Top` = data + 72*(count-1); `Pop` releases +0x20, +0x30, +0x40 and decrements the count.

## Vtable
Primary `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>::vftable{for IMILRenderTarget}` at 0x7FF4E17B3C0. Overridden slots only (rest `_purecall_0`):

| Slot | Method |
|---|---|
| +40 | `CBaseRenderTarget::GetBounds` (0x7FF4E0E9820) |
| +60 | `CBaseRenderTarget::GetDeviceTransform` (0x7FF4E174210) |
| +B0 | `BeginLayer` (0x7FF4E0CD91C) |
| +B8 | `EndLayer` (0x7FF4E0CDB80) |
| +C0 | `EndAndIgnoreAllLayers` (0x7FF4E0B6530) |
| +D0 | `CBaseRenderTarget::GetType` (1024) |
| +100 | `CBaseSurfaceRenderTarget::~` scalar/vector deleting (0x7FF4E15F768) |
| +108 | `BeginLayerInternal` `_purecall` in this class |
| +110 | `EndLayerInternal` `_purecall` in this class |

Its `IRenderTargetCreator` sub-object (vptr at +0x08) is `CBaseSurfaceRenderTarget<...>::vftable{for IRenderTargetCreator}` at 0x7FF4E17E7C0 (+0 `_purecall`).

## Methods

### 0x7FF4E0CD91C `BeginLayer(MilRectF const &bounds, CShapeBase const *clip, CMultiOutSpaceMatrix<LocalRenderingHPC> const *clipXform, float opacity, CBrushRealizer *brush, UINT flags)`
Pushes one record and decides how much of it is real GPU work:
1. `rec = m_layers.Push()` (on failure `DoStackCapture(hr, 77)`). Save `rec.prevRect = m_surfaceRect` (+0x58).
2. `intersects = IntersectAliasedBoundsRectFWithSurfaceRect(bounds, &m_surfaceRect, &rec.rect)`. If it does not intersect, or the cutoff exceeds the opacity (`m_layerOpacityCutoff > opacity`, the float at +0x78), the layer is **empty**: `rec.rect = 0`, `rec.opacity` stays, and nothing else is done except the push and the rect update below.
3. Otherwise: `rec.opacity = opacity`, `rec.clip = clip` (AddRef), `rec.flags = flags`.
4. Decide if the layer needs an off-screen surface: `needsSurface = (cutoff > 1.0 - opacity)` (the layer is effectively opaque, so it can draw straight through) plus the media-control override (`g_pMediaControl` data word at +0x64 `*(DataPtr+100)`). When there is **no clip**, no brush and no flags, and not `needsSurface`, the function skips `BeginLayerInternal` and only updates the surface rect.
5. With a clip: `shape = new CShape` (296 bytes, `WPF::g_pProcessHeap`), `clip->GetBounds(&r)` (CShapeBase vtable +0x60), `ClipToSafeDeviceBounds(clip, clipXform, &r, shape, &flag)` (error `DoStackCapture(hr, 147)`), if not `flag`: `CShape::AddShapeData(shape, clip, clipXform)` (error line 152) and `shape->figureCount = clip->GetFigureCount()` (CShapeBase vtable +0x30). Stored at `rec.shape` (+0x20).
6. `hr = this->BeginLayerInternal(rec)` (vtable +0x108; error line 162). On success `m_surfaceRect = rec.rect` (+0x58). On error the record is popped (`Pop`) and the HRESULT returned.
Returns S_OK (or the error). Note a decision flag `v19` (`needsSurface`) is combined with the media-control check, so the exact guard is open question 2.

### 0x7FF4E0CDB80 `EndLayer(void)`
1. `rec = Top()`. If `rec.destTexture` (+0x40) is set: copy `rec.rect` into the target's clip result (+0x68), then `hr = this->EndLayerInternal()` (vtable +0x110; error line 233 = 0xE9). Two HRESULTs are treated as success: `0x88980007` and `0x8898000A` (the "device lost / was still drawing" pair, see Constants).
2. Restore `m_surfaceRect = rec.prevRect` (+0x58 from +0x10 of the record).
3. `Pop()`.

### 0x7FF4E0B6530 `EndAndIgnoreAllLayers(void)`
`while (count) Pop()`; then reset the surface rect to (0, 0, width, height) exactly as `CBaseRenderTarget::Init` does (+0x58..+0x64).

### 0x7FF4E0CDE90 `GetPartialLayerCaptureRects(rec, RECT out[4], UINT *count)` (protected)
Used by `CHwSurfaceRenderTarget::BeginLayerInternal` when the layer's destination can reuse the existing contents: it computes up to four rectangles that cover the layer area **outside** the clip's bounds, so only those need to be copied in. Requires `rec.flags == 0`, a clip shape, `cutoff <= 1-opacity` and a clip shape whose bounds (vtable +0x28/+0x38 of the shape) are axis aligned. Clips the shape rectangle to the layer rect (`max` on L/T, `min` on R/B, rounding with `cmplt`), then emits left/top/right/bottom bands that are not empty. Returns true with `*count` in 1..4 when the result is non-empty.

### 0x7FF4E0CD748 `CRenderTargetLayerStack::Top()`
`return data + 72 * (count - 1);` (no check for count 0; callers ensure a push first).

### 0x7FF4E0CDB28 `CRenderTargetLayerStack::Push(RECORD **out)`
`DynArrayImpl<0>::AddMultiple(stack, 0x48, 1, out)`; on success zero +0x20, +0x30, +0x40 and set +0x28 = 1.0f. On failure `DoStackCapture(hr, 74)`.

### 0x7FF4E0CDC18 `CRenderTargetLayerStack::Pop()`
Releases `+0x20` (`vtbl[0]`), `+0x30` (Release at vtbl+8), `+0x40` (Release at vtbl+8), then `count--`.

### 0x7FF4E0EF918 `CRenderTargetLayerStack::~`
Pops every record (releases the same three members) and then `DynArrayImpl<1>::~DynArrayImpl`.

## Constants
| Value | Meaning |
|---|---|
| 0x48 (72) | layer record size |
| 16 | inline layer records (+0xB0..+0x52F) |
| 1.0f (0x3F800000) | default layer opacity |
| 0x88980007 / 0x8898000A | HRESULTs accepted by `EndLayer` (same pair as `CHwSurfaceRenderTarget` drawing paths: treated as "nothing to do") |
| Stack-capture lines | 74 (Push), 77 (BeginLayer push), 147, 152, 162 (BeginLayer), 233 (EndLayer) |

## Relationships
- Base: `CBaseRenderTarget`. Subclass: `CHwSurfaceRenderTarget` (implements +0x108/+0x110 and the GPU parts; 0x570 total).
- Uses: `CShape` (clip), `ClipToSafeDeviceBounds`, `CShapeBase` vtable (GetBounds, GetFigureCount), `IntersectAliasedBoundsRectFWithSurfaceRect`, `DynArrayImpl<0>`, `WPF::g_pProcessHeap`, `CMediaControl` (`g_pMediaControl`).
- Layer destination textures: `CHwSurfaceRenderTargetSharedData::GetHwDestinationTexture` (see `CHwSurfaceRenderTargetSharedData` doc).

## Open questions
1. `CRenderTargetLayerStack` is `DynArrayImpl<0>` for Push and `DynArrayImpl<1>` in the destructor, with 72-byte elements. Confirm the `DynArrayImpl<1>` instance (same layout, different element type at the template level).
2. `BeginLayer` at 0x7FF4E0CD91C: the condition that skips `BeginLayerInternal` (line ~2180 path) combines `needsSurface`, the media-control word at `DataPtr+100` and `(clip == NULL && brush == NULL && flags == 0)`. Verify with `fn.py 7FF4E0CD91C asm`, the Hex-Rays output mixes register variables here.
3. The meaning of `CMediaControl` data word (+0x64, `DataPtr[25]`) is not known from this class; likely a debugging/media-session override.
4. `CHwRenderTargetLayerData` (the per-layer GPU data template argument) is not documented here; its fields are used at `rec+0x40` (destination texture pointer) only.

# CHwSurfaceRenderTarget

**Base:** `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` (-> `CBaseRenderTarget`) · **Implements:** `IMILRenderTarget` (primary), `IRenderTargetCreator` (sub-object +0x08), a `CMILCOMBase` sub-object at +0x538 (only `HrFindInterface`) · **Size:** 0x570 (1392) bytes; the concrete classes add to it (`CHwTextureRenderTarget` 1440 bytes allocated, `CHwDisplayRenderTarget` and its children 1528 bytes allocated)
**Source:** export/classes/CHwSurfaceRenderTarget.c (38 functions)

## Purpose
The hardware (Direct3D 10.1) render target: a GPU surface (`CD3DSurface` / render-target view) on one `CD3DDeviceLevel1`, with all of the 2D/3D drawing entry points of `IMILRenderTarget` implemented through the HW pipeline (`CHwPipeline`, `CHwShaderPipeline`, `CFillTessellator`, `CHwBrush`, `CHwRenderStateManager`). It is the common base of:
- `CHwTextureRenderTarget`: an off-screen texture target (`IMILRenderTargetBitmap`), created by `CreateRenderTargetBitmap` (the `IRenderTargetCreator` slot) and by the layer code;
- `CHwDisplayRenderTarget` (-> `CHwHWNDRenderTarget` for windowed presentation, `CHwFullScreenRenderTarget` for exclusive full screen), the per-display targets that present through a swap chain (see `CHwDisplayRenderTarget` doc);
- the desktop targets are built on `CDesktopRenderTarget` over these (see `CDesktopRenderTarget` doc).

It is created on the render thread with `CD3DDeviceLevel1` and a `DisplayId`. All D3D work is done inside `CD3DDeviceLevel1::Enter/Leave` (the device critical section) with a `CD3DUseContextGuard` active.

## Field layout
Offsets from the start of the object (`CBaseRenderTarget` fields are in its doc: +0x10 width, +0x14 height, +0x18 device transform, +0x58 surface rect, +0x68 clip result, +0x78 opacity cutoff, +0x7C/+0x80 invalid list, +0x88 invalid flag).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x88 | `CBaseRenderTarget` | | see CBaseRenderTarget |
| +0x90..+0x52F | `CBaseSurfaceRenderTarget` | m_layers | layer stack (16 inline records) — see CBaseSurfaceRenderTarget |
| +0x530 | `DisplayId` (DWORD) | m_displayId | Set by the constructor (4th argument). `GetDisplayId` returns it. Also read by `CreateRenderTargetBitmap` (`CHwTextureRenderTarget::Create` gets it when the `MilRTInitialization` flag bit 2 is set). |
| +0x538 | `CMILCOMBase` (vptr + refcount at +0x08) | m_comBase | sub-object with `HrFindInterface` (vtable `CHwSurfaceRenderTarget::vftable`, 0x7FF4E17EE18). Its QI/AddRef/Release slots are pure. `CHwSurfaceRenderTarget::HrFindInterface` returns `CBaseRenderTarget::HrFindInterface(this-0x538 ...)` i.e. `this - 1336`. |
| +0x548..+0x54F | | | not written by the code seen; alignment (`(guess)`) |
| +0x550 | `int[4]` (L,T,R,B) | m_savedSurfaceRect | `Begin3D` saves `m_surfaceRect` here and `End3D` restores it. |
| +0x558 | `BYTE` | m_in3D | 1 between `Begin3D` and `End3D`. |
| +0x559 | `BYTE` | (flag) | initialised to 0 in the constructor; use not identified. |
| +0x560 | `CD3DDeviceLevel1 *` | m_pDevice | AddRef'd in the constructor (`(*(a2))(a2)` = vtable +0 `AddRef`), Released in the destructor. Every D3D call uses it. Read as `*((_QWORD*)this + 172)`. |
| +0x568 | `CD3DSurface *` (or texture view holder) | m_pSurface | The render-target surface. Released in the destructor (`vtable +8`, under `Enter`/`Leave`). Read by `GetBits` (`CD3DSurface::CopyPixelsToBitmap`) and `SetAsRenderTarget`. Initially 0; set by the subclass that creates the surface. |
| +0x570 | (end) | | size 0x570 |

Constructor (`0x7FF4E0EF6E0`, `CHwSurfaceRenderTarget(CD3DDeviceLevel1 *dev, DXGI_FORMAT (unused), DisplayId id)`):
1. `CBaseRenderTarget::CBaseRenderTarget(this)`; the layer `DynArrayImpl<0>(this+0x90, this+0xB0, 16)`.
2. `m_displayId = id` (+0x530); `CMILCOMBase::CMILCOMBase(this+0x538)`.
3. vptrs: `this+0x08 = CHwTextureRenderTarget::vftable{IRenderTargetCreator}`, `this+0 = CHwSurfaceRenderTarget::vftable{IMILRenderTarget}`, `this+0x538 = CHwSurfaceRenderTarget::vftable` (HrFindInterface).
4. `m_pDevice = dev` (+0x560); `dev->AddRef()` (vtable slot 0).
5. `+0x558 = 0`, `+0x559 = 0`, `+0x568 = 0`.
6. `CBaseMatrix::Scale(this+0x18, g_DesktopDpiX, g_DesktopDpiY)`: the device transform is the desktop DPI scale.

Destructor (`0x7FF4E0EF9EC`): restores the vptrs in reverse, then under `dev->Enter()`, Releases `m_pSurface` (+0x568) and `dev->Leave()`; then Releases the device (+0x560) (`vtable +8`), destroys the layer stack, `CBaseRenderTarget::~`.

## Vtable
Primary `CHwSurfaceRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17B150. QI/AddRef/Release/GetPixelFormat/HasPremultipliedAlpha and the other format/colour slots are `_purecall_0` here (they are supplied by the concrete subclasses). The complete table:

| Slot | Address | Method | Notes |
|---|---|---|---|
| +00..+38 | | `_purecall_0` x8 | QI, AddRef, Release, GetPixelFormat, HasPremultipliedAlpha, (+28 stub), GetColorSpace, GetCustomColorSpaceInfo: supplied by subclasses |
| +40 | 0x7FF4E0E9820 | `CBaseRenderTarget::GetBounds` | |
| +48 | 0x7FF4E0C1104 | `Clear(_D3DCOLORVALUE const *, CAliasedClip const *)` | |
| +50 | 0x7FF4E0EBCC0 | `Begin3D(MilRectF const &, bool, float)` | |
| +58 | 0x7FF4E0EBE00 | `End3D()` | |
| +60 | 0x7FF4E174210 | `CBaseRenderTarget::GetDeviceTransform` | |
| +68 | 0x7FF4E15EE80 | `DrawBitmap(CContextState *, IMILBitmapSource *, IMILEffectList *)` | |
| +70 | 0x7FF4E0EA564 | `DrawMesh3D(CContextState *, BrushContext *, CMILMesh3D *, CBrushRealizer *, IMILEffectList *)` | |
| +78 | 0x7FF4E0BC330 | `DrawPath(CContextState *, BrushContext *, CShapeBase *, CBrushRealizer *, CBrushRealizer *)` | |
| +80 | 0x7FF4E15F18C | `DrawInfinitePath(CContextState *, BrushContext *, CBrushRealizer *)` | |
| +88 | 0x7FF4E0CB260 | `BlurShapes(CContextState *, CShapeBase *x4, CCapturedGlassColorizationParameters const *)` | |
| +90 | 0x7FF4E0D4770 | `DrawMesh2D(CContextState *, CMilGeometry2DDuce *, IMILBitmapSource *)` | |
| +98 | 0x7FF4E0D58A0 | `DrawGlyphs(DrawGlyphsParameters &)` | |
| +A0 | 0x7FF4E155628 | `CFlipChain::ProcessSection` stub (`DrawVideo` slot) | returns E_NOTIMPL |
| +A8 | 0x7FF4E15F230 | `ColorKey(IMILBitmapSource *, CColorKey const *, MilRectF const *)` | |
| +B0 | 0x7FF4E0CD91C | `CBaseSurfaceRenderTarget::BeginLayer` | |
| +B8 | 0x7FF4E0CDB80 | `CBaseSurfaceRenderTarget::EndLayer` | |
| +C0 | 0x7FF4E0B6530 | `CBaseSurfaceRenderTarget::EndAndIgnoreAllLayers` | |
| +C8 | 0x7FF4E10C9DC | `GetBits(tagRECT *, IMILBitmap *, int, int)` | |
| +D0 | 0x7FF4E0B6524 | `CBaseRenderTarget::GetType` (1024) | |
| +D8 | 0x7FF4E0E3370 | `GetRealizationCacheIndex()` | returns `device->+0x18` (DWORD) |
| +E0 | 0x7FF4E1554CC | `GetNumQueuedPresents(UINT *)` | writes 0, returns S_OK |
| +E8 | purecall | (unused) | |
| +F0 | 0x7FF4E15F740 | `GetDisplayId(DisplayId *)` | `*out = m_displayId` |
| +F8 | purecall | `ReadTexture` (supplied by subclass) | |
| +100 | 0x7FF4E15EE40 | `vector deleting destructor` | |
| +108 | 0x7FF4E0CD580 | `BeginLayerInternal(CRenderTargetLayer *)` | |
| +110 | 0x7FF4E0CE36C | `EndLayerInternal()` | |
| +118 | purecall | `IsValid` (supplied by subclass) | |

Other vtables of this class (all sub-objects):
- `CHwSurfaceRenderTarget::vftable` (0x7FF4E17EE18, CMILCOMBase sub-object at +0x538): +00/+08/+10 purecall (QI/AddRef/Release), +18 `[thunk] vector deleting destructor adjustor{1336}` (0x7FF4E15F754), +20 `HrFindInterface` (0x7FF4E0ED55C).
- `CHwTextureRenderTarget::vftable{for IRenderTargetCreator}` (0x7FF4E17EE40), +00 `CreateRenderTargetBitmap` (0x7FF4E0ED5F8, the one implementation in this class). Its IRenderTargetCreator sub-object is at +0x08 for every class built on this one.

## Methods (grouped)

### Device and state setup
- `SetAsRenderTarget()` (0x7FF4E0BB9D8): `CD3DDeviceLevel1::SetRenderTarget(device, m_pSurface)`.
- `EnsureClip(CContextState const *)` (0x7FF4E0BF190): `UpdateCurrentClip(&state+332)`; when non-empty `CD3DDeviceLevel1::SetClipRect(device, this+0x68)`. Returns `144179201` (`0x08980001`, a DXGI_STATUS-style "nothing to do" code) when the clip is empty, which `EnsureState` treats as "skip".
- `EnsureState(CContextState const *)` (0x7FF4E0C0B44): `SetAsRenderTarget`; `EnsureClip`; if not empty: `CHwSurfaceRenderTargetSharedData::ResetPerPrimitiveResourceUsage(shared)` (shared at `device+24`), then `Ensure3DState` when the state's 3D flag (`state+321`) is set, otherwise `Ensure2DState`.
- `Ensure2DState()` (0x7FF4E0C0BB8): sets the 2D rasterizer state object `device+2896` through `CHwRenderStateManager::ForceSetRasterizerState` if different.
- `Ensure3DState(CContextState const *)` (0x7FF4E0EAD3C): `CD3DDeviceLevel1::Set3DTransforms`; rasterizer state chosen by the state's cull mode (`state+328 == 2` -> `device+2912`, else `device+2920`).

### 3D bracket
- `Begin3D(MilRectF const &bounds, bool, float)` (0x7FF4E0EBCC0): error `0x88980085` (`DoStackCapture(hr, 347)`) if already in 3D (`+0x558`). Otherwise saves `m_surfaceRect` to `+0x550`, intersects `bounds` with the surface rect (writes the result to +0x58), then `Begin3DInternal`. On error restores +0x58 from +0x550 (`DoStackCapture(hr, 360)`). Sets +0x558 = 1 on success.
- `Begin3DInternal()` (0x7FF4E0EBD38): under `Enter`, if the surface is valid (`IsValid` slot +0x118 of IMILRenderTarget) runs `Setup3DRenderTargetAndDepthState` (SetAsRenderTarget + `SetClipRect(this+0x58)`), otherwise zeroes the four rect ints at +0x58..+0x64.
- `End3D()` (0x7FF4E0EBE00): if not in 3D, `DoStackCapture(0x88980085, 467)`. Otherwise clears +0x558 and restores +0x58 from +0x550.

### Clear
`Clear(D3DCOLORVALUE const *colour, CAliasedClip const *clip)` (0x7FF4E0C1104):
1. Under `Enter`: fails silently (returns 0) unless the surface is valid, the colour is non-null and `IntersectCAliasedClipWithSurfaceRect(clip, this+0x58)` is non-empty.
2. Colour conversion: `GetColorSpace()` (+0x30) is compared to 1: when true the colour is converted scRGB -> sRGB (`Convert_MilColorF_scRGB_To_MilColorF_sRGB`, or the premultiplied variant when `HasPremultipliedAlpha()` (+0x20) is set). The result is quantised to 8-bit per channel: `floor(v*255 + 0.5)` clamped to [0,255].
3. If the clip equals the full surface (`IsEquivalentTo(clipRect, (0,0,width,height))`): `CD3DDeviceLevel1::Clear(device, &colour)`.
4. Otherwise a solid quad fills the clip: `ForceSetInputLayout`, `ForceSetVertexShader`, `ForceSetPixelShader` (the 2D solid-colour shaders), `SetClipRect(clip)`, `Set2DTransformForVertexShader`, `UpdateConstantBuffers`, `CD3DRenderState::SetAlphaBlendMode(0, 0)` (opaque), `CD3DDeviceLevel1::DrawPrimitiveUP` with a 4-vertex strip.
Returns the HRESULT (`Clear` itself does not stack-capture; `SetClipRect` errors are returned).

### Drawing
- `DrawPath` (0x7FF4E0BC330) -> `DrawPathInternal(state, state+360 (the stored matrix), brush, shape, realizer, realizer)`: under `Enter` + `CD3DUseContextGuard`, copies `state+360` (a 0x30-byte matrix), tests `IsOfType`-style 3D flag through the vtable +0x118? (`(*(this)+280)(this)` = IsValid check), gets the 'extra transform' from the state (`state+352`/`+384`), multiplies with the shape transform when `realizer->+132` is set, and calls `FillPath`. A `CD3DDeviceLevel1` error of `-2003304441` or `-2003304438` (0x88980007, 0x8898000A) is returned as success.
- `FillPath(CContextState const *, BrushContext *, CShapeBase const *, CMatrix const *, CRectF const *, CBrushRealizer *, CMatrix const &)` (0x7FF4E0BC530): `ClipToSafeDeviceBounds` for the shape (line 989), `EnsureState(state)` (line 1024; `144179201` = nothing to draw), then `FillPathWithBrush` (line 1037).
- `FillPathWithBrush(...)` (0x7FF4E0BCF80): the main brush fill. Gets the shape's cached device bounds (`GetCachedBounds`), intersects with the surface rect (+0x68 clip) and derives the HW brush through `CHwSurfaceRenderTargetSharedData::DeriveHWBrush` (line 1221) using the brush type (`CMILBrush` vtable +0x18 = brush kind; kind 3 = bitmap brush, which also gets the derivatives via `CalcEstimatedDDXY` when `state+352+84 == 6`). The fill tessellator comes from `CShapeBase::SetupFillTessellator` (line 1240); `AcceleratedFillPath` draws it.
- `AcceleratedFillPath(MilCompositingMode, IGeometryGenerator *, CHwBrush *, IMILEffectList *, CHwBrushContext const *, TMilRect<int> const *, bool)` (0x7FF4E0BD300) -> `ShaderAcceleratedFillPath` (0x7FF4E0BD344) when a shader is needed: `CHwPipeline` constructed, `CHwShaderPipeline::InitializeForRendering`, `Execute`, then `CD3DDeviceLevel1::ReadTexture` for the destination when blending needs it.
- `DrawBitmap(state, IMILBitmapSource *, IMILEffectList *)` (0x7FF4E15EE80): wraps the bitmap in a scratch bitmap brush (`GetScratchDrawBitmapBrushNoAddRef`, `CMILBrushBitmapLocalSetterWrapper`), makes a rectangle figure (`CParallelogramFigure::Set`) and fills it through `FillPath`.
- `DrawInfinitePath` (0x7FF4E15F18C): builds an infinite-extent parallelogram from the surface rect and calls `DrawPathInternal`.
- `DrawMesh2D(state, CMilGeometry2DDuce *, IMILBitmapSource *)` (0x7FF4E0D4770): `CMesh2DGeometryGenerator` feeds `AcceleratedFillPath` with a bitmap brush from `DeriveHWBrush`.
- `DrawMesh3D(state, BrushContext *, CMILMesh3D *, CBrushRealizer *, IMILEffectList *)` (0x7FF4E0EA564): `EnsureState` (3D), `CHwSurfaceRenderTargetSharedData::DeriveHWShader`, then `CHwShader::DrawMesh3D`. Under `Enter`/`CD3DUseContextGuard`.
- `DrawGlyphs(DrawGlyphsParameters &)` (0x7FF4E0D58A0): `EnsureState`, then `CD3DGlyphRunPainter::Paint` (the glyph run painter writes glyph quads from the glyph cache).
- `BlurShapes(state, CShapeBase *x4, CCapturedGlassColorizationParameters const *)` (0x7FF4E0CB260): when the high-quality flag is set in the glass parameters, `HighQualityBlurShapes` (0x7FF4E0CB494): Gaussian blur through `CHwBlurShader::BlurFirstStageIntoIntermediate` with the shared Gaussian shader (`GetHwGaussianBlurShader`), destination through `GetHwDestinationTexture`, then `HwShaderFillPath` (0x7FF4E0CB77C, the blur result is drawn with `CHwShader::DrawHwVertexBuffer`). Otherwise the blur is drawn as a plain fill. At feature level 10.0 and above the source is the target itself; below, a copy (`GetHwDestinationTexture`). OpenDWM: with `CContextState::m_fWindowBackdrop` the source is always `GetHwDestinationTexture(..., fWindowBackdrop = true)`: the window's capture. OpenDWM: the original's first pass blurs each shape's whole bounds, with everything between the figures of a `DwmEnableBlurBehindWindow` region of several parts. `GetBlurPieces` gathers the figures into at most 8 rectangles, joining those that are near, and the first pass covers only these. A draw more counts as 256 x 256 source pixels (measured on a physical card, two boxes break even a little below 200 x 200); when the bounds cost no more, they are blurred whole. The second pass is as it was, and so are the pixels (Blur_Pieces).
- `DrawMesh2D` / `ColorKey(IMILBitmapSource *, CColorKey const *, MilRectF const *)` (0x7FF4E15F230): a colour-key shader pass. Uses `CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef` to find the bitmap's device copy, `SetTexture`, `SetAlphaBlendMode`, `DrawPrimitiveUP`.

### Layers (GPU side)
- `BeginLayerInternal(CRenderTargetLayer *rec)` (0x7FF4E0CD580): under `Enter`/`CD3DUseContextGuard`; fails with `E_NOTIMPL` (0x80004001) at line 2207 if the record already has a clip shape (`rec+0x30`). Computes the surface-rect-clipped `opacity` test, `GetHwDestinationTexture` (line 2213; creates or reuses the layer's destination texture sized to the layer rect, with `shared+24` as the cache), and when `GetPartialLayerCaptureRects` allows, restricts the copy to those rects (`GetHwDestinationTexture` with rect count `v8`). `g_LockAndReadLayer` (a debug global) forces `CD3DDeviceLevel1::ReadTexture` on the layer texture (`ReadTexture(device, texture->+88)` and `(rec+64)->+128->+80`). OpenDWM: a capture (a layer with flags) is aligned to a multiple of 4 horizontally, because its blur takes every fourth texel: a partial redraw then takes the same ones as a whole one.
- `EndLayerInternal()` (0x7FF4E0CE36C): creates a `CEffectList` with the record's opacity and clip (`CEffectList::Add`), a `CHwTexturedColorSourceBrush` over the destination texture, and draws the rect with `AcceleratedFillPath` after `Ensure2DState` / `SetAsRenderTarget`. Requires the destination texture (`rec+0x40`). `SetClipRect` restores the target clip.

### Creation and misc
- `CreateRenderTargetBitmap(UINT w, UINT h, IntermediateRTUsage, TMILFlags<MilRTInitialization>, DXGI_FORMAT *fmt, bool alpha, ColorSpace, void **sharedHandle, IMILRenderTargetBitmap **out)` (0x7FF4E0ED5F8): rejects w or h > 0x1000000 with `E_INVALIDARG` (0x80070057, line 2011). If the object's validity check (`vtbl+280` of the IMILRenderTarget sub-object, i.e. `IsValid`-style) fails, returns `*out = &qword_7FF4E1892F0` (a static dummy) with S_OK. Format: keeps `R32G32B32A32_FLOAT`, `R16G16B16A16_FLOAT`, `R16G16B16A16_UNORM`, `R10G10B10A2_UNORM`, `R8G8B8A8_UNORM`, `R8_UNORM` and `B5G5R5A1..B8G8R8X8` family as they are; for other formats `GetPixelFormat` gives the format and `alpha = alpha && HasAlphaChannel(fmt)`. Low-precision alpha formats get a high-precision alternative (`GetHighPrecisionAlphaFormat`) when flag bit 0 of the MilRT flags is set. Creates the texture target with `CHwTextureRenderTarget::Create(w, h, device, displayId, fmt, alpha, colourSpace, sharedHandle, out)`; the display id is `this+0x528` when flag bit 2 is set (see open question 1), else `DisplayId::None` (error line 2140). Media-control counter increments (`_InterlockedAdd(data+21)`).
- `HrFindInterface` (0x7FF4E0ED55C): forwards to `CBaseRenderTarget::HrFindInterface` with `this - 1336`.
- `GetBits(RECT *, IMILBitmap *, int, int)` (0x7FF4E10C9DC): under `Enter` and `CD3DUseContextGuard`, if the surface is valid: `CD3DSurface::CopyPixelsToBitmap(m_pSurface, rect, 0, 0, bitmap, x, y)` (error line 0xA11 = 2577).
- `GetNumQueuedPresents` (0x7FF4E1554CC): 0.
- `GetRealizationCacheIndex` (0x7FF4E0E3370): `device->+0x18`.
- `GetSize(UINT *w, UINT *h)` (0x7FF4E0C8634): returns `this+0x10`, `this+0x14` (the `CBaseRenderTarget` size).
- `PopulateDestinationTexture(rect, POINT const *, CD3DTexture *)` (0x7FF4E0C8B28): `CD3DDeviceLevel1::CopySurfaceRect` from the surface into a texture level (`CD3DTexture::GetD3DSurfaceLevel`).
- `GetHwDestinationTexture(rect, rects?, count, ...)` (0x7FF4E0C9E2C): delegates to `CHwSurfaceRenderTargetSharedData::GetHwDestinationTexture`; first checks whether an existing `CHwDestinationTexture::Contains` the rect: the top layer's saved content when the layer has flags (a capture, `CBaseSurfaceRenderTarget.md` +0x38), which no layer of Windows 7's has. Its last `bool` is ignored in the binary (the blur passes `true`). OpenDWM: that `bool` is `fWindowBackdrop`. With it, the nearest capture layer under the layers above (a window's backdrop, `../../docs/accent-plan.md` §10) is taken when it contains the rect; without it, always a fresh copy.

## Constants
| Value | Name / meaning |
|---|---|
| 0x88980085 (-2003304315) | `WGXERR_*` (name not recovered): "already in 3D" (Begin3D) / "not in 3D" (End3D) |
| 0x88980007 (-2003304441) and 0x8898000A (-2003304438) | returned by the device layer when the device was lost or still drawing; `DrawPathInternal`, `EndLayer` and `DrawPathInternal` map them to S_OK |
| 0x08980001 (144179201) | "nothing to draw" from `EnsureClip`, `EnsureState`, `FillPath` (DXGI-style `S_FALSE`-like) |
| 0x80070057 | `E_INVALIDARG` (CreateRenderTargetBitmap size check) |
| 0x80004001 | `E_NOTIMPL` (BeginLayerInternal with an existing clip, line 2207) |
| 0x80004002 | `E_NOINTERFACE` (via CBaseRenderTarget::HrFindInterface) |
| 0x1000000 (16 Mi) | max width / height for `CreateRenderTargetBitmap` |
| 1368 (0x558) | in-3D flag |
| 0x528 | `CreateRenderTargetBitmap` reads the display id here (see open question 1) |
| device+2896 / +2912 / +2920 / +3992 | `CD3DDeviceLevel1` fields: 2D rasterizer state, 3D rasterizer states (cull mode 2 / other), `CHwRenderStateManager *`; see the D3D device docs |

## Relationships
- Base: `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>`.
- Subclasses: `CHwTextureRenderTarget` (+ `IRenderTargetCreator`), `CHwDisplayRenderTarget` (+ `IRenderTargetHWNDInternal` at +0x570; allocated 1528 bytes), `CHwHWNDRenderTarget`, `CHwFullScreenRenderTarget`.
- Uses: `CD3DDeviceLevel1` (device; `Enter`/`Leave`, `SetRenderTarget`, `SetClipRect`, `Clear`, `DrawPrimitiveUP`, `Present`, `ReadTexture`, `CopySurfaceRect`), `CHwRenderStateManager` (`ForceSet*`), `CHwSurfaceRenderTargetSharedData` (scratch brushes, destination textures, blur shaders), `CHwPipeline`/`CHwShaderPipeline`, `CFillTessellator`, `CShapeBase::SetupFillTessellator`, `CD3DGlyphRunPainter`, `CHwBlurShader`, `CEffectList`, `CHwTexturedColorSourceBrush`, `CD3DUseContextGuard`, `CMediaControl` (counter updates).
- Used by: the composition's drawing walkers (`CDrawingContext`), `CRenderTargetManager`, `CDesktopRenderTarget` family through `CMetaRenderTarget`.

## Open questions
1. **0x528 vs 0x530 (display id).** `CreateRenderTargetBitmap` reads `*(this+1320)` (0x528) when flag bit 2 is set, while the constructor writes `*(this+1328)` (0x530) and `GetDisplayId` reads 0x530. 0x528 lies in the last layer record's inline storage (the inline buffer ends at 0x530), so this looks like a genuine second field or a decompiler index slip. Verify in the asm of `CHwSurfaceRenderTarget::CreateRenderTargetBitmap` (0x7FF4E0ED5F8).
2. `Begin3D`: which exact error the second path returns. The Hex-Rays output sets `v4 = v6` only in the failing path; confirm the restore semantics with the asm.
3. The `+0x559` byte and `+0x548` alignment: no reader found in this class. Check `CHwDisplayRenderTarget` and `CHwTextureRenderTarget` readers (they set/clear it differently).
4. The vtable meaning of `+0x118` as `IsValid` (used by `Begin3DInternal`): the value in the table is `_purecall` here, so the check must read the subclass slot. Confirm which slot `CHwSurfaceRenderTarget::Begin3DInternal` calls (it uses `vtable+280` = 0x118).
5. `DrawPath` reads `state+352` and `state+384`: exact `CContextState` layout is needed (documented elsewhere).
6. Stack-capture line numbers are listed in the code only; the table of DoStackCapture lines per function is available with `fn.py` (not repeated here).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Layout corrected: +0x548 saved surface rect, +0x558 `m_fIn3D`, +0x559 `m_fZBufferEnabled`, +0x560 device, +0x568 surface. `EndLayerInternal` blends with mode 6 (`SourceOverNonPremultiplied`), so an opaque layer at 0.5 over opaque gives alpha 0.75.

## OpenDWM's filter-effect passes (`FilterEffects.md`, D7d)

Not in the original. `DrawFilterEffectPass(pass)` (`FilterEffectPass.h`; non-virtual, reached through the free
`DrawFilterEffectPass(IRenderTargetInternal *, pass)`, which takes a `GetType` of 1024 without a meta target for this
class): one draw of an effect's shader into this target, with the device held. Each input
(`GetFilterEffectInput`, 42301-42307) is a bitmap of device textures or a meta intermediate, whose part for this target's
realization cache index and display is taken (`CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRef`, as
`CBrushRealizer` does), its map and valid texels moved by that part's origin; its texture must be this device's (its
single contributor, `CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef`), else the pass fails
(`E_INVALIDARG`). Then `SetAsRenderTarget`, `Ensure2DState`, `CHwFilterEffectShaders::Draw` and
`ReleaseUseOfRenderTarget` (42311-42313).

## OpenDWM's primitive meshes (`PrimitiveMesh.md`, D7c-edges)

Not in the original. `FillPrimitiveMesh(context state, mesh, fill)` (non-virtual, reached through the free
`FillPrimitiveMesh`, as `DrawFilterEffectPass` is): a DirectComposition primitive's mesh filled as `DrawMesh2D` fills a
mesh, with the device held and the context in world space: the fill realized as `DrawPath` realizes one (its brush and
effects), the brush context's world-to-sample transform the identity and its sampling bounds the mesh's texture bounds
(`DeriveHWBrush`), then `AcceleratedFillPath` with `CPrimitiveMeshGenerator` (the vertices through the context state's
world-to-device transform, the brush times their coverage) and the context state's compositing mode. A clipped-out
target draws nothing; so do `MILERR_NONINVERTIBLEMATRIX` and `MILERR_BADNUMBER`, which succeed. Lines 42511-42517;
`FillPrimitiveMeshEntered` is the part inside the device's lock.

## OpenDWM: CopyRectTo (PORT10)

`CopyRectTo(const RECT &rcSource, CHwSurfaceRenderTarget *pDestination, const POINT &ptDest)`, for the magnifier's
slicer (`../../docs/magnifier-plan.md` §8; 10240 `CD3DDeviceLevel1::CopyPixelsToSlicerBitmap` 0x180133BB8): a GPU copy
(`CD3DDeviceLevel1::CopySurfaceRect`) of `rcSource` of this target's surface into the destination's at `ptDest`, with the
device held, then `Flush` so that another device sharing the destination's texture (the client's) sees it. Both targets
must be on this device (`E_INVALIDARG`, line 3170); a lost target copies nothing. Called on a display's target after it
presented: the copy reads the back buffer as Windows 7's screen capture does (`GetBits`, after the present).

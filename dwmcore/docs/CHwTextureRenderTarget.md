# CHwTextureRenderTarget

**Base:** `CHwSurfaceRenderTarget` (-> `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` -> `CBaseRenderTarget`) · **Implements:** `IMILRenderTarget` (primary, vptr at +0x00: 0x7FF4E179E90), `IMILRenderTargetBitmap` (sub-object: 0x7FF4E1796B0 with adjustor 1392), `IRenderTargetCreator` (+0x08: 0x7FF4E17EE40), `CMILCOMBase`/`CHwSurfaceRenderTarget` sub-object at +0x538 (0x7FF4E17F088) · **Size:** 1440 bytes (0x5A0), `ProcessHeap->Alloc(1440)` in `Create` (`CHwSurfaceRenderTarget` is 0x570, so the texture part adds 0x30)
**Source:** export/classes/CHwTextureRenderTarget.c (19 functions)

## Purpose
An **off-screen render target backed by a video-memory-only texture** (`CD3DVidMemOnlyTexture`) on one device. It is the HW realisation of `IMILRenderTargetBitmap` created by `CreateRenderTargetBitmap` (from the desktop, the layer code, the meta bitmap of the magnifier, and `CHwDisplayRenderTarget`'s child paths). Drawing is inherited from `CHwSurfaceRenderTarget`; this class adds the texture, its render-target view, its description and the "bitmap source" view that lets the texture be used as a bitmap later (`GetBitmapSource` builds a `CBitmapOfDeviceBitmaps` with a device colour source for the texture and a shared handle).

The texture is evictable (`CD3DResource::SetAsEvictable` in the destructor): when video memory is short, the device layer may release the contents and recreate them (`TryReleaseNonResidentVideoMemoryResources`).

## Field layout (additions to CHwSurfaceRenderTarget, 0x570 and up)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x570 | `CD3DVidMemOnlyTexture *` / `CD3DTexture *` | m_pTexture | created by `CD3DVidMemOnlyTexture::Create` in `Init`; its render-target view (`CD3DTexture::GetD3DSurfaceLevel`) is stored in `CHwSurfaceRenderTarget::m_pSurface` (+0x568) |
| +0x578 | `DXGI_FORMAT` (DWORD) | m_format | from `Create`'s `DXGI_FORMAT *` argument (after `CheckRenderTargetFormat`) `(guess)` |
| +0x57C | `DWORD` | m_displayId | the display the texture belongs to (`DisplayId` argument of `Create`) `(guess)` |
| +0x580 | `BYTE` | m_alpha | `alpha` argument `(guess)` |
| +0x584 | `ColorSpace` (DWORD) | m_colorSpace | colour space argument `(guess)` |
| +0x588 | `void *` | m_sharedHandle | the DXGI shared handle requested by the caller, when any `(guess)` |
| +0x590 | `CBitmapOfDeviceBitmaps *` | m_pDeviceBitmap | created by `GetBitmapSource` (`CBitmapOfDeviceBitmaps::Create(w, h, format, alpha, colour space, &this+0x590)`) `(guess offset)` |

Offsets in the 0x570..0x5A0 region are inferred from the constructor and `Create`; they are not all confirmed. The object layout relative to `CHwSurfaceRenderTarget` is the important part.

## Vtable
- Primary `CHwTextureRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E179E90: QI (0x7FF4E0ED5E4), AddRef (`CHwDisplayRenderTarget::AddRef` folded), Release (folded), GetPixelFormat (0x7FF4E0EC0C0, returns 0 `(guess: the texture's format is in the surface)`), HasPremultipliedAlpha (0x7FF4E0EC0D4), `SendGeometryModifiers` (no-op stub), GetColorSpace (0x7FF4E0EC0E4), `CFlipChain::ProcessSection` stub, GetBounds (0x7FF4E0E9810), Clear (0x7FF4E0EC0F4), Begin3D (0x7FF4E15FC60), End3D (0x7FF4E15FC70), GetDeviceTransform (`CBaseRenderTarget`), DrawBitmap / DrawMesh3D / DrawPath / DrawInfinitePath / BlurShapes / DrawMesh2D / DrawGlyphs (`CHwSurfaceRenderTarget`), ProcessSection stub, ColorKey (`CHwSurfaceRenderTarget`), BeginLayer/EndLayer/EndAndIgnoreAllLayers (`CBaseSurfaceRenderTarget`), GetBits (`CHwSurfaceRenderTarget`), GetType (1024), GetRealizationCacheIndex (`CHwSurfaceRenderTarget`), GetNumQueuedPresents (0x7FF4E15FCC4), `SendGeometryModifiers` stub, GetDisplayId (`CHwSurfaceRenderTarget`), ReadTexture (0x7FF4E15FCD0), `CHwSurfaceRenderTarget::BeginLayerInternal` (+0x108), `EndLayerInternal` (+0x110), IsValid (0x7FF4E0EC0AC, +0x118).
- `CHwTextureRenderTarget::vftable{for IMILRenderTargetBitmap}` at 0x7FF4E1796B0 (adjustor 1392): QI, AddRef, Release, GetPixelFormat, HasPremultipliedAlpha, `IgnoreAlphaChannel`, GetColorSpace, GetCustomColorSpaceInfo, GetBounds, Clear, Begin3D, End3D, `GetBitmapSource` (0x7FF4E0E9BE8), `GetCacheableBitmapSource` (0x7FF4E15FC7C), ProcessSection stub, GetNumQueuedPresents, `CMilMatrixCameraDuce::ShouldComputeClipPlanes`, `SendGeometryModifiers`.
- `CHwTextureRenderTarget::vftable{for IRenderTargetCreator}` at 0x7FF4E17EE40: `CreateRenderTargetBitmap` (`CHwSurfaceRenderTarget` implementation, 0x7FF4E0ED5F8).
- `CHwTextureRenderTarget::vftable{for CHwSurfaceRenderTarget}` at 0x7FF4E17F088 (CMILCOMBase sub-object at +0x538): QI thunk, AddRef, Release, deleting destructor thunk (0x7FF4E0E918C), `HrFindInterface` (0x7FF4E0ED51C).

## Methods

### 0x7FF4E0ED77C `static Create(UINT w, UINT h, CD3DDeviceLevel1 *dev, DisplayId, DXGI_FORMAT *fmt, bool alpha, ColorSpace, void **sharedHandle, CHwTextureRenderTarget **out)` (105 lines)
1. `dev->CheckRenderTargetFormat(*fmt)`; a format the device cannot render to fails with the device's error.
2. Allocates 1440 bytes; constructs (`CHwTextureRenderTarget(dev, fmt, alpha, colour space, displayId)`).
3. `Init(w, h, sharedHandle)`; on failure releases the object.
4. Returns the object through `out`.

### 0x7FF4E0ED410 `CHwTextureRenderTarget(CD3DDeviceLevel1 *dev, DXGI_FORMAT, bool alpha, ColorSpace, DisplayId)` (29 lines)
Calls `CHwSurfaceRenderTarget(dev, format, displayId)` (the surface base), sets the vptrs (primary `{IMILRenderTarget}`, creator, bitmap sub-object, CMILCOMBase sub-object), stores format/alpha/colour space.

### 0x7FF4E0ED89C `Init(UINT w, UINT h, void **sharedHandle)` (71 lines)
1. `CBaseRenderTarget::Init` (sets size and rectangles, colour-space cutoff).
2. `GetSurfaceDescription(w, h, &desc)` (`D3D10_TEXTURE2D_DESC`, 59 lines): width/height, `DXGI_FORMAT`, mip levels 1, sample count 1, `D3D10_USAGE_DEFAULT`, `D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE`, `GetMinimalTextureDesc` for the size class.
3. `CD3DVidMemOnlyTexture::Create(dev, &desc, ...)` creates the texture in video memory only.
4. `CD3DTexture::GetD3DSurfaceLevel` gives the render-target view; it is stored in `m_pSurface` (+0x568).

### 0x7FF4E0E9BE8 `GetBitmapSource(IMILBitmapSource **out)` (152 lines)
Returns a bitmap view of the texture: when the texture has no `CBitmapOfDeviceBitmaps` yet, creates one (`CBitmapOfDeviceBitmaps::Create(w, h, format, alpha, colour space)`), creates a device colour source for the texture (`SetDeviceBitmapColorSource(surfaceId, displayId, sharedHandle, source)`), and `AddUpdateRect` for the full rectangle (the texture is the writer). `Enter`/`Leave` around the device calls. Returns the bitmap as `IMILBitmapSource` (AddRef'd).

### 0x7FF4E15FC7C `GetCacheableBitmapSource(IMILBitmapSource **out)` (33 lines)
Like `GetBitmapSource` but returns the cacheable view (the same bitmap, marked for the bitmap cache of the device).

### 0x7FF4E0EC0AC `IsValid()`
Returns whether the texture is still valid (`CD3DVidMemOnlyTexture::IsValid`, through `CD3DResource`).

### 0x7FF4E0EC0C0 `GetPixelFormat(DXGI_FORMAT *out)`
Writes `m_format` (returns 0).

### 0x7FF4E0EC0D4 `HasPremultipliedAlpha()`, 0x7FF4E0EC0E4 `GetColorSpace()`
Return the stored alpha and colour space.

### 0x7FF4E0EC0F4 `Clear(D3DCOLORVALUE const *, CAliasedClip const *)`
Calls `CHwSurfaceRenderTarget::Clear` (the surface clear with the texture as target).

### 0x7FF4E15FC60 / 0x7FF4E15FC70 `Begin3D`, `End3D`
Forward to `CHwSurfaceRenderTarget::Begin3D/End3D`, with the texture's 3D state.

### 0x7FF4E15FCC4 `GetNumQueuedPresents(UINT *)` and 0x7FF4E15FCD0 `ReadTexture()`
`GetNumQueuedPresents` writes 0 (no swap chain). `ReadTexture` reads the texture back (`CD3DDeviceLevel1::ReadTexture`) for debugging.

### 0x7FF4E0E91DC `~CHwTextureRenderTarget()`
Under `dev->Enter()`: `CD3DResource::SetAsEvictable(texture)` (the texture may be dropped under memory pressure), releases the device bitmap, then `~CHwSurfaceRenderTarget` and `dev->Leave()`.

### 0x7FF4E0ED51C `HrFindInterface` and 0x7FF4E0ED5E4 `QueryInterface`
Accept the `IMILRenderTargetBitmap`/`IRenderTargetInternal`/`IMILBitmapSource` IIDs (see CBaseRenderTarget) and `IUnknown`; forward to `CHwSurfaceRenderTarget::HrFindInterface` / `CMILCOMBase::InternalQueryInterface`.

### 0x7FF4E0E9810 `GetBounds(MilRectF *)`
Calls `CBaseRenderTarget::GetBounds` (the size rectangle).

## Constants
| Value | Meaning |
|---|---|
| 1440 (0x5A0) | object size |
| 1024 | `GetType` (inherited from the render target base) |
| `D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE` | texture bind flags (from `GetSurfaceDescription`) `(guess from usage)` |
| `D3D10_USAGE_DEFAULT` | texture usage |
| 1 | mip levels |
| Source lines | 273 (HrFindInterface), 431 (Init), 503 (GetSurfaceDescription), 563, 576 (Begin3D, End3D), 585 (GetCacheableBitmapSource) |

## Relationships
- Base: `CHwSurfaceRenderTarget`. Created by: `CHwSurfaceRenderTarget::CreateRenderTargetBitmap` (IRenderTargetCreator slot), `CMetaRenderTarget::CreateRenderTargetBitmap` (per display, through `CMetaBitmapRenderTarget::Init`).
- Uses: `CD3DDeviceLevel1` (`CheckRenderTargetFormat`, `Enter/Leave`, `ReadTexture`), `CD3DVidMemOnlyTexture`, `CD3DTexture`, `CD3DResource::SetAsEvictable`, `CBitmapOfDeviceBitmaps` (device bitmap), `CHwSurfaceRenderTargetSharedData` (not directly; drawing uses it through the surface base).
- Used by: `CMetaBitmapRenderTarget` (children), `CHwDisplayRenderTarget`'s `CreateRenderTargetBitmap` path, `CSlaveOffScreenRenderTarget` (magnifier).

## Open questions
1. Field offsets 0x578..0x590 are inferred; confirm from the constructor (line 243, 0x7FF4E0ED410) and from `Create` (line 325).
2. `GetSurfaceDescription` bind flags and the `GetMinimalTextureDesc` size rule: read 0x7FF4E0ED974 lines 503-561.
3. `GetBitmapSource` (152 lines): the exact `AddUpdateRect` rectangle and whether the writer is the texture's own id: read 0x7FF4E0E9BE8.
4. The `Create` error-handling for `CheckRenderTargetFormat`: the stack-capture line numbers in the listing were not all matched.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`GetBitmapSource` needs `CBitmapOfDeviceBitmaps`, a stub until layer 10 (`Create` returns E_NOTIMPL).

## OpenDWM: IID_CHwTextureRenderTarget (PORT10)

`HrFindInterface` also answers OpenDWM's `IID_CHwTextureRenderTarget` ({3B1344A6-8902-4B83-918C-E59331C7E62C}) with the
object itself, so that `CMetaBitmapRenderTarget::SliceFrom` can copy into a client's texture
(`CHwSurfaceRenderTarget::CopyRectTo`; the magnifier's slicer, `../../docs/magnifier-plan.md` §8).

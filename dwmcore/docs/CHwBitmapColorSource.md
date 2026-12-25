# CHwBitmapColorSource
**Base:** `CHwTexturedColorSource` (whole base; see that doc, it carries the `CMILRefCountBase` refcount and the device pointer at +0x10) · **Implements:** `IHwPrimaryColorSource` via the textured base (`SendOperations`, `SendDeviceStates`, `SendVertexMapping`, `SendShaderData`, `IsOpaque`, `Realize`, `IsValid`, `GetDirtyRects`) · **Size:** 0x138 bytes (312, from `CHwBitmapColorSource::Create`: `g_pProcessHeap->Alloc(312)` at `0x7FF4E0E15B4`)
**Source:** export/classes/CHwBitmapColorSource.c (39 functions, 2731 lines)

**Coverage note:** this doc was written from the constructor, `Create`, `Realize`, `IsValid`, `IsRealizationValid`, `FillTexture`, `SendVertexMapping`, `SendDeviceStates`, the reuse-list release, and the derivation entry point `DeriveFromBitmapAndContext`. The realization-size maths (`ComputeRealizationParameters`, `ComputeRealizationSize`, `ComputeMinimumRealizationBounds`, `CalcTextureTransform`, `CheckRequiredRealizationBounds`), the upload (`PushTheSourceBitsToVideoMemory`, `PrepareToPushSourceBitsToVidMem`, `FillTextureWithTransformedSource`), and the reuse machinery (`CheckAndSetReusableSource(s)`, `UpdateFromReusableSource`, `AddToReusableRealizationSourceList`, `DoPrefilterDimensionsMatch`, `AdjustLayoutForConditionalNonPowerOfTwo`, `ReconcileLayouts`) are summarised only from their names and call sites; they are listed under Open questions for a second pass.

## Purpose
A HW colour source that **samples a bitmap** (a `CBitmap` or its `IMILBitmapSource`) through a **realized texture**: a D3D texture (`CD3DVidMemOnlyTexture`, `BindFlags = SHADER_RESOURCE`) that holds the part of the bitmap the current draw needs, at the resolution the draw needs (possibly scaled, possibly converted to a DXGI format the device samples well, possibly colour-keyed). The texture is filled from the source by `FillTexture` (scale and convert on the CPU, then copy) and kept valid while the source does not change. The shader sees one texture stage plus sampler constants (`SendVertexMapping` emits the texel-clamp constants, `SendDeviceStates` binds the texture).

Created by `CHwBitmapCache` for a bitmap plus a set of cache parameters (format, flags, size, sub-rect, colour key), so one realized texture is shared between identical draws (see `CHwBitmapCache.md`). `DeriveFromBitmapAndContext` is the entry: it either returns a solid-colour texture source for a device bitmap without content (`CHwSolidColorTextureSourcePool::RetrieveTexture`) or computes the realization parameters, asks `CHwBitmapCache::GetBitmapColorSource` for a (possibly shared) source, and binds the transform with `SetBitmapAndContext`.

## Field layout (real object; offsets from the constructor and accessors)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x5F | | (CHwTexturedColorSource, see its doc) | `CMILRefCountBase` vptr/refcount, device at +0x10 (`CD3DDeviceLevel1*`), textured-source fields to +0x5F |
| +0x54 | `BYTE` | m_flag54 | from `CacheParameters+4` (ctor argument `a5`) |
| +0x58 | `UINT` | m_mode58 | from `CacheParameters+8` (ctor `a6`) |
| +0x60 | `IMILBitmapSource*` | m_pBitmapSource | the source bitmap (`FillTexture` reads it); `CBitmapOfDeviceBitmaps` or `CBitmap` behind it |
| +0x68 | `UINT` | m_realizedWidth? | (guess) realization width used by `IsRealizationValid`/`FillTexture` (DWORD index 26-27 used as the destination rect) |
| +0x70..+0x7C | `RECT`-like | m_destRect | `+0x68/+0x6C` (= DWORD 26,27) and `+0x70/+0x74`: destination rectangle; `FillTexture` tests the texture size (`desc.Width/Height` at +0xC0/+0xC4) against `(+0x78 - +0x68, +0x7C - +0x6C)` (guess on the exact names) |
| +0x80 | `UINT` | m_displayId | `CacheParameters+68`; the display the realization targets (ctor `a8`); `DisplayId::None` is the default in the derive path |
| +0x88 | `CD3DVidMemOnlyTexture*` | m_pTexture | the realized texture (`CreateTexture` writes it; `Release`d in dtor via vt[1]); `SendDeviceStates` binds it |
| +0x90 | `UINT` | m_validMip? | (guess) texture-valid bookkeeping; 0 in ctor |
| +0x98 | `DWORD` | m_colourSpace? | (ctor `a7`, `CacheParameters+...`); stored at +0xEC by the ctor (see below) |
| +0xB8 | `void*` | m_pRealizationOwner | (ctor argument `a3`/`r8`: the CBitmap of the cache entry (guess); `Release`d via vt[2] in dtor) |
| +0xC0..+0xEB | `D3D10_TEXTURE2D_DESC` (0x2C) | m_desc | the texture description, copied in the ctor from `GetD3DSDRequired` (see Methods). `Width` at +0xC0, `Height` at +0xC4, `Format` at +0xC8, `BindFlags` at +0xD8 |
| +0xEC | `DWORD` | m_extra | ctor `a7` (the out value of `GetD3DSDRequired`; not set there, see Open questions) |
| +0xF0 | `CHwBitmapColorSource*` | m_pNextReusable | next entry of the reusable realization-source list (`ReleaseRealizationSources` walks it via `+0xF0` of each entry); `Release`d via vt[1] |
| +0xF8 | `IUnknown*` | m_pSourceRef | a referenced source/brush; released in dtor via vt[2] (AddRef/Release style: `vt[2]` = Release) |
| +0x100 | `UINT` | m_srcWidth | source/realization width used for the texel-clamp constants (`SendVertexMapping` reads it as `a1[48]` = +0xC0 is the texture width; this field is `a1[64]`, see Open questions) |
| +0x108 | `CColorKey` (0x20) | m_colorKey | colour-key range (ctor `CColorKey::CColorKey` at `this+268`, i.e. `+0x10C`; the decompile uses `a1+268`) |
| +0x12C | `UINT` | m_filterMode | `SendVertexMapping` uses it as `a1[75]`: 0 = no clamp constants; 1 and 3 select sampler mode; 4 = skip. |
| +0x130 | `UINT` | m_wrapMode | `SendVertexMapping` uses it as `a1[76]`; a value 3 adds bit 2 to the flags it sends. |

Summary of the valid rectangle used by `Realize`/`IsRealizationValid`: four DWORDs at `+0x94..+0xA0` (`DWORD 37..40`) hold the rectangle of the texture that is currently valid (cleared to 0 when a texture is created), and `+0xA8..+0xB4` (`DWORD 42..45`) the rectangle the current draw needs. `IsRealizationValid` tests the second inside the first, then `IsRealizationCurrent`.

(The byte offsets in this table are verified only where stated in the code paths listed; the names are mine.)

## Vtable
`CHwBitmapColorSource::vftable` (its primary, slot 0 = dtor `0x7FF4E0DE3A4`; the `IHwPrimaryColorSource` methods are the textured base's slots, overridden here as below: `SendDeviceStates` `0x7FF4E0BEFD8`, `SendVertexMapping` `0x7FF4E0BFED0`, `Realize` `0x7FF4E0C5150`, `IsValid` `0x7FF4E0C5260`, `GetDirtyRects` `0x7FF4E0C65A0`, `IsOpaque` `0x7FF4E0C7660`). The complete table was not dumped in this pass (the vtable is large; see `vtables.txt`).

## Methods (the read ones)
### 0x7FF4E0DDA1C `CHwBitmapColorSource::CHwBitmapColorSource(CD3DDeviceLevel1 *device, CBitmap *bmp, D3D10_TEXTURE2D_DESC const &desc, bool flag54, ColorSpace cs?, UINT mode58, int ?, DisplayId display)`
```
CHwTexturedColorSource::CHwTexturedColorSource(this, device)
vptr = CHwBitmapColorSource::vftable
m_displayId = display                     // +0x80
m_pRealizationOwner = bmp                 // +0xB8 (guess)
memcpy(m_desc, desc, 0x2C)                // +0xC0..+0xEB
m_extra = extra                           // +0xEC
m_pSourceRef = NULL                       // +0xF8
m_colorKey = CColorKey()                  // +0x10C..+0x12B (min = 1, max = 0: empty)
m_pTexture = NULL                         // +0x88
m_flag54 = flag54; m_mode58 = mode58      // +0x54, +0x58
the remaining fields (+0x60, +0x68..+0x7C, +0x90..+0xB4, +0xF0, +0x100, +0x12C, +0x130 …) zeroed or set to 0
```

### 0x7FF4E0DE3A4 `CHwBitmapColorSource::~CHwBitmapColorSource(void)`
`vptr = CHwBitmapColorSource::vftable`; `Release(m_pTexture)` (vt[1], +0x88); `Release(m_pSourceRef)` (vt[1], +0xF8)... the decompile releases `+0x88` (vt[1]), `+0xF0` (vt[1]) and `+0xF8` (vt[2]); then `CHwTexturedColorSource::~CHwTexturedColorSource(this)`.

### 0x7FF4E0E1330 `GetD3DSDRequired(CD3DDeviceLevel1 const*, CacheParameters const &cp, D3D10_TEXTURE2D_DESC *desc, UINT *out)`
```
desc.BindFlags      = 8   (D3D10_BIND_SHADER_RESOURCE)
desc.Width          = cp.width      (cp+0x2C = DWORD 11)
desc.Height         = cp.height     (cp+0x38 = DWORD 14)
desc.MipLevels      = 1
desc.ArraySize      = 1
desc.Format         = cp.format     (cp+0 = DWORD 0)
desc.SampleDesc     = {1, 0}
desc.Usage          = D3D10_USAGE_DEFAULT (0)
desc.CPUAccessFlags = 0
desc.MiscFlags      = 0
```
(`out` is not written; the caller passes a dummy. The caller `Create` adds `BindFlags |= 0x20` (D3D10_BIND_RENDER_TARGET) when the byte `r10` is set, i.e., when the source is used as a render target.)

### 0x7FF4E0E15B4 `HRESULT Create(CD3DDeviceLevel1 *device, CBitmap *bmp, CacheParameters const &cp, bool asRenderTarget, CHwBitmapColorSource **out)` (static)
```
GetD3DSDRequired(device, cp, &desc, &dummy)
if (asRenderTarget) desc.BindFlags |= 0x20
p = g_pProcessHeap->Alloc(312)
obj = p ? ctor(p, device, bmp, &desc, cp.byte4, cp.dw8, cp.int?, cp.dw68) : NULL
*out = obj
if (obj) obj->vt[0]() (AddRef -> 1) else { hr = E_OUTOFMEMORY; DoStackCapture(hr, 0x6AF (1711)) }
```

### 0x7FF4E0E1378 `HRESULT CreateTexture(void **ppTexture)`
`CD3DVidMemOnlyTexture::Create(&m_desc, ppTexture == NULL, device, &m_pTexture, ppTexture)`; `DoStackCapture(hr, 0xA60 (2656))` on failure. (The flag argument is true when no output pointer is requested, i.e., a texture that is only stored in `m_pTexture`.)

### 0x7FF4E0C5150 `HRESULT Realize(void)`
```
if (m_pTexture && !m_pTexture->vt[3]())        // texture lost (IsValid false)
    { m_pTexture->Release(); m_pTexture = NULL }
if (m_pTexture) {
    if (IsRealizationValid()) goto release     // the texture already holds what the draw needs
} else {
    hr = CreateTexture(NULL)                    // DoStackCapture 3854 (0xF0E) on failure
    valid rect (+0x94..+0xA0) = 0
}
if (m_pOwner (+0xB8?) == NULL || m_pOwner->vt[6]() != 1)      // not an already-current source
    hr = FillTexture()                          // DoStackCapture 3873 (0xF21) on failure
else {
    copy the current rectangle (+0xA4..+0xB0) into +0x94..+0xA0; if (owner) owner->vt[5](owner+0x30, &valid_rect)
}
release: ReleaseRealizationSources()            // walks the reusable list at +0xF0 and Releases them
return hr
```
(The `vt[6]() == 1` test on the owner means "the owner already holds the realization" (the reuse path). The decompile's signs for the owner's sub-object are as read.)

### 0x7FF4E0C51EC `bool IsRealizationValid(void)`
`needed` rectangle (+0xA8..+0xB4) inside the valid rectangle (+0x94..+0xA0) (with the rule that an empty needed rectangle counts as valid) AND `IsRealizationCurrent()` (`0x7FF4E0C4740`) → true. Otherwise false.

### 0x7FF4E0C5260 `bool IsValid(void)`
`m_pTexture != NULL && m_pTexture->vt[3]() != 0` (texture still valid on the device).

### 0x7FF4E0C5DDC `HRESULT FillTexture(void)`
```
src = m_pBitmapSource (+0x60)
if (m_flag...(+0x108) != 0) {                               // colour-keyed: CBitmapColorKey::Create(src, &m_colorKey, &key)
    hr = CBitmapColorKey::Create(src, &m_colorKey, &key)   // DoStackCapture 0xAD0 (2768) on failure
    src = key + 0x10                                        // the key's IMILBitmapSource view
}
if (realized size (+0x78,+0x7C) != the requested size (+0x100 ...)) {
    // scale: WIC factory -> CreateBitmapScaler (IWICImagingFactory slot 11, +0x58) -> QI IMILBitmapScaler
    // scaler->Initialize(src, w, h, mode 3)  (vt slot 9 = +0x48)    // DoStackCapture 2798..2806 (0xAEE..0xB06)
    src = scaler
}
hr = DXGIFormatFromIBitmapSource(src, &fmt, &premult, NULL)       // DoStackCapture 2819 (0xB03)
if (m_desc.Format (+0xC8 = desc.Format, DWORD 52) != fmt && !IsNoAlphaFormOf(fmt, desc.Format)) {
    hr = CFormatConverter::HrConvertBitmapNoHalftone(…, src, &converted)   // DoStackCapture 2852 (0xB24)
    src = converted
}
if (desc.Width < (+0x78 - +0x68) || desc.Height < (+0x7C - +0x6C)) hr = 0x88980000 (WGXERR?), DoStackCapture 2876 (0xB3C)
hr = FillTextureWithTransformedSource(src, premult?)               // DoStackCapture 2880 (0xB40)
release temporaries (src, scaler, key, factory object)
```
The first branch condition is `*(this+264)` (byte) = the colour-key flag; the scale condition compares (+0x78, +0x7C) with (+0x100, +0x104) which are the realization size fields (DWORD 30,31 vs 64,65 in the decompile) — the names are mine.

### 0x7FF4E0C5F10 `HRESULT FillTextureWithTransformedSource(IMILBitmapSource *src, BOOL alias)`
Not read in this pass (about 230 lines). It computes the transformed destination rectangle and copies through `PushTheSourceBitsToVideoMemory`, using `CacheParameters` and the transform.

### 0x7FF4E0C61B0 `HRESULT PushTheSourceBitsToVideoMemory(UINT flags, TMilRect<UINT> *rc, IMILBitmapLock *lock)`
Uses the lock (IMILBitmapLock slots 4 = `GetStride` and 5 = `GetDataPointer`, see `CBitmapLock.md`), obtains the D3D sub-resource via the texture (`D3DSurfaceLevel`, `DoStackCapture 0xE6B (3691)` on failure), converts the source format if needed (`DXGIFormatFromIBitmapLock`), and calls `CD3DDeviceLevel1::UpdateSubresource` (`CHwBitmapColorSource.c:~394`) with the lock's data. Updates `g_dwTextureUpdatesPerFrame` (an `InterlockedExchangeAdd` counter, global) with the number of bytes uploaded. Details not read in this pass.

### 0x7FF4E0BEFD8 `HRESULT SendDeviceStates(UINT64 a, UINT slot)`
```
hr = CHwTexturedColorSource::SendDeviceStates(this, a, slot)      // DoStackCapture 3925 (0xF55) on failure
hr = CD3DDeviceLevel1::SetTexture(device, slot, m_pTexture)         // DoStackCapture 3927 (0xF57) on failure
```
(`SetTexture` binds the realized texture to the shader texture stage `slot`.)

### 0x7FF4E0BFED0 `HRESULT SendVertexMapping(builder, MilVertexFormatAttribute attr)`
```
hr = CHwTexturedColorSource::SendVertexMapping(this, builder, attr)     // DoStackCapture 3950 (0xF6E) on failure
if (m_filterMode (+0x12C) != 0 && m_filterMode != 4) {
    hr = CHwTexturedColorSource::MVFAttrToCoordIndex(attr, &coordIndex) // DoStackCapture 3975 (0xF87)
    W = desc.Width (+0xC0), H = desc.Height (+0xC4)
    c[0] = 1.0/W;  c[1] = 1.0/H;  c[2] = (W - 2.0)/W;  c[3] = (H - 2.0)/H
    flags = (m_filterMode == 3) ? 3 : 1;   if (m_wrapMode (+0x130) == 3) flags |= 4
    hr = builder->vt[9](builder, coordIndex, c, flags)                  // DoStackCapture 4000 (0xFA0) on failure
}
```
So a bitmap source contributes **one texture coordinate set** with a texel-clamp rectangle: UV inset by one texel on each side (`(W-2)/W`), to keep bilinear filtering inside the realized area. The `vt[9]` slot of the builder is the "texture coordinate / sampler constant" emitter (see `CHwPipelineBuilder`, outside group 7).

### 0x7FF4E0C46C0, 0x7FF4E0C4740 `SetBitmapAndContextCacheParameters` / `IsRealizationCurrent`
Not read in this pass. `IsRealizationCurrent` compares the realization's cache serial with the source's current serial (`CBitmap::m_serial`, see `CBitmap.md`, real+0xA8).

### 0x7FF4E0C4828 `HRESULT DeriveFromBitmapAndContext(device, IMILBitmapSource *src, CBitmap *bmp, CHwBitmapCache *cache, …, BitmapToXSpaceTransform const *xf, float opacity, int ?, … CacheContextParameters *cp, CHwBitmapColorSource **out)`
```
if (cache) cache->AddRef() else cache = CHwBitmapCache::RetrieveFromBitmapSource(src, device, &bmp, &cache)
if (bmp && bmp->vt[6]() == 2) {                       // device bitmap (CBitmapOfDeviceBitmaps)
    state = CBitmapOfDeviceBitmaps::GetValidContentStateForTargetedDisplay(bmp, cp.display)
    if (state == 2) out-display = cp.display          // valid on the target: use it
    else if (state == 0) {                              // no valid content: solid colour
        color = (0,0,0, HasAlphaChannel(cache) ? 0 : 1)
        CHwSolidColorTextureSourcePool::RetrieveTexture(device+0xF50, &color, &tex)   // DoStackCapture 468 (0x1D4)
        tex->+0x50 = cp.dw8; *out = tex
    }
}
if (!*out) {
    params = ComputeRealizationParameters(device, src, cp.format, cp.dw28?, cp.dw8, cp.byte12, opacity, subrect?, … )  // DoStackCapture 497 (0x1F1)
    hr = CHwBitmapCache::GetBitmapColorSource(device, src, bmp, &params, cp, cache, out, &reuse, resourceCache)    // DoStackCapture 515 (0x203)
    hr = SetBitmapAndContext(*out, subrect?, bounds, xf, &params, reuse)
}
release bmp, cache
```
(DoStackCapture 447 (0x1BF) is the `GetCacheEntry`-style failure on the device-bitmap branch.)

### 0x7FF4E0F4CD8 / 0x7FF4E0F4C50 `ComputeMinimumRealizationBounds(...)`
The texels a primitive samples, widened by the filter (`src/CHwBitmapColorSource.cpp`). A wrapped axis keeps the whole
bitmap unless the bounds lie inside it; a clamped one is cut to it. **OpenDWM** (D7c): each axis by its own address mode
(`ConvertWrapModeToTextureAddressModes`); the binary's modes wrap both axes or neither.

### 0x7FF4E1166E0 `ReleaseReferencesToBits(bool)`
Not read in this pass (drops the references to the source bits held by the realization).

### 0x7FF4E15771C `AddToReusableRealizationSourceList(CHwBitmapColorSource *&)`
Not read in this pass (links `this` into the `+0xF0` list of the reusable realization sources).

## Constants
- `D3D10_BIND_SHADER_RESOURCE` = 8, `D3D10_BIND_RENDER_TARGET` = 0x20, `D3D10_USAGE_DEFAULT` = 0.
- Texel clamp: `1/W`, `1/H`, `(W-2)/W`, `(H-2)/H`.
- Sampler flags sent with the clamp: 1 (default), 3 (`m_filterMode == 3`), +4 (`m_wrapMode == 3`).
- Device offset of the solid-colour texture pool: `+0xF50` (3920).
- Global `g_dwTextureUpdatesPerFrame` (counter of uploaded bytes or texels).
- Scale mode `3` passed to `IMILBitmapScaler::Initialize`.
- HRESULTs: `E_OUTOFMEMORY` `0x8007000E`; `0x88980000` (`MIL` WGX error, name not verified) for "texture too small for the rectangle" (DoStackCapture 2876).
- `DoStackCapture` lines (decimal): 447, 468, 497, 515, 1711, 2656, 2768, 2798, 2799, 2801, 2806, 2819, 2852, 2876, 2880, 3691, 3854, 3873, 3925, 3927, 3950, 3975, 4000.

## Relationships
- Base: `CHwTexturedColorSource` (`CHwTexturedColorSource.md`), therefore `CMILRefCountBase`.
- Created by `CHwBitmapCache` (`CHwBitmapCache.md`) and by the brush layer (`CHwBitmapBrush`).
- Uses: `CD3DDeviceLevel1` (`SetTexture`, `UpdateSubresource`, `Create` helpers), `CD3DVidMemOnlyTexture::Create`, `CBitmapColorKey::Create` (`CBitmapColorKey.md`), `CFormatConverter::HrConvertBitmapNoHalftone` (`CFormatConverter.md`), `DXGIFormatFromIBitmapSource`, `IsNoAlphaFormOf`, `CBitmapOfDeviceBitmaps::GetValidContentStateForTargetedDisplay`, `CHwSolidColorTextureSourcePool::RetrieveTexture` (`CHwSolidColorTextureSourcePool.md`), `WICCreateImagingFactory_Proxy_0`, `IMILBitmapScaler`.
- Its `IHwPrimaryColorSource` contract is used by the pipeline: `SendVertexMapping` (texcoord constants), `SendDeviceStates` (texture binding), `SendOperations` (inherited).

## Open questions
1. Field names and offsets in the 0x90..0x130 range are only partly verified: `a1[48]`/`a1[49]` (= +0xC0/+0xC4) are the descriptor width/height (confirmed by `GetD3DSDRequired`); `a1[64]`/`a1[65]` (= +0x100/+0x104) and `a1[75]`/`a1[76]` (= +0x12C/+0x130) are used as mode/size fields. Confirm with `disasm/CHwBitmapColorSource.asm` before the re-implementation fixes them.
2. The constructor's stores for `+0xB8` (`v9`) and `+0xEC` (`a7`) come from LTCG-merged argument registers; the parameter list in the decompile is not fully typed. The `GetD3DSDRequired` output `*a4` is never written (the value stored at +0xEC is therefore uninitialised), so this parameter may be a dead argument (LTCG specialisation).
3. `Realize` `IsRealizationValid` / `IsRealizationCurrent` / `ComputeRealizationParameters` / `ComputeRealizationSize` / `CheckRequiredRealizationBounds` / `CalcTextureTransform` / `ComputeMinimumRealizationBounds` (2 overloads) / `AdjustLayoutForConditionalNonPowerOfTwo` / `ReconcileLayouts` / `CheckAndSetReusableSource(s)` / `UpdateFromReusableSource` (~280 lines) are the bulk of the unread code: the realization size, the texel mapping for non-power-of-two textures and the reuse of realized textures between sources. Second pass needed.
4. `PushTheSourceBitsToVideoMemory` and `PrepareToPushSourceBitsToVidMem` (`0x7FF4E0C61B0`, `0x7FF4E0C63E8`): upload path, details (which lock slots, partial updates, `UpdateSubresource` box) to be documented.
5. The IHwPrimaryColorSource vtable of this class (full slot list) is not dumped; `vtables.txt` has it under `CHwBitmapColorSource::vftable` (`0x7FF4E175930`, 15 lines in the extracted table).

## Nested: CHwBitmapColorSource::CacheContextParameters (0x50 bytes)
The **request context** of a bitmap draw, built from the MIL brush and the drawing context before the realization is chosen. It is the input of `CHwBitmapCache::GetBitmapColorSource` (`ctx`) and of `CHwBitmapCache`'s "last used" check (`CHwBitmapCache.md`). Its derived counterpart is `CacheParameters` (0x98 bytes, the first DWORD is the DXGI format; `GetD3DSDRequired` reads the width at +0x2C and the height at +0x38 of it).

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | m_owner | the brush / context pointer the parameters were built from (ctor argument, not a key) |
| +0x08 | `UINT` | m_interpMode | from the context state (`+84` of the state at `+352`) |
| +0x0C | `BYTE` | m_flag12 | from the context state (`+88`); cleared when the media control is active (ctor 1). Used by `ChooseBitmapColorSource`: a flagged request is not stored as "last used" unless the mode uses mipmaps |
| +0x10 | `UINT` | m_arg16 | ctor argument (format class / display-related value; ctor 2 takes it as the 4th argument) |
| +0x14 | `BYTE` | m_flag20 | ctor argument (`a5` / `a6`) |
| +0x18 | `UINT` | m_arg24 | ctor argument |
| +0x1C | `UINT` | m_arg28 | ctor argument (the size/layout key starts at +0x0C in the derived struct) |
| +0x20 | `UINT` | m_brushFlags | the brush's flags DWORD (brush +0xE4) |
| +0x24 | `UINT` | m_brushSerial | the brush's DWORD at +0x60 (serial of the brush content) |
| +0x28 | `UINT` | m_brushState | the brush's DWORD at +0xB0 |
| +0x2C | `BYTE` | m_hasColorKey | 1 when the brush carries a colour key (brush flags bit 1 set) |
| +0x30 | `CColorKey` (0x20 bytes) | m_colorKey | the brush colour key (copied from the brush when `m_hasColorKey`), otherwise the empty key (min 1, max 0) |

Two constructors: `CacheContextParameters(device, CContextState const*, CMILBrushBitmap*, ..., int, bool, int, int)` (0x7FF4E0BB3BC) builds the record from a brush and context; `CacheContextParameters(bool)` (0x7FF4E0DDC94) only resets the colour key; `CacheContextParameters(interp, bool, format, bool, ColorSpace?, ...)` (0x7FF4E156FEC) is the explicit form used for device bitmaps (brush fields zero, colour key empty, no colour key flag).

Open questions for this struct: the exact meaning of +0x10/+0x14/+0x18/+0x1C (format, flags, DisplayId) and of the brush offsets (+0xE4, +0x60, +0xB0) should be verified against `CMILBrushBitmap` and `CContextState` (outside group 7).

## Re-implementation (layer 7b)
`src/CHwBitmapColorSource.h/.cpp` · tests: Pipeline_BitmapFill (point-sampled, every texel exact).

- 0x138 bytes; the nested `DimensionLayout`, `TextureLayout` (natural 0, edge-wrapped 2, edge-mirrored 3, rounded up to a power of two 4), `CacheSizeLayoutParameters` (0x3C), `CacheParameters` (0x48), `RealizationParameters` (0x5C) and `CacheContextParameters` (0x50, three constructors) are in the header.
- `ComputeMinimumRealizationBounds` saturates at +-2^31 before ceil/floor. `FillTexture` scales with WIC's Fant scaler. Oddities kept: the system-memory copy in `PrepareToPush` compares its size with 0; `UpdateSubresource` gets 1 as its depth pitch. The third `CacheContextParameters` constructor ignores the interpolation and wrap modes in the binary; ours honours them.
- `CMILBrushBitmap::Create` does not store its bitmap argument: the brush needs `SetBitmap` (or the setter wrapper) before it can be realized (`E_INVALIDARG` at line 237 otherwise).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

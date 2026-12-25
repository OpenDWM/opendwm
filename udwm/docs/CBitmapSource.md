# CBitmapSource

**Base:** `CBaseObject` · **Implements:** none · **Size:** 0x60 bytes (from `CBitmapSource` creators, `AllocClear(96)`)
**Source:** `../shared/dll/udwm/export/classes/CBitmapSource.c` (15 functions)
**Vtable:** `0x7FF72FE38A8` (slot 0 named: `0x7FF72FBBD38`, vector deleting destructor; dtor `0x7FF72FBBD78`)

## Purpose
A bitmap known to dwmcore. It owns a bitmap-source resource (type 0x36) and keeps the bitmap size and source-clip
rectangle on the client side. Creators: from an icon (`HICON`), from an `IWICBitmap`, from raw pixels, from a
compressed resource (theme part 213), or as a sub-image of the non-client atlas. Consumers: `CImage` (+0xE0),
the nine-grid and image instructions, `CText` glow, `CButton` and `CTopLevelWindow::WindowFrame` image sets.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CBitmapSource::vftable` @ 0x7FF72FE38A8 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pResource | type 0x36 (bitmap source). Sub-images share the atlas resource (AddRef'd). Channel at `+0x10` of this resource |
| +0x18 | int | m_cx | bitmap width (pixels) |
| +0x1C | int | m_cy | bitmap height (pixels) |
| +0x20 | MARGINS (16 B) | m_nineGrid | source nine-grid insets L, R, T, B. Set by the sub-image Create; used by CDrawNineGridInstruction |
| +0x30 | MARGINS (16 B) | m_outset | destination outset L, R, T, B: `CMeshImage::AppendMeshNineGrid` grows the destination by it on each side |
| +0x40 | MARGINS (16 B) | m_contentMargins | the frame part's `TMT_CONTENTMARGINS` (3602), set by `CTopLevelWindow` when it loads the theme parts; `CMeshButton` centres its glyph in the content area inside them |
| +0x50 | RECT (16 B) | m_sourceClip | left, top, right, bottom. Unset = `0x80000000` in all four (ctor) |
| +0x60 | — | | end of object |

Source-clip test (`HasSourceClip`): `left > 0 && right > 0 && top > 0 && bottom > 0` (the decompile tests in the order index 20, 22, 21, 23).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBBD38 | `virtual CBitmapSource::\`vector deleting destructor'(uint)` |

Other slots are not named in vtables.txt.

## Methods
### `bool CBitmapSource::HasSourceClip() const` — 0x7FF72FB1C60
Returns `left > 0 && right > 0 && top > 0 && bottom > 0` for the `+0x50` RECT (see the field layout).

### `CBitmapSource::CBitmapSource()` — 0x7FF72FB25F0
`CBaseObject` ctor (m_cRef = 1). Sets `+0x50`, `+0x54`, `+0x58`, `+0x5C` to `0x80000000` (no source clip). vptr = `CBitmapSource::vftable`.

### `HRESULT CBitmapSource::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FB2624
`CResource::Create(0x36, ch, &m_pResource)`. Failure logged at 0x209.

### `HRESULT CBitmapSource::Update(IWICBitmap *bmp)` — 0x7FF72FB2650
If `bmp` is non-NULL:
1. `bmp->QueryInterface(IID_IMILBitmap, &src)` (IMILBitmapSource). Failure logged at 0x227 (551). If the QI succeeds but returns NULL: E_HANDLE, logged at 0x228.
2. `src->GetSize(&w, &h)` (IMILBitmapSource vtable +0x18). Store `m_cx = w`, `m_cy = h`. Failure logged at 0x22B.
3. `bmp->SetResolution(96.0, 96.0)` (IWICBitmap vtable +0x50; every bitmap is forced to 96 DPI). Failure logged at 0x232.
4. `MilResource_SendCommandBitmapSource(m_pResource->h, src, 1, 1, channel)`. Failure logged at 0x23A.
Otherwise (bmp NULL): placeholder bitmap. `CResource::SendWithData(m_pResource, hdr, 0x34, data, 4)` with `hdr = {14, h, 1, 1, 16, 4, 0, 4, zeros}` and data = 0. Failure logged at 0x254.
Release `src` at exit.

### `static HRESULT CBitmapSource::Create(HICON icon, MIL_CHANNEL *ch, CBitmapSource **out)` — 0x7FF72FB29A4
`AllocClear(96)`, ctor, `Initialize(ch)`, `Update(icon)`. On success `*out = obj`. Errors 0x12D, 0x12F, 0x131.

### `HRESULT CBitmapSource::Update(HICON icon)` — 0x7FF72FB2A50
1. Icon to WIC: `DM+0x80` factory vtable +0xB0 (`CreateBitmapFromHICON`, guess) with `(factory, icon, &src)`. On failure: `DoStackCapture(hr, 679)` and return S_OK with no bitmap.
2. `CreateFormatConverterToPBGRA(src, &bmp)`. Failure logged at 0x2B5.
3. `Update(IWICBitmap)` (above). Failure logged at 0x2B7.
Releases `bmp` and `src`.

### `HRESULT CBitmapSource::GetDrawNineGridInstruction(CDrawNineGridInstruction **out)` — 0x7FF72FB2BC8
`CDrawNineGridInstruction::Create(this, out)`. Failure logged at 0x2D0.

### `HRESULT CBitmapSource::CreateOrUpdateImageBrush(CResource **brush, CResource **viewport, CResource **opacity, MilStretch stretch)` — 0x7FF72FB4730
Note: the demangled signature shows `CResource **` for the first three; the call passes `this` as the first argument (the decompile's first parameter).
1. `brush`: reuse `*brush` (AddRef) or `CResource::Create(0x34, ch, &t)`. Failure logged at 0x2FE.
2. If `viewport` is non-NULL: reuse `*viewport` or create type 0x1F. Failure logged at 0x307.
3. If `opacity` is non-NULL: reuse `*opacity` or create type 0x1C. Failure logged at 0x311.
4. Build the cmd 141 buffer (0x94 bytes, `MILCMD_IMAGEBRUSH`, field names in `udwm.md` section 5):
   - `+0x08 = 1.0`.
   - `+0x20 = viewport ? 0.0 : 1.0`, `+0x28 = viewport ? 0.0 : 1.0`.
   - Source rect `+0x30..+0x48` (x, y, w, h doubles): if HasSourceClip: `(left, top, right-left, bottom-top)` clamped at 0; else zeros.
   - `+0x60 = opacity ? opacity->h : 0`.
   - `+0x6C = viewport ? 0 : 1`.
   - `+0x74 = viewport ? viewport->h : 0`.
   - `+0x90 = this->m_pResource->h`.
5. `CResource::Send(brush, buf, 0x94)`. Failure logged at 0x34F.
6. On success: replace `*brush`, `*viewport` (if given), `*opacity` (if given) with the new objects (AddRef'd, old released).
Errors 0x2FE, 0x307, 0x311, 0x34F. Cleanup releases the locals.

### `static HRESULT CBitmapSource::Create(const CBitmapSource *a, const RECT &r, const MARGINS *nine, CBitmapSource **out)` — 0x7FF72FB6F34
Creates a sub-image that shares the non-client atlas resource:
1. `AllocClear(96)`, ctor. Failure logged at 0x1A9.
2. `obj->m_pResource = atlas->+0x10` (AddRef), where `atlas = CTopLevelWindow::s_pbsNonClientAtlas`.
3. `obj->m_sourceClip = r` (16 bytes at +0x50).
4. `obj->m_cx = max(0, r.right - r.left)`, `obj->m_cy = max(0, r.bottom - r.top)`.
5. If `nine`: `obj->m_nineGrid = *nine` (16 bytes at +0x20).
6. `*out = obj`.
The first argument `a` is not referenced in the decompile; the atlas global is used.

### `static HRESULT CBitmapSource::CreateCompressedBitmap(HINSTANCE hInst, void *data, int size, MIL_CHANNEL *ch, CBitmapSource **out)` — 0x7FF72FB8AC0
1. `GetThemeStream(data, 0, 0, 213, &stream, &cb, hInst)` (UxTheme). Failure logged at 0x5C.
2. `AllocClear(96)`, ctor. Failure logged at 0x5F.
3. `Initialize(ch)`. Failure logged at 0x61.
4. If `DM+0x28 == 2`: `CreateCompressedBitmapLocal(obj, stream, cb)`; else `CreateCompressedBitmapRemote(obj, stream, cb)`. Failures logged at 0x64 or 0x68.
5. On success: `CTopLevelWindow::s_pbsNonClientAtlas = obj`, without releasing the previous value (`udwm.md` section 16.7).
   The binary writes the global directly and ignores the `CBitmapSource**` parameter, but its only caller
   (`CTopLevelWindow.c:5043`) passes `&CTopLevelWindow::s_pbsNonClientAtlas`, so `/src` writes through the parameter.
   The `int` third argument is unused (the caller passes 0; the stream size comes from `GetThemeStream`).
   The second argument is the `HTHEME` passed to `GetThemeStream`.

### `HRESULT CBitmapSource::CreateCompressedBitmapLocal(void *data, ULONG size)` — 0x7FF72FB8BB0
1. `DM factory` vtable +0x70 (`IWICImagingFactory::CreateStream`) → `IWICStream *s`. Failure logged at 0xC4.
2. `s->AddRef()` (vtable +8); `LocalAlloc(LMEM_ZEROINIT (0x40), size)`; copy the data.
3. `s->InitializeFromMemory(copy, size)` (IWICStream vtable +0x80, slot 16). Failure logged at 0xCE.
4. `CResource::Send(m_pResource, hdr, 0x30)` with `hdr = {16, h, s, copy, size, 96.0 (dpi x), 96.0 (dpi y)}` (48 bytes; fields at +0x08, +0x10, +0x18, +0x20, +0x28). On success the copy and one stream reference belong to dwmcore (see open question 3), and `+0x18/+0x1C` (size) are zeroed. On failure the copy is freed with `LocalFree` (0x7FF72FC6DC4). Failure logged at 0xDA.
5. `s->Release()` at exit. Errors 0xCB, 0xC5 (E_HANDLE if no stream), 0xCE.

### `HRESULT CBitmapSource::CreateCompressedBitmapRemote(void *data, ULONG size)` — 0x7FF72FD0F58
1. `BeginCommand(m_pResource, hdr, 0x18, size)` with `hdr = {15, h, dpiX = 96.0 (+8), dpiY = 96.0 (+0x10)}` (24 bytes).
2. `AppendCommandData(data, size)`, `EndCommand`. On success `m_cx = m_cy = 0`.
Errors 0x8F, 0x94, 0x97.

### `static HRESULT CBitmapSource::Create(UINT w, UINT h, UINT dstW, UINT dstH, const void *pixels, MIL_CHANNEL *ch, CBitmapSource **out)` — 0x7FF72FD1060
1. Range check: `4 * w` must fit in 32 bits (`E_INVALIDARG`, `-2147024362`, logged at 0x1D3).
2. `factory->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppPBGRA, 4*w, 4*w*h, pixels, &bmp)` (DM factory vtable +0xA0). Failure logged at 0x1DD (477). A NULL bitmap with success is E_HANDLE, logged at 0x1DE.
3. If `(dstW, dstH) != (w, h)`: `CreateBitmapScaler(&scaler)` (factory +0x58); `scaler->Initialize(bmp, dstW, dstH, 1)` (vtable +0x40, linear); `CreateBitmapFromSource(scaler, 2, &scaled)` (factory +0x90). Failures logged at 0x1E5, 0x1E8, 0x1EA.
4. `CBitmapSource::Create(bmp or scaled, 0, ch, out)` (the WIC overload). Failure logged at 0x1F4.
Releases the temporaries.

### `static HRESULT CBitmapSource::Create(IWICBitmap *bmp, const MARGINS *nine, MIL_CHANNEL *ch, CBitmapSource **out)` — 0x7FF72FB9D3C
`AllocClear(96)`, ctor, `Initialize(ch)`, `Update(bmp)`. On success `*out = obj`. Errors 0x17A, 0x17C, 0x17E. The `nine` argument is never read in the binary (an LTCG specialization, both callers pass NULL); `/src` stores it into `+0x20` when non-NULL.

### `virtual ~CBitmapSource()` — 0x7FF72FBBD78
vptr; Release and NULL `+0x10`; `~CBaseObject`.

### `CBitmapSource::CreateCompressedBitmapRemote` and `Local`: see above.

## Constants, strings, registry values, messages
- Resource types: 0x36 (54) bitmap source; 0x34 (52) image brush; 0x1F (31) viewport; 0x1C (28) opacity.
- Commands: 14 (0x0E) placeholder bitmap, 15 (0x0F) compressed remote, 16 (0x10) compressed local, 141 (0x8D) image brush.
- Pixel format `GUID_WICPixelFormat32bppPBGRA`. DPI 96.0 for compressed bitmaps.
- Theme resource id 213 (`GetThemeStream`).
- Source clip sentinel `0x80000000`.
- Errors: 0x12D, 0x12F, 0x131, 0x17A, 0x17C, 0x17E, 0x1A9, 0x1D3, 0x1DD, 0x1DE, 0x1E5, 0x1E6, 0x1E8, 0x1EA, 0x1EB, 0x1F4, 0x209, 0x227, 0x228, 0x22B, 0x232, 0x23A, 0x254, 0x2B5, 0x2B7, 0x2D0, 0x2FE, 0x307, 0x311, 0x34F, 0x5C, 0x5F, 0x61, 0x64, 0x68, 0x8F, 0x94, 0x97, 0xC4, 0xC5, 0xCB, 0xCE, 0xDA.

## Relationships
- Consumers: `CImage` (+0xE0), `CDrawNineGridInstruction` (reads +0x10, +0x18/+0x1C, +0x20/+0x30, +0x50), `CDrawImageInstruction` (copies +0x10 as its brush), `CText::SetGlowImage` (via `CMeshImage`), `CButton` and `CTopLevelWindow::WindowFrame` (CBitmapSourceArray).
- Creators: `CTopLevelWindow` (non-client atlas, compressed theme images), `CDesktopManager` (WIC factory at DM+0x80), `CLivePreview`.
- Global: `CTopLevelWindow::s_pbsNonClientAtlas`.
- Imports: dwmcore `MilResource_SendCommandBitmapSource`, `CResource::*`, WindowsCodecs (through the DM factory), UxTheme `GetThemeStream`, KERNEL32 `LocalAlloc/LocalFree`.

## Re-implementation notes
- The source clip is a RECT, and `HasSourceClip` requires all four fields positive. Keep the sentinel initialisation in the ctor.
- Sub-images share the atlas resource and do not copy pixels.
- The four creators differ only in how the WIC bitmap is obtained; `Update(IWICBitmap)` is the common path and sends the bitmap source command.
- Cmd 14 placeholder values are copied as-is; their meaning is not recovered.

## Open questions
None open.

Resolved:
1. ~~`Update(IWICBitmap)` DPI handling~~ resolved (asm 0x7FF72FB26A2..0x7FF72FB26E8): `bmp->GetSize(&w, &h)` (vtable +0x18), store `+0x18 = w`, `+0x1C = h`, then `bmp->SetResolution(96.0, 96.0)` (IWICBitmap vtable +0x50; `__real@4058000000000000` = 96.0). Every bitmap is forced to 96 DPI.
2. ~~Margins argument of `Create(IWICBitmap*, …)`~~ resolved: never read (`rdx` isn't saved or used, 0x7FF72FB9D3C), and both callers (`CBitmapSource.asm` 0x7FF72FD122D, `CDesktopManager` 0x7FF72FBA057) pass NULL. An LTCG specialization; re-implement by storing it into `+0x20` when non-NULL.
3. ~~Who frees the buffer and stream of `CreateCompressedBitmapLocal`~~ resolved: dwmcore. `CMilSlaveBitmap::ProcessCompressedSource` (dwmcore 0x7FF4E101FC0) constructs a `CCompressedSourceBitmap(cmd.pBuffer, cmd.cbBuffer)`, which keeps the buffer at `+0x138`, and `HrInitFromSource` keeps the stream at `+0x130` without an `AddRef`. The destructor (dwmcore 0x7FF4E1191D0) frees the buffer with `GpFree` (the process heap, which is also where `LocalAlloc(LMEM_FIXED)` memory lives) and releases the stream. So udwm's extra `AddRef` before the send is the reference it hands over, and the `Release` at exit drops its own. Only a failed send leaks: the copy is `LocalFree`d but the handed-over stream reference is not released (harmless, the stream is small). The command carries raw pointers, so it only works when dwmcore runs in the same process (the `DM+0x28 == 2` case).
4. ~~First argument of `Create(const CBitmapSource*, RECT, …)`~~ confirmed: ignored, and `CTopLevelWindow::s_pbsNonClientAtlas` is loaded directly (0x7FF72FB6F4D). Every caller passes that same global in `rcx` (`CTopLevelWindow` 0x7FF72FB6E08, 0x7FF72FB6EEE, 0x7FF72FB718D). Another LTCG specialization; honor the argument in a re-implementation.
5. ~~Factory interface~~ resolved: `desk+0x80` is created by `WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION = 0x236, &desk->+0x80)` (0x7FF72FB91B0), so it's an `IWICImagingFactory`. Slots by SDK order: +0x58 = `CreateBitmapScaler`, +0x70 = `CreateStream`, +0x90 = `CreateBitmapFromSource`, +0xA0 = `CreateBitmapFromMemory`, +0xB0 = `CreateBitmapFromHICON`.
6. ~~Ownership of `+0x30`~~ resolved in layer 3: it is the destination outset (see `CMeshImage::AppendMeshNineGrid`).

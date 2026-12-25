# CBitmapColorKey
**Base:** `CMILCOMBase` (primary) with `IMILBitmapSource` view and `IDWMPixelFormat` view; it is a bitmap-source wrapper · **Implements:** `IMILBitmapSource` (CopyPixels, GetSize, GetPixelFormat, GetResolution), `IDWMPixelFormat`, `IUnknown` · **Size:** 120 bytes (0x78; from `Create`: `g_pProcessHeap->Alloc(120)`, error 0x4A = 74)
**Source:** export/classes/CBitmapColorKey.c (16 functions; 563 lines)

**Coverage note:** `Create`, the format checks, `ProcessColorKey` (header and the colour conversion branch), `ApplyColorKeyToBuffer` (dispatch by format), and the view accessors were read; `Initialize` and the range-key helpers `ApplyRangeColorKey<T>` (templates) were only located.

## Purpose
A **colour-key bitmap source**: it wraps an `IMILBitmapSource` and makes pixels that fall inside a colour-key range fully transparent (alpha 0), so the result can be composited with transparency without an alpha channel in the source. Used by `CHwBitmapColorSource::FillTexture` when the bitmap-brush cache parameters carry a colour key (the key is the `CColorKey` at `CHwBitmapColorSource+0x10C`, `CBitmapColorKey::Create(src, &key, &out)`, `CHwBitmapColorSource.md`). The key is in scRGB or sRGB depending on the destination format (`ProcessColorKey`).

## Field layout (as used)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CBitmapColorKey::vftable{for CMILCOMBase}` (`0x7FF4E177F00`) |
| +0x08 | `UINT` | m_cRef | refcount |
| +0x10 | `IMILBitmapSource*` | m_pSource | the wrapped source (`Initialize`) |
| +0x30 (DWORD index 12 in the decompile) | `UINT` | m_keyKind | 1 = sRGB-space key (converted with `Convert_MilColorF_scRGB_To_MilColorF_sRGB`), otherwise the key is taken as given; the switch on this value selects the conversion |
| +0x28 (DWORD index 10) | `UINT` | m_pixelFormatMIL / DXGI | the source's format; `ApplyColorKeyToBuffer` switches on it (`2`, `10`, `28`, `0x57`, `0x58`, ...) |
| +0x44 .. +0x6F | `CColorKey` (range, normalised per format) | m_range | the range used by `ApplyRangeColorKey` (for float formats the `_D3DCOLORVALUE` range at +0x44/+0x58, for 16-bit the `GpCCRf16` range at +0x3C/+0x5C, for 8-bit the `GpCC` range at +0x34/+0x54) |

## Vtable
`CBitmapColorKey::vftable{for CMILCOMBase}` (`0x7FF4E177F00`), `{for IMILBitmapSource}` (`0x7FF4E178980`), `{for IDWMPixelFormat}` (`0x7FF4E179360`).

## Methods
### 0x7FF4E15BB74 `CBitmapColorKey(void)` (ctor) and 0x7FF4E15BC20 `~CBitmapColorKey(void)`
The ctor zeroes the state; the dtor releases `m_pSource` (`vt[2]`) and the base.

### 0x7FF4E15BC6C `HRESULT Create(IMILBitmapSource *src, CColorKey const *key, CBitmapColorKey **out)` (static)
`p = g_pProcessHeap->Alloc(120)`; construct; AddRef; `hr = Initialize(obj, src, key)`; on success `*out = obj` (ownership moves to the caller); on failure `DoStackCapture` 78 (0x4E) and release. Allocation failure: `E_OUTOFMEMORY` with `DoStackCapture` 74 (0x4A).

### 0x7FF4E15BD20 `static HRESULT IsSupportedColorKeyFormat(DXGI_FORMAT f)`
`S_OK` for `f == 2` (R32G32B32A32_FLOAT), `f == 10` (R16G16B16A16_FLOAT), `f == 28` (R8G8B8A8_UNORM) and `87 <= f <= 88` (B8G8R8A8 / B8G8R8X8); otherwise `0x88982F80` (`WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT`).

### 0x7FF4E15BD48 `static DXGI_FORMAT GetSupportedColorKeyFormat(DXGI_FORMAT f)`
If `f` is supported, `f` (the decompile returns the input); otherwise `2` (R32G32B32A32_FLOAT, the fallback format for colour-keying).

### 0x7FF4E15BD68 `HRESULT ProcessColorKey(CColorKey const *key)`
Converts the key into the format's range: `m_keyKind == 1` (sRGB) converts both corners of the range with `Convert_MilColorF_scRGB_To_MilColorF_sRGB`; then the range is stored per format (`float` for format 2, 16-bit half for 10, 8-bit for 28/87/88 with rounding). `DoStackCapture` 220 (0xDC) and `-2003292288` (`0x88982F80`) for an unhandled key kind.

### 0x7FF4E15C0F4 `Initialize(IMILBitmapSource *src, CColorKey const *key)` (not read in full)
Stores `m_pSource`, the source format and size, and calls `ProcessColorKey`.

### 0x7FF4E15C25C `GetSize(UINT *w, UINT *h)`, 0x7FF4E15C270 `GetPixelFormat(MilPixelFormat *)`, 0x7FF4E15C8C8 `GetPixelFormat(DXGI_FORMAT *)`, 0x7FF4E15C8BC `HasPremultipliedAlpha()`, 0x7FF4E0E93A4 `GetResolution(double *, double *)`
Forward to `m_pSource` (size, resolution) or report the source's formats. Format reporting: the output format is the source format only when it has alpha (the colour key produces alpha), otherwise the converted format from `GetSupportedColorKeyFormat`.

### 0x7FF4E15C2A4 `HRESULT CopyPixels(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)` (IMILBitmapSource slot 7)
`hr = m_pSource->CopyPixels(rc, stride, cb, buf)`; then `ApplyColorKeyToBuffer(rc, stride, cb, buf)` on the result (`DoStackCapture` on failures).

### 0x7FF4E15C3B0 `HRESULT ApplyColorKeyToBuffer(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)`
Dispatches on the source format (`m_pixelFormat` +0x28):
- `2` (float RGBA): `ApplyRangeColorKey<D3DCOLORVALUE>(rc, stride, cb, buf, lo=+0x44, hi=+0x54)`;
- `10` (half): `ApplyRangeColorKey<GpCCRf16>(..., lo=+0x3C, hi=+0x5C)`;
- `28` (R8G8B8A8): `ApplyRangeColorKey<GpCCR>(..., lo=+0x38, hi=+0x58)`;
- `0x57` (87, BGRA8): `ApplyRangeColorKey<GpCC>(..., lo=+0x34, hi=+0x54, 0)`;
- `0x58` (88, BGRX8): the same with the alpha forced to 0xFF (the decompile's `v7 = -16777216` = `0xFF000000` mask).
Each per-pixel test: a pixel whose channels all lie inside the range `[lo, hi]` gets alpha 0 (transparent); others are unchanged.

### 0x7FF4E15C1D4 `HrFindInterface(REFIID, void **)`
Answers `IMILBitmapSource`, `IDWMPixelFormat` and the base; `E_NOINTERFACE` otherwise.

## Constants
- Supported colour-key formats: DXGI `2`, `10`, `28`, `87`, `88`.
- `DoStackCapture` lines: 74 (0x4A), 78 (0x4E), 220 (0xDC).
- `0x88982F80` `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT`; `0xFF000000` alpha mask for the X8 format.
- Object size 120 (0x78).

## Relationships
- Used by `CHwBitmapColorSource::FillTexture` (`CHwBitmapColorSource.md`), and the colour key in `CHwBitmapColorSource`+0x10C (`CColorKey.md`).
- Uses `CColorKey` (`CColorKey.md`), `Convert_MilColorF_scRGB_To_MilColorF_sRGB` (Globals), the range helpers `ApplyRangeColorKey<T>` (template, `GpCC`, `GpCCR`, `GpCCRf16`, `GpCCRf` colour-key types from the WPF core).

## Open questions
1. `ApplyRangeColorKey<T>` bodies (the per-pixel range test and whether the bounds are inclusive) and the exact field offsets used in its arguments (+0x34 .. +0x6F) were not read in full.
2. `Initialize` (0x7FF4E15C0F4, about 70 lines) should be read to confirm the stored source format.
3. Whether the sRGB-kind conversion applies to the range bounds only or also to the pixel data (`ApplyRangeColorKey` works on the converted bounds, so the source pixels are compared in their own space).

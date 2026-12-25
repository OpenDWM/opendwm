# CFormatConverter
**Base:** `CMILCOMBase` (primary, +0x00) with views: `IMILBitmapSource` [+0x48, `CFormatConverter::vftable{for IMILFormatConverter}`-family; the converter's bitmap-source view], `IWICFormatConverter` [+0x48 family], `IDWMPixelFormat` [+0x58], `CMTALock` [+0x40..] · **Implements:** `IMILBitmapSource`, `IMILFormatConverter`, `IWICFormatConverter`, `IDWMPixelFormat`, `IMILPalette` copy paths (`CopyPalette`) · **Size:** 2936 bytes (0xB78; from `HrConvertBitmapNoHalftone`: `g_pProcessHeap->Alloc(2936)`, error 0x510 = 1296)
**Source:** export/classes/CFormatConverter.c (22 functions; 1456 lines)

**Coverage note:** the public entry points, format checks, the no-halftone helper, `CanConvert`, `GetPixelFormat`, `HasPremultipliedAlpha`, the `CopyPixels` wrapper and the palette/dither validation were read; the internal conversion engine (`CScanPipeline::InitializeForFormatConversion`, `CopyPixelsHelper`, `CheckAlphaRatio`) and the full `Initialize` body (about 440 lines of branch logic for palette/dither selection) are only summarised.

## Purpose
A **pixel-format converter** bitmap source: it wraps an `IMILBitmapSource` (a CPU bitmap, a decoder output or a `CBitmap`) and presents it in another pixel format, optionally with a palette (indexed output), dithering and premultiplication changes. It is the object behind WIC-style `CreateFormatConverter` requests from the MIL side and behind the internal conversions the HW colour sources use when a source format is not directly uploadable (`CHwBitmapColorSource::FillTexture`, `CBitmapColorKey`, `CMILBitmapSourceFromWic`). `CopyPixels` converts the requested rectangle on demand through the scan pipeline (`CScanPipeline`, outside the file), so nothing is converted up front.

## Field layout (as used by the accessors)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (CMILCOMBase) | |
| +0x08 | `int` | m_cRef | COM refcount |
| +0x40 | `CMTALock` | m_lock | MTA lock: the views take it as `this-56`/`this-64`/`this-72` (`CMTALock` at +0x40 in the decompile's view arithmetic; the exact base offset of the lock view is +0x48 minus the view step) |
| +0x48 | `void*` | vptr (IMILBitmapSource view) | `CFormatConverter` table for the IMILBitmapSource view; `HrConvertBitmapNoHalftone` returns `this+0x48` as the output source |
| +0x58 | `void*` | vptr (IDWMPixelFormat view) | |
| +0x90? (`this+144`, DWORD index 36) | `UINT` | m_dstDXGI | destination DXGI format (set by the ctor-level `Initialize(..., DXGI_FORMAT, bool, double)`) |
| +0x94 (DWORD index 37 in the decompile: `this+148`) | `BYTE` | m_premultiplied | destination premultiplied flag (`Initialize`) |
| +0x88 (DWORD index 34) | `UINT` | m_initialized | 1 after `Initialize` |
| +0x1CC? / (DWORD index 14 and 15 relative to the lock view) | `UINT` | m_dstPixelFormatMIL / m_hasDstDXGI | the `GetPixelFormat` path: when index 14 is non-zero the cached DXGI format (index 16) is returned, otherwise `PixelFormatToDXGIFormat(index 15)` (`GetPixelFormat(DXGI_FORMAT*)`) |
| (lots) | `CScanPipeline`, `CPalette*`, `CBitmapColorKey`… | | the conversion state (inside the 2936-byte object) |

The layout beyond the first fields was not decoded fully; offsets above are the ones used by the accessors that were read.

## Vtable
`CFormatConverter` has six secondary vtables in `vtables.txt`: `{for CMILCOMBase}` (primary), `{for IDWMPixelFormat}`, `{for IMILFormatConverter}` (`0x7FF4E17E110`), `{for IWICFormatConverter}` (`0x7FF4E17E170`), `{for CMTALock}`, and the `IMILBitmapSource` view.

## Methods
### 0x7FF4E10E044 `CFormatConverter(void)` (ctor)
`CMILCOMBase::CMILCOMBase(this)`; the CMTALock and the scan pipeline are constructed; the state is zeroed (`m_initialized = 0`).

### 0x7FF4E10D550 `~CFormatConverter(void)`
Releases the source (`vt[2]`), the palette (`CPalette`, `Release`), and the scan pipeline; `CMTALock` dtor; `CMILCOMBase::~CMILCOMBase`.

### 0x7FF4E10DC60 `HRESULT Initialize(IMILBitmapSource *src, MilPixelFormat dstFmt, MilBitmapDitherType dither, IMILPalette *palette, double alphaThreshold, MilBitmapPaletteType paletteType)` (MIL overload)
```
if (src == NULL) E_INVALIDARG
if (HrCheckSrcPixelFormat(srcFormat) < 0)  -> error (line 0x... )
if (HrCheckDstPixelFormat(dstFmt) < 0)     -> error
if (!IsValidDitherType(dither)) -> E_INVALIDARG; if (!IsValidPaletteType(paletteType)) -> E_INVALIDARG
palette: if (palette) CPalette::CPalette(...) and copy (or predefined palette for paletteType)
srcDXGI = DXGIFormatFromIBitmapSource(src) ; dstDXGI = PixelFormatToDXGIFormat(dstFmt)
CScanPipeline::InitializeForFormatConversion(pipeline, src, srcFormat, dstFormat, dither, palette, alphaThreshold)
m_initialized = 1
```
(The full branch structure selects palette generation (`CColorReduceMC` for adaptive palettes, `CHalftone` for halftone), alpha handling (`CheckAlphaRatio`) and the scan pipeline; not decoded line by line.)

### 0x7FF4E10E464 `HRESULT Initialize(IMILBitmapSource *src, DXGI_FORMAT dst, BOOL premult, double threshold)` (no-halftone DXGI overload)
`m_dstDXGI = dst; m_premultiplied = premult; m_initialized = 1;` then `Initialize(src, MIL format of dst, dither none, palette NULL, threshold, ...)` (the forwarding call at the end of the function).

### 0x7FF4E10E390 `HRESULT HrConvertBitmapNoHalftone(DXGI_FORMAT dst, BOOL premult, IMILBitmapSource *src, IMILBitmapSource **out)` (static)
```
hr = DXGIFormatFromIBitmapSource(src, &srcDXGI, NULL, NULL)        // DoStackCapture 1277 (0x4FD) on failure
if (srcDXGI == dst) { *out = src; src->AddRef(); return S_OK }      // no conversion needed
conv = g_pProcessHeap->Alloc(2936); conv = CFormatConverter(conv)   // DoStackCapture 1296 (0x510) on failure: E_OUTOFMEMORY
conv->Release() (initial count dance)
hr = conv->Initialize(src, dst, premult, 0.0)                       // DoStackCapture 1305 (0x519) on failure; the converter is released
*out = conv + 0x48                                                  // IMILBitmapSource view of the converter
```
This is the entry used by `CHwBitmapColorSource::FillTexture` (`HrConvertBitmapNoHalftone`, DoStackCapture 0xB24 there).

### 0x7FF4E10DF00 `HRESULT HrCheckDstPixelFormat(DXGI_FORMAT)` and 0x7FF4E165374 `CheckDstPixelFormat(MilPixelFormat)`
Accept the destination formats the converter supports (the DXGI check is `PixelFormatToDXGIFormat(...) != UNKNOWN`; the MIL check maps through the same table). Failures use `0x88982F80` (`WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT`).

### 0x7FF4E165264 `HRESULT HrCheckSrcPixelFormat(MilPixelFormat fmt)`
```
if (fmt > 0 && (fmt <= 17 || (19 < fmt && fmt <= 23) || (24 < fmt && fmt <= 27))) return S_OK
return 0x88982F80 (WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT)
```
The valid source MIL formats are therefore 1..17, 20..23 and 25..27 (the gaps are formats the converter does not read: see Open questions).

### 0x7FF4E165290 `HRESULT CanConvert(GUID const &srcWic, GUID const &dstWic, int *canConvert)`
Maps both WIC GUIDs to MIL formats (`HrWicPfToMil`, `DoStackCapture` 197/198 (0xC5/0xC6)) and reports whether the pair is convertible through the converter table (`*canConvert` set by the table lookup; no fast path).

### 0x7FF4E1657B0 `GetPixelFormat(MilPixelFormat *out)`, 0x7FF4E165830 `GetPixelFormat(GUID *out)` (WIC overload, through `MilPfToWic`), 0x7FF4E165384 `GetPixelFormat(DXGI_FORMAT *out)`
DXGI form: if the cached DXGI value is set (`m_dstDXGIValid`), return it; otherwise `PixelFormatToDXGIFormat(m_dstMIL)`; UNKNOWN maps to `-2003292288` (`0x88982F80`-class) with `DoStackCapture` 733 (0x2DD) and then 232 (0xE8) on the error path.

### 0x7FF4E16542C `HasPremultipliedAlpha(void)`
Enter lock; if the destination is set: return `m_premultiplied` (byte, `+0x94`); otherwise derive from the destination format (`CheckAlphaRatio`-style test, not read). Leave.

### 0x7FF4E10CFBC `HRESULT CopyPixels(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)` (IMILBitmapSource slot 7, view)
```
Enter lock
if (buf == NULL) E_INVALIDARG (DoStackCapture 517 (0x205))
if (rc == NULL) rc = full image (from the source's size)
// convert the rectangle: source -> scan pipeline -> destination rows (CopyPixelsHelper, row-by-row)
hr = CopyPixelsHelper(...)                                          // DoStackCapture on failure
Leave
```
(The rectangle is converted on demand; the source rows are read through the source's `CopyPixels` into a temporary.)

### 0x7FF4E1658C0 `GetSize(UINT *w, UINT *h)`, 0x7FF4E16597C `GetResolution(double *x, double *y)`, 0x7FF4E165BB0 `GetColorSpace()`
Forward to the source (`GetSize`, `GetResolution`) or return the colour space of the destination. Not read in full.

### 0x7FF4E165A18 `CopyPalette(IMILPalette *dst)`, 0x7FF4E165AAC `CopyPalette(IWICPalette *dst)`
Copy the converter's palette (created for indexed destinations) into `dst`; when there is no palette returns `WINCODEC_ERR_PALETTEUNAVAILABLE` (0x88982F45) like `CBitmap::CopyPalette`.

### 0x7FF4E1654A0 `HrFindInterface(REFIID, void**)`
Answers `IMILBitmapSource`, `IMILFormatConverter`, `IWICFormatConverter`, `IDWMPixelFormat` by offset (`this+0x48`, the converter views); other IIDs `E_NOINTERFACE`.

## Constants
- `DoStackCapture` lines: 197 (0xC5), 198 (0xC6), 232 (0xE8), 517 (0x205), 733 (0x2DD), 1277 (0x4FD), 1296 (0x510), 1305 (0x519), and others in `Initialize`.
- Object size 2936 (0xB78).
- HRESULTs: `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` `0x88982F80`; `WINCODEC_ERR_PALETTEUNAVAILABLE` `0x88982F45`; `E_INVALIDARG` `0x80070057`; `E_OUTOFMEMORY` `0x8007000E`.
- Source format ranges accepted: MIL 1..17, 20..23, 25..27.

## Relationships
- Used by `CHwBitmapColorSource::FillTexture` (`HrConvertBitmapNoHalftone`), `CBitmapColorKey`, `CMILBitmapSourceFromWic`, `CHwBitmapColorSource`-paths that need a different format, and the palette generation of `CPalette` / `CColorReduceMC`.
- Uses `CScanPipeline` (scan pipeline, outside this group), `CPalette` (`CPalette.md`), `CColorReduceMC` (`CColorReduceMC.md`), `CHalftone` (`CHalftone.md`), `DXGIFormatFromIBitmapSource`, `PixelFormatToDXGIFormat`, `DXGIFormatToPixelFormat`, `HrWicPfToMil`, `MilPfToWic`, `IsValidDitherType`, `IsValidPaletteType`, `CheckAlphaRatio`, `HrCalcDWordAlignedScanlineStride`, `GetPixelFormatSize` (Globals, pixel-format conversion helpers).

## Open questions
1. The gap in the accepted MIL source formats (18, 19, 24) and the destination-format table: check `Globals.md` for the pixel-format enum names.
2. The palette and dither branches of `Initialize` (MIL overload, 0x7FF4E10DC60, about 730 lines): which palette types build a `CColorReduceMC`, which use `CHalftone`, and the alpha-threshold rule (`CheckAlphaRatio`). Second pass needed.
3. `CopyPixelsHelper` (0x7FF4E10D1D4): the per-format conversion loop lives in `CScanPipeline`; document there.
4. The lock view offsets are inconsistent in the decompile (`this-56`, `this-64`, `this-72` for different views): verify against `vtables.txt` for `CFormatConverter::vftable{for CMTALock}`.

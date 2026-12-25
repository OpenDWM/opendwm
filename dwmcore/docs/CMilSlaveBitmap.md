# CMilSlaveBitmap

**Base:** `CMilSlaveResource` · **Implements:** `IMILBitmapSource` (via `GetBitmapSource`) · **Size:** 0x60 bytes (96) (factory type 0x36, `Alloc(96)`, `CResourceFactory.md`; ctor 0x7FF4E0E1E30, dtor 0x7FF4E0F07EC)
**Source:** export/classes/CMilSlaveBitmap.c (19 functions). Commands: opcode 13 (`MILCMD_BITMAP_SOURCE`, `ProcessSource`), 14 (`MILCMD_BITMAP_PIXELS`), 15 (`MILCMD_BITMAP_COMPRESSEDPIXELS`, 24 bytes header), 16 (`MILCMD_BITMAP_COMPRESSEDSOURCE`, 48 bytes header), 15/`ProcessSection` (`MILCMD_BITMAP_SECTION`). Structs: udwm `milcore.h` (`MILCMD_BITMAP_SOURCE_PLACEHOLDER`, `MILCMD_BITMAP_COMPRESSEDPIXELS`, `MILCMD_BITMAP_COMPRESSEDSOURCE`).

## Purpose
The server-side bitmap resource that udwm and dwmredir fill with pixels: the bitmap source behind every image (window snapshots, thumbnails, icons, the wallpaper). It wraps one of the bitmap implementations (`CSourceBitmap`, `CCompressedSourceBitmap`, `CDemandBitmap`, see their docs in this folder) and exposes `IMILBitmapSource` for drawing (`Draw`) and for the image-source category (type 36 via `CMilImageSource`).

## Command layouts
Opcode 13 `MILCMD_BITMAP_SOURCE` (`ProcessSource`): `Type` (+0), `Handle` (+4), `Width` (+8), `Height` (+12), `PixelFormat` (+16, `MilPixelFormat`), then the source (`IMILBitmap*` at +28 in the same-process variant; the placeholder form is 0x34 bytes: `Width = 1, Height = 1, Stride = 4, BufferSize = 4`). The pixel format is converted with `PixelFormatToDXGIFormat`.

Opcode 14 `MILCMD_BITMAP_PIXELS` (`ProcessPixels`): `Type`, `Handle`, `Width` (+8), `Height` (+12), `PixelFormat` (+16), `Stride` (+20), `…` (+32: DWORD count, used as `4 * count` bytes of a second block), then the pixel bytes (`cbPixels = Stride × Height`, checked for overflow: `Stride × Height ≤ 0xFFFFFFFF`, `4 × count + pixels ≤ 0xFFFFFFFF`, and the total must equal the delivered size `a5`, else line not traced).

Opcode 15 `MILCMD_BITMAP_COMPRESSEDPIXELS` (24 bytes): `Type`, `Handle`, `double DpiX` (+8), `double DpiY` (+16), then the compressed image bytes (WIC-decodable; `ProcessCompressedPixels`).

Opcode 16 `MILCMD_BITMAP_COMPRESSEDSOURCE` (48 bytes): `Type`, `Handle`, `IUnknown *pStream` (+8, same-process `IWICStream`), `void *pBuffer` (+16), `UINT cbBuffer` (+24), `UINT Reserved` (+28), `double DpiX` (+32), `double DpiY` (+40). `ProcessCompressedSource` decodes through `Initialize(PixelFormat, CCompressedSourceBitmap*)`.

## Field layout (object)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMILCOMBase*` | m_pBitmap | the wrapped bitmap implementation (`CSourceBitmap`, `CCompressedSourceBitmap` or `CDemandBitmap`); `UpdateSource(IMILBitmap*)` replaces it |
| +0x28 | `DWORD` | m_width | pixels |
| +0x2C | `DWORD` | m_height | pixels |
| +0x38 | `DWORD` | m_dxgiFormat | `PixelFormatToDXGIFormat(cmd+16)` |
| +0x3C | `BYTE` | m_alphaMode | premultiplied/straight from the pixel format (`HasPremultipliedAlpha` reads it) |
| +0x40..+0x5F | | | (dpi, mapped section pointers, not traced) |

## Vtable (concrete, selected)
Slot 6 `IsOfType` (0x7FF4E0DE930; `t == 54 || t == 36`), `GetPixelFormat(DXGI_FORMAT *)` (0x7FF4E0B7750), `GetBitmapSource(IMILBitmapSource **)` (0x7FF4E0C76E0), `Dispose()` (0x7FF4E0DC654), `UnmapSection()` (0x7FF4E0DC67C), `GetResolution(double *dpiX, double *dpiY)` (0x7FF4E0EF4CC), `HasContent()` (0x7FF4E0EF500), `HasPremultipliedAlpha()` (0x7FF4E14B7E8), `GetBounds(CContentBounder *, MilRectF *, bool *)` (0x7FF4E110044), `Draw(CDrawingContext *, MilBitmapWrapMode)` (0x7FF4E14F198), `ProcessSection(handles, cmd)` (0x7FF4E14F1AC).

## Methods
### 0x7FF4E0F4804 `ProcessSource(handles, cmd)` (opcode 13)
1. `format = PixelFormatToDXGIFormat(cmd+16)`; if the format is one of the accepted classes (the switch on the pixel format value 16..27 and 68..69 is accepted, others are rejected), continue; otherwise `DoStackCapture` (lines not traced) and error.
2. `UpdateSource(IMILBitmap *)` with `cmd+28`. Failure → `DoStackCapture`.

### 0x7FF4E0F48B0 `UpdateSource(IMILBitmap *src)`: replaces `m_pBitmap` with a bitmap wrapping `src` (a `CSourceBitmap`), releases the old one.

### 0x7FF4E14F594 `ProcessPixels(handles, cmd, data, cbData)` (opcode 14)
Validates the sizes as described in the command layout (overflow checks at each multiplication/addition, then `size == cbData`), sets `m_width` (+0x28), `m_height` (+0x2C), `m_dxgiFormat` (+0x38) from `cmd+16`, `m_alphaMode` (+0x3C), creates or resets the source bitmap, and copies the pixels (into the bitmap's buffer, stride from `cmd+20`). Errors through the `DoStackCapture` path.

### 0x7FF4E14F47C `ProcessCompressedPixels(handles, cmd, data, cbData)` (opcode 15): stores DPI (`cmd+8`, `cmd+16`), creates a compressed source (`CCompressedSourceBitmap`) over the bytes, and initialises it (`Initialize`).

### 0x7FF4E101FC0 `ProcessCompressedSource(handles, cmd)` (opcode 16): wraps the `IWICStream` (`cmd+8`) and buffer (`cmd+16`, `cmd+24`) in a `CCompressedSourceBitmap` and calls `Initialize(PixelFormat, bitmap)` (0x7FF4E10209C).

### 0x7FF4E14F1AC `ProcessSection(handles, cmd)`: `MILCMD_BITMAP_SECTION` (the chunked upload of a bitmap section into the flip/section path); not traced in full.

### 0x7FF4E14F198 `Draw(CDrawingContext *ctx, MilBitmapWrapMode mode)`: draws the bitmap through the context (`DrawBitmap`) with the wrap mode.

### 0x7FF4E110044 `GetBounds(CContentBounder *, MilRectF *out, bool *flag)`: the bitmap's pixel size divided by the DPI (`GetResolution`) gives the bounds in DIPs.

### 0x7FF4E0C76E0 `GetBitmapSource(IMILBitmapSource **out)`: returns the wrapped bitmap's `IMILBitmapSource` (`*out = &m_pBitmap->…`), AddRef'd.

## Constants
- Opcodes 13 (source), 14 (pixels), 15 (compressed pixels), 16 (compressed source), section (`MILCMD_BITMAP_SECTION`).
- Types: 54 (0x36, bitmap, exact), 36 (image-source category).
- Placeholder bitmap: 1×1, stride 4, 4 bytes.
- Errors: `DoStackCapture` (lines not all traced), overflow checks yield `0x80070216`-style guesses, `E_INVALIDARG` for a bad pixel format.

## Relationships
- Base: `CMilSlaveResource`; implements the image-source behaviour of `CMilImageSource`.
- Wraps: `CSourceBitmap`, `CCompressedSourceBitmap`, `CDemandBitmap` (group 2/4 docs in this folder).
- Used by: `CMilImageBrushDuce` (`hImageSource`), `CDrawingContext::DrawImage`/`DrawBitmap`, `CWindowNode::RenderImage`, udwm `CBitmapSource`.
- Created by: `CResourceFactory::Create` (type 0x36).

## Open questions
1. The accepted pixel-format list in `ProcessSource` (the values 16..27 and 68..69 in the switch) must be mapped to `MilPixelFormat` names (not done).
2. The exact error line numbers and the `ProcessPixels` size equation (`cbData == Stride × Height + 4 × count + …`) should be transcribed from the asm.
3. `ProcessSection` (`MILCMD_BITMAP_SECTION`) and the mapped-section handling (`UnmapSection`) were not traced.

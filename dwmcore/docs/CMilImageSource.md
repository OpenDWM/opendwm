# CMilImageSource

**Base:** `CMilSlaveResource` and `IDWMPixelFormat` (at +0x20: `GetPixelFormat`, `HasPremultipliedAlpha`, `GetColorSpace`; the first pass read it as an `IMILBitmapSource` sub-object) · **Implements:** `IDWMPixelFormat` (`HrFindInterface` hands out +0x20; `E_INVALIDARG` without an out pointer, `E_NOTIMPL` for other IIDs) · **Size:** interface base (concrete classes: bitmaps `CMilSlaveBitmap` 96 B, cached visual image 184 B, glyph and others)
**Source:** export/classes/CMilImageSource.c (3 functions: `IsOfType`, `HrFindInterface`, `GetBitmapSource`). Type 36 (0x24) is the image-source category (`udwm.md` §5 lists type 0x24 as "image source").

## Purpose
Abstract base of every resource that can be used as an image source by brushes (`CMilImageBrushDuce`, `hImageSource`), by drawing instructions (`DrawImage`, instructions 112/113), and by the render paths. A concrete image source supplies an `IMILBitmapSource` (the WIC-like bitmap interface) and a `GetBitmapSource` that returns the current bitmap for drawing.

## Methods
### 0x7FF4E14B800 `IsOfType(t)` → `t == 36`.

### 0x7FF4E14B810 `HrFindInterface(const GUID &iid, void **out)`
- `out == NULL` → `E_INVALIDARG`-style return `0x80070057`? (the pseudocode returns `2147942487` = 0x80070057 `E_INVALIDARG`).
- If `iid == IID_IMILBitmapSource` (`{18a0a88e-…}`): `*out = this + 0x20` (the interface sub-object); return 0.
- Else return `E_NOINTERFACE` (0x80004002, `2147500033` in the pseudocode is `E_NOTIMPL` 0x80004001 — the code returns `2147500033` = 0x80004001).
The GUID comparison is the usual 128-bit compare split into two QWORDs.

### 0x7FF4E14F940 `GetBitmapSource(IMILBitmapSource **out)`: virtual; the base returns the bitmap interface of the concrete class (the realisation of the source). Concrete classes override it (`CMilSlaveBitmap`, the cached visual image and glyph sources).

## Constants
- Type 36 (0x24) exact.
- IID `IMILBitmapSource`: `{18A0A88E-19AA-4455-B0CF-98CBEA89863B}`.
- HRESULTs: `0x80070057` (E_INVALIDARG for a NULL out pointer), `0x80004001` (E_NOTIMPL for an unsupported interface; the pseudocode's value).

## Relationships
- Subclasses: `CMilSlaveBitmap` (type 54 bitmap), `CMilCachedVisualImageDuce` (type 37), `CMilGdiSpriteBitmap` (type 56, not in this group), `CMilSlaveGlyphCache`-derived sources where applicable.
- Users: `CMilImageBrushDuce` (`hImageSource`), `CDrawingContext::DrawImage` / `DrawBitmap`, `CWindowNode::RenderImage` (`GetBitmapSource`).

## Open questions
1. The `GetBitmapSource` slot number and its out-parameter semantics (`IMILBitmapSource**` plus a valid flag) were read from `CDrawingContext::GetBitmapSource` callers; confirm the slot in the concrete vtables.
2. The `HrFindInterface` fallback value (`0x80004001` vs `E_NOINTERFACE`) was taken from the pseudocode constant; check the asm.

# CGlyphBitmapHolder

**Base:** none (no vtable) · **Implements:** none · **Size:** 0x28 (a stack object in `CGlyphCache::UpdateCache`; last field at +0x20)
**Source:** `../shared/dll/udwm/export/classes/CGlyphBitmapHolder.c` (3 functions)

## Purpose
Rasterises one text string into a 1-bit DIB. It measures the text with `DrawTextW(DT_CALCRECT)`, draws it into a
DIB section selected into the `CGlyphGen` DC, applies a byte lookup table to the bits, and reports the ink size and
stride. `CGlyphCache::UpdateCache` copies the bits into the dwmcore command stream and then destroys the holder.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | HDC | m_hdc | copied from `CGlyphGen+0x08` |
| +0x08 | void* | m_pBits | DIB section bits (from `CreateDIBSection`) |
| +0x10 | DWORD | m_cxInk | `rc.right` after the draw: ink width in 6x subpixels |
| +0x14 | DWORD | m_cyInk | `rc.bottom`: ink height in rows |
| +0x18 | DWORD | m_stride | bytes per row (`biWidth >> 3`, biWidth a multiple of 32) |
| +0x1C | DWORD | m_yOffset | `(cyRequested - rc.bottom) / 2` (vertical centring) |
| +0x20 | HBITMAP | m_hbm | DIB section; deleted in the dtor |

Note: `UpdateCache` reads `+0x10` as a WORD (the decompile shows `unsigned short`); the values fit in 16 bits for glyph sizes.

## Methods
### `CGlyphBitmapHolder::CGlyphBitmapHolder(CGlyphGen &g)` — 0x7FF72FB3268
`m_hdc = g.m_hdc` (`g+0x08`), `m_pBits = NULL`, `m_hbm = NULL`.

### `HRESULT CGlyphBitmapHolder::MakeBitmap(const WCHAR *text, SIZE *io, bool rtl)` — 0x7FF72FB3290
Inputs: `io->cx`, `io->cy` are the maximum width and height in device pixels (on output: the advance and height).

1. If `rtl`: `old = GetTextAlign(dc)`, `SetTextAlign(dc, old | TA_RTL (0x100))`; `old` is restored at the end.
2. `rc = {0, 0, io->cx, io->cy}`. Flags `F = rtl ? 2082 : 2080` (`DT_SINGLELINE | DT_NOPREFIX`, plus `DT_RIGHT` (2) when rtl).
3. `SetLastError(0)`; `DrawTextW(dc, text, -1, &rc, F | 0x400)` (DT_CALCRECT). On failure: map GetLastError, logged at 0x124 (292).
4. `io->cy = rc.bottom`; `io->cx = (rc.right + 5) / 6` (advance width from 6x subpixels).
5. `right = min(rc.right, 6 * io->cx_in)`; `bottom = min(rc.bottom, io->cy_in)`. Store them back in `rc`.
6. If `right == 0 || bottom == 0`: zero `+0x10..+0x1F`, success.
7. `memset(bmi, 0, 0x30)`; `bmi.biSize = 40`; `bmi.biPlanes = 1`; `bmi.biBitCount = 1`; `bmi.biCompression = 0`;
   `bmi.biWidth = (right + 31) & ~31`; `bmi.biHeight = -bottom` (top-down); palette[0] = `0x00FFFFFF` (white).
8. `SetLastError(0)`; `hbm = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &m_pBits, NULL, 0)`; `m_hbm = hbm`.
   On failure: map GetLastError; if success-coded, `CheckGUIHandleQuota(0, 0x8007000E, 0x88980003)`; logged at 0x14C.
9. `old = SelectObject(dc, hbm)`; `SetLastError(0)`; `DrawTextW(dc, text, -1, &rc, F | 0x8004)` (DT_END_ELLIPSIS | DT_VCENTER).
   On failure: map GetLastError, logged at 0x157 (343).
10. `SelectObject(dc, old)`; `GdiFlush()`.
11. `m_cxInk = rc.right`; `m_cyInk = rc.bottom`; `m_stride = biWidth >> 3`; `m_yOffset = (io_in.cy - rc.bottom) >> 1`.
12. For `i = stride*rc.bottom - 1 .. 0`: `bits[i] = byte_7FF72FE38C0[bits[i]]` (in-place lookup).
13. Restore TA alignment if rtl. Return result.

### `CGlyphBitmapHolder::~CGlyphBitmapHolder()` — 0x7FF72FB3A80
If `m_hbm`: `DeleteObject(m_hbm)`.

## Constants, strings, registry values, messages
- DrawText flags: `DT_SINGLELINE` 0x20, `DT_NOPREFIX` 0x800, `DT_RIGHT` 0x2, `DT_CALCRECT` 0x400, `DT_VCENTER` 0x4, `DT_END_ELLIPSIS` 0x8000 (so F|0x8004 = 2080|0x8004 or 2082|0x8004).
- Horizontal oversampling factor 6.
- `TA_RTL` 0x100.
- `byte_7FF72FE38C0`: 256-byte table, applied to every bitmap byte. It is an 8-bit bit reversal (GDI's MSB-first rows to dwmcore's LSB-first order, see open questions): `LUT[b]` = `b` with its bit order reversed (read with peek.py: LUT[0x01] = 0x80, LUT[0x02] = 0x40, LUT[0x03] = 0xC0, LUT[0x80] = 0x01, LUT[0x81] = 0x81, LUT[0x82] = 0x41).
- BITMAPINFO size 0x30 (header 40 + one RGBQUAD palette entry used for white).
- Error lines: 0x124, 0x14C, 0x157.

## Relationships
- Constructed and used only inside `CGlyphCache::UpdateCache` (CGlyphCache.c:198-237).
- Reads `CGlyphGen` (DC and font state).

## Re-implementation notes
- The DIB must remain selected only during the second DrawText; the holder deletes the HBITMAP after the bits are copied into the command stream.
- Keep the `(right+31)&~31` width and top-down height. The stride drives the metrics block (cmd 82).
- Apply the LUT to exactly `stride * m_cyInk` bytes.

## Open questions
None open.

Resolved:
1. ~~Why the bit reversal~~ resolved from dwmcore: the glyph-run code reads glyph bits LSB-first. `CGlyphRunMaker::ComposeGlyphs` (dwmcore) merges glyphs with `dst |= src << shift` on little-endian DWORDs, and `CGlyphRunMaker::FilterBox` (dwmcore 0x7FF4E0F2ABC) extracts 6-bit windows from the low bits upwards (`(v >> 2k) & 0x3F`). A GDI DIB stores the leftmost pixel in bit 7, so the table turns each byte into dwmcore's order.
2. ~~Which palette index is ink~~ resolved: index 1. The DIB section starts zeroed, which is index 0 = white (the background). The DC's text colour is never set, so it is the default black, which GDI maps to index 1 (`bmiColors[1]` = 0). Set bits are therefore ink, which is what dwmcore's filter counts: its table `byte_7FF4E17E8C0` is `popcount(6 bits) * 0x2A` (0, 0x2A, …, 0xFC).
3. ~~Holder size~~ resolved: 0x28. The object has no vtable, its last field is the 8-byte `HBITMAP` at +0x20, and it only ever lives on `CGlyphCache::UpdateCache`'s stack, so nothing else constrains it.

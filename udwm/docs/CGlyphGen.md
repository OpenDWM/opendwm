# CGlyphGen

**Base:** none (no vtable) · **Implements:** none · **Size:** 0x74 bytes (embedded; no separate allocation)
**Source:** `../shared/dll/udwm/export/classes/CGlyphGen.c` (6 functions)
**Embedded in:** `CGlyphCache` at +0x28 (`CGlyphCache.c`), so `CGlyphGen` offsets are relative to `CGlyphCache+0x28`.

## Purpose
Owns the GDI objects used to rasterise glyphs: a memory DC, the current font, and the font that was selected before
(so it can be restored). It also records the LOGFONTW the current font was built from, which is the cache key used
by `SetFont` to skip re-creation.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | HFONT | m_hFont | current font (0 if none) |
| +0x08 | HDC | m_hdc | compatible memory DC, created in Init |
| +0x10 | HFONT | m_hOldFont | font that was selected into m_hdc before m_hFont |
| +0x18 | LOGFONTW (92 B) | m_lf | cache key (the requested font, with lfWidth restored, see SetFont) |

## Methods
### `CGlyphGen::CGlyphGen()` — 0x7FF72FB9880
Zero `+0x00`, `+0x08`, `+0x10`.

### `CGlyphGen::~CGlyphGen()` — 0x7FF72FC06BC
If `m_hFont`: `ReleaseFont`. If `m_hdc`: `DeleteDC(m_hdc)` and zero it.

### `HRESULT CGlyphGen::Init()` — 0x7FF72FB97E0
1. `m_hdc = CreateCompatibleDC(NULL)`.
2. If created: `SetBkMode(m_hdc, TRANSPARENT (1))`.
3. Else: `GetLastError()`, mapped to HRESULT (`0x80070000 | code`), passed through `CheckGUIHandleQuota(0, 0x8007000E, 0x88980003)` when it is 0 or positive, logged at 0x78.

### `HRESULT CGlyphGen::SetupFont()` — 0x7FF72FB57D4
1. `SetLastError(0)`; `m_hFont = CreateFontIndirectW(&m_lf)`.
2. If created: `m_hOldFont = SelectObject(m_hdc, m_hFont)`.
3. Else: map the last error, `CheckGUIHandleQuota`, logged at 0x4C.

### `void CGlyphGen::ReleaseFont()` — 0x7FF72FB5BA0
`SelectObject(m_hdc, m_hOldFont)`; `DeleteObject(m_hFont)`; zero `m_hFont` and `m_hOldFont`.

### `HRESULT CGlyphGen::SetFont(const LOGFONTW &src)` — 0x7FF72FB3210
1. If a font exists: if `memcmp(m_lf, src, 92) == 0` return S_OK (cache hit). Else `ReleaseFont`.
2. Probe (oversampled width):
   a. `m_lf = src`; `m_lf.lfHeight *= 6`; `m_lf.lfWidth *= 6`; `SetupFont()`. Failure logged at 0xA4.
   b. `GetTextMetricsW(m_hdc, &tm)`; `ReleaseFont()`. Failure: map GetLastError, logged at 0xAF.
   c. `m_lf.lfHeight = src.lfHeight`; `m_lf.lfWidth = tm.tmAveCharWidth`; `SetupFont()`. Failure logged at 0xB9.
3. Final: `m_lf.lfWidth = src.lfWidth`. Return S_OK.

Net result: the font handle is created with the original height and with the width set to the 6x-probe average character width.
The stored key is the original request (the width is restored).

## Constants, strings, registry values, messages
- Oversampling factor 6 (`*= 6` on both lfHeight and lfWidth in the probe).
- SetBkMode TRANSPARENT (1).
- LOGFONTW size 0x5C (92 bytes).
- Error lines: 0x4C, 0x78, 0xA4, 0xAF, 0xB9.

## Relationships
- Embedded in `CGlyphCache` (+0x28). `CGlyphBitmapHolder` reads `m_hdc` (gen+0x08) in its constructor.
- `CText::SetFont` and `CGlyphCache::CreateRealization` pass the LOGFONTW.

## Re-implementation notes
- Keep the 6x scaling and the probe order. The probe result (tmAveCharWidth) is part of the final font, so the order matters.
- `m_lf` is compared with `memcmp` (92 bytes). The stored value must be the original request for cache hits to work.

## Open questions
None open.

Resolved:
1. ~~Width from the 6x probe~~ resolved: the design is 6x horizontal oversampling with the normal height. The final font has the requested height and the average character width of the 6x font, so text is drawn six times wider. `CGlyphBitmapHolder::MakeBitmap` turns the ink width back into the advance with `(W6 + 5) / 6`, clips the bitmap to `6 * maxWidth`, and dwmcore's `CGlyphRunMaker::FilterBox` (dwmcore 0x7FF4E0F2ABC) filters the rows with a 6-subpixel box window evaluated every 2 subpixels, i.e. three coverage samples per output pixel (one per colour subpixel, ClearType style; the per-channel use is a guess).

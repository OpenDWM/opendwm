# CText

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** CVisual virtuals · **Size:** 0x190 bytes (from `CText::CText` callers, `AllocClear(400)`, CTopLevelWindow.c:2478 and CText::CloneVisualTree)
**Source:** `../shared/dll/udwm/export/classes/CText.c` (23 functions)
**Vtable:** `0x7FF72FE2DC0` (`CText::vftable`)

## Purpose
A text visual. It holds a UTF-16 string, a LOGFONTW, a COLORREF colour and flags, and turns them into dwmcore resources:
a colour brush, a glyph run and a glyph-cache face (realization). Its instruction list is, in order:
`[PushTransform (reverse alignment)] -> Text (cmd 114) -> [Pop]`. An optional glow (`CMeshImage`, +0x178) draws a
blurred copy behind the text. Owned by `CTopLevelWindow` (window pointer at +0x180, not AddRef'd).

Validation runs from `UpdateLayout` and `ValidateVisual`. A dirty bit 0x1000 rebuilds everything (`ValidateResources`).

## Field layout
CVisual base at 0x00..0xDF (see CVisual.md). Members used here:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CText::vftable` @ 0x7FF72FE2DC0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pVisualRes | CVisual. Channel = `+0x10` of this resource |
| +0x18 | CVisual* | m_pParent | CVisual base (set by `SetParent`). For a caption text it is the frame's `CMesh2DVisual`, and `UpdateGlow` inserts the glow mesh image into it |
| +0x50 | DWORD | dirty flags | CVisual. 0x1000 resources, 0x2000 colour, 0x8000 reverse transform, 0x10 glyph/realization, 0x800A checked in ValidateVisual |
| +0x54 | BYTE | m_stateFlags | CVisual. Bit0 (RTL mirrored) makes `CreateGlyphRunRealization` set transform dirty (0x10) and negates the reverse-alignment shift (asm 0x7FF72FD9A85 reads `[rcx+54h]`) |
| +0x68 / +0x6C | POINT | m_offset | CVisual offset, used by UpdateGlow |
| +0x70 / +0x74 | int | width / height | CVisual size (`this[28]`, `this[29]`) |
| +0xC0..+0xD8 | DynArray | instruction list | CVisual |
| +0xE0 | DWORD | m_flags | bit0 glyph realization valid, bit1 RTL reading, bit2 reverse alignment (same byte at +0xE0 used by SetRTLReading / SetReverseAlignment) |
| +0xE8 | WCHAR* | m_pText | heap copy (NUL-terminated), owned |
| +0xF0 | LOGFONTW (92 B) | m_font | last LOGFONTW (through +0x14B) |
| +0x10C | WCHAR[] | (face name) | LOGFONTW.lfFaceName (offset 0x1C inside the LOGFONT) |
| +0x14C | DWORD | m_knownFace | 1 if the face name is Segoe UI or Meiryo (table `off_7FF72FEA200`): one extra subpixel of glyph emboldening in dwmcore (see open questions) |
| +0x150 | CResource* | m_pBrush | colour brush, type 0x30 |
| +0x158 | CResource* | m_pGlyphRun | glyph run, type 0x14 |
| +0x160 | CResource* | m_pTransform | reverse alignment transform, type 0x2A |
| +0x168 | DWORD | m_glyphFace | glyph cache face index; 0x100000 = none |
| +0x16C | SIZE | m_sizeGlyphs | in/out size of `CGlyphCache::CreateRealization`: the visual size going in, the rendered text's advance width (`+0x16C`) and height (`+0x170`) coming out |
| +0x174 | DWORD | m_colorRef | COLORREF (byte0 = R, byte1 = G, byte2 = B). Default `-1` |
| +0x178 | CMeshImage* | m_pGlow | glow image (NULL when created with `noGlow`) |
| +0x180 | CTopLevelWindow* | m_pWindow | not AddRef'd |
| +0x188 | POINT | m_glowInset | added to the glow clip origin in `UpdateGlow`. Set by `CTopLevelWindow::UpdateNCAreaPositionsAndSizes` to `(-margins.cxLeftWidth, -margins.cyTopHeight)` of the TLW's outside (or clip) margins; copied by `Clone` |

Size 0x190.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB988 | `virtual CText::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB0730 | `CVisual::Initialize(MIL_CHANNEL *)` |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` |
| 3 | +0x18 | 0x7FF72FB2E58 | `virtual CText::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` |
| 6 | +0x30 | 0x7FF72FB319C | `virtual CText::UpdateLayout` |
| 7 | +0x38 | 0x7FF72FAAA80 | `virtual CText::SetSize(const tagSIZE *)` |
| 8..10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBEF68 | `virtual CText::CloneVisualTree(CVisual **)` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FD9B30 | `virtual CText::GetMirrorTransform(D2DMatrix *)` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |
| 19 | +0x98 | 0x7FF72FB3CA4 | `virtual CText::Initialize(MIL_CHANNEL *, bool noGlow)` |

## Methods
### `virtual HRESULT CText::Initialize(MIL_CHANNEL *ch, bool noGlow)` — 0x7FF72FB3CA4
1. `CVisual::Initialize(this, ch)`. Failure logged at 0x46.
2. If `!noGlow`: `CMeshImage::Create(ch, &m_pGlow)`. Failure logged at 0x4A.

### `CText::CText()` — 0x7FF72FB3C64
`CVisual::CVisual(this)`; `m_colorRef = -1`; `+0x14C = 0`; `m_glyphFace = 0x100000`; vptr = `CText::vftable`.

### `virtual ~CText()` — 0x7FF72FBB9C8
1. vptr; free `m_pText` (ProcessHeap vtable +0x20) and NULL it.
2. `ReleaseResources()`.
3. Release `m_pGlow`; `m_pWindow = NULL`.
4. `CVisual::~CVisual`.

### `void CText::ReleaseResources()` — 0x7FF72FA8D3C
1. `ClearInstructions(this)`.
2. If `m_glyphFace < 0x100000`: `CGlyphCache::DestroyRealization(DM+0x68, face)`; `m_glyphFace = 0x100000`.
3. `CMeshImage::DisconnectFromParent(m_pGlow)` if set.
4. Release and NULL `+0x158`, `+0x150`, `+0x160`.

### `virtual HRESULT CText::SetSize(const tagSIZE *s)` — 0x7FF72FAAA80
1. Mark 0x1000 (rebuild) if `!(m_flags & 1)`, or `s->cy != height`, or `s->cx < m_sizeGlyphs.cx` (the text no longer fits), or `width < m_sizeGlyphs.cx` (it didn't fit before, so the new size may show more of it).
2. Mark 0x8000 if `(m_flags & 4)` and `s->cx != width`.
3. `CVisual::SetSize(this, s)`. Failure logged at 0x143.

### `void CText::SetFont(const LOGFONTW &f)` — 0x7FF72FAAAE8
1. If `memcmp(m_font, f, 92) == 0`: return.
2. `m_flags &= ~1` (realization no longer valid).
3. `memcpy(m_font, f, 92)`; `m_knownFace = 0`.
4. Binary search of `m_font.lfFaceName` (`_wcsicmp`) in the table `off_7FF72FEA200`. Exact match sets `m_knownFace = 1`. The table is sorted and NULL-terminated with two entries (read with peek.py): `"Meiryo"` (0x7FF72FE39D8) and `"Segoe UI"` (0x7FF72FE39C0). So `m_knownFace = 1` only for those two faces, matched case-insensitively.
5. Mark 0x1000.

### `void CText::SetColor(DWORD colorRef)` — 0x7FF72FAAB44
If changed: store at `+0x174`; mark 0x2000.

### `void CText::SetGlowImage(CBitmapSource *bs)` — 0x7FF72FAAB60
`CMeshImage::SetBitmapSource(m_pGlow, bs)`.

### `void CText::SetGlowOpacity(float a)` — 0x7FF72FAAB80
`CMeshImage::SetOpacity(m_pGlow, a)`.

### `void CText::SetRTLReading(bool v)` — 0x7FF72FAAB94
If bit1 of `+0xE0` differs from `v`: set/clear it; mark 0x1000.

### `void CText::SetReverseAlignment(bool v)` — 0x7FF72FAABC0
If bit2 of `+0xE0` differs from `v`: set/clear it; mark 0x1000.

### `HRESULT CText::ValidateResources()` — 0x7FF72FB2C94
Runs when dirty bit 0x1000 is set (bit 12 of the dirty flags):
1. `ReleaseResources()`.
2. If `m_pText != NULL`:
   a. `m_pBrush = CResource::Create(0x30, channel, &m_pBrush)`. Failure logged at 0x184.
   b. Mark 0x2000 (colour dirty).
   c. `CreateGlyphRun()` (cmd 84). Failure logged at 0x187.
   d. `CreateGlyphRunRealization()` (cmd 85, face). Failure logged at 0x188.
   e. If bit2 of `+0xE0`: `m_pTransform = CResource::Create(0x2A, ...)`; `CPushTransformInstruction::Create(m_pTransform, &t)`; `AddInstruction(t)`. Failure logged at 0x18C, 0x18D, 0x18E.
   f. `CTextInstruction::Create(...)`: `new(24)` with `CTextInstruction(handle(+0x150), handle(+0x158))`; `AddInstruction`. Failure logged at 0x192, 0x193 (line 398/403 path).
   g. If bit2 of `+0xE0`: `CPopInstruction::Create(&p)`; `AddInstruction(p)`; mark 0x8000. Failure logged at 0x197.
3. Clear 0x1000.
4. If 0x2000 set: `UpdateTextColor()`; clear 0x2000.
5. If 0x8000 set: `UpdateReverseAlignmentTransform()`; clear 0x8000.

Error paths release the locally held instruction objects.

### `virtual HRESULT CText::ValidateVisual()` — 0x7FF72FB2E58
1. `v3 = (dirty & 0x800A) != 0`.
2. If dirty bit 1 (0x2) is set, or `ValidateResources()` succeeds: `CVisual::ValidateVisual`, whose result is returned (failure logged at 0x161); on success `UpdateGlow()` runs when one of the bits 0x800A was set on entry. A failed `ValidateResources` is logged at 0x15E and returned.
3. If `v3`: `UpdateGlow()`.
Failure from ValidateResources logged at 0x15E.

### `void CText::UpdateGlow()` — 0x7FF72FB2EC0
Only when `m_pGlow` is set. Recovered from the asm (0x7FF72FB2EC0). Hex-Rays lost `r11 = this`, which is kept across the `CMeshImage` calls (LTCG).
```c
SIZE sz = { min(m_sizeGlyphs.cx /*+0x16C*/, m_size.cx /*+0x70*/), min(m_sizeGlyphs.cy /*+0x170*/, m_size.cy /*+0x74*/) };
m_pGlow->SetSize(sz);
POINT p = m_offset;                                   // +0x68/+0x6C
if (m_flags /*+0xE0*/ & 4)                            // reverse alignment
    p.x += max(0, m_size.cx - m_sizeGlyphs.cx);
p.y += (m_size.cy - sz.cy) / 2;                       // signed, truncating
m_pGlow->SetOffset(p);
RECT clip;
clip.left   = 1 - (p.x + m_glowInset.x /*+0x188*/);
clip.top    = -(p.y + m_glowInset.y /*+0x18C*/);
clip.right  = m_size.cx + (m_pGlow->m_pSource /*+0x48*/ ? m_pGlow->m_pSource->+0x34 : 0);   // + right outset of the glow bitmap
clip.bottom = clip.top + m_size.cy - 1;
m_pGlow->SetClip(clip);
```
`m_glowInset` (+0x188) is written by `CTopLevelWindow::UpdateNCAreaPositionsAndSizes` for the caption text (`TLW+0x218`, asm 0x7FF72FA5DD7): `m_glowInset = (-m.cxLeftWidth, -m.cyTopHeight)`, where `m = (TLW+0xE0 & 4) ? TLW->m_marClip (+0x29C) : TLW->m_marOutside (+0x28C)`. That makes the glow clip relative to the window's outer frame edge.

### `virtual HRESULT CText::UpdateLayout()` — 0x7FF72FB319C
`CVisual::UpdateLayout`, then `ValidateResources()`. Failures logged at 0x26A and 0x26B.

### `HRESULT CText::CreateGlyphRun()` — 0x7FF72FB3538
1. Release the old `+0x158`.
2. `CResource::Create(0x14, channel, &run)`. Failure logged at 0x1CB.
3. `hdr = {84, run->h (set by BeginCommand), cacheH = DM+0x68 ->+0xA0, 1, m_knownFace}`, 20 bytes. `CResource::BeginCommand(run, hdr, 0x14, 2)`, then `AppendCommandData(&word0, 2)`, `EndCommand`. Failures logged at 0x1D5, 0x1D6, 0x1D7.
4. Store `run` at `+0x158`.
5. If a glow exists and its mesh parent differs from `+0x18`: `DisconnectFromParent(glow)`; insert it after the last non-client mesh image of the window (`CTopLevelWindow::GetLastNonClientMeshImage(+0x180)`) with `CMesh2DVisual::InsertAfterMeshImage(+0x18, glow, last)`. Failure logged at 0x1E7.

### `HRESULT CText::UpdateTextColor()` — 0x7FF72FB36A0
1. If `m_pBrush` is NULL: return 0.
2. Build cmd 139 (48 bytes): `[0] = 139`, `[8] (double) = 1.0`, `[0x10..0x1F]` = colour, `[0x20..0x2F]` = 0.
   Colour: `r = GammaLUT_sRGB_to_scRGB[byte0(+0x174)] / 255`, `g = ...[byte1] / 255`, `b = ...[byte2] / 255`, `a = CLivePreview::ms_opacityGlassSheet`.
3. `CResource::Send(m_pBrush, buf, 0x30)`. Failure logged at 0x28B.

### `HRESULT CText::CreateGlyphRunRealization()` — 0x7FF72FB378C
1. If `m_pText` is NULL: `m_sizeGlyphs.cx = m_sizeGlyphs.cy = 0`; flags |= 1; `m_glyphFace = 0x100000`; return 0.
2. `m_sizeGlyphs` (`+0x16C`, `+0x170`) = visual size (`+0x70`, `+0x74`) as an input limit.
3. `CGlyphCache::CreateRealization(DM+0x68, m_pText, &m_font, &size(+0x16C), &m_glyphFace, bit1 of +0xE0)`. Failure logged at 0x210.
4. `UpdateGlow()`. Flags |= 1.
5. `buf = {85, run->h, 0, m_glyphFace}` (16 bytes). `CResource::Send(m_pGlyphRun, buf, 0x10)`.
   On failure: `CGlyphCache::DestroyRealization(face)`; `m_glyphFace = 0x100000`.
6. If `(+0x54 & 1)`: mark 0x10.

### `HRESULT CText::SetText(const WCHAR *s)` — 0x7FF72FB3B10
1. Mark 0x1000; clear flags bit0.
2. Free the old `m_pText` (ProcessHeap vtable +0x20).
3. If `s`: measure the length (limit 0x7FFFFFFF). Length 0 → NULL text. Else `Alloc((len+1)*2)` (ProcessHeap vtable +0x08), copy the characters with a bounds check and NUL-terminate.
   Errors logged at 0x6C (E_INVALIDARG), 0x74 (E_OUTOFMEMORY), 0x76 (ERROR_INSUFFICIENT_BUFFER, `-2147024774`).

### `void CText::SetTopLevelWindow(CTopLevelWindow *w)` — 0x7FF72FB3E1C
`m_pWindow = w` (no AddRef).

### `virtual HRESULT CText::CloneVisualTree(CVisual **out)` — 0x7FF72FBEF68
1. `CText::CText()` on 400 bytes; `Initialize(channel, noGlow = true)` (slot 19). Failure logged at 0x307.
2. `*out = clone`; AddRef; `CVisual::CloneVisualTree(this, out)`. Failure logged at 0x30B.
3. `SetText(clone, m_pText)`, `SetFont(clone, m_font)`, `SetColor(clone, m_colorRef)`, `SetRTLReading`, `SetReverseAlignment`, copy `+0x188`. Failures logged at 0x30D.
4. Release the local AddRef.

### `HRESULT CText::UpdateReverseAlignmentTransform()` — 0x7FF72FD9A4C
If `m_pTransform` and bit2 of `+0xE0`: build cmd 135 (60 bytes): `[0] = 135`; `+0x08 = 1.0`, `+0x10 = 0`, `+0x18 = 0`, `+0x20 = 1.0`, `+0x28 = dx`, `+0x30 = 0`, `+0x38 = 0` (a 2D matrix m11, m12, m21, m22, dx, dy). `dx = max(0, width - m_sizeGlyphs.cx)`, negated if bit0 of `+0x54` (CVisual RTL mirrored) is set. `CResource::Send(m_pTransform, buf, 0x3C)`. Failure logged at 0x2AE.

### `virtual void CText::GetMirrorTransform(D2DMatrix *out)` — 0x7FF72FD9B30
`D2DMatrixIdentity(out)`; `out.m11 = -1.0f`; `out.dx = min(width, m_sizeGlyphs.cx)` (float, row-3 column 0).

## Constants, strings, registry values, messages
- MIL commands: 84 (0x54) glyph run decl; 85 (0x55) glyph run realization; 135 (0x87) 2D transform; 139 (0x8B) solid brush.
- Resource types: 0x30 brush, 0x14 glyph run, 0x2A transform.
- Dirty flags: 0x10, 0x1000, 0x2000, 0x8000, 0x800A.
- Flags in `+0xE0`: bit0 (realization valid), bit1 (RTL), bit2 (reverse alignment).
- Face sentinel 0x100000. Colour gamma table `GammaLUT_sRGB_to_scRGB` (256 floats at 0x7FF72FE33F0, `LUT[i] = 255 * sRGB_to_linear(i/255)`; checked: LUT[1] = 0.0774, LUT[2] = 0.1548, LUT[255] = 255.0). Alpha `CLivePreview::ms_opacityGlassSheet` = 1.0 (at 0x7FF72FE2888, read with peek.py).
- Face-name table `off_7FF72FEA200`: two pointers, `"Meiryo"` and `"Segoe UI"`, then NULL (see SetFont).
- Error lines: many, see the decompile (0x143, 0x15E, 0x161, 0x184..0x197, 0x1CB..0x1E7, 0x210, 0x26A, 0x26B, 0x28B, 0x2AE, 0x307..0x30D).

## Relationships
- Glyph cache: `CDesktopManager+0x68` (`CGlyphCache`). Glyph run and realization: `CGlyphCache::CreateRealization`, `DestroyRealization`.
- Instructions: `CTextInstruction`, `CPushTransformInstruction`, `CPopInstruction` (same visual's list).
- Glow: `CMeshImage` (+0x178), `CMesh2DVisual` (+0x18), `CTopLevelWindow` (+0x180, `GetLastNonClientMeshImage`).
- Colour: `CLivePreview::ms_opacityGlassSheet`.

## Re-implementation notes
- `ValidateResources` must run in this order: release, brush, glyph run, realization (sets face), optional transform, text instruction, optional pop, then colour and transform updates.
- The COLORREF byte order at +0x174 matters: byte0 is red.
- `CText::Initialize(ch, noGlow)` is the entry point used by Clone (noGlow = true); CTopLevelWindow creates the glow version (noGlow = false).
- +0x188 (`m_glowInset`) is copied by Clone.

## Open questions
None open.

Resolved:
1. ~~`UpdateGlow`~~ resolved from the asm (see the method).
2. ~~Meaning of `m_knownFace`~~ resolved from dwmcore: it is DWORD 4 of `MILCMD_GLYPHRUN_CREATE` (cmd 84), which `CGlyphRunStorage::InitStorage` (dwmcore 0x7FF4E0F33C0) keeps in the glyph run. `CGlyphRunMaker::Init` (dwmcore 0x7FF4E0D3B50) adds it to the render context's base level and clamps the sum to 0..6; `CGlyphRunMaker::ThickenBitmap` then ORs that many shifted copies of each glyph row into itself. So Segoe UI and Meiryo, the two UI faces, are drawn one subpixel bolder than other fonts. (The earlier guess, a fast path, was wrong.)
3. ~~`+0x18`~~ resolved: it is `CVisual::m_pParent` (written by `CVisual::SetParent`, 0x7FF72FA32DC), not a CText field. `CTopLevelWindow` adds the caption `CText` as a child of the frame's `CMesh2DVisual`, so `UpdateGlow` can cast it and insert the glow mesh image there.
4. ~~`+0x84` flag~~ resolved: the byte is `+0x54`, CVisual's `m_stateFlags`; bit0 is RTL mirrored (an offset conversion slip).
5. ~~`+0x188`~~ resolved: `m_glowInset`, written by `CTopLevelWindow::UpdateNCAreaPositionsAndSizes` (see the field table). An earlier pass by the lead wrongly said nothing writes it: the store goes through `TLW+0x218` (the caption `CText`), so a search keyed on the `CText` class missed it.
6. ~~Return value on the 0x161 path~~ resolved: `ValidateVisual` returns `CVisual::ValidateVisual`'s HRESULT (`v5 = v4`), so a base failure is returned after the trace (see the method).
7. ~~`this[91]` in `SetSize`~~ resolved: `+0x16C` is the `SIZE` that `CreateGlyphRunRealization` passes to `CGlyphCache::CreateRealization` as the in/out size (`lea r9, [rcx+16Ch]`, 0x7FF72FB37BC), i.e. the rendered text's width; it is zeroed with `+0x170` when the realization is destroyed (0x7FF72FCB6ED). Named `m_sizeGlyphs` in `/src`.

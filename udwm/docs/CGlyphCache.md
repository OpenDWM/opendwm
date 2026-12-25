# CGlyphCache

**Base:** none (no vtable) · **Implements:** none · **Size:** 0xA8 bytes (from `CDesktopManager` at CDesktopManager.c:1605, `AllocClear(168)`)
**Source:** `../shared/dll/udwm/export/classes/CGlyphCache.c` (8 functions)
**Owner:** `CDesktopManager` (+0x68, `s_pDesktopManagerInstance + 13`)

## Purpose
The process-wide glyph cache. It turns UTF-16 text plus a LOGFONTW into a "realization": a glyph run face in the
dwmcore glyph cache, identified by a face index (0..0xFFFFF). It owns the GDI DC used to rasterise (through
`CGlyphGen`), the face-slot table, and the dwmcore cache resource (MIL type 17). Created once in CDesktopManager; text
visuals (CText) use it through `CDesktopManager+0x68`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | MIL_CHANNEL* | m_pChannel | channel the cache writes to |
| +0x08 | DynArrayImpl<BYTE> (32 B) | m_faces | data @+0x08, capacity @+0x1C, count @+0x20 (DynArrayImpl layout). One byte per face: 0 free, 1 in use |
| +0x28 | CGlyphGen (0x74 B) | m_gen | font probe and DC (see CGlyphGen.md) |
| +0xA0 | DWORD | m_hCache | dwmcore glyph-cache resource handle (type 17). Filled by `MilResource_CreateOrAddRefOnChannel` in Init |

## Methods
### `CGlyphCache::CGlyphCache(MIL_CHANNEL *ch)` — 0x7FF72FB9830
`DynArrayImpl<0>` ctor at +0x08 (no inline buffer), `CGlyphGen` ctor at +0x28, `m_pChannel = ch`. Returns `this`.

### `HRESULT CGlyphCache::Init()` — 0x7FF72FB978C
1. `CGlyphGen::Init(m_gen)` (CreateCompatibleDC, SetBkMode TRANSPARENT). Failure logged at 0x3E.
2. `MilResource_CreateOrAddRefOnChannel(m_pChannel, 17, &m_hCache)`. Failure logged at 0x40.

### `CGlyphCache::~CGlyphCache()` — 0x7FF72FC067C
If channel and `m_hCache` non-zero: `MilResource_ReleaseOnChannel(m_pChannel, m_hCache, 0)`. Then `~CGlyphGen`, then the DynArray dtor.

### `HRESULT CGlyphCache::AllocateFaceHandle(UINT *out)` — 0x7FF72FB34E0
1. Scan `m_faces[0..count-1]` for a zero byte; the first free index is the result.
2. If none is free: if count == 0x100000 → E_OUTOFMEMORY (`-2147024882`), logged at 0xA3. Else append one zero byte (DynArray `AddMultipleAndSet` when count+1 exceeds capacity, logged at 0xBB; overflow check logs 0xB0 with `-2147024362`) and use the new index.
3. `*out = index`. Failure returns with log 0xA6.

### `HRESULT CGlyphCache::CreateRealization(const WCHAR *text, const LOGFONTW &font, SIZE *io, UINT *outFace, bool rtl)` — 0x7FF72FB386C
1. `AllocateFaceHandle(&face)`. Failure logged at 0x60.
2. `CGlyphGen::SetFont(m_gen, font)`. Failure logged at 0x62.
3. `UpdateCache(face, text, io, rtl)`. Failure logged at 0x64.
4. On success: `m_faces[face] = 1`, `*outFace = face`.

Note: `io` is in/out. On input it holds the maximum size (the visual size); on output the glyph's size (advance width and height).

### `HRESULT CGlyphCache::UpdateCache(UINT face, const WCHAR *text, SIZE *io, bool rtl)` — 0x7FF72FB3920
1. `CGlyphBitmapHolder holder(m_gen)`; `MakeBitmap(holder, text, io, rtl)`. Failure logged at 0xD2.
2. `MilChannel_BeginCommand(m_pChannel, hdr, 0x10, stride*H + 42)` with `hdr = {82, m_hCache, face, 1}` (`hdr[2]` taken from the face argument; the decompile loses the source register). Failure logged at 0xDA.
3. `MilChannel_AppendCommandData` the 40-byte metrics block, then the `stride*H` bitmap bytes from `holder.bits`, then a WORD 0. `MilChannel_EndCommand`.
4. Destroy the holder (DeleteObject on the HBITMAP).

Metrics block (40 bytes, see open question 2): (`+0x0C = -yOffset`, `+0x1C = width`, `+0x20 = height`, `+0x24 = stride`).

### `HRESULT CGlyphCache::RemoveGlyphBitmaps(UINT face)` — 0x7FF72FA8E18
`hdr = {83, m_hCache, face, 1}` (16 bytes). `MilChannel_BeginCommand(m_pChannel, hdr, 0x10, 2)`, `MilChannel_AppendCommandData(&word0, 2)`, `MilChannel_EndCommand`. Failure logged at 0x118.

### `HRESULT CGlyphCache::DestroyRealization(UINT face)` — 0x7FF72FA8DD4
`RemoveGlyphBitmaps(face)`. On success `m_faces[face] = 0`. Failure logged at 0x82.

## Constants, strings, registry values, messages
- MIL commands: 82 (0x52) glyph bitmap, 83 (0x53) remove.
- Resource type 17 (0x11) for the cache resource.
- Face limit 0x100000 (1 048 576 faces). `CText` uses 0x100000 as "no face".
- Error lines: 0x3E, 0x40, 0x60, 0x62, 0x64, 0x82, 0xA3, 0xA6, 0xB0, 0xBB, 0xD2, 0xDA, 0x118.

## Relationships
- Owned by `CDesktopManager` (+0x68); created at CDesktopManager.c:1608, `Init` at 1614.
- Used by `CText` (`CreateRealization`, `DestroyRealization`, `CText::ReleaseResources`). Also `CText::CreateGlyphRun` reads `m_hCache` from `DM+0x68 +0xA0`.
- Contains `CGlyphGen` (font/DC) and `CGlyphBitmapHolder` (bitmap, stack object in UpdateCache).

## Re-implementation notes
- Channel is mandatory: the destructor and the commands use `m_pChannel` directly (no CResource wrapper).
- Face slots are per-process; keep the table byte-per-face (values 0/1) to match the 0x100000 limit.
- The metrics block and bitmap must be appended in the exact order above.

## Open questions
None open.

Resolved:
1. ~~`hdr[2]` source~~ confirmed (asm 0x7FF72FB3937/0x7FF72FB3975): the `face` argument (`edx`), kept in `r10d` across the `CGlyphBitmapHolder` ctor call. `hdr = {82, m_hCache /*+0xA0*/, face, 1}`.
2. ~~Metrics block~~ confirmed (asm 0x7FF72FB39BD): `+0x00..+0x07` are never written (uninitialized stack; zeroed in `/src`), `+0x08 = 0`, `+0x0C = -(short)yOffset`, `+0x10..+0x18 = 0`, `+0x1C = (WORD)cxInk`, `+0x20 = (WORD)cyInk`, `+0x24 = (WORD)stride`.

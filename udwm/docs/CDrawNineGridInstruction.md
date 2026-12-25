# CDrawNineGridInstruction

**Base:** `CRenderDataInstruction` (→ `CBaseObject`; see `udwm.md` section 4) · **Implements:** render-instruction vtable · **Size:** 0x80 bytes (from `CDrawNineGridInstruction::Create`, `AllocClear(128)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawNineGridInstruction.c` (8 functions)
**Vtable:** `0x7FF72FE3890` (`CDrawNineGridInstruction::vftable`)

## Purpose
Draws a bitmap as a nine-slice: the source image is split by its margins into 3x3 cells, and the destination
rectangle (visual bounds grown by an outset margin) is split the same way. Every visible destination cell becomes a
rectangle record (cmd 109) whose fill is a cached image brush (cmd 141) for that source cell. Created by
`CBitmapSource::GetDrawNineGridInstruction` and added to the visual by `CImage::UpdateBitmap` when the image has no
geometry. Owned by the visual's instruction list (AddRef'd by `CVisual::AddInstruction`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawNineGridInstruction::vftable` @ 0x7FF72FE3890 |
| +0x08 | DWORD | m_cRef | from CBaseObject |
| +0x10 | `_MARGINS` (16 B) | m_margins | copy of CBitmapSource+0x20 (source insets L,R,T,B) |
| +0x20 | `_MARGINS` (16 B) | m_outset | copy of CBitmapSource+0x30 (destination outset L,R,T,B) |
| +0x30 | CResource*[9] | m_cells | cell brushes, row-major (CResource type 0x34). NULL = empty cell. Owned (Release in dtor) |
| +0x78 | int | m_cVisibleCells | count of non-NULL cells; read by GetInstructionSize |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBBDB4 | `virtual CDrawNineGridInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB1A20 | `virtual GetInstructionSize(int *)` |
| 2 | +0x10 | 0x7FF72FB1A44 | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `static void CDrawNineGridInstruction::GetNineGridLayout(_MARGINS m, const MilPointAndSizeL &r, NineGridLayout *out)` — 0x7FF72FA88E0
`out` is 8 ints: `out[0..3]` = x-edges, `out[4..7]` = y-edges.
- `out[0] = 0`, `out[3] = r.w`, `out[4] = 0`, `out[7] = r.h`.
- If `m.L + m.R > r.w`: `out[1] = out[2] = r.w * m.L / (m.L + m.R)` (signed int division). Else `out[1] = m.L`, `out[2] = r.w - m.R`.
- Same for rows with T/B into `out[5]`, `out[6]` (with `r.h`).
- Finally every x-edge `out[0..3] += r.x`, every y-edge `out[4..7] += r.y`.

### `static void CDrawNineGridInstruction::GetCurrentRect(uint i, NineGridLayout &L, MilPointAndSizeL *out)` — 0x7FF72FA8980
`col = i % 3`, `row = i / 3`. `out = { L[col], L[4+row], L[col+1] - L[col], L[5+row] - L[4+row] }`.

### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FB1A20
`pcb = 48 * m_cVisibleCells - 4` when the count is non-zero, else `pcb = 0`. Returns 0.
So UpdateRenderData reserves `48 * N` bytes for this instruction (N records of 48 bytes).

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FB1A44
1. Destination rectangle, from the visual size `visW = v+0x70`, `visH = v+0x74`:
   `x = -m_outset.L`, `y = -m_outset.T`, `w = max(0, visW + m_outset.L + m_outset.R)`, `h = max(0, visH + m_outset.T + m_outset.B)`.
2. `GetNineGridLayout(m_margins, dest, layout)`.
3. For `i = 0..8`: if `m_cells[i]` is non-NULL, `GetCurrentRect(i, layout)` gives the cell rect, then write a 48-byte
   record: `[0]=48`, `[4]=109`, doubles `x,y,w,h` at `+8, +0x10, +0x18, +0x20`, `[0x28] = cell->m_hResource` (+0x18 of the cell).
   `+0x2C` is not written (`CVisual::UpdateRenderData` doesn't zero the stream). Advance 48 bytes.
Returns 0. Does not NULL-check the cell's resource (non-NULL by the test above).

### `CDrawNineGridInstruction::Initialize(CBitmapSource *bs)` — 0x7FF72FB28A0
1. `m_margins = bs+0x20` (16 bytes), `m_outset = bs+0x30` (16 bytes).
2. Source rect: origin `(0,0)`, size `(bs+0x18, bs+0x1C)` (width, height). If `bs->HasSourceClip()` the origin becomes `(bs+0x50, bs+0x54)`
   (the decompile loses the base pointer here; see open questions).
3. `GetNineGridLayout(m_margins, srcRect, layout)`. `m_cVisibleCells = 0`.
4. For `i = 0..8`: `GetCurrentRect(i, layout, &cell)`. If `cell.w <= 0 || cell.h <= 0`: `m_cells[i] = NULL`, continue.
   Else: `++m_cVisibleCells`; `CResource::Create(0x34, bs->m_pChannel, &m_cells[i])` (channel is `*(bs+0x10)+0x10`);
   build the 0x94-byte cmd 141 buffer (`MILCMD_IMAGEBRUSH`, `udwm.md` section 5): `[0]=141`, `+0x08 = 1.0`, `+0x20 = 1.0`, `+0x28 = 1.0`,
   `+0x30..+0x48` = cell x,y,w,h as doubles, `+0x60 = 0`, `+0x6C = 1`, `+0x74 = 0`, `+0x7C = 1`, `+0x84 = 1`, `+0x88 = 1`,
   `+0x90 = bs->m_hResource`. `CResource::Send(m_cells[i], buf, 0x94)`.
   Errors: Send failure logs and returns; Create failure returns 0x70 path.

### `static HRESULT CDrawNineGridInstruction::Create(CBitmapSource *bs, CDrawNineGridInstruction **out)` — 0x7FF72FB2BEC
`AllocClear(128)` from the process heap, ctor, `Initialize(bs)`. On success `*out = obj` (refcount 1). On failure Release.
Error lines 0x34 (alloc), 0x36 (Initialize).

### `CDrawNineGridInstruction::CDrawNineGridInstruction()` (protected) — 0x7FF72FB2C70
`CBaseObject::CBaseObject(this)`; vptr = `CDrawNineGridInstruction::vftable`.

### `virtual ~CDrawNineGridInstruction()` (protected) — 0x7FF72FBBDF4
vptr; for the 9 cell slots: if non-NULL, Release and NULL; then `~CBaseObject`.

## Constants, strings, registry values, messages
- Command 109 (0x6D) rectangle record, 48 bytes. Command 141 (0x8D) cached image brush, 0x94 bytes.
- Resource type 0x34 (52) for cells. Margins are 4 ints (L, R, T, B).
- Record stride 48; GetInstructionSize returns `48*N - 4`.
- Error line numbers: 0x34, 0x36, 0x70, 0x8B.

## Relationships
- Created by `CBitmapSource::GetDrawNineGridInstruction` (CBitmapSource.c:245), called from `CImage::UpdateBitmap` (CImage.c:136).
- Reads `CBitmapSource` +0x10 (resource), +0x18/+0x1C (size), +0x20/+0x30 (margins), +0x50..+0x5F (source clip).
- Creates `CResource` objects (type 0x34) and sends cmd 141 via `CResource::Send`.
- Layout and record format are shared with `CRectangleInstruction` (cmd 109) and `CBitmapSource::CreateOrUpdateImageBrush` (cmd 141).

## Re-implementation notes
- Write the 16 bytes of margins and outsets by value (both are copied, not referenced).
- Cell brushes must be created in `Initialize`; the bitmap resource handle at cmd 141 +0x90 is read at that time.
  If the source bitmap is replaced, the instruction must be rebuilt (CImage does this on dirty flag 0x1000).
- Keep the 4-byte pad at +0x2C of each record zeroed (the stream is allocated without zeroing).
- `GetInstructionSize` must return 0 when there are no visible cells, so UpdateRenderData skips the instruction.

## Open questions
None open.

Resolved:
1. ~~Source-clip base pointer~~ confirmed (asm 0x7FF72FB28EB..0x7FF72FC8989): it's the `CBitmapSource*` argument (`rdx`), which survives the `HasSourceClip` call (LTCG).
2. ~~Source clip and size~~ confirmed: the source rect is `{origin = hasClip ? (bs+0x50, bs+0x54) : (0,0), size = (bs+0x18, bs+0x1C)}`. The size is set before the clip test and the clip only overrides the origin. With an atlas sub-image the clip size presumably equals the full size field, so this is consistent; reproduce it as-is.
3. ~~cmd 141 fields `+0x7C`, `+0x84`, `+0x88`~~ resolved: `MILCMD_IMAGEBRUSH` Stretch = Fill and AlignmentX/Y = center (WPF field names, `udwm.md` section 5). `+0x6C = 1` is ViewportUnits = relative and `+0x70 = 0` ViewboxUnits = absolute, so each cell's source pixels fill its destination rectangle.

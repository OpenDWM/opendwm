# CDrawOcclusionRectangleInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x20 bytes (from `CDrawOcclusionRectangleInstruction::Create`, `AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawOcclusionRectangleInstruction.c` (5 functions)
**Vtable:** `0x7FF72FE46C0`

## Purpose
Writes an occlusion rectangle (cmd 107): a rectangle inside the visual that is excluded from the glass or content drawn
underneath. It stores four margins, and the rectangle is recomputed from the visual size at write time.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawOcclusionRectangleInstruction::vftable` @ 0x7FF72FE46C0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | `_MARGINS` (16 B) | m_margins | cxLeftWidth @+0x10, cxRightWidth @+0x14, cyTopHeight @+0x18, cyBottomHeight @+0x1C |

No resource pointers. The object has no own destructor body beyond CBaseObject.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FD1D18 | `virtual CDrawOcclusionRectangleInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FD1DEC | `virtual GetInstructionSize(int *)` |
| 2 | +0x10 | 0x7FF72FD1DFC | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `static HRESULT CDrawOcclusionRectangleInstruction::Create(const _MARGINS &m, CDrawOcclusionRectangleInstruction **out)` — 0x7FF72FD1D68
`AllocClear(32)`, ctor 0x7FF72FD1CF4, then copies the 16-byte margins into `+0x10` (`*(__m128i*)(obj+0x10) = loadu(m)`), then
`*out = obj`. Returns 0. Alloc failure: E_OUTOFMEMORY, line 0x2C. (Create does not AddRef or Release anything else.)

### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FD1DEC
`pcb = 36`. Record = 40 bytes.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FD1DFC
The decompile types the buffer as `double *`. Layout (byte offsets within the record):
1. `buf[0] = 40`, `buf[1] = 107` (0x6B).
2. `+0x08 (double) = m_margins.cxLeftWidth`.
3. `+0x10 (double) = m_margins.cyTopHeight`.
4. `+0x18 (double) = max(0, v->+0x70 - m_margins.cxRightWidth - m_margins.cxLeftWidth)` (visual width minus horizontal margins).
5. `+0x20 (double) = max(0, v->+0x74 - m_margins.cyBottomHeight - m_margins.cyTopHeight)` (visual height minus vertical margins).
Returns 0. The record is exactly 40 bytes (the 16-byte store in the decompile is an 8-byte `movsd` to `+0x20`).

### `CDrawOcclusionRectangleInstruction::CDrawOcclusionRectangleInstruction()` — 0x7FF72FD1CF4
`CBaseObject` ctor; vptr.

### `virtual ~CDrawOcclusionRectangleInstruction()` — 0x7FF72FD1D50
vptr; `~CBaseObject`. No resources to release.

## Constants, strings, registry values, messages
- Command 107 (0x6B). Record 40 bytes, all written.
- Error line 0x2C.
- Visual size fields: `+0x70` (width), `+0x74` (height), the same as used by CDrawImageInstruction.

## Relationships
- Reads the visual size of the visual it is written into (the `v` argument of WriteInstruction), so it has no visual pointer of its own.
- Created only by `CTopLevelWindow::UpdateOcclusionHints` (0x7FF72FA3EA8, CTopLevelWindow.c:1081), which puts it on the window's content visual (`+0xF0`).

## Re-implementation notes
- The margins are stored as ints; the record stores doubles (conversion at write time).
- Clamp both extents at zero; the original clamps with `if (v < 0) v = 0`.

## Open questions
None open.

Resolved:
1. ~~The 16-byte store~~ resolved (asm 0x7FF72FD1E45..0x7FF72FD1E91): every double is written with an 8-byte `movsd` (`+0x08`, `+0x10`, `+0x18`, `+0x20`); `cvtdq2pd` only converts in a register. The record is exactly 40 bytes.
2. ~~Creators~~ resolved: only `CTopLevelWindow::UpdateOcclusionHints`. It rebuilds the instruction on the content visual when the frame has glass margins, the window's GDI content is opaque (`cwd+0x1D1` bit 0x80, `IsGDIContentOpaque`) and the effective colorization has no afterglow or blur balance (`+0x0C == 0 && +0x10 == 0`, asm 0x7FF72FA3F58/0x7FF72FCCA6A). The margins are the frame's outer margins plus two thirds of the corner radius (at least the clip margins), so the rectangle covers the opaque inner part of the window and dwmcore can skip what lies behind it. See `CTopLevelWindow.md`.

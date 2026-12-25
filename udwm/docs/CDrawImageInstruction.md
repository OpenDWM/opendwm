# CDrawImageInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x28 bytes (from `CDrawImageInstruction::Create`, `AllocClear(40)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawImageInstruction.c` (5 functions)
**Vtable:** `0x7FF72FE3E40`

## Purpose
Draws a bitmap source into a rectangle (cmd 112). Its only creator is `CDesktopManager::CreateDesktopWindowForMonitor`
(CDesktopManager.c:2146), which draws the per-monitor desktop bitmap. The instruction references the source bitmap's composition resource and copies the destination
rectangle. The destination is the given RECT, or the visual's own size when the RECT is empty.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawImageInstruction::vftable` @ 0x7FF72FE3E40 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | RECT (16 B) | m_rect | copied from the caller's RECT by `Initialize` (one 16-byte `movdqu`); zero when no RECT is given |
| +0x20 | CResource* | m_pBrush | CBitmapSource+0x10 (the bitmap resource), AddRef'd |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FB9CA0 | `virtual CDrawImageInstruction::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB9ED4 | `CRectangleInstruction::GetInstructionSize` (shared; pcb = 44, record 48) |
| 2 | +0x10 | 0x7FF72FB9E10 | `virtual CDrawImageInstruction::WriteInstruction(void *, const CVisual *)` |

## Methods
### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FB9E10
1. `pcb = GetInstructionSize()` (44). `buf[0] = 48`, `buf[1] = 112` (0x70).
2. `buf[10] = m_pBrush->h` (`+0x28`).
3. If `IsRectEmpty(&m_rect)`: `x = 0`, `y = 0`, `w = v->+0x70` (visual width), `h = v->+0x74` (visual height). Doubles written at
   `+0x08 = 0.0`, `+0x10 = 0.0`, `+0x18 = (double)w`, `+0x20 = (double)h`.
4. Else: `+0x08 = left`, `+0x10 = top`, `+0x18 = max(0, right-left)`, `+0x20 = max(0, bottom-top)` (all as doubles).
5. `+0x2C` (pad) is not written.

### `static HRESULT CDrawImageInstruction::Create(CBitmapSource *bs, const RECT *rect, CDrawImageInstruction **out)` — 0x7FF72FBA138
`AllocClear(40)`, ctor 0x7FF72FB9DE0, `Initialize(bs, rect)`. On success `*out = obj` (refcount 1). Errors 0x30 (alloc), 0x32 (Initialize).

### `HRESULT CDrawImageInstruction::Initialize(CBitmapSource *bs, const RECT *rect)` — 0x7FF72FBA1D0
1. Release the old `m_pBrush` (if any) and NULL it.
2. If `bs`: `m_pBrush = bs->+0x10` (resource) with AddRef.
3. If `rect`: `m_rect = *rect` (16 bytes). Else zero `m_rect`. Returns 0.

### `virtual ~CDrawImageInstruction()` — 0x7FF72FB9CE0
vptr; Release `+0x20` (NULL it); `~CBaseObject`.

### `CDrawImageInstruction::CDrawImageInstruction()` — 0x7FF72FB9DE0
`CBaseObject` ctor; vptr.

## Constants, strings, registry values, messages
- Command 112 (0x70). Record 48 bytes, pad at +0x2C.
- Error lines 0x30, 0x32.

## Relationships
- Source: `CBitmapSource` (+0x10 resource). Visual size: `CVisual+0x70/+0x74` (per CImage/CDrawOcclusion usage).
- Created by `CDesktopManager::CreateDesktopWindowForMonitor` (0x7FF72FB9F14, CDesktopManager.c:2146).
- Record type shares the 48-byte layout with `CRectangleInstruction` (cmd 109) and `CDrawNineGridInstruction` cells.

## Re-implementation notes
- `IsRectEmpty` is the Win32 test (`right <= left || bottom <= top`).
- The empty-RECT fallback reads the visual size at write time, so visual resizes do not require a rebuild.
- Store the record's pad at +0x2C as zero.

## Open questions
None open.

Resolved:
1. ~~RECT by value or by pointer~~ resolved (asm 0x7FF72FBA21B): `Initialize` copies the caller's RECT into `+0x10` with one 16-byte `movdqu`; the instruction keeps no pointer to it. A NULL RECT zeroes the field (`memset`, 0x7FF72FC889F), which selects the visual-size fallback.
2. ~~Visual size or viewport~~ resolved (asm 0x7FF72FC88B4): the fallback reads `[rdi+70h]`/`[rdi+74h]` of the `CVisual*` argument, which is `CVisual::m_size` (`CVisual.md`).

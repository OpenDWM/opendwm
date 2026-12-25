# CDrawVisualTreeInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x18 bytes (from `CDrawVisualTreeInstruction::Create`, `AllocClear(24)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawVisualTreeInstruction.c` (6 functions)
**Vtable:** `0x7FF72FE42E0`

## Purpose
Draws another visual's composition tree into the current visual (cmd 108). The instruction stores a pointer to the
child `CVisual` and writes the child's resource handle. dwmcore renders the child's tree at this point of the stream.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawVisualTreeInstruction::vftable` @ 0x7FF72FE42E0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CVisual* | m_pVisual | AddRef'd in Initialize; no Release of the previous value |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FC4430 | `virtual CDrawVisualTreeInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FC44D0 | `virtual GetInstructionSize(int *)` |
| 2 | +0x10 | 0x7FF72FC44E0 | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FC44D0
`pcb = 8`. Record = 12 bytes.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FC44E0
`buf[0] = 12`, `buf[1] = 108` (0x6C). `buf[2] = (m_pVisual && m_pVisual->+0x10) ? m_pVisual->+0x10->+0x18 : 0`,
i.e. the child visual's resource handle. Returns 0.

### `HRESULT CDrawVisualTreeInstruction::Initialize(CVisual *child)` — 0x7FF72FC47F0
`m_pVisual = child`; AddRef if non-NULL. Returns 0. (Does not release a previous value; Create calls it once on a fresh object.)

### `static HRESULT CDrawVisualTreeInstruction::Create(CVisual *child, CDrawVisualTreeInstruction **out)` — 0x7FF72FC476C
`AllocClear(24)`, ctor 0x7FF72FC44AC, `Initialize(child)`. On success `*out = obj` (refcount 1). Errors 0x2C (alloc), 0x2E (Initialize).

### `CDrawVisualTreeInstruction::CDrawVisualTreeInstruction()` — 0x7FF72FC44AC
`CBaseObject` ctor; vptr.

### `virtual ~CDrawVisualTreeInstruction()` — 0x7FF72FC4470
vptr; Release `+0x10` (NULL it); `~CBaseObject`.

## Constants, strings, registry values, messages
- Command 108 (0x6C). Record 12 bytes, fully written.
- Error lines 0x2C, 0x2E.

## Relationships
- Holds a `CVisual` (see CVisual.md for the visual layout). The handle read is the visual's `CResource` (`CVisual+0x10`).
- Created only by `CSecondaryWindowRepresentation::UpdateOwnedWindowVisualTreeRootVisual` (0x7FF72FC46E0), which draws the primary window's content visual (`CTopLevelWindow+0xF0`) into the representation's root visual.

## Re-implementation notes
- The child visual's resource must exist when the record is written; a NULL resource writes handle 0.
- The Initialize path does not release a previous child; keep this if the layout must match, or add a Release (safer).

## Open questions
None open.

Resolved:
1. ~~Creators~~ resolved: only `CSecondaryWindowRepresentation::UpdateOwnedWindowVisualTreeRootVisual`. An owned-window representation (thumbnail or Flip3D part of an owned window) gets a root visual whose single instruction re-draws the source window's content visual, so the tree is shared, not copied.
2. ~~Rebuild on a handle change~~ resolved: not needed. The handle is read at write time, and a visual's resource (`CVisual+0x10`) is created once in `CVisual::Initialize` and released only by the visual's destructor, which the instruction's reference prevents. The SWR still rebuilds the instruction whenever its dirty bit 0x4 is set: by `OnRepresentationUpdated` (the representation changed, so the source visual may be a different window's) and by `EnsureOwnedWindowVisual`.

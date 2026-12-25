# CPopInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x10 bytes (from `CPopInstruction::Create`, `AllocClear(16)`)
**Source:** `../shared/dll/udwm/export/classes/CPopInstruction.c` (3 functions)
**Vtable:** `0x7FF72FE33B8`

## Purpose
Ends the transform scope opened by `CPushTransformInstruction` (cmd 120). It carries no payload: the record is 8 bytes.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CPopInstruction::vftable` @ 0x7FF72FE33B8 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x0C | 4 bytes | (padding) | not used |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FA7B30 | `CBaseObject::\`vector deleting destructor'(uint)` (folded; symbol shows as `CTimeline<uint>::\`vector deleting destructor'`) |
| 1 | +0x08 | 0x7FF72FD9288 | `virtual GetInstructionSize(int *)` |
| 2 | +0x10 | 0x7FF72FD9298 | `virtual WriteInstruction(void *, const CVisual *)` |

CPopInstruction defines no destructor of its own, so slot 0 is the CBaseObject deleting destructor.

## Methods
### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FD9288
`pcb = 4`. Record = 8 bytes.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FD9298
`buf[0] = 8`, `buf[1] = 120` (0x78). Returns 0. Record fully written.

### `static HRESULT CPopInstruction::Create(CPopInstruction **out)` — 0x7FF72FD9210
1. `AllocClear(16)`; if the allocation is non-NULL: `CBaseObject::CBaseObject(obj)` and vptr = `CPopInstruction::vftable`.
2. If the object is non-NULL: `*out = obj`. Otherwise E_OUTOFMEMORY (`-2147024882`), logged at line 0x1C.

Decompile note: the variable holding the new object is uninitialised in the text (`v4`), but the intent is clearly the allocated object (`v3`). The re-implementation should use the allocation result.

## Constants, strings, registry values, messages
- Command 120 (0x78). Record 8 bytes.
- Error line 0x1C.

## Relationships
- Created in `CText::ValidateResources` (CText.c:261) when reverse alignment is set, after the text instruction.
- Its partner is `CPushTransformInstruction` (cmd 119).

## Re-implementation notes
- No fields. Any heap block of at least 16 bytes with vptr at +0 and refcount 1 at +8 is sufficient.
- Keep the CBaseObject deleting destructor (no own dtor needed).

## Open questions
None open.

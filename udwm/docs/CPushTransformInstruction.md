# CPushTransformInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x18 bytes (from `CPushTransformInstruction::Create`, `AllocClear(24)`)
**Source:** `../shared/dll/udwm/export/classes/CPushTransformInstruction.c` (5 functions)
**Vtable:** `0x7FF72FE3328`

## Purpose
Pushes a transform resource for the instructions that follow it (cmd 119). It is paired with `CPopInstruction` (cmd 120).
`CText::ValidateResources` creates one when reverse alignment is set (CText+0x160 transform resource, type 0x2A), placed
before the text instruction.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CPushTransformInstruction::vftable` @ 0x7FF72FE3328 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pTransform | AddRef'd; handle written at record +0x08 |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FD92F8 | `virtual CPushTransformInstruction::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FA798C | `CDrawScene3DInstruction::GetInstructionSize` (shared; pcb = 12) |
| 2 | +0x10 | 0x7FF72FD9428 | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `HRESULT CPushTransformInstruction::Initialize(CResource *t)` — 0x7FF72FAEFCC
Release the old `+0x10` if set. Store `t` with AddRef if non-NULL. Returns 0. Shared with `CDrawScene3DInstruction::Create`.

### `CPushTransformInstruction::CPushTransformInstruction()` — 0x7FF72FD92D4
`CBaseObject` ctor; vptr.

### `virtual ~CPushTransformInstruction()` — 0x7FF72FD9338
vptr; if `+0x10`: Release and NULL; `~CBaseObject`.

### `static HRESULT CPushTransformInstruction::Create(CResource *t, CPushTransformInstruction **out)` — 0x7FF72FD9374
1. `AllocClear(24)`; if NULL → E_OUTOFMEMORY, logged at 0x2E.
2. Ctor, then `Initialize(obj, t)`. On failure: logged at 0x30 and Released.
3. On success `*out = obj`.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FD9428
1. `GetInstructionSize` gives 12. `buf[0] = 16`, `buf[1] = 119` (0x77).
2. `buf[2] = m_pTransform->h` (record +0x08).
3. `buf[3]` (record +0x0C) is not written: pad (notes section 1).

## Constants, strings, registry values, messages
- Command 119 (0x77). Record 16 bytes, pad at +0x0C not written.
- Error lines 0x2E, 0x30.

## Relationships
- `CText::ValidateResources` (CText.c:219) creates it with CText+0x160 and calls `CVisual::AddInstruction`.
- Paired with `CPopInstruction` (CText.c:261) when reverse alignment is set.
- Shares Initialize and the GetInstructionSize body with `CDrawScene3DInstruction`.

## Re-implementation notes
- Write buf[3] explicitly as zero; the record stride is 16.
- Initialize does not check for a change of pointer; the caller's behaviour is to rebuild the instruction when the transform resource changes.

## Open questions
None open.

Resolved:
1. ~~Pad contents~~ resolved: `CVisual::UpdateRenderData` allocates the instruction stream with `WPF::g_pProcessHeap->Alloc` (`vt+0x08`, **not** `AllocClear`, 0x7FF72FA78EE), and the writer never stores the pad. So the original sends uninitialized heap bytes there, which dwmcore evidently ignores. Re-implementation: zero the pad; it's harmless and deterministic.

# CTextInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x18 bytes (from `CText::ValidateResources`, `AllocClear(24)`, CText.c:238)
**Source:** `../shared/dll/udwm/export/classes/CTextInstruction.c` (2 functions)
**Vtable:** `0x7FF72FE32C0`

## Purpose
The glyph draw of a text visual (cmd 114). It holds two raw dwmcore handles: the text colour brush and the glyph run,
both owned by `CText` (CText+0x150 and CText+0x158). The record tells dwmcore to draw glyph run B with brush A.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CTextInstruction::vftable` @ 0x7FF72FE32C0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | DWORD | m_hBrush | raw MIL handle of CText+0x150 (colour brush). Not a CResource pointer; not AddRef'd |
| +0x14 | DWORD | m_hRun | raw MIL handle of CText+0x158 (glyph run). Not a CResource pointer; not AddRef'd |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FA7B30 | `CBaseObject::\`vector deleting destructor'(uint)` (folded, as CPopInstruction) |
| 1 | +0x08 | 0x7FF72FA798C | `CDrawScene3DInstruction::GetInstructionSize` (shared; pcb = 12) |
| 2 | +0x10 | 0x7FF72FB2E04 | `virtual CTextInstruction::WriteInstruction(void *, const CVisual *)` |

No destructor of its own. The handles are not released.

## Methods
### `CTextInstruction::CTextInstruction(DWORD a, DWORD b)` — 0x7FF72FB3764
The decompile shows only `this`. The body: `CBaseObject::CBaseObject(this)`; `+0x10 = a` (edx); `+0x14 = b` (r8d); vptr = `CTextInstruction::vftable`.
Called from CText.c:242 with `*(DWORD*)(CText+0x150 ->+0x18)` and `*(DWORD*)(CText+0x158 ->+0x18)`. Note: CText calls it on memory from `AllocClear(24)`.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FB2E04
1. `GetInstructionSize` gives 12. `buf[0] = 16`, `buf[1] = 114` (0x72).
2. `buf[2] = m_hBrush`, `buf[3] = m_hRun`.
3. Returns 0. Record fully written.

## Constants, strings, registry values, messages
- Command 114 (0x72). Record 16 bytes, fully written.
- Brush and run handles come from CText (types 0x30 and 0x14 respectively).

## Relationships
- Created by `CText::ValidateResources` (CText.c:238-258) after the glyph run and realization are valid; added with `CVisual::AddInstruction`.
- The handles come from `CText::ValidateResources`; `CText::ReleaseResources` clears the visual's instructions, so this object is dropped whenever the text resources are rebuilt.
- Relies on the glyph run being realised (cmd 85 sent to the run; see CText.md and CGlyphCache.md).

## Re-implementation notes
- Because the handles are raw, the instruction is only valid while the CText resources (+0x150, +0x158) are alive. Rebuild it whenever either resource is recreated.
- Keep the ctor signature `(DWORD brush, DWORD run)`.

## Open questions
None open.

Resolved:
1. ~~Handle order~~ resolved from dwmcore: `CMilSlaveRenderData::Draw` plays record 114 (`'r'`) as `IDrawingContext` vtable +0x20 with DWORDs 1 and 2 of the payload, and that slot is `CDrawingContext::DrawGlyphRun(CMilBrushDuce*, CGlyphRunResource*)` (`vtables.txt`). So `buf[2]` is the colour brush and `buf[3]` the glyph run, as `CText` passes them.

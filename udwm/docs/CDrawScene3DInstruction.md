# CDrawScene3DInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x18 bytes (from `CDrawScene3DInstruction::Create`, `AllocClear(24)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawScene3DInstruction.c` (5 functions)
**Vtable:** `0x7FF72FE32F0`

## Purpose
Draws a 3D scene resource into the current visual (cmd 115). Its Initialize is shared with `CPushTransformInstruction`
(same single resource pointer). Only the handle of the scene resource is written.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawScene3DInstruction::vftable` @ 0x7FF72FE32F0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pScene | AddRef'd. A `TYPE_SCENE3D` resource (see open question 2) |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FACD70 | `virtual CDrawScene3DInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FA798C | `virtual GetInstructionSize(int *)` (pcb = 12; shared with CText, CPushTransform, CDrawGeometry, CDrawMesh2D) |
| 2 | +0x10 | 0x7FF72FAED90 | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FA798C
`pcb = 12`. Record = 16 bytes. Shared body (COMDAT).

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FAED90
1. `GetInstructionSize` gives 12; `buf[0] = 16`, `buf[1] = 115` (0x73).
2. `buf[2] = m_pScene->h` (`+0x18` of the resource).
3. `buf[3]` (`+0x0C`) is not written. The record is 16 bytes, so the last 4 bytes are the pad (notes section 1).

### `static HRESULT CDrawScene3DInstruction::Create(CResource *scene, CDrawScene3DInstruction **out)` — 0x7FF72FAEF48
`AllocClear(24)`, ctor 0x7FF72FAED6C, then `CPushTransformInstruction::Initialize(obj, scene)` (0x7FF72FAEFCC).
On success `*out = obj` (refcount 1). Errors 0x2F (alloc), 0x31 (Initialize).

### `CDrawScene3DInstruction::CDrawScene3DInstruction()` — 0x7FF72FAED6C
`CBaseObject` ctor; vptr.

### `virtual ~CDrawScene3DInstruction()` — 0x7FF72FACDB0
vptr; Release `+0x10` (NULL it); `~CBaseObject`.

## Constants, strings, registry values, messages
- Command 115 (0x73). Record 16 bytes, pad at +0x0C not written.
- Error lines 0x2F, 0x31.

## Relationships
- Shares `CPushTransformInstruction::Initialize` (AddRef new, Release old pointer at `+0x10`).
- Shares the GetInstructionSize body with CTextInstruction, CPushTransformInstruction, CDrawGeometryInstruction, CDrawMesh2DInstruction.
- Created by `CFlip3D::EnsureInstructions` (0x7FF72FD3D48, on the Flip3D scene resource `+0x1B8`) and `CTopLevelWindow3D::ValidateVisual` (0x7FF72FAB668, on the minimize/restore scene resource `+0x110`).

## Re-implementation notes
- Write `buf[3] = 0` explicitly (stream stride must be 16). Do not rely on a pre-zeroed buffer.
- Initialize releases the previous resource before storing the new one (same as PushTransform).

## Open questions
None open.

Resolved:
1. ~~Pad contents~~ resolved: `CVisual::UpdateRenderData` allocates the instruction stream with `WPF::g_pProcessHeap->Alloc` (`vt+0x08`, **not** `AllocClear`, 0x7FF72FA78EE), and the writer never stores the pad. So the original sends uninitialized heap bytes there, which dwmcore evidently ignores. Re-implementation: zero the pad; it's harmless and deterministic.
2. ~~Type of the scene resource~~ resolved: a `TYPE_SCENE3D` (1) resource. Both creators pass one: `CFlip3D` `+0x1B8` (`CResource::Create(1, …)`, filled with MILCMD 122) and `CTopLevelWindow3D` `+0x110` (created in `UpdateScene3DResource`).

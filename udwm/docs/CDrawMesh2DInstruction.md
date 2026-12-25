# CDrawMesh2DInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x20 bytes (from `CDrawMesh2DInstruction::Create`, `AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawMesh2DInstruction.c` (4 functions)
**Vtable:** `0x7FF72FE32D8`

## Purpose
Draws a 2D mesh textured with a bitmap (cmd 106). Same layout and Initialize as `CDrawGeometryInstruction`; only the command ID
differs. Created for mesh-based visuals (see CMesh2DVisual / CMeshImage in other groups).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawMesh2DInstruction::vftable` @ 0x7FF72FE32D8 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pMesh | Create arg 1: the mesh-list resource (type 13). AddRef'd |
| +0x18 | CResource* | m_pTexture | Create arg 2: the texture, a `CBitmapSource`'s bitmap resource. AddRef'd |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FA7750 | `virtual CDrawMesh2DInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FA798C | `CDrawScene3DInstruction::GetInstructionSize` (shared; pcb = 12, record 16) |
| 2 | +0x10 | 0x7FF72FA7CD8 | `virtual CDrawMesh2DInstruction::WriteInstruction(void *, const CVisual *)` |

## Methods
### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FA7CD8
`buf[0] = 16`, `buf[1] = 106` (0x6A), `buf[2] = m_pMesh->h`, `buf[3] = m_pTexture->h`. Returns 0. dwmcore plays record 106 (`'j'`) as `IDrawingContext::DrawMesh2D(CMilGeometry2DDuce* mesh, CMilImageSource* texture)` (vtable +0x38), which confirms the order.

### `static HRESULT CDrawMesh2DInstruction::Create(CResource *a, CResource *b, CDrawMesh2DInstruction **out)` — 0x7FF72FA7DF4
`AllocClear(32)`, ctor 0x7FF72FA7E88, then `CDrawGeometryInstruction::Initialize(obj, a, b)` (0x7FF72FA7A00). On success
`*out = obj`. Errors 0x32 (alloc), 0x34 (Initialize).

### `CDrawMesh2DInstruction::CDrawMesh2DInstruction()` — 0x7FF72FA7E88
`CBaseObject` ctor; vptr.

### `virtual ~CDrawMesh2DInstruction()` — 0x7FF72FA7790
vptr; Release `+0x18` then `+0x10`; `~CBaseObject`.

## Constants, strings, registry values, messages
- Command 106 (0x6A). Record 16 bytes, fully written.
- Error lines 0x32, 0x34.

## Relationships
- Shares `CDrawGeometryInstruction::Initialize` (0x7FF72FA7A00) and the GetInstructionSize body of `CDrawScene3DInstruction`.

## Re-implementation notes
- Identical layout to CDrawGeometryInstruction. A single template or shared base can cover both if the lead wants.

## Open questions
None open.

Resolved:
1. ~~Creators~~ resolved: two. `CMesh2DVisual::AddDrawMesh2DInstruction` (0x7FF72FA7D88), called at the end of `CMesh2DVisual::UpdateMesh` and `CTopLevelMesh2DVisual::UpdateMesh`, adds the visual's own mesh: the texture is the source bitmap resource of the mesh images and the mesh is the type-13 mesh-list resource built in the same call. `CTopLevelMesh2DVisual::GetInstructionForLivePreview` (0x7FF72FD9030) builds a second mesh from images 13..22 (26 with drop shadows) for the live-preview clone of a window frame. See `CMesh2DVisual.md` and `CTopLevelMesh2DVisual.md`.

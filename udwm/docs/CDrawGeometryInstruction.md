# CDrawGeometryInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x20 bytes (from `CDrawGeometryInstruction::Create`, `AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawGeometryInstruction.c` (5 functions)
**Vtable:** `0x7FF72FE3310`

## Purpose
Draws a geometry resource filled with a brush (cmd 111). `CImage::UpdateBitmap` creates it with the image's brush and
the image geometry (CImage.c:80). The same `Initialize` is reused by `CDrawMesh2DInstruction`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawGeometryInstruction::vftable` @ 0x7FF72FE3310 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pBrush | Create arg 1 (CImage+0xF0, the image brush). AddRef'd. The brush (see open question 1) |
| +0x18 | CResource* | m_pGeometry | Create arg 2 (CImage+0xE8). AddRef'd. The geometry |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FB4104 | `virtual CDrawGeometryInstruction::\`vector deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FA798C | `CDrawScene3DInstruction::GetInstructionSize` (shared; pcb = 12, record 16) |
| 2 | +0x10 | 0x7FF72FB49E0 | `virtual CDrawGeometryInstruction::WriteInstruction(void *, const CVisual *)` |

## Methods
### `HRESULT CDrawGeometryInstruction::Initialize(CResource *a, CResource *b)` — 0x7FF72FA7A00
Release old `+0x10`, store `a` with AddRef. Release old `+0x18`, store `b` with AddRef. Returns 0.
Shared with `CDrawMesh2DInstruction::Create` (CDrawMesh2D.c:69).

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FB49E0
`buf[0] = 16`, `buf[1] = 111` (0x6F), `buf[2] = m_pBrush->h`, `buf[3] = m_pGeometry->h`. Both handles unchecked. Returns 0.

### `static HRESULT CDrawGeometryInstruction::Create(CResource *a, CResource *b, CDrawGeometryInstruction **out)` — 0x7FF72FB4A3C
`AllocClear(32)`, ctor 0x7FF72FB4AD0, `Initialize(a, b)`. On success `*out` set (refcount 1). Errors 0x31 (alloc), 0x33 (Initialize).

### `virtual ~CDrawGeometryInstruction()` — 0x7FF72FB4144
vptr; Release `+0x18` then `+0x10`; `~CBaseObject`.

### `CDrawGeometryInstruction::CDrawGeometryInstruction()` — 0x7FF72FB4AD0
`CBaseObject` ctor; vptr.

## Constants, strings, registry values, messages
- Command 111 (0x6F). Record 16 bytes (fully written).
- Error lines 0x31, 0x33.

## Relationships
- Created by `CImage::UpdateBitmap` (CImage.c:80), added to the image visual.
- Shares `Initialize` with `CDrawMesh2DInstruction`.

## Re-implementation notes
- Layout is identical to `CDrawMesh2DInstruction` (two resource pointers at +0x10, +0x18); only the command ID differs (111 vs 106).
- Create returns refcount 1 owned by the caller.

## Open questions
None open.

Resolved:
1. ~~Handle roles~~ resolved from dwmcore's render-data playback (`CMilSlaveRenderData`, record `'o'` = 111): `IDrawingContext::DrawGeometry(CMilBrushDuce* brush, CMilGeometryDuce* geometry)` gets record DWORD 2 as the **brush** (`+0x10`) and DWORD 3 as the **geometry** (`+0x18`).

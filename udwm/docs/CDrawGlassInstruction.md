# CDrawGlassInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x38 bytes (from `CDrawGlassInstruction::Create`, `AllocClear(56)`)
**Source:** `../shared/dll/udwm/export/classes/CDrawGlassInstruction.c` (6 functions)
**Vtable:** `0x7FF72FE33D0`

## Purpose
Glass draw. One instruction per glass frame: it names the four glass-band geometries and the window's
`CGlassColorizationResources` (GCR). The record (cmd 105) carries the handles of those resources and of the GCR's five
colorization resources, so dwmcore can composite the glass with the current colorization. Created in `CTopLevelWindow`
(three call sites: CTopLevelWindow.c:1175, :3812, :7265) and kept in the window's visual instruction list.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CDrawGlassInstruction::vftable` @ 0x7FF72FE33D0 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_rgpGeometry[0] | top glass band (or the client-blur geometry). AddRef'd. Handle written unchecked (never NULL, see open question 2) |
| +0x18 | CResource* | m_rgpGeometry[1] | left band. AddRef'd. NULL in the client-blur path |
| +0x20 | CResource* | m_rgpGeometry[2] | right band. AddRef'd. NULL in the client-blur path |
| +0x28 | CResource* | m_rgpGeometry[3] | bottom band. AddRef'd. NULL in the client-blur path |
| +0x30 | CGlassColorizationResources* | m_pColorization | Create arg 5. AddRef'd. Its +0x10..+0x30 are read at write time |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB620 | `virtual CDrawGlassInstruction::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB1468 | `virtual GetInstructionSize(int *)` |
| 2 | +0x10 | 0x7FF72FB1478 | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `virtual HRESULT GetInstructionSize(int *pcb)` — 0x7FF72FB1468
`pcb = 40`. Record = 44 bytes.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FB1478
1. `memset(buf+4, 0, 40)` (zeroes payload).
2. `buf[0] = 44`, `buf[1] = 105` (0x69).
3. `buf[2] = m_pRes0->h` (no NULL check), `buf[3] = m_pRes1->h`, `buf[4] = m_pRes2->h`, `buf[5] = m_pRes3->h` (0 when NULL).
4. `g = m_pGCR`: `buf[6] = g->+0x10->h`, `buf[7] = g->+0x18->h`, `buf[8] = g->+0x20->h`, `buf[9] = g->+0x28->h`, `buf[10] = g->+0x30->h`
   (each 0 when the GCR resource is NULL).
Returns 0. Record is fully written (no pad).

### `CDrawGlassInstruction::CDrawGlassInstruction()` — 0x7FF72FB1588
`CBaseObject::CBaseObject(this)`; vptr.

### `static HRESULT CDrawGlassInstruction::Create(CResource *r0, CResource *r1, CResource *r2, CResource *r3, CGlassColorizationResources *gcr, CDrawGlassInstruction **out)` — 0x7FF72FB15AC
1. `AllocClear(56)`, ctor.
2. `Initialize(r0, r1, r2, r3, gcr)`; error 0x41 (logged) on failure.
3. On success: `*out = obj; AddRef(obj)`; then unconditionally `Release(obj)` (the local reference from the ctor). Net refcount is 1 (owned by the caller); on failure the same `Release` destroys the object.
4. Allocation failure: E_OUTOFMEMORY, line 0x39.

### `HRESULT CDrawGlassInstruction::Initialize(CResource *r0, CResource *r1, CResource *r2, CResource *r3, CGlassColorizationResources *gcr)` — 0x7FF72FB1668
For each of the five members: Release the old pointer if set, store the new one, AddRef it if non-NULL. Returns 0.

### `virtual ~CDrawGlassInstruction()` — 0x7FF72FBB660
vptr; Release the five members (NULL-checked), then `~CBaseObject`.

## Constants, strings, registry values, messages
- Command 105 (0x69). Record 44 bytes = 11 DWORDs (indices 0..10).
- GCR fields used: +0x10, +0x18, +0x20, +0x28, +0x30 (see CGlassColorizationResources.md).
- Error lines: 0x39, 0x41.

## Relationships
- Created by `CTopLevelWindow` (Create at CTopLevelWindow.c:1175, :3812, :7265). Those callers pass window images
  (`this+0x478..0x490` as `*((CResource**)this+71..74)`) and the GCR at `this+0x260`.
- Holds `CGlassColorizationResources`, which is updated from `CDesktopManager::SetGlassColorizationColorResource`.
- Shares the record format idea with `CDrawMesh2DInstruction` and `CDrawGeometryInstruction` (two or more handles).

## Re-implementation notes
- The GCR handles are read at write time, not at Create time. The record stays valid across GCR `Update` calls because
  the GCR resources keep their handles; only the instruction list needs a rebuild if the GCR object itself changes.
- Keep the `memset` of the payload before filling (the record must be fully initialised).
- Create must end with refcount 1 owned by the caller.

## Open questions
None open.

Resolved:
1. ~~The four window resources~~ resolved from dwmcore (`CMilSlaveRenderData::DrawGlass` → `IDrawingContext::DrawGlass(CMilGeometryDuce*, ×4, CCapturedGlassColorizationParameters*)`): they are **four glass geometries**, the top/left/right/bottom glass bands that `CTopLevelWindow` builds (the client-blur path passes one combined geometry and three NULLs). DWORDs 5–6 are the two colour resources, and 7–9 are the three balance doubles, which dwmcore clamps to [0, 1.2].
2. ~~Is `m_pRes0` always non-NULL?~~ resolved: yes, for every caller. `UpdateBlurBehind` (CTopLevelWindow.c:1175) creates the instruction only after `UpdateNCAreaGeometry` succeeded, and that function fills all four band geometries (`+0x238..+0x250`) or fails. `UpdateClientBlur` (:3812) passes the window's blur geometry (`wd+0x100`), or the client rectangle geometry `+0x258` it has just created (returning on failure), or their combination with the blur region. `GetGlassInstructionForLivePreview` (:7265) reuses the frame's band geometries, which exist once the frame has been laid out. So only geometry 0 needs no NULL check; `/src` keeps the unchecked read.
3. ~~The AddRef/Release pair in `Create`~~ resolved (asm 0x7FF72FB1634..0x7FF72FB163F): it is the usual local-reference pattern. The ctor starts the count at 1 (the local reference); on success `*out = obj; AddRef` gives the caller its own reference, and the common exit path's `Release` drops the local one. On an `Initialize` failure the jump lands on that same `Release`, which destroys the object. Nothing is missing.

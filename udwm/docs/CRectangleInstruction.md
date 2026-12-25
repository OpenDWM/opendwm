# CRectangleInstruction

**Base:** `CBaseObject` (instruction family) · **Implements:** render-instruction vtable · **Size:** 0x48 bytes (from `CRectangleInstruction::Create`, `AllocClear(72)`)
**Source:** `../shared/dll/udwm/export/classes/CRectangleInstruction.c` (9 functions)
**Vtable:** `0x7FF72FE3E58`

## Purpose
A filled rectangle (cmd 109). The instruction owns the rectangle (a `MilPointAndSizeD`, copied into the record at
write time), a fill brush resource created on demand, and an optional dependent resource. `SetSolidFill` and
`SetLinearGradientFill` (re)create the brush and send its content (cmd 139 solid, cmd 140 gradient). Used by
CFlip3D.c:1756 (solid, opacity 1.0) and CWindowIconic.c:481 (gradient).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CRectangleInstruction::vftable` @ 0x7FF72FE3E58 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pOpacityAnimation | SetSolidFill's `a4`. AddRef'd. Its handle goes into cmd 139 at +0x20, the brush's `hOpacityAnimations` (`udwm.md` section 5) |
| +0x18 | CResource* | m_pFill | fill brush: type 0x30 (solid) or 0x32 (gradient). Created on first Set*. Its handle is written into record +0x28 |
| +0x20 | `MilPointAndSizeD` (32 B) | m_rect | x, y, w, h doubles. Copied into the record at +0x08 |
| +0x40 | MIL_CHANNEL* | m_pChannel | set by Initialize; not reference counted |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FD94A0 | `virtual CRectangleInstruction::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB9ED4 | `virtual GetInstructionSize(int *)` (pcb = 44, record 48; shared with CDrawImageInstruction) |
| 2 | +0x10 | 0x7FF72FD953C | `virtual WriteInstruction(void *, const CVisual *)` |

## Methods
### `static HRESULT CRectangleInstruction::Create(MIL_CHANNEL *ch, CRectangleInstruction **out)` — 0x7FF72FD5D68
1. If `out == NULL`: returns E_INVALIDARG (`-2147024809`), logged at line 0x13.
2. `AllocClear(72)`, ctor 0x7FF72FD9478, `Initialize(ch)` (0x7FF72FD952C).
3. On success `*out = obj`. On Initialize failure: logged at 0x13 and the object is Released.
4. Allocation failure: E_OUTOFMEMORY, logged at 0x13.

### `CRectangleInstruction::CRectangleInstruction()` — 0x7FF72FD9478
`CBaseObject` ctor; vptr.

### `virtual ~CRectangleInstruction()` — 0x7FF72FD94E0
vptr; Release `+0x10` (NULL it); Release `+0x18` (NULL it); `~CBaseObject`.

### `HRESULT CRectangleInstruction::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FD952C
`m_pChannel = ch` (+0x40). Returns 0. The channel is not reference counted.

### `virtual HRESULT WriteInstruction(DWORD *buf, const CVisual *v)` — 0x7FF72FD953C
1. `GetInstructionSize` gives 44. `buf[0] = 48`, `buf[1] = 109` (0x6D).
2. `memcpy(buf+8, this+0x20, 32)`: the rectangle doubles at record offsets +0x08..+0x27.
3. If `m_pFill` is non-NULL: `buf[10] = m_pFill->h` (record +0x28). Otherwise buf[10] is not written.
4. Record +0x2C (pad) is not written.

### `HRESULT CRectangleInstruction::SetSolidFill(const D3DCOLORVALUE &color, double opacity, CResource *dep)` — 0x7FF72FD95A8
1. If `m_pFill == NULL`: `CResource::Create(0x30, m_pChannel, &m_pFill)`; failure logged at 0x66 and returned.
2. If `dep != m_pOpacityAnimation`: Release old `m_pOpacityAnimation`, store `dep` (AddRef if non-NULL).
3. Build a 48-byte cmd 139 buffer (zero the whole thing first):
   - `+0x00 = 139`; `+0x04` = handle (written by Send).
   - `+0x08 (double) = opacity`.
   - `+0x10..+0x1F` = a 16-byte colour (4 floats, D3DCOLORVALUE layout). The decompile loads it from global `stru_7FF72FE4550`, not from `color` (see notes section 9). That global is `{r 0.0, g 0.0, b 0.0, a 1.0}` (opaque black; read with peek.py). The only caller (CFlip3D) passes the same global.
   - `+0x20 (DWORD) = dep ? dep->h : 0`.
   - `+0x24..+0x2F` = 0.
4. `CResource::Send(m_pFill, buf, 0x30)`. Failure logged at 0x77.

### `HRESULT CRectangleInstruction::SetLinearGradientFill(bool a2, const D3DCOLORVALUE &c0, const D3DCOLORVALUE &c1, double a5, CResource *unused)` — 0x7FF72FD96AC
1. If `m_pFill == NULL`: `CResource::Create(0x32, m_pChannel, &m_pFill)`; failure logged at 0x90.
2. Release `m_pOpacityAnimation` and set it NULL. (The 6th argument, CResource*, is not stored; see open questions.)
3. `CResource::BeginCommand(m_pFill, hdr, 0x54, 0x30)` with hdr: `[0] = 140` (0x8C), `[4]` = handle (set by BeginCommand),
   `+0x08 (double) = a5`, `+0x18 (double) = 1.0` and further ints (partly unrecovered; see open questions). Failure logged at 0xB9.
4. `CResource::AppendCommandData(m_pFill, &blk1, 0x18)` where `blk1 = { int64 0 (offset 0.0), c0 (16 bytes) }`. Failure 0xBA.
5. `CResource::AppendCommandData(m_pFill, &blk2, 0x18)` where `blk2 = { double 1.0 (offset), c1 (16 bytes) }`. Failure 0xBB.
6. `CResource::EndCommand(m_pFill)`. Failure 0xBC.
Returns the status of the last step. Colours c0/c1 are taken from the call arguments. CWindowIconic passes global `stru_7FF72FE4520` = `{1.0, 1.0, 1.0, 1.0}` (opaque white) as c0 and `stru_7FF72FE4530` = `{0.6, 0.6, 0.6, 1.0}` (opaque grey) as c1, with opacity 1.0 and CResource NULL. The gradient therefore runs white at offset 0.0 to grey at offset 1.0 (values read with peek.py).

### `void CRectangleInstruction::SetRect(const MilPointAndSizeD *r)` — 0x7FF72FD985C
If `r`: copy 32 bytes to `+0x20`; else zero `+0x20..+0x3F`. Does not signal a dirty flag (the owner must do that).

## Constants, strings, registry values, messages
- Command 109 (0x6D) rectangle, 48-byte record, pad +0x2C.
- Command 139 (0x8B) solid brush, 48 bytes (`Send` size 0x30).
- Command 140 (0x8C) gradient brush: BeginCommand header 0x54 bytes, then 0x30 bytes appended (two 0x18 blocks).
- Resource types: 0x30 (48) solid brush, 0x32 (50) gradient brush.
- Error lines: 0x13, 0x66, 0x77, 0x90, 0xB9..0xBC.

## Relationships
- Callers: CFlip3D.c:1756 (`SetSolidFill`, colour global `stru_7FF72FE4550`, opacity 1.0, dependent = CFlip3D+0x3A0 (this[58] as resource)); CWindowIconic.c:481 (`SetLinearGradientFill`).
- Creators: `CFlip3D::EnsureInstructions` (the black solid-fill background of the Flip3D scene, sized to the desktop rect) and `CWindowIconic::UpdateClientArea` (the white-to-grey gradient behind an iconic window's icon).
- Shares record 109 and the 0x30 cmd 139 layout with CText::UpdateTextColor.

## Re-implementation notes
- Set* must be followed by a dirty flag on the owning visual so the brush update is sent; the record itself does not change.
- Reproduce the zero-filled 48-byte cmd 139 buffer exactly; the pad bytes at +0x24..+0x2F matter to dwmcore.
- Keep `m_pChannel` as a raw pointer (no AddRef).

## Open questions
None open.

Resolved:
1. ~~`SetSolidFill` colour source~~ confirmed (asm 0x7FF72FD95A8): `rdx` (the colour reference) is never read; the 16 bytes are loaded from `stru_7FF72FE4550` (0x7FF72FD9634). It's an LTCG specialization for the single caller (`CFlip3D`, black). Send layout: `{139, h, double opacity, D3DCOLORVALUE color, UINT dependentHandle (0 if NULL), 3×DWORD 0}` = 48 bytes, on a type-0x30 resource created on first use at `+0x18`. Re-implement with the parameter honored.
2. ~~`SetLinearGradientFill` 6th argument~~ confirmed: never read (no reference to its stack slot `arg_28` in the asm). The function releases `m_pOpacityAnimation` (+0x10) and sets it to NULL, which matches the only caller passing NULL (LTCG specialization). Re-implement by storing the argument.
3. ~~`SetLinearGradientFill` arguments~~ resolved: `a5` (double) is the brush **opacity** (`MILCMD_LINEARGRADIENTBRUSH+0x08`); `a2` (bool) is not read.
4. ~~cmd 140 header~~ resolved (dwmcore `CMilLinearGradientBrushDuce::ProcessUpdate`; layout in `udwm.md` §5). udwm sends opacity `a5`, start point (0, 0), end point (0, 1.0), three NULL handles, interpolation mode 0, mapping mode 1 (relative to bounding box), spread 0 (pad), `GradientStopsSize = 48`, and two NULL animation handles, followed by stops `{0.0, white}` and `{1.0, grey}`. That makes a top-to-bottom vertical gradient. The ignored 6th argument (`CResource*`) probably belonged in the first handle slot, the opacity animation.
5. ~~Pad contents~~ resolved: `CVisual::UpdateRenderData` allocates the instruction stream with `WPF::g_pProcessHeap->Alloc` (`vt+0x08`, **not** `AllocClear`, 0x7FF72FA78EE), and the writer never stores the pad. So the original sends uninitialized heap bytes there, which dwmcore evidently ignores. Re-implementation: zero the pad; it's harmless and deterministic.

# CGlassColorizationResources

**Base:** `CBaseObject` · **Implements:** none · **Size:** 0x38 bytes (from `CGlassColorizationResources::Create`, `AllocClear(56)`)
**Source:** `../shared/dll/udwm/export/classes/CGlassColorizationResources.c` (4 functions)
**Vtable:** `0x7FF72FE3258` (slot 0 named: `0x7FF72FBB118`, vector deleting destructor; dtor `0x7FF72FBB158`)

## Purpose
Holds the five dwmcore resources that carry the window glass colorization: two colours (scRGB) and three scalars
(percentages as 0..1 doubles). `Update` sends the current `CGlassColorizationParameters` to those resources. The
`CDrawGlassInstruction` record reads their handles (instruction [6..10]). One GCR exists per window (CTopLevelWindow
`this+0x260`); the instruction refers to it and does not own its contents.

## Field layout
| Offset | Type | Name | Resource type | Written by Update |
|--------|------|------|---------------|-------------------|
| +0x00 | vtable* | | | |
| +0x08 | DWORD | m_cRef | | |
| +0x10 | CResource* | m_pColor | 29 (0x1D) colour | cmd 19: GetColor_scRGB (ColorizationColor) |
| +0x18 | CResource* | m_pAfterglow | 29 (0x1D) colour | cmd 19: GetAfterglow_scRGB (ColorizationAfterglow) |
| +0x20 | CResource* | m_pColorBalance | 28 (0x1C) scalar | cmd 18: double ColorBalance / 100 |
| +0x28 | CResource* | m_pAfterglowBalance | 28 (0x1C) scalar | cmd 18: double AfterglowBalance / 100 |
| +0x30 | CResource* | m_pBlurBalance | 28 (0x1C) scalar | cmd 18: double BlurBalance / 100 |

All five are owned (AddRef in the ctor, Release in the dtor).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB118 | `virtual CGlassColorizationResources::\`vector deleting destructor'(uint)` |

Only slot 0 is identified in vtables.txt.

## Methods
### `HRESULT CGlassColorizationResources::Update(const CGlassColorizationParameters *p)` — 0x7FF72FA4494
1. Colour: `buf = {19, h, 0, scRGB(ColorizationColor)}`, 24 bytes. The colour is computed with `GetColor_scRGB(p, &c)` and copied to `buf+8`. `CResource::Send(m_pColor, buf, 0x18)`. Failure logged at 0xA0.
2. Afterglow: same with `GetAfterglow_scRGB` on `m_pAfterglow`. Failure logged at 0xA8.
3. Colour balance: `buf = {18, h, 0, double(p->+0x08)/100}`, 16 bytes, on `m_pColorBalance`. Failure logged at 0xB0.
4. Afterglow balance: same with `p->+0x0C` on `m_pAfterglowBalance`. Failure logged at 0xB8.
5. Blur balance: same with `p->+0x10` on `m_pBlurBalance`. Failure logged at 0xC0.
Stops at the first failure, returns its HRESULT.

The scalar is stored as a double in the record's `+8` field (the decompile writes the float conversion into the low double).

### `static HRESULT CGlassColorizationResources::Create(MIL_CHANNEL *ch, CGlassColorizationResources **out)` — 0x7FF72FB0E60
1. `CResource::Create(29, ch, &c1)`; `CResource::Create(29, ch, &c2)`; `CResource::Create(28, ch, &s1)`; `CResource::Create(28, ch, &s2)`; `CResource::Create(28, ch, &s3)`.
   Failure codes logged at 0x64, 0x66, 0x68, 0x6A, 0x6C.
2. `AllocClear(56)`; ctor `CGlassColorizationResources(c1, c2, s1, s2, s3)` (0x7FF72FB0FF4); AddRef on the new object.
   Allocation failure: E_OUTOFMEMORY, logged at 0x77.
3. `*out = obj`. The local references are released at the end (each object is held by the GCR through AddRef in the ctor).

The decompile releases `v12` (uninitialised) where the intent is the temporary object reference (see notes section 9).

### `CGlassColorizationResources::CGlassColorizationResources(c1, c2, s1, s2, s3)` — 0x7FF72FB0FF4
`CBaseObject` ctor; each of the five pointers stored at +0x10..+0x30 with AddRef if non-NULL; vptr.

### `virtual ~CGlassColorizationResources()` — 0x7FF72FBB158
vptr; Release each of the five pointers (NULL-checked); `~CBaseObject`.

## Constants, strings, registry values, messages
- Resource types 29 (0x1D) for colours, 28 (0x1C) for scalars.
- Commands 18 (0x12, scalar double, 16-byte record) and 19 (0x13, scRGB colour, 24-byte record).
- Error lines: 0x64, 0x66, 0x68, 0x6A, 0x6C, 0x77 (Create), 0xA0, 0xA8, 0xB0, 0xB8, 0xC0 (Update).

## Relationships
- `CDrawGlassInstruction` (+0x30 holds this object; record fields [6..10] are the handles of +0x10..+0x30).
- `CDesktopManager::SetGlassColorizationColorResource` calls `Update` with an effective parameter block (CDesktopManager.c:101).
- `CTopLevelWindow` creates it on demand (`CGlassColorizationResources::Create` at CTopLevelWindow.c:1233 path, stored at `this+0x260`).
- `CGlassColorizationParameters` (source of the values).

## Re-implementation notes
- The five resource types must match exactly (the dwmcore shader expects colour and scalar kinds in these slots).
- Update does not recreate resources; it only sends new values. Keep that so the instruction's handles stay valid.
- Keep the order of the five sends (colour, afterglow, colour balance, afterglow balance, blur balance) since a failure aborts the rest.

## Open questions
None open.

Resolved:
1. ~~A sixth resource for the reflection intensity?~~ resolved: none exists. The intensity never reaches dwmcore as a resource; udwm applies it itself, as a factor on the opacity of the window's environment-map (reflection) visuals (`CDesktopManager::GetAdjustedEnvironmentMapOpacity`, see `CGlassColorizationParameters.md` question 3).
2. ~~`Release(v12)` in Create~~ resolved (asm 0x7FF72FB0F7A..0x7FF72FB0F83): `rcx` holds the new object across `AddRef` (LTCG), so the pair is `*out = obj; obj->AddRef(); obj->Release();`, the usual hand-over of the creation reference (as in `CDrawGlassInstruction::Create`). Net count 1, owned by the caller.

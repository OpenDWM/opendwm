# CVisual

**Base:** `CBaseObject` (→ refcount + vptr) · **Implements:** none · **Size:** 0xE0 bytes (224) (from `CVisual::Create`: `WPF::g_pProcessHeap->AllocClear(224)`, 0x7FF72FBBF9C, vslot +0x10)
**Source:** `../shared/dll/udwm/export/classes/CVisual.c` (58 functions), `../shared/dll/udwm/export/classes/VisualCollection.c` (8 functions, embedded child list)

## Purpose
`CVisual` is the udwm-side node of the DWM composition visual tree. Every window frame, glass sheet, thumbnail, live-preview panel, Flip3D tile and magnifier layer is a `CVisual` or a subclass. Each `CVisual` owns exactly one dwmcore visual resource (`CResource`, type 0x12, at `+0x10`) and mirrors its state into it through MIL commands; children are linked on the dwmcore side with `AddChild`/`RemoveChild`-style commands (opcodes 34-36) issued through the parent's `VisualCollection`.

Life cycle: created by `CVisual::Create(channel, &out)` (refcount 1, owned by the caller; e.g. `CDesktopManager` root at `CDesktopManager.c:1888`), attached under a parent with `AddChild`/`InsertChildBefore`/`InsertChildAfter` (the child list holds one `AddRef`), and destroyed by the last `Release` (vector deleting dtor, vtable +0x00). Changing a property never sends a command immediately: it sets a dirty bit in `+0x50` and propagates a "descendant dirty" bit (`0x01`) up the parent chain. The per-frame walk `RenderRecursive` (called by `CDesktopManager`, `CFullScreenMagnifier`, `CLivePreview`) validates dirty visuals top-down, which emits the actual MIL commands (see "Dirty-flag model").

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CVisual::vftable` @ `0x7FF72FE2BE0` (19 slots, see Vtable) |
| +0x08 | `DWORD` | m_cRef | refcount (`CBaseObject`), initialised to 1 |
| +0x10 | `CResource*` | m_pVisualRes | dwmcore visual resource, type `0x12`, created in `Initialize`; all per-visual commands go to it (`Send(this+0x10, ...)`). Released in dtor. `CResource+0x10` = channel, `+0x18` = handle. |
| +0x18 | `CVisual*` | m_pParent | NON-owning back pointer; set by `SetParent`. NULL = root / detached. |
| +0x20 | `VisualCollection` | m_children | embedded child list, 0x30 bytes (+0x20..+0x50). Its +0x08 (= CVisual+0x28) is the owner pointer, set to `this` in the ctor. See `VisualCollection.md`. |
| +0x50 | `DWORD` | m_dirtyFlags | dirty bits, see "Dirty-flag model". Byte `+0x50` = bit 0 is the "descendant dirty" flag used by `RenderRecursive`. |
| +0x54 | `BYTE` | m_stateFlags | bit0 `RTLMirrored` (SetRTLMirror); bit1 `HasTransform` (cached by `UpdateTransform`: non-identity); bit2 `IsVisible` = connected to the parent's composition node (SetIsVisible / VisualCollection insert/remove); bit3 (guess) excluded from `CloneVisualTree`. |
| +0x58 | `CResource*` | m_pRenderDataRes | render-data (instruction blob) resource, type `0x15`; created lazily in `UpdateRenderData`; released in dtor. |
| +0x60 | `CBaseObject*` | m_pTransformRes | transform resource, type `0x2A`; created lazily in `UpdateTransform`; released in dtor. |
| +0x68 | `POINT` | m_offset | `x` (int) at +0x68, `y` at +0x6C. Written by `SetOffset` (dirty 0x08); layout result from `UpdateLayout`. |
| +0x70 | `SIZE` | m_size | `cx` at +0x70, `cy` at +0x74. Written by `SetSize`. |
| +0x78 | `MARGINS` | m_insetFromParent | `cxLeftWidth` +0x78, `cxRightWidth` +0x7C, `cyTopHeight` +0x80, `cyBottomHeight` +0x84. All initialised to `0x7FFFFFFF` (= "unset"/auto). |
| +0x88 | `double` | m_rotationDeg | rotation in degrees; read by `GetCurrentTransform` (× pi/180). Nothing in the binary writes it (see open question 1), so it is always 0. |
| +0x90 | `double` | m_scaleX | init 1.0; `SetScale`. |
| +0x98 | `double` | m_scaleY | init 1.0; `SetScale`. |
| +0xA0 | `double` | m_opacity | init 1.0; `SetOpacity`; sent as a double by `UpdateOpacity`. |
| +0xA8 | `DWORD` | m_hitTestTag | init `0xFFFFFFFE` (-2). Returned as the hit tag by `DoHitTest`; `0xFFFFFFFF` (-1) excludes the visual (and its subtree) from hit-testing for non-root visuals. |
| +0xAC | `DWORD` | m_renderOptFlags | bit0 prefiltering disabled, bit1 trilinear disabled, bit2 Z-buffer disabled, bit4 interpolation mode set, bit6 anisotropic disabled. Start of the 20-byte block copied by `UpdateRenderOptions` / `CloneVisualTree`. |
| +0xB0 | `DWORD` | m_interpolationMode | `MilBitmapInterpolationMode` (valid when bit4 of +0xAC). |
| +0xB4 | `DWORD` | (unused in CVisual.c) | sent as part of the render-options block; never written here. |
| +0xB8 | `DWORD` | m_prefilterOverride | set to 1 by `DisablePrefiltering` (meaning on the dwmcore side unknown; part of the render-options block). |
| +0xBC | `DWORD` | (unused in CVisual.c) | part of the render-options block; never written here. |
| +0xC0 | `DynArrayImpl<0>` | m_instructions | 0x20-byte dyn array of `CRenderDataInstruction*` (8-byte elements, each `AddRef`'d). data +0xC0, inline ptr +0xC8, inline cap +0xD0, capacity +0xD4, count +0xD8 (`DynArrayImpl.md`). |
| +0xE0 | | (end) | sizeof = 0xE0. Subclasses append their own fields here. |

Field offsets were converted from the decompiler's `_DWORD`/`_QWORD` indices (`N*4` / `N*8`; e.g. `*((double *)this + 17)` is `+0x88`). Spot-check the `double` slots `+0x88..+0xA0` in IDA.

## Vtable
`CVisual::vftable` @ `0x7FF72FE2BE0`. Slot = offset / 8. Names are the PDB names; several entries are COMDAT-folded (see the notes below the table).

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FC3FE0` | `virtual ~CVisual` (vector deleting dtor) |
| 1 | +0x08 | `0x7FF72FB0730` | `virtual HRESULT Initialize(MIL_CHANNEL* const)` |
| 2 | +0x10 | `0x7FF72FA2E70` | `virtual HRESULT UpdateRenderData()` |
| 3 | +0x18 | `0x7FF72FA14E0` | `virtual HRESULT ValidateVisual()` |
| 4 | +0x20 | `0x7FF72FAFBA4` | PDB name `OnGlobalTimeUpdated`, base body `return 0`. **Role: `ValidateVisualPostSubgraph()`** — called by `RenderRecursive` after the children; overridden by CMesh2DVisual, CButton, CAnimatedGlassSheet, CLivePreview. |
| 5 | +0x28 | `0x7FF72FA32D8` | `virtual HRESULT SetParent(CVisual*)` |
| 6 | +0x30 | `0x7FF72FAFB24` | `virtual HRESULT UpdateLayout()` (overridden by CCanvas, CMesh2DVisual, CTopLevelWindow, CLivePreview, CText, ...) |
| 7 | +0x38 | `0x7FF72FA47A8` | `virtual HRESULT SetSize(const SIZE*)` (also the target of `UpdateLayout`'s `(this->vt[7])(this, &size)`) |
| 8 | +0x40 | `0x7FF72FBC3D0` | `OnMouseEnter()`, base no-op (folded with slot 9/10) |
| 9 | +0x48 | `0x7FF72FBC3D0` | `OnMouseLeave()`, base no-op |
| 10 | +0x50 | `0x7FF72FBC3D0` | `OnMouseLeftButton(bool)` (CButton), base no-op |
| 11 | +0x58 | `0x7FF72FBCD90` | `virtual bool DoHitTest(const POINT&, CVisual**, UINT*)` |
| 12 | +0x60 | `0x7FF72FAFBA4` | `virtual HRESULT OnGlobalTimeUpdated()` (base returns 0; slot 4's code is folded with it) |
| 13 | +0x68 | `0x7FF72FD9FF4` | `virtual void Hide()` (sends opacity 0 to dwmcore) |
| 14 | +0x70 | `0x7FF72FDA038` | `virtual void Unhide()` (= `this->vt[16]()` = UpdateOpacity) |
| 15 | +0x78 | `0x7FF72FBEDF0` | `virtual HRESULT CloneVisualTree(CVisual**)` |
| 16 | +0x80 | `0x7FF72FBC580` | `virtual HRESULT UpdateOpacity()` (protected) |
| 17 | +0x88 | `0x7FF72FDA1C4` | `virtual void GetMirrorTransform(D2DMatrix*)` (protected; used when RTL-mirrored) |
| 18 | +0x90 | `0x7FF72FAFCD4` | `virtual HRESULT UpdateOffset()` (protected) |

Folding notes (COMDAT): slots 8, 9 and 10 all point at the same `ret` body, so `MouseEnter`/`MouseLeave` (which call slots 8/9) and the PDB name `OnMouseLeave` are not evidence of anything in the base. Slot 4 and slot 12 point at the same `return 0` body; the PDB name `OnGlobalTimeUpdated` is therefore wrong for slot 4 (see the table). `CTopLevelWindow3D`'s listener slot 2 and `CVisual::OnMouseLeave` are the same code.

Vtable sizes: each concrete subclass vtable repeats all 19 slots (`vtables.txt`); the subclasses' own additions are at slot 19+ (`CMesh2DVisual::UpdateMesh` at +0x98, `CClientArea::Initialize(channel, uint)` at +0x98, `CTopLevelWindow::Initialize(channel, bool)` at +0x98, `CText::Initialize(channel, bool)` at +0x98).

## Dirty-flag model
`+0x50` is the single dirty dword. `SetDirtyFlags(this, bits)` does: `if ((bits & flags) != bits) { flags |= bits; PropagateDirtyChildren(this); }`. `PropagateDirtyChildren(this)` walks `p = this->m_pParent` upward and sets bit 0 (`0x01`) on each ancestor, stopping at the first ancestor that already has bit 0. Bit 0 is therefore an invariant "some descendant needs validation".

CVisual's own bits (handled by `ValidateVisual`, in this order):

| Bit | Value | Meaning | Action in `ValidateVisual` (slot 3) |
|-----|-------|---------|-------------------------------------|
| 0 | 0x01 | descendant dirty | gates the child walk in `RenderRecursive`; cleared after the children. Not cleared by `ValidateVisual`. |
| 1 | 0x02 | layout dirty | `vt[6]` UpdateLayout (virtual, slot 6 at +0x30), then clear |
| 2 | 0x04 | render data dirty (instructions/children) | `vt[2]` UpdateRenderData (slot 2 at +0x10), then clear |
| 3 | 0x08 | offset dirty | `vt[18]` UpdateOffset (slot 18 at +0x90), then clear |
| 4 | 0x10 | transform dirty | `UpdateTransform()` (non-virtual), then clear |
| 5 | 0x20 | opacity dirty | `vt[16]` UpdateOpacity (slot 16 at +0x80), then clear |
| 6 | 0x40 | render options dirty | `UpdateRenderOptions()` (non-virtual), then clear |
| 7+ | 0x80.. | subclass bits, never cleared by CVisual code | Used by subclasses only (see below) |

Order matters: UpdateLayout (0x02) sets 0x04 (`SetDirtyFlags(this,4)` at the end of `CVisual::UpdateLayout`), so the render-data step runs in the same pass; `UpdateRenderData` is then followed by 0x08 (from SetOffset inside UpdateLayout) and 0x10...

Subclass bit meanings (the same bit numbers are reused with different meaning per class):
- `0x80`: "validate the SecondaryWindowRepresentation" (CTopLevelWindow3D `ValidateVisual`, CThumbnailVisual `ValidateVisual`; set by the listener `OnSWRInvalidated`).
- `0x1000`: CMesh2DVisual mesh layout (`UpdateMeshLayout`); CThumbnailVisual brush rebuild (`EnsureVisualBrush`); CTopLevelWindow3D scene/animation step (`ValidateVisual` branch, `OnGlobalTimeUpdated` sets it each frame).
- `0x2000`: CMesh2DVisual mesh rebuild (`UpdateMesh`); CThumbnailVisual source rect (`UpdateSourceRect`).
- `0x4000`: CThumbnailVisual destination rect (`UpdateDestinationRect`) and a subclass "geometry" flag set by `CThumbnailVisual::UpdateProperties`.
- `CMesh2DVisual` uses `0x1000`/`0x2000` and then `4` in `ValidateVisualPostSubgraph`.

`RenderRecursive` (CVisual.c:3, 0x7FF72FA1120), the only entry point that walks the tree:
```c
HRESULT RenderRecursive(CVisual *this) {          // "validate" walk, returns first failure
  if (this->flags & ~1) { hr = this->vt[3]() /*ValidateVisual*/; if (hr<0) { MIL_Instr(0x1D4); return hr; } }
  if (this->flags & 1) {
    iterate children in REVERSE index order (last child first) [iterator, see VisualCollection]:
      hr = RenderRecursive(child); if (hr<0) { MIL_Instr(0x1E7); return hr; }
    this->flags &= ~1;
  }
  if (this->flags & ~1) { hr = this->vt[4]() /*ValidateVisualPostSubgraph*/; if (hr<0) MIL_Instr(0x1F4); }  // line 500
  return hr;
}
```
Source lines in the MilInstrumentationCheckHR calls (`0x1D4`, `0x1E7`, `0x1F4`) are original source line numbers, useful for matching the original file.

## Vtable-driven command table
Opcodes sent by CVisual code (first DWORD of each MIL command; the second DWORD is the target resource handle, stamped by `CResource::Send`/`BeginCommand`/`SendWithData`). All go to `this->m_pVisualRes` unless noted.

| Op | Size | Sent by | Payload |
|----|------|---------|---------|
| 24 | 0x6C | SetColorTransform (new 0x22 resource) | `MilColorTransform` 100 bytes (5x5 floats, guess) |
| 25 | 12 + data | UpdateRenderData (on `m_pRenderDataRes`) | `SendWithData` header {25, h, dataSize} + instruction blob |
| 28 | 0x20 | UpdateOffset | {28, h, double x, double y, double z = 0}: OpenDWM's extended form (dwmcore `milcore.h`; `../docs/dcomp-plan.md` §5.4 item 5). The original sends 0x18 bytes, without z |
| 29 | 0x0C | UpdateTransform (attach) | {29, h, transformResourceHandle} |
| 31 | 0x10 | UpdateOpacity / Hide | {31, h, double opacity} (Hide sends 0.0) |
| 32 | 0x1C | UpdateRenderOptions | {32, h, 5 DWORDs copied from +0xAC..+0xC0 at +0x08} |
| 33 | 0x0C | UpdateRenderData (attach render-data res) | {33, h, renderDataResourceHandle} |
| 34 | 0x08 | VisualCollection::RemoveAll | {34, h} |
| 35 | 0x0C | disconnect child (see VisualCollection) | {35, h, childHandle} |
| 36 | 0x10 | connect child (see VisualCollection) | {36, h, childHandle, position} |
| 37 | 0x0C | SetColorTransform (apply) | {37, h, colorTransformHandle or 0 for identity} |
| 38 | 0x30 | ApplyContextualizedOpacityParameter | {38, h, 2, ..., double a2 at +0x20} |
| 40 | 0x0C | SetHasContextualizedOpacity | {40, h, bool} |
| 41 | 0x0C | SetColorTransformRoot | {41, h, 1} |
| 42 | 0x0C | SetRenderForCapture | {42, h, bool} |
| 135 (0x87) | 0x3C | UpdateTransform (on `m_pTransformRes`, type 0x2A) | {135, h, m11, m12, m21, m22, dx, dy (doubles), 0} from the D2DMatrix floats `[0],[1],[4],[5],[12],[13]` |

Resource types used by CVisual (MIL_RESOURCE_TYPE, numeric only): 0x12 visual (base), 0x15 render data, 0x22 colour transform, 0x2A transform.

## Methods
Addresses are IDA image-base addresses. "vt[N]" = the slot number in the table above. Error line numbers quoted from the `MilInstrumentationCheckHR` calls.

### `CVisual::CVisual()` — 0x7FF72FB075C (ctor, protected)
`CBaseObject::CBaseObject(this)` (refcount 1, vptr set to `CTimeline<unsigned int>::vftable` = folded `CBaseObject` vtable) → `*(void**)this = CVisual::vftable` → `VisualCollection::VisualCollection(this+0x20)` → `DynArrayImpl<0>(this+0xC0, 0, 0)` → `+0x78..+0x84 = 0x7FFFFFFF` (margins unset) → `+0x90 = +0x98 = +0xA0 = 1.0` → `+0xA8 = -2` → `*(this+0x28) = this` (VisualCollection owner back-pointer).

### `CVisual::Create(MIL_CHANNEL* const, CVisual**)` — 0x7FF72FBBF9C (static)
If out is NULL → E_INVALIDARG (line 0x1E). `p = g_pProcessHeap->AllocClear(224)` (vt+0x10). `CVisual::CVisual(p)`. `p->vt[1](channel)` = Initialize; on failure release. On success `*out = p` with the refcount-1 reference transferred. E_OUTOFMEMORY (0x8007000E) if the allocation fails.

### `virtual HRESULT CVisual::Initialize(MIL_CHANNEL* const channel)` — 0x7FF72FB0730 (vt[1])
`CResource::Create(0x12, channel, &this->m_pVisualRes)`. Error line 0x46.

### `void CVisual::PropagateDirtyChildren()` — 0x7FF72FA146C
`for (p = this->m_pParent; p && !(p->flags & 1); p = p->m_pParent) p->flags |= 1;`

### `void CVisual::SetDirtyFlags(DWORD bits)` — 0x7FF72FA148C
`if ((bits & flags) != bits) { flags |= bits; PropagateDirtyChildren(); }`

### `HRESULT CVisual::RenderRecursive()` — 0x7FF72FA1120
See "Dirty-flag model". Walks children in reverse index order (the iterator's first step is `index = count-1`, see VisualCollection::GetIterator). Errors: `0x1D4` (ValidateVisual), `0x1E7` (child), `0x1F4` (post-subgraph).

### `virtual HRESULT CVisual::ValidateVisual()` — 0x7FF72FA14E0 (vt[3])
```c
if (flags & 0x02) { hr = vt[6](this)  /*UpdateLayout*/;     if (hr<0) MIL(0xAF);  flags &= ~2; }
if (flags & 0x04) { hr = vt[2](this)  /*UpdateRenderData*/; if (hr<0) MIL(0xB6);  flags &= ~4; }
if (flags & 0x08) { hr = vt[18](this) /*UpdateOffset*/;     if (hr<0) MIL(0xBD);  flags &= ~8; }
if (flags & 0x10) { hr = UpdateTransform();                  if (hr<0) MIL(0xC4);  flags &= ~0x10; }
if (flags & 0x20) { hr = vt[16](this) /*UpdateOpacity*/;    if (hr<0) MIL(0xCB);  flags &= ~0x20; }
if (flags & 0x40) { hr = UpdateRenderOptions();              if (hr<0) MIL(0xD2);  else flags &= ~0x40; }
return hr;   // first failure returns; later bits stay dirty
```
Note the `0x40` branch clears its bit only on success, while the others clear after success too (same effect). Returns S_OK when nothing is dirty.

### `void CVisual::ClearInstructions()` — 0x7FF72FA2C0C
If count (`+0xD8`) > 0: release each instruction (`CBaseObject::Release`) and null its slot; `count = 0`; `DynArrayImpl<0>::ShrinkToSize(this+0xC0, 8)`; `SetDirtyFlags(4)`. Returns S_OK either way (no error path).

### `virtual HRESULT CVisual::UpdateRenderData()` — 0x7FF72FA2E70 (vt[2])
Builds the instruction blob and sends it:
1. If `m_pRenderDataRes == NULL`: `CResource::Create(0x15, m_pVisualRes->channel, &m_pRenderDataRes)` (error line 0x16D). Then `CResource::Send(m_pVisualRes, {33, h, m_pRenderDataRes->handle}, 12)` (error line 0x174). Then fall through to step 2.
2. Pass 1: for each instruction i (0..count-1): `i->vt[1](&hasData)` (instruction size query; out-param `int`; error 0x18A). If `hasData > 0`: `total += 4 + hasData` (4-byte per-instruction header; overflow → 0x80070216, lines 0x18E/0x18F).
3. If `total == 0` → skip to step 5 with NULL buffer.
4. Else `buf = g_pProcessHeap->Alloc(total)` (vt+0x08, uncleared; E_OUTOFMEMORY, line 0x198). Pass 2: for each instruction with data: `i->vt[2](buf + off, this)` (serialise; the instruction writes its own 4-byte header plus `hasData` payload bytes; errors 0x1A0 size re-query, 0x1A4 write), `off += 4 + hasData`.
5. `CResource::SendWithData(m_pRenderDataRes, {25, h, total}, 12, buf, total)` (error line 0x1BA). `buf` is freed with `vt+0x20` (Free) on exit.
Returns the HRESULT. Note that when count==0 the command is still sent with size 0.

### `void CVisual::SetOpacity(double)` — 0x7FF72FA31CC
`ratio = (float)(m_opacity - a) / (a == 0.0 ? CLivePreview::ms_opacityGlassSheet : a)` (sic; the same global is used as a divisor for 0.0). If `|ratio| >= 1.1920929e-6`: `m_opacity = a; SetDirtyFlags(0x20)`. (Epsilon literal in the binary; ~10x FLT_EPSILON.)

### `HRESULT CVisual::SetClip(CResource*)` — OpenDWM (PORT10), not in the original
Sends dwmcore's `VISUAL_SETCLIP` (opcode 30, `{30, visual, geometry}`, the `MILCMD_VISUAL_HANDLE` shape) at once, without a
dirty bit: the visual and its children are clipped to the geometry in the visual's own coordinates (dwmcore pushes the
clip after the visual's transform). Windows 7's udwm clips through meshes only; `CVirtualDesktopThumbnail` (D5b) clips its
scaled root with it.

### `HRESULT CVisual::SetIsVisible(bool)` — 0x7FF72FA329C
If `IsVisible` (+0x54 bit2) differs from the argument: set/clear bit2; `p = m_pParent->m_children`. If now visible → `VisualCollection::CompNodeReconnectChild(p, this)` (line 0x59C on failure) else `CompNodeDisconnectChild(p, this)` (0x5A0). Note: dereferences `m_pParent` unconditionally.

### `virtual HRESULT CVisual::SetParent(CVisual* p)` — 0x7FF72FA32D8 (vt[5])
`m_pParent = p`. If `p == NULL` → clear bit2 (IsVisible). If `m_dirtyFlags != 0` → `PropagateDirtyChildren()`. Returns 0.

### `void CVisual::SetOffset(const POINT*)` — 0x7FF72FA39CC
If x or y differs from +0x68/+0x6C: store and `SetDirtyFlags(8)`.

### `virtual HRESULT CVisual::SetSize(const SIZE*)` — 0x7FF72FA47A8 (vt[7])
If cx or cy differs: store (`+0x70`). If RTL-mirrored (`+0x54` bit0) → `SetDirtyFlags(0x10)`. Always `SetDirtyFlags(2)`. Returns 0.

### `static bool CVisual::DoCanvasLayout(const SIZE& parentSize, const MARGINS& m, const SIZE& childSize, POINT* outPos, SIZE* outSize)` — 0x7FF72FA483C
Canvas-style layout. Returns FALSE if all four margins are 0x7FFFFFFF (no layout). Otherwise, per axis (X uses left/right and parent/child width; Y uses top/bottom and height):
- Far edge unset (`right`/`bottom` == INT_MAX): `x = (left set ? left : 0)`, `w = child.cx`.
- Far edge set, near edge unset: `x = parent.cx - child.cx - right`, `w = child.cx`.
- Both set: `x = left`, `w = parent.cx - left - right`.
Then `outSize = (max(0,w), max(0,h))`, `outPos = (x, y)`, returns TRUE. (Y is the same with top/bottom and `cy`.)

### `void CVisual::SetRTLMirror(bool)` — 0x7FF72FA4904
If the flag differs: toggle bit0 of +0x54, `SetDirtyFlags(0x10)`.

### `void CVisual::SetInsetFromParentLeft(int)` / `...Top` / `...Bottom` / `...Right` — 0x7FF72FA54F0 / 0x7FF72FA5508 / 0x7FF72FA5524 / 0x7FF72FA5EF0
Store to +0x78 / +0x80 / +0x84 / +0x7C if different; `SetDirtyFlags(2)`.

### `void CVisual::SetInsetFromParent(const MARGINS&)` — 0x7FF72FB13EC
If any of the four differs: copy 16 bytes to +0x78; `SetDirtyFlags(2)`.

### `HRESULT CVisual::AddInstruction(CRenderDataInstruction*)` — 0x7FF72FA77DC
If non-NULL: `AddRef`. If `count+1` overflows → 0x80070216 (line 0xB0). If `count+1 <= capacity(+0xD4)` → store at `data[count]`, `count++`; else `DynArrayImpl<0>::AddMultipleAndSet(this+0xC0, 8, 1, &p)` (error line 0xBB). On error `MIL(0x5A)`; else `SetDirtyFlags(4)`. NULL argument → returns S_OK without doing anything.

### `virtual HRESULT CVisual::UpdateLayout()` — 0x7FF72FAFB24 (vt[6])
`parent = m_pParent`. If `parent` and `DoCanvasLayout(parent->m_size, m_insetFromParent, m_size, &pos, &size)` returns TRUE: `hr = vt[7](this, &size)` (SetSize with the computed size; error 0x14D), then `SetOffset(pos)`. Then `SetDirtyFlags(4)`. Returns hr.

### `virtual HRESULT CVisual::OnGlobalTimeUpdated()` — 0x7FF72FAFBA4 (vt[4] and vt[12])
`return 0`. (Overridden at vt[12] by CTopLevelWindow3D, CTopLevelWindow, CLivePreview, CFlip3D, CRippleEffect, CButton.)

### `virtual HRESULT CVisual::UpdateOffset()` — 0x7FF72FAFCD4 (vt[18], protected)
Sends `{28, h, double(m_offset.x), double(m_offset.y)}` (24 bytes) to `m_pVisualRes` (`CResource::Send`, error 0x409).

### `void CVisual::SetInterpolationMode(MilBitmapInterpolationMode)` — 0x7FF72FB0054
If bit4 of `+0xAC` is clear or `+0xB0 != mode`: set `+0xAC |= 0x10`, `+0xB0 = mode`, `SetDirtyFlags(0x40)`.

### `void CVisual::SetScale(double sx, double sy)` — 0x7FF72FB057C
`s = (sx == 0.0 ? ms_opacityGlassSheet : sx)`. If `|(old_sx - sx)/s| >= 1.19e-6` OR the same test on `sy` (divisor `sy==0 ? ms_opacityGlassSheet : sy`): store `+0x90 = sx`, `+0x98 = sy`, `SetDirtyFlags(0x10)`.

### `HRESULT CVisual::UpdateRenderOptions()` — 0x7FF72FB0650 (private)
`Send(m_pVisualRes, {32, h, copy of +0xAC..+0xC0 (20 bytes) at +0x08}, 0x1C)` (line 0x556 on error). 4 + 4 + 20 = 0x1C, so there is no padding DWORD before the block.

### `HRESULT CVisual::AddChild(CVisual* c, bool notify)` — 0x7FF72FB070C
`VisualCollection::InsertRelative(&m_children, c, NULL, /*after*/0, notify)` → append at the top of the z-order (last index).

### `HRESULT CVisual::InsertChildAfter(CVisual* c, CVisual* ref)` — 0x7FF72FB0858
`InsertRelative(&m_children, c, ref, 1, 1)` (notify = 1).

### `HRESULT CVisual::InsertChildBefore(CVisual* c, CVisual* ref)` — 0x7FF72FC10DC
`InsertRelative(&m_children, c, ref, 0, 1)`.


### `void CVisual::DisablePrefiltering()` — 0x7FF72FB10B0
If bit0 of +0xAC clear: `+0xAC |= 1`, `+0xB8 = 1`, `SetDirtyFlags(0x40)`.

### `void CVisual::DisableTrilinearFiltering()` — 0x7FF72FB10E4
If bit1 clear: `+0xAC |= 2`, `SetDirtyFlags(0x40)`.

### `void CVisual::DisableAnisotropicFiltering()` — 0x7FF72FB1110
If bit6 clear: `+0xAC |= 0x40`, `SetDirtyFlags(0x40)`.

### `void CVisual::DisableZBuffer()` — 0x7FF72FB8A90
If bit2 clear: `+0xAC |= 4`, `SetDirtyFlags(0x40)`.

### `void CVisual::ClearInterpolationMode()` — 0x7FF72FB9760
If bit4 set: clear it, `SetDirtyFlags(0x40)`.

### `HRESULT CVisual::SetColorTransformRoot()` — 0x7FF72FB6BA0
`Send(m_pVisualRes, {41, h, 1}, 12)` (line 0x31F).

### `HRESULT CVisual::RemoveChild(CVisual* c)` — 0x7FF72FBAD00
`VisualCollection::Remove(&m_children, c)`.

### `HRESULT CVisual::RemoveAllChildren()` — 0x7FF72FBAE10
`VisualCollection::RemoveAll(&m_children)`.

### `virtual ~CVisual()` — 0x7FF72FBAE70 (vt[0] deleting variant at 0x7FF72FC3FE0)
Set vptr; `ClearInstructions()`; `RemoveAllChildren()` (sends {34} to this visual's own resource); release `+0x58` (render data res), `+0x10` (visual res: `CResource` dtor → `MilResource_ReleaseOnChannel`), `+0x60` (transform res); `DynArrayImpl<0>::~DynArrayImpl(this+0xC0)`; `VisualCollection::~VisualCollection(this+0x20)`; `CBaseObject::~CBaseObject`. Note the order: ClearInstructions sets dirty and propagates to the (possibly still alive) parent chain.

### `virtual void CVisual::OnMouseLeave()` — 0x7FF72FBC3D0 (vt[8], vt[9], vt[10] — folded no-op)

### `virtual HRESULT CVisual::UpdateOpacity()` — 0x7FF72FBC580 (vt[16], protected)
`Send(m_pVisualRes, {31, h, double m_opacity}, 16)` (line 0x4D3).

### `virtual bool CVisual::DoHitTest(const POINT& pt, CVisual** outVisual, UINT* outTag)` — 0x7FF72FBCD90 (vt[11])
Runs only if `m_pParent == NULL` (root) or (IsVisible bit2 set AND `m_hitTestTag != -1`). Iterates children in reverse (topmost first). For each child `c`: `local = TransformFromParent(c, pt)` (subtract `c->m_offset`, inverse-transform if `c->HasTransform`); if `TransformFromParent` succeeds, `c->vt[11](local, &hit, &tag)` (virtual DoHitTest, slot 11); stop at the first hit. If no child hit: if `pt` is inside `[0,cx) x [0,cy)` of this → `hit = this, tag = m_hitTestTag`; else `hit = NULL`, `tag = child tag`. Returns `hit != NULL`. Note: if the visual is not a root and not visible, `*outVisual = NULL`, `*outTag = 0`.

### `bool CVisual::TransformFromParent(const POINT& in, POINT* out)` — 0x7FF72FBD070
`*out = in - m_offset`; if `HasTransform` (+0x54 bit1): `M = GetCurrentTransform(this)`, `inv = D2DMatrixInverse(M)`; if the inverse fails return FALSE; else `*out = TransformCoord(inv, *out)` (D3DXVec2TransformCoord). Returns TRUE otherwise.

### `void CVisual::MouseLeave()` — 0x7FF72FBD18C (vt[9]); `MouseEnter()` — 0x7FF72FBD19C (vt[8]).

### `void CVisual::GetLocalToWorldTransform(D2DMatrix* out)` — 0x7FF72FBD680
`out = identity`; `c = this`; loop: `if (GetCurrentTransform(c, &M)) out = out * M`; `out = out * Translate(c->m_offset.x, c->m_offset.y)`; `c = c->m_pParent`; continue while `c && c->m_pParent`. The root (no parent) is NOT included.

### `bool CVisual::GetCurrentTransform(D2DMatrix* out)` — 0x7FF72FBD704 (private)
Builds `out = Mirror * Scale * Rotation` (D2D row-vector order) and returns TRUE if any part was non-identity:
- `Rot`: if `|m_rotationDeg| >= 1.19e-6`: `D2DMatrixRotationZ(deg * 0.01745329238474369)`.
- `Scale`: if `|m_scaleX - 1| >= eps` or `|m_scaleY - 1| >= eps`: `D2DMatrixScaling(scaleX, scaleY, 1.0)`.
- `Mirror`: if RTL-mirrored (+0x54 bit0): `GetMirrorTransform(&M)` (vt[17]).
- `out = Mirror * Scale`, then `out = out * Rot`.

### `virtual void CVisual::GetMirrorTransform(D2DMatrix* out)` — 0x7FF72FDA1C4 (vt[17], protected)
`identity`; `out[0][0] = -1.0f`; `out[3][0] = (float)m_size.cx / m_scaleX` (divides by scale X: a zero scale yields inf/NaN). Mirror about the visual's width, before the scale.

### `HRESULT CVisual::MoveToFront()` — 0x7FF72FBDB24
`parent = m_pParent`; if NULL → S_OK. Find the last child index (iterator with count-1). If it exists and is not `this`: `AddRef(this)`; `RemoveChild(parent, this)` (error 0x275); `AddChild(parent, this, 1)` (error 0x278); `Release(this)`. Returns hr.

### `virtual HRESULT CVisual::CloneVisualTree(CVisual** pp)` — 0x7FF72FBEDF0 (vt[15])
Creates the target if `*pp == NULL` (`CVisual::Create(parentChannel, ...)`; in subclasses the factory is different: CCanvas clones via `CCanvas::Create`). Then for each child `c` (in forward order) without bit3 of `+0x54`: `c->vt[15](&tmp)` (recursive clone), `AddChild(target, tmp, 1)`, release tmp. Then (on the target): `SetOffset(this.m_offset)`, `vt[7](target, &this.m_size)` (SetSize), `SetScale(this.scale)`, `SetRTLMirror(this.+0x54 bit0)`, if `this.+0xAC != 0`: copy the 20-byte render-option block and `SetDirtyFlags(target, 0x40)`, `SetOpacity(this.m_opacity)`, and `AddInstruction(target, instr)` for every instruction (shares the instruction pointers, AddRef'd). Returns S_OK; writes `*pp = target`. (Hex-Rays dropped the target register in some calls; the arguments are the target `v4`.)


### `HRESULT CVisual::SetRenderForCapture(bool)` — 0x7FF72FC3D58 — `Send({42, h, bool}, 12)` (line 0x29A).
### `HRESULT CVisual::SetHasContextualizedOpacity(bool)` — 0x7FF72FC3DA4 — `Send({40, h, bool}, 12)` (line 0x2D0).
### `HRESULT CVisual::ApplyContextualizedOpacityParameter(double)` — 0x7FF72FC3F74 — 48-byte message `{38, h, 2 @+8, double @+0x20}` (line 0x2B5).

### `HRESULT CVisual::SetColorTransform(const MilColorTransform&)` — 0x7FF72FD9EA0
If the transform equals `gMilColorTransfIdentity` (memcmp 100 bytes): `handle = 0`, no resource. Else: `CResource::Create(0x22, channel, &res)` (line 0x2F1); `CResource::Send(res, {24, h, transform(100 bytes)}, 0x6C)` (line 0x2F7). Then `CResource::Send(m_pVisualRes, {37, h, handle}, 12)` (line 0x302). `res` is released at exit (dwmcore keeps it by handle).

### `virtual void CVisual::Hide()` — 0x7FF72FD9FF4 (vt[13])
`Send(m_pVisualRes, {31, h, 0.0}, 16)` (return value ignored).

### `virtual void CVisual::Unhide()` — 0x7FF72FDA038 (vt[14]) — `vt[16]()` = UpdateOpacity.

### `HRESULT CVisual::UpdateTransform()` — 0x7FF72FDA048 (private)
1. If `m_pTransformRes == NULL`: `CResource::Create(0x2A, channel, &m_pTransformRes)` (line 0x420); `Send(m_pVisualRes, {29, h, m_pTransformRes->handle}, 12)` (line 0x425).
2. `M = GetCurrentTransform()`; set `+0x54` bit1 = `M`'s "non-identity" result.
3. Build the 2D affine from the 4x4 float matrix: `m11=M[0], m12=M[1], m21=M[4], m22=M[5], dx=M[12], dy=M[13]` (doubles).
4. `Send(m_pTransformRes, {135, h, m11, m12, m21, m22, dx, dy, 0}, 0x3C)` (line 0x436).


## Constants, strings, registry values, messages
- Epsilon used for float comparisons: `0.0000011920929` (≈10 × FLT_EPSILON), literal in the binary (`SetOpacity`, `SetScale`, `GetCurrentTransform`).
- Degrees-to-radians: `0.01745329238474369` (pi/180).
- `0x7FFFFFFF` = "unset" margin/inset; `0x80000000` = INT_MIN (used in CMesh2DVisual clip rectangles, not here).
- `1.0` doubles for opacity/scale defaults.
- HRESULTs: `E_HANDLE` 0x80070006 (`-2147024890`, InsertRelative ref not found), `E_INVALIDARG` 0x80070057 (`-2147024809`), `E_OUTOFMEMORY` 0x8007000E (`-2147024882`), `ERROR_ARITHMETIC_OVERFLOW` 0x80070216 (`-2147024362`, count/size overflows).
- Globals used: `CLivePreview::ms_opacityGlassSheet` (float, `.rdata` 0x7FF72FE2888; used as a divisor default in SetOpacity/SetScale; value 1.0f, read from the DLL bytes by the lead; most likely a pooled 1.0f literal reused across the binary), `gMilColorTransfIdentity` (`.data` 0x7FF72FEA420, 100 bytes), `WPF::g_pProcessHeap` (`.data` 0x7FF72FE90C8).
- `MilInstrumentationCheckHR(5, 0, 0, hr, line)` is a local instrumentation helper (not an import); the `line` argument is the original source line number.

## Relationships
### Inheritance tree (classes whose ctor calls `CVisual::CVisual` or `CCanvas::CCanvas`, verified against `vtables.txt`)
```
CBaseObject (refcount, vptr)
└── CVisual  0xE0   vftable 0x7FF72FE2BE0   ctor 0x7FF72FB075C   [this file]
    ├── CCanvas  0xE0   vftable 0x7FF72FE28C0   ctor 0x7FF72FB0D34 (CCanvas.c:113)  Create: AllocClear(224)
    │   └── CMesh2DVisual  (>=0x108, exact size not recovered)  vftable 0x7FF72FE2A00  ctor 0x7FF72FB1310  -> CMesh2DVisual.md
    │       ├── CTopLevelMesh2DVisual  0x110  vftable 0x7FF72FE2AA0   (alloc CTopLevelWindow.c:4240, 272)  -> CTopLevelMesh2DVisual.md
    │       ├── CAnimatedGlassSheet    0x1E0  vftable 0x7FF72FE2E60   (alloc CWindowArrangementTransition.c:45, 480)  -> CAnimatedGlassSheet.md
    │       └── CButton                0x180  vftable 0x7FF72FE3040   (alloc CTopLevelWindow.c:2121, 384)  -> CButton.md
    ├── CClientArea     0xE8  vftable 0x7FF72FE2960   (alloc CClientArea.c:42, 232)
    ├── CTopLevelWindow 0x2E0 vftable 0x7FF72FE2B40   (alloc CTopLevelWindow.c:4338, 736)
    ├── CLivePreview          vftable 0x7FF72FE2C80   (ctor CLivePreview.c:662)
    ├── CFlip3D               vftable 0x7FF72FE2D20   (ctor CFlip3D.c:157)
    ├── CText           0x190 vftable 0x7FF72FE2DC0   (alloc CText.c:842, 400)
    ├── CRippleEffect   0x170 vftable 0x7FF72FE2F00   (alloc CWindowArrangementTransition.c:84, 368)
    ├── CImage          0x118 vftable 0x7FF72FE31A0   (alloc CImage.c:213, 280)
    ├── CThumbnailVisual 0x128 vftable 0x7FF72FE2FA0 (+ listener vtable 0x7FF72FE3838 at +0xE0)   (alloc CThumbnailData.c:19, 296)  -> CThumbnailVisual.md
    └── CTopLevelWindow3D 0x138 vftable 0x7FF72FE30E0 (+ listener vtable 0x7FF72FE3238 at +0xE0)  (alloc CWindowList.c:1855, 312)  -> CTopLevelWindow3D.md
```
Not CVisual subclasses (despite similar names): `CMeshImage` (CBaseObject; `CMesh2DVisual` owns a list of them), `CMeshButton` (CMeshImage subclass, 184 bytes), `Flip3DWindow` (its vtable shares a folded `CVisual::OnMouseLeave` slot; not a visual).

Which subclass overrides which slot (from the vtables):
| Slot | Overrides seen |
|------|----------------|
| 1 Initialize | CCanvas, CMesh2DVisual, CAnimatedGlassSheet, CLivePreview, CFlip3D, CText, CThumbnailVisual, CTopLevelWindow3D, CImage, CButton, CRippleEffect; CClientArea/CTopLevelWindow/CText add a slot-19 `Initialize(channel, bool/uint)` overload |
| 3 ValidateVisual | CTopLevelWindow, CLivePreview, CFlip3D, CText, CThumbnailVisual, CTopLevelWindow3D, CImage, CButton, CRippleEffect, CAnimatedGlassSheet |
| 4 ValidateVisualPostSubgraph | CMesh2DVisual, CButton, CAnimatedGlassSheet, CLivePreview |
| 5 SetParent | CTopLevelWindow3D |
| 6 UpdateLayout | CCanvas, CMesh2DVisual, CTopLevelWindow, CLivePreview, CText, CAnimatedGlassSheet(=Mesh2D) |
| 7 SetSize | CText |
| 11 DoHitTest | CTopLevelWindow, CThumbnailVisual (always returns false), CButton inherits |
| 12 OnGlobalTimeUpdated | CTopLevelWindow, CLivePreview, CFlip3D, CRippleEffect, CButton, CTopLevelWindow3D, CAnimatedGlassSheet |
| 13 Hide | CImage, CAnimatedGlassSheet |
| 15 CloneVisualTree | CCanvas, CClientArea, CMesh2DVisual, CTopLevelMesh2DVisual, CTopLevelWindow, CText, CButton |
| 16 UpdateOpacity | CImage |
| 17 GetMirrorTransform | CText |
| 18 UpdateOffset | CButton |
| 19 (Mesh2D) UpdateMesh | CMesh2DVisual, CTopLevelMesh2DVisual, CAnimatedGlassSheet, CButton |

### Who creates / owns / uses CVisual
- Roots: `CDesktopManager` (`CDesktopManager.c:1888`, `:1909`) creates the composition root (`CDesktopManager+0x60`), and its `RenderRecursive` is called from CDesktopManager.c:12 and :1938.
- `CVisual::Create` is also called from `CFlip3D.c:640/646`, `CLivePreview.c:700/708`, `CMagnifierControl.c:129`, `CSecondaryWindowRepresentation.c:2223`, and `CVisual::CloneVisualTree` (creates clones when the target is NULL).
- Children of a visual are owned by the parent's `VisualCollection` (strong refs). Parent pointers are not owning.
- `CThumbnailVisual` / `CTopLevelWindow3D` hold a `CSecondaryWindowRepresentation` (SWR) listener at `+0xE0`; they receive `OnSWRInvalidated` (→ dirty 0x80), `OnSizeChanged`, `OnRootVisualChanged`.
- `CTopLevelWindow3D` and `CThumbnailVisual` call `CVisual::SetDirtyFlags` through the listener's back-cast `this-224` (the listener sub-object is at +0xE0).

## Re-implementation notes
- Keep the exact byte layout (`sizeof == 0xE0`, `offsetof` as listed); subclasses start at 0xE0. The embedded `VisualCollection` occupies exactly +0x20..+0x50 (vptr +0x20, owner +0x28, DynArray at +0x30 with data +0x30, capacity +0x44, count +0x48). The flags dword at +0x50 is immediately after it.
- Dirty flag propagation is a correctness invariant: any code that changes a child's flags must call `SetDirtyFlags`, not write `+0x50` directly; `PropagateDirtyChildren` stops at the first ancestor already flagged, so the invariant depends on `RenderRecursive` clearing bit 0 only after processing children.
- `ValidateVisual` ordering (2,4,8,0x10,0x20,0x40) matters: UpdateLayout sets 4 and 8, and 4 must be processed in the same pass.
- The command stream is `{DWORD opcode, DWORD resourceHandle, args...}`; `CResource::Send` overwrites word 1 with the target's handle, so the placeholder values in the decompiler (`v[1]=0`) are not meaningful.
- The unlisted MIL `CResource`/`MilChannel_*` imports and signatures are documented in `udwm.md` §5 and §15.
- `GetLocalToWorldTransform` skips the root; `DoHitTest` treats roots differently (no visibility check). Both are easy to get wrong.
- `GetCurrentTransform` uses degrees for `+0x88`, D2D row vectors (`M = Mirror * Scale * Rotation`), and the translation is applied separately in `GetLocalToWorldTransform`.
- `GetMirrorTransform` divides by `m_scaleX`; a zero scale is not guarded (keep the same behaviour or document the guard).
- `UpdateRenderData`'s 4-byte per-instruction header is written by the instruction's own serialise method (`vt[2]`), not by CVisual; CVisual only reserves `4 + size` per instruction.
- `CloneVisualTree` clones children recursively, shares instruction pointers (AddRef), and does not copy the dwmcore resources (new visuals get their own). Subclass clones (CCanvas, CMesh2DVisual, CTopLevelMesh2DVisual, CText, CButton, ...) override slot 15.
- `InsertRelative` does not detach a child from a previous parent; callers must `RemoveChild` first (`MoveToFront` does).

## Open questions
None open.

Resolved:
1. ~~`m_rotationDeg` writer~~ resolved: **no writer exists** anywhere in the binary (no `movsd [reg+88h]` store into a visual and no `SetRotation`). The field stays 0.0 from the zeroed allocation, so the rotation branch of `GetCurrentTransform` is dead code in Win7. Keep the field and branch for fidelity or drop them; behavior is the same.
2. ~~`+0xB4`/`+0xBC`~~ resolved: no code in udwm writes them (only `+0xAC`, `+0xB0` and `+0xB8` are stored), so they are always 0 in the 20-byte block sent as `MILCMD_VISUAL_SETRENDEROPTIONS` (opcode 32, payload at `+0x08`). dwmcore's `CMilVisual::ProcessSetRenderOptions` (dwmcore 0x7FF4E0E2258) packs DWORD 2 (flags, 7 bits), 3 (interpolation mode, 3 bits), 4 (4 bits, from `+0xB4`) and 5 (2 bits, the prefilter override from `+0xB8`) into its visual's state word and never reads DWORD 6 (`+0xBC`). So `+0xB4` is a render option udwm never sets and `+0xBC` is unused padding.
3. ~~Setter of `+0x54` bit 3~~ resolved: `CTopLevelWindow::CloneVisualTreeForLivePreview` (0x7FF72FC1948) sets or clears it on the TLW's part visuals (`+0x100`, `+0x108`, `+0x218`, `+0x220`, `+0x230`, the four at `+0x1F8..+0x210`) before cloning, to choose which parts the live-preview clone contains.
4. ~~Slot 4 naming~~ resolved: the base body at 0x7FF72FAFBA4 is the shared `return S_OK` that many empty functions were folded into, so its PDB name is arbitrary. The overrides carry the real name: `CMesh2DVisual::ValidateVisualPostSubgraph` (0x7FF72FA3070) sits in slot 4 of every mesh-derived vtable, and `RenderRecursive` calls the slot after the children. `/src` declares it `ValidateVisualPostSubgraph`.
5. ~~`ms_opacityGlassSheet` as divisor~~ resolved: it's the pooled `1.0f` literal (see CLAUDE.md), not a shared global with meaning.
6. ~~`DoCanvasLayout`~~ confirmed: the pseudocode is clean and the description above matches it case by case.
7. ~~Opcode 36 position~~ resolved from dwmcore. `MILCMD_VISUAL_INSERTCHILDAT {36, parent, child, index}` (`CMilVisual::ProcessInsertChildAt` → `InsertChildAt` → `CPtrArrayBase::InsertAt`, dwmcore 0x7FF4E0DBD40) inserts at `index` in dwmcore's child array, which only holds **connected** children, and fails with `E_INVALIDARG` when `index > count`. udwm sends its local list index, which also counts disconnected (`IsVisible`-clear) children. So with a hidden child below the insertion point the child lands too high, or the insert fails. `CompNodeReconnectChild` always uses index 0, so a re-shown child goes to the bottom of dwmcore's order whatever its local position. Only `CTopLevelWindow` disconnects children (`SetIsVisible` on its own part visuals `+0xF0` and `+0x110`, CTopLevelWindow.c:690/3673/3837), so the hazard is limited to those siblings. A re-implementation should count only connected children when computing both indices; that matches the original whenever no hidden sibling is involved.
8. ~~`CloneVisualTree` call targets~~ resolved (asm 0x7FF72FBEE6D..0x7FF72FBEEA2): both target the **clone** (`rbx`). `rcx = clone` survives `SetOffset`/`SetScale` (LTCG), and the vtable is the clone's (`r9 = [rbx]`). The sequence is `clone->SetOffset(&src->+0x68); clone->vt[7](&src->+0x70) /*SetSize*/; clone->SetScale(src->+0x90, src->+0x98); clone->SetRTLMirror(src->+0x54 & 1);`.
9. ~~Size of CMesh2DVisual~~ resolved: 0x108 (see `CMesh2DVisual.md`).

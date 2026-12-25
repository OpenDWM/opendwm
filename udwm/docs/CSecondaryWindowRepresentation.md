# CSecondaryWindowRepresentation

**Base:** `CBaseObject` (→ nothing above it) · **Implements:** `ISecondaryWindowRepresentationChangedListener` (second vtable at +0x10) · **Size:** 0x1E0 bytes (480), allocated from `WPF::g_pProcessHeap` in `CSecondaryWindowRepresentation::Create` (line 690)
**Source:** `../shared/dll/udwm/export/classes/CSecondaryWindowRepresentation.c` (35 functions)

## Purpose
A secondary window representation (SWR) is a second, independently positioned copy of a top-level window. The window's own visual tree (its `CTopLevelWindow` content visual) is drawn into the SWR's visual root with a `CDrawVisualTreeInstruction`, and the frame and client area are split into five parts that are drawn as nine-grid image brushes. Users are Flip3D (`Flip3DWindow`, `CFlip3D`), the thumbnail visuals (`CThumbnailVisual`), and the 3D top-level window (`CTopLevelWindow3D`). The SWR also owns child SWRs for owned windows (dialogs, tool windows); the parent's visual root receives each child's visual root as a child, so an owned window's thumbnail moves with its owner.

So, in short: an SWR does not own a bitmap. It mirrors the primary `CTopLevelWindow` by reference: the primary's visual tree is drawn into the SWR's root through a MIL instruction, the brush sources are the primary's visual resource IDs, and the SWR's offset, size and margins are read from the primary's `CWindowData` each time the representation changes. The SWR can also run in a 3D mode (flag `0x40`) where its five parts are meshes instead of quads, and then a `CModel3DGroup` resource (type 5) is sent with the parts' instance resources.

## Field layout
Offsets are bytes. Two vptrs: `+0x00` is the `CBaseObject` vtable and `+0x10` is the listener interface. Members that have no name yet are listed as `+0xNN`.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | vptr | | `CSecondaryWindowRepresentation::vftable{for CBaseObject}` @ 0x7FF72FE3830 |
| +0x008 | DWORD | m_cRef | `CBaseObject` |
| +0x010 | vptr | | `CSecondaryWindowRepresentation::vftable{for ISecondaryWindowRepresentationChangedListener}` @ 0x7FF72FE37F0. Passed to child SWRs as their listener (`this + 0x10`) |
| +0x018 | DWORD | m_dirty | Dirty word: `0x1` children need validation; `0x2` 3D model / instance dirty; `0x4` root visual dirty; `0x8` render dirty; `0x10` alpha dirty |
| +0x020 | CWindowData* | m_pWindowData | The primary window (`wd`). `wd+0x120` is its `CTopLevelWindow`. Released/unlinked in dtor (`CWindowData::RemoveSecondaryWindowRepresentation`) |
| +0x028 | DWORD | m_flags | `SWRUsage::FlagsEnum` (TMILFlagsEnum). See Flags below. Byte +0x28 is tested as a byte for `0x01`..`0x80`; bit `0x100` is in byte +0x29 |
| +0x030 | CVisual* | m_pRootVisual | The SWR's visual root. Created by `EnsureOwnedWindowVisual`. Parent of child SWR root visuals; holds the `CDrawVisualTreeInstruction` |
| +0x038 | CWindowRepresentation | m_rep | 16 bytes: `{ CWindowData* wd (+0x38); DWORD kind (+0x40) }`. Chooses which window's visuals are mirrored (see `CWindowRepresentation.md`) |
| +0x048 | SIZE | m_sourceSize | Window size (cx, cy) as last published to the listener (set in `OnMarginsOrSizeUpdated`) |
| +0x050 | MARGINS | m_margins | (cxLeft, cxRight, cyTop, cyBottom) at +0x50/+0x54/+0x58/+0x5C. Normally the TLW's `m_marOutside` (`TLW+0x28C`; with flag 0x80, minus `TLW+0x2AC..` element-wise), or `wd+0x40` (scaled client insets) in iconic mode, or zero for the desktop window. All sources are MARGINS; Hex-Rays only typed the local as `RECT` |
| +0x060 | RECT | m_sourceRect | Copy of `wd+0x27C` (the source/dest rect used for the model) |
| +0x070 | DynArray | m_ownedSWRs | Child SWRs for owned windows, 8-byte entries. Count DWORD at +0x88, capacity DWORD at +0x84 |
| +0x090 | ISecondaryWindowRepresentationChangedListener* | m_pListener | Owner notified through vslot 0 (`OnSWRInvalidated`), vslot 1 (`OnSizeChanged`), vslot 2 (`OnRootVisualChanged`) |
| +0x098 | PartRec[5] | m_parts | Five 56-byte part records (see below). Part index: 0 top strip, 1 left strip, 2 right strip, 3 bottom strip, 4 client area |
| +0x1B0 | CResource* | m_pModel3DGroup | Type 5 resource (`GetModel3D`). Receives the instance list in `UpdateModel3DGroup` |
| +0x1B8 | CResource* | m_pMatrixRes | Type 0x10 resource. Receives the 3D transform (`SetTransform3D`, opcode 130). Its handle is also sent in the model group payload |
| +0x1C0 | BYTE | m_useGdiClientBrush | 1 when the window has a simple client area and no root visual; part 4 then uses `CWindowData::CreateOrUpdateGDIClientAreaBrush` |
| +0x1C8 | CResource* | m_pOpacityRes | Type 0x1C resource. Receives the opacity payload (opcode 18). Also the `a5` input to `GetBrush` |
| +0x1D0 | double | m_opacity | User opacity set by `SetOpacity` (initially 1.0) |
| +0x1D8 | double | m_sourceAlpha | Constant alpha of the primary window, `wd+0xF0 / 255.0` (initially 1.0) |
| +0x1E0 | | | end (480 bytes) |

### Part record `PartRec` (56 bytes, `m_parts[p]` at +0x98 + 56p)
| Offset in record | Absolute (p = 0) | Type | Name | Notes |
|------------------|------------------|------|------|-------|
| +0x00 | +0x98 | CBaseObject* | brush | Image brush, `CCachedVisualImageBrushResource` (type 52), output `a7` of `GetBrush`. Created in `EnsureBrush` |
| +0x08 | +0xA0 | CResource* | model | Type 8 resource ("instance"). Created in `UpdateModel`. Sent with opcode 126 in `UpdateGeometryModel`. Its handle goes into the model group |
| +0x10 | +0xA8 | CResource* | mesh | Type 0xA resource. Created in `UpdateModel`. Receives the BeginCommand/AppendCommandData stream for the part's geometry |
| +0x18 | +0xB0 | CBaseObject* | (unnamed) | Released in `ReleaseResources`; not created in this file. OpenDWM: `pSnapshotImage`, a transition snapshot's cached image until its snapshot command (see "Transition snapshots") |
| +0x20 | +0xB8 | CResource* | srcA | Type 0x1F (`GetBrush` output `a3`). Receives the viewbox rect (opcode 21) in `UpdateViewBoxRect` |
| +0x28 | +0xC0 | CResource* | srcB | Type 0x20 (`GetBrush` output `a6`). Receives the viewbox size clamp (opcode 22) |
| +0x30 | +0xC8 | BYTE | valid | Part has non-empty size (`UpdateModel3D`) |

## Flags (`m_flags` at +0x28)
Observed bits (names are guesses from use; the enum is `SWRUsage::FlagsEnum`):

| Bit | Used in | Meaning (observed) |
|-----|---------|--------------------|
| 0x01 | `Initialize`, `UpdateAlpha` | Owned-window child SWR: create `m_pRootVisual` up front (`EnsureOwnedWindowVisual`). `UpdateAlpha` applies opacity to the root visual when set (and no 0x08) |
| 0x02 | `OnRepresentationUpdated` | Call the listener's vslot +0x10 when the representation changes |
| 0x04 | `GetBrush`, `OnMarginsOrSizeUpdated` | Margins path: the brush source is `top+0x228` instead of `top+0xF0`; size uses the frame-margin computation |
| 0x08 | `UpdateAlpha`, `OnRepresentationUpdated`, `OnMarginsOrSizeUpdated` | Opacity goes through the resource (`m_pOpacityRes`) instead of the visual; a change marks the model dirty (`0x2`) |
| 0x10 | `UpdateModel3DGroup` | Include the shared ambient light resource in the model group |
| 0x20 | `OnRepresentationUpdated` | Ideal-representation variant (passed to `CWindowData::GetIdealWindowRepresentation`) |
| 0x40 | `UpdateModel` | 3D mode: parts are 3D meshes (command 0x2E8) instead of 2D quads (command 0x88) |
| 0x80 | `OnMarginsOrSizeUpdated` | Negative-inset rect variant (uses `wd+0x2AC..0x2B8` to inset the destination rect) |
| 0x100 | `OnMarginsOrSizeUpdated` | Use `CDesktopManager::AdjustDesktopWindowSize` for the size |

## Vtable
`CBaseObject` vtable (0x7FF72FE3830) slot 0 is `CSecondaryWindowRepresentation::`vector deleting destructor'` (0x7FF72FACDEC). Its other slots are the `CBaseObject` defaults.

Listener vtable (0x7FF72FE37F0) slot 0 is `CSecondaryWindowRepresentation::OnSWRInvalidated` (0x7FF72FC4668), so a child SWR can call `OnSWRInvalidated` on its parent through `parent+0x10`.

## Methods

### Lifecycle

#### `CSecondaryWindowRepresentation::CSecondaryWindowRepresentation()` — 0x7FF72FAD7F8
1. `CBaseObject::CBaseObject(this)`; vptr = CBaseObject vtable.
2. Listener vptr at +0x10.
3. `+0x38 = 0` (wd), `+0x40 = 0` (kind).
4. `DynArrayImpl<0>` at +0x70 (empty).
5. `m_opacity (+0x1D0) = 1.0`, `m_sourceAlpha (+0x1D8) = 1.0`.

#### `static HRESULT CSecondaryWindowRepresentation::Create(TMILFlagsEnum<SWRUsage::FlagsEnum> flags, ISecondaryWindowRepresentationChangedListener *listener, CWindowData *wd, CSecondaryWindowRepresentation **out)` — 0x7FF72FAD8B0
1. `obj = HeapAlloc(480)`; construct. On allocation failure: `E_OUTOFMEMORY` (error `0x58`).
2. `Initialize(obj, flags, listener, wd)`; on failure error `0x5A`.
3. On success `*out = obj` and ownership moves to the caller; otherwise release `obj`.

Callers seen: `CTopLevelWindow3D` (flags `184` = 0xB8, listener `this+0xE0`, wd `this+0x108`), `CThumbnailVisual` (line 596), `Flip3DWindow` (line 54), and this class itself for owned children (flags `1`, listener `this + 0x10`).

#### `HRESULT CSecondaryWindowRepresentation::Initialize(flags, listener, wd)` — 0x7FF72FAD948
1. `+0x28 = flags`; `+0x20 = wd`; `+0x90 = listener`.
2. If `flags & 1`: `EnsureOwnedWindowVisual()` first (error `0x7A`, return on failure).
3. `CWindowData::AddSecondaryWindowRepresentationToPrimary(wd, this)` (error `0x7D`). This runs for both owned and non-owned children.
4. `OnRepresentationUpdated()` (error `0x84`).

#### `virtual CSecondaryWindowRepresentation::~CSecondaryWindowRepresentation()` — 0x7FF72FACE2C
1. vptrs reset.
2. `ReleaseAllResources()`.
3. Release `+0x1B0`, `+0x1B8`, `+0x1C8`.
4. `RemoveOwnedWindowRepresentation(i)` for all children (from last to first).
5. `CWindowData::RemoveSecondaryWindowRepresentation(wd, this)`.
6. Release `+0x30` (root visual).
7. Destroy `m_ownedSWRs` (+0x70). `~CBaseObject`.

### Representation and geometry

#### `void CSecondaryWindowRepresentation::OnRepresentationUpdated()` — 0x7FF72FAD4F4
Called when the primary window or the representation kind changes.
1. `flags = +0x28`; `old = m_rep (+0x38..+0x47)` (copied before the call); `CWindowData::GetIdealWindowRepresentation(wd, (flags & 0x20) != 0, &m_rep)` writes the new `{wd, kind}`.
2. If `m_rep` changed (`wd` or `kind`): `ReleaseAllResources()`; `CWindowData::ChangeSecondaryWindowRepresentation(wd, this, &old)` (error `0x15A`); `OnSourceConstantAlphaUpdated()` (error `0x15B`); `changed = true`.
3. `v7 = CWindowData::IsSimpleClientArea(GetRepresentationWindowData(m_rep)) && m_pRootVisual == NULL`; then `m_useGdiClientBrush (+0x1C0) = v7`.
4. If `!changed`: if the previous `m_useGdiClientBrush` and `v7` are both 0, return (no dirty flags, no `OnMarginsOrSizeUpdated`). Otherwise release `+0x178` (the GDI client-area brush cache) if set. If `changed`, skip the release (step 2's `ReleaseAllResources` already did it) and continue. The "previous" value is loaded into `r10b` at 0x7FF72FAD554, before the two calls, and survives them (LTCG).
5. If `flags & 0x08`: `SetDirtyFlags(0x2)`.
6. If `flags & 0x02`: call listener vslot +0x10 with `this` (`CThumbnailVisual::OnRootVisualChanged`-style notification).
7. `SetDirtyFlags(0x4)`.
8. `CVisual::PropagateDirtyChildren(rwd->+0x120)` (the representation's top-level visual).
9. `OnMarginsOrSizeUpdated()`.

#### `void CSecondaryWindowRepresentation::OnMarginsOrSizeUpdated()` — 0x7FF72FAD648
Recomputes `m_sourceSize`, `m_margins` and `m_sourceRect` from the representation window and notifies the listener if anything changed.
1. `rwd = GetRepresentationWindowData(m_rep)`; `top = rwd+0x120`; if none, return.
2. Size selection:
   - if flag `0x100` is clear and `CDesktopManager::AdjustDesktopWindowSize(rwd->hwnd, &adj)` succeeds: `size = (adj.right-adj.left, adj.bottom-adj.top)` (clamped at 0) and `margins = &s_zeroRect (unk_7FF72FE4368)`;
   - otherwise `size = (rwd->rect.right - rwd->rect.left, rwd->rect.bottom - rwd->rect.top)` (clamped), and then:
     - if flag `0x04`: if `m_pRootVisual` exists, `margins = rwd+0x40`; else `size = rwd+0x9C..+0xA8` minus `rwd+0xCC..+0xD8` (frame margins);
     - else if flag `0x80` is clear: `margins = rwd+0x28C` (RECT);
     - else (flag `0x80` set): `margins = rwd+0x28C` minus the insets `rwd+0x2AC`, `+0x2B0`, `+0x2B4`, `+0x2B8`.
3. If `size` (`+0x48`), the 16-byte `margins` block (`+0x50`), or `rwd+0x27C` (copied to `+0x60`) differ from the stored values:
   - store all three (`+0x48`, `+0x50`, `+0x60`);
   - notify the listener: vslot +0x08 (`OnSizeChanged`);
   - if flag `0x08`: `SetDirtyFlags(0x2)`.
   (All three sources are MARGINS; see the field table.)

#### `void CSecondaryWindowRepresentation::OnWindowOffsetUpdated()` — 0x7FF72FC40B0
For each child SWR `c`: `c.m_pRootVisual->SetOffset(GetOffsetToOwner(c.wd, &tmp))`. Then, if `m_pRootVisual` exists: `SetOffset(root, GetOffsetToOwner(m_pWindowData, &tmp))`, and if `root+0x50` (its dirty word) is nonzero, `SetDirtyFlags(0x8)`. This is how a child's thumbnail follows its owner.

#### `void CSecondaryWindowRepresentation::OnSourceConstantAlphaUpdated()` — 0x7FF72FADA44
`a = wd_rep->+0xF0 (BYTE) / 255.0`. If `|(float)(a - m_sourceAlpha) / div| >= eps` (where `div = ms_opacityGlassSheet` when `m_sourceAlpha == 0`, else `m_sourceAlpha`): `m_sourceAlpha = a`; `SetDirtyFlags(0x10)`. Returns 0.

#### `HRESULT CSecondaryWindowRepresentation::SetOpacity(double a)` — 0x7FF72FAC5B8
Same tolerance pattern: `if |(float)(a - m_opacity)/div| >= eps { m_opacity = a; SetDirtyFlags(0x10) }`. Returns 0.

#### `HRESULT CSecondaryWindowRepresentation::UpdateAlpha()` — 0x7FF72FABB90
- If flag `0x08` (+0x28 byte bit 3): `Send(m_pOpacityRes (+0x1C8), {DWORD 18, DWORD 0, double m_sourceAlpha * m_opacity}, 16)` (error `0x2F7`).
- Else if flag `0x01` and `m_pRootVisual`: `CVisual::SetOpacity(m_pRootVisual, m_sourceAlpha * m_opacity)`.

#### `HRESULT CSecondaryWindowRepresentation::SetTransform3D(const D2DMatrix &m)` — 0x7FF72FABC10
If `m_pMatrixRes (+0x1B8)`: `Send(+0x1B8, {DWORD 130 (0x82), DWORD 0, D2DMatrix m (64 bytes)}, 72)` (error `0x317`). Returns 0 if the resource is absent.

#### `HRESULT CSecondaryWindowRepresentation::GetModel3D(CResource **out)` — 0x7FF72FAC7A8
If `m_pModel3DGroup (+0x1B0)` is null: create type 5 (`+0x1B0`, error `0x32C`), type 0x10 (`+0x1B8`, error `0x32D`), type 0x1C (`+0x1C8`, error `0x32E`) on the MIL channel, then `SetDirtyFlags(0x2)` and `SetDirtyFlags(0x10)`. Return `+0x1B0` with `AddRef`.

#### `void CSecondaryWindowRepresentation::SetDirtyFlags(DWORD f)` — 0x7FF72FAB558
If `(f & m_dirty) != f`: `m_dirty |= f`; call the listener's vslot 0 (`OnSWRInvalidated`) with `this`. So dirtiness propagates up to the owner, and the owner validates children when its own `0x1` is set.

#### `RECT CSecondaryWindowRepresentation::GetRelativeWindowRect() const` — 0x7FF72FAB620
Returns the window's client area relative to its frame:
```
left   = m_margins.cxLeft   (+0x50)
top    = m_margins.cyTop    (+0x58)
right  = m_sourceSize.cx (+0x48) - m_margins.cxRight  (+0x54)
bottom = m_sourceSize.cy (+0x4C) - m_margins.cyBottom (+0x5C)
```

#### `CResource *CSecondaryWindowRepresentation::GetChannel()` — 0x7FF72FAE0F4
Returns `CDesktopManager::s_pDesktopManagerInstance->+0x20` (the MIL channel).

#### `GetSourceOffset() const` — 0x7FF72FD99C8
Returns `POINT{rwd.left (+0x30), rwd.top (+0x34)}` of the representation window.

#### `THUMBNAIL_TYPE CSecondaryWindowRepresentation::GetThumbnailType() const` — 0x7FF72FD99F4
Switch on `m_rep.kind`:
- kind 1 → 0.
- kind 2 → 1.
- kind 3 → look at `wdRep->+0x138` object's DWORD +0x10: 1 → 3; 2 → 4; anything else → 2.
- default → 2.
(The return type is `enum THUMBNAIL_TYPE` (mangled name); its enumerator names are not public. `/src` names them by meaning: 0 live, 1 snapshot, 2 icon, 3 iconic bitmap pending, 4 iconic bitmap.) The only caller is `CWindowList::QueryThumbnailType` (the `MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE` request), which returns it to the client.

### Part construction and brushes

#### `HRESULT CSecondaryWindowRepresentation::EnsureBrush(int part)` — 0x7FF72FAE108
- If `part == 4 && m_useGdiClientBrush`: `CWindowData::CreateOrUpdateGDIClientAreaBrush(rwd, m_pOpacityRes (+0x1C8), &m_gdiBrush (+0x178))` (error `0x467`).
- Otherwise, if `PartRec[part].brush` is null: `GetBrush(stretch = 1, &rec.srcA, NULL, a5, &rec.srcB, &rec.brush)` (error `0x472`), where `a5 = &m_pOpacityRes` only if `m_pOpacityRes` is already set, else NULL (the pseudocode masks the pointer with the value's nonzero-ness).

#### `HRESULT CSecondaryWindowRepresentation::GetBrush(MilStretch stretch, CResource **a3, CResource **a4, CResource **a5, CResource **a6, CResource **a7)` — 0x7FF72FADC70
Creates or reuses the brush chain for one part. Output parameters (each optional, each `AddRef`'d on output):
- `a3`: type 0x1F resource (created if the input is null; error `0x374`/`0x37E`).
- `a4`: type 0x1F (second slot; error `0x37E`).
- `a5`: type 0x1C (`m_pOpacityRes`) (error `0x388`).
- `a6`: type 0x20 (error `0x392`).
- Always creates a temporary type 0x25 `v41` (a `CachedVisualImage`, i.e. a cached image of the source visual; error `0x396`) and sends `{DWORD 131 (0x83) = CachedVisualImage update, 80 bytes}` (0x54 total) with the source visual's resource handle. Source visual = `m_pRootVisual` if set, else `top+0x228` (flag `0x04`) or `top+0xF0`. Error `0x3C2`.
- Creates a type 52 `CCachedVisualImageBrushResource` (`v42`, error `0x3C5`) and sends `{DWORD 141 (0x8D), 0x90 bytes}` (error `0x3F5`) with: stretch (`a2`), handles of `a3`, `a4`, `a5`, `a6` resources, and four doubles of 1.0 and 0.0 depending on which inputs are present.
- Outputs: `*a7 = brush (v30)`. `*a3..*a6` as above.
- Ownership: all outputs are `AddRef`'d; temporaries released at the end.

#### `HRESULT CSecondaryWindowRepresentation::ReleaseResources(int part)` — 0x7FF72FAB4B4
Releases the six pointer fields of `PartRec[part]` (+0x00, +0x08, +0x10, +0x18, +0x20, +0x28) and clears `valid` (+0x30). `ReleaseAllResources()` (0x7FF72FAB480) calls this for parts 0..4.

#### `HRESULT CSecondaryWindowRepresentation::UpdateModel3D()` — 0x7FF72FAE1E0
If `m_pModel3DGroup` and `rwd+0x120` both exist:
1. Pick the inner margins: `in = m_margins` (`+0x50`) normally, or `+0x60` (a copy of the TLW's glass margins `m_marGlass`, `TLW+0x27C`) if `m_useGdiClientBrush`.
2. Build the nine-grid edges (confirmed; the pseudocode was right) from the size `W = +0x48`, `H = +0x4C`, the outer margins `out = m_margins` and `in`:
   ```c
   int xs[4] = { out.cxLeft, in.cxLeft, W - in.cxRight,  W - out.cxRight  };
   int ys[4] = { out.cyTop,  in.cyTop,  H - in.cyBottom, H - out.cyBottom };
   ```
   Without the GDI brush, `in == out`, so parts 0..3 have zero width or height (released) and part 4 covers the whole window inside the outside margins. With the GDI brush, parts 0..3 are the frame band between the outside and glass margins, and part 4 is the glass-inset client area filled from the GDI client brush.
3. For each part `i = 0..4` with grid indices (see the table below), call `GetNineGridRect<int, MilPointAndSizeL>` to get the part rectangle `r`:
   - `valid = (r.cx > 0 && r.cy > 0)`; store in `PartRec[i].valid`;
   - if valid: `UpdatePart(i, r)` (error `0x2AE`); else `ReleaseResources(i)`;
   - if `valid` changed for any part: `UpdateModel3DGroup()` (error `0x2C1`).

Nine-grid index table (4 indices per part: x-start, x-end, y-start, y-end; grid is 3 x 3 with 4 edges per axis):

| Part | Name | x range | y range |
|------|------|---------|---------|
| 0 | top strip | 0..3 | 0..1 |
| 1 | left strip | 0..1 | 1..2 |
| 2 | right strip | 2..3 | 1..2 |
| 3 | bottom strip | 0..3 | 2..3 |
| 4 | client area | 1..2 | 1..2 |

#### `HRESULT CSecondaryWindowRepresentation::UpdatePart(int part, const MilPointAndSizeL &r)` — 0x7FF72FAE3BC
`EnsureBrush(part)` (error `0x44B`), then `UpdateModel(part, r)` (error `0x44D`), then `UpdateViewBoxRect(part, r)` (error `0x44F`).

#### `HRESULT CSecondaryWindowRepresentation::UpdateViewBoxRect(int part, const MilPointAndSizeL &r)` — 0x7FF72FAE440
1. If `PartRec[part].srcA` (+0x20) exists: `Send(srcA, {DWORD 21 (0x15), 4 pad bytes, double r.x, double r.y, double r.cx, double r.cy}, 40)` (error `0x5C7`).
   (The pseudocode stores x at offset 8 and y/cx/cy as doubles; the layout is 4 + 4 pad + 4 doubles = 40 bytes.)
2. If `PartRec[part].srcB` (+0x28) exists: `w = min(r.cx, desk.+0x48)`, `h = min(r.cy, desk.+0x4C)`, but only if `desk.+0x40` is non-null (otherwise both are 0). `Send(srcB, {DWORD 22 (0x16), pad, double w, double h}, 24)` (error `0x5D0`).

#### `HRESULT CSecondaryWindowRepresentation::UpdateModel(int part, const MilPointAndSizeL &r)` — 0x7FF72FAE598
- Creates the mesh resource `PartRec[part].mesh` (type 0xA; error `0x48A`) if absent, and the instance resource `PartRec[part].model` (type 8; trace id 1428) if absent.
- Converts the part rectangle to UV space of the relative window rect (`GetRelativeWindowRect`):
  - `u0 = (r.x - rel.left) / W`, `v0 = (r.y - rel.top) / H`, `u1 = u0 + r.cx / W`, `v1 = v0 + r.cy / H` (with `W`, `H` the relative rect width and height, as floats).
- If flag `0x40` is clear (2D): `BeginCommand(mesh, header {opcode 127, data sizes 48, 64, 24}, 24, 0x88)`, `AppendCommandData` ×3 (the float UV quad block, a 64-byte block of doubles (1.0 defaults), and a 24-byte block of ints), `EndCommand`. Errors `1415`, `1417`-`1420`.
- If flag `0x40` is set (3D): the same stream with command `0x2E8` and four blocks of sizes 216, 288, 168, 72. The 288-byte block holds 36 doubles (vertex data, NDC-like with `2.0/W`, `2.0/H` scales and `0.5` texel offsets); the 168-byte block is an index table (42 DWORDs with values 1-14); the 72-byte block is parameters. Errors `1359`-`1365`.
- Then `UpdateGeometryModel(part)` (error `1434`).

#### `HRESULT CSecondaryWindowRepresentation::UpdateGeometryModel(int part)` — 0x7FF72FAE934
`Send(PartRec[part].model (+0x08), {DWORD 126 (0x7E), DWORD 0, DWORD 0, DWORD mesh.handle, DWORD brush.handle}, 20)` (error `0x5B1`). Here `mesh.handle = mesh resource +24`, `brush.handle = PartRec[part].brush +24` (0 if null).

#### `HRESULT CSecondaryWindowRepresentation::UpdateModel3DGroup()` — 0x7FF72FAEA10
Builds the list of instance handles:
1. `DynArrayImpl<0>` with an inline buffer of 6 DWORDs.
2. If flag `0x10`: `CDesktopManager::GetSharedAmbientLight(&amb)` (error `0x428`), append `amb->+24` (DWORD handle) (error `0xBB` on array growth).
3. For each part `i = 0..4`: if `PartRec[i].model` (+0x08) is non-null, append its handle `+24`.
4. `SendWithData(m_pModel3DGroup, {DWORD 124 (0x7C), DWORD 0, DWORD m_pMatrixRes.handle, DWORD 4*count}, 16, list, 4*count)` (error `0x43A`).
5. Release the ambient light, destroy the list.

### Owned windows

#### `HRESULT CSecondaryWindowRepresentation::OnEligibleOwnedWindowAddedOrRemoved(CWindowData *child, bool added)` — 0x7FF72FA6274
- `added == false`: find the child whose `+0x20 == child`, `RemoveOwnedWindowRepresentation(index)`.
- `added == true`: `c = Create(flags = 1, listener = this + 0x10, child)` (error `0x1E5`); append `c` to `m_ownedSWRs` (error `0xBB`/`0xB0`); `AddRef(c)`; `EnsureOwnedWindowVisual()` (error `490`); `CVisual::AddChild(m_pRootVisual, c->+0x30, 1)` (error `493`); release `c`.

#### `void CSecondaryWindowRepresentation::RemoveOwnedWindowRepresentation(unsigned int index)` — 0x7FF72FC43A8
1. `c = m_ownedSWRs[index]`; `CVisual::RemoveChild(m_pRootVisual, c->+0x30)` if both exist.
2. Remove the entry from the list (shift down; count--; error `0x17D` if out of range).
3. `Release(c)`. If the list is now empty: release `m_pRootVisual` and null it.

#### `HRESULT CSecondaryWindowRepresentation::EnsureOwnedWindowVisual()` — 0x7FF72FC4830
If `m_pRootVisual` is null: `CVisual::Create(GetChannel(), &m_pRootVisual)` (error `0x94`); `SetDirtyFlags(0x4)`; `SetDirtyFlags(0x10)`; `OnWindowOffsetUpdated()`.

#### `HRESULT CSecondaryWindowRepresentation::UpdateOwnedWindowVisualTreeRootVisual()` — 0x7FF72FC46E0
This is the mirror step. `rwd = GetRepresentationWindowData(m_rep)`; `top = rwd+0x120`; if present:
1. `instr = CDrawVisualTreeInstruction::Create(top->+0xF0 (the primary's visual root), &instr)` (error `0xBA`).
2. `ClearInstructions(m_pRootVisual)`; `AddInstruction(m_pRootVisual, instr)` (error `0xBE`).

So the representation's visual root contains one `CDrawVisualTreeInstruction` that re-draws the primary's visual tree. The primary's tree is not copied.

#### `void CSecondaryWindowRepresentation::OnSWRInvalidated(const CSecondaryWindowRepresentation *child)` — 0x7FF72FC4668 (listener vslot 0)
Called on the listener subobject (`this` is the parent's `+0x10`). Calls `SetDirtyFlags(1)` on the owning SWR (`this - 16`), so the parent re-validates children.

### Validation

#### `HRESULT CSecondaryWindowRepresentation::Validate()` — 0x7FF72FAB58C
Strict order:
1. If `m_dirty & 0x4`: if `m_pRootVisual`: `UpdateOwnedWindowVisualTreeRootVisual()` (error `0x232`). Clear `0x4`.
2. If `m_dirty & 0x2`: `UpdateModel3D()` (error `0x23A`). Clear `0x2`.
3. If `m_dirty & 0x10`: `UpdateAlpha()` (error `0x241`). Clear `0x10`.
4. If `m_pRootVisual`: `CVisual::RenderRecursive(root)` (error `0x24A`). Clear `0x8` (also when the root is null).
5. If `m_dirty & 0x1`: for each child `c`: `c->Validate()` (error `0x256`); on all success clear `0x1`.

`ISecondaryWindowRepresentationChangedListener` callbacks are not called from Validate.

### Misc

#### `HRESULT CSecondaryWindowRepresentation::OnSizeChanged/OnRootVisualChanged` (not in this file)
These are listener-side (`CThumbnailVisual`, `CTopLevelWindow3D`, `Flip3DWindow`). This class calls them only through the listener vtable (slots +0x08 and +0x10).

## Constants, strings, registry values, messages
- Brush and resource type codes: 5 (Model3DGroup), 8 (GeometryModel3D), 0xA (MeshGeometry3D), 0x10 (MatrixTransform3D), 0x1C (double, opacity), 0x1F (rect value) and 0x20 (size value) for the view sources, 0x25 (CachedVisualImage), 52 (ImageBrush, `CCachedVisualImageBrushResource`). Names from dwmcore (see `udwm.md` §5).
- Payload opcodes (`CResource::Send` first DWORD): 18 (0x12, opacity), 21 (0x15, viewbox rect), 22 (0x16, viewbox size), 103 (0x67, `CachedVisualImage` freeze), 124 (0x7C, Model3DGroup update with handle list), 126 (0x7E, GeometryModel3D update), 130 (0x82, MatrixTransform3D update), 131 (0x83, CachedVisualImage update), 141 (0x8D, image brush). Stream header opcode 127 (0x7F) for the mesh command stream, command ids `0x88` (2D) and `0x2E8` (3D).
- Trace ids and error annotations are the pseudocode's numbers (decimal and hex mixed, as in the source).
- `0.5` (`0x3FE0000000000000`) used as a texel offset in the 3D vertex data; `2.0` used as `2.0 / W`, `2.0 / H` (NDC scale).
- `1.0`, `0.0`; `1.1920929e-6` tolerance (see `CTimelineBase.md`).
- `unk_7FF72FE4368`: 16-byte constant used as the default margins in `OnMarginsOrSizeUpdated`: all zero, i.e. `MARGINS{0,0,0,0}` (read from the DLL's bytes).
- `ms_opacityGlassSheet` (float, `.rdata` 0x7FF72FE2888) = 1.0f, used as a divisor when the stored value is 0.
- `CDesktopManager` fields: `+0x20` channel, `+0x40`/`+0x48`/`+0x4C` (texture size limits; `+0x40` gates the viewbox clamp), `+0x280` desktop bounds.

## Relationships
- Created by `CTopLevelWindow3D`, `CThumbnailVisual`, `Flip3DWindow`, and by itself (owned children).
- Owned by its creator (`CThumbnailVisual`, `Flip3DWindow`, or `CTopLevelWindow3D`), registered with the primary `CWindowData` (`AddSecondaryWindowRepresentationToPrimary` / `RemoveSecondaryWindowRepresentation`) and with the listener.
- Reads `CWindowData` (`GetIdealWindowRepresentation`, `GetRepresentationWindowData`, `IsSimpleClientArea`, `GetOffsetToOwner`, `ChangeSecondaryWindowRepresentation`, `CreateOrUpdateGDIClientAreaBrush`), `CTopLevelWindow` (`+0x120`, `+0xF0`, `+0x228`), `CDesktopManager` (`GetSharedAmbientLight`, `AdjustDesktopWindowSize`, channel).
- Uses `CVisual` (`AddChild`, `RemoveChild`, `AddInstruction`, `ClearInstructions`, `RenderRecursive`, `SetOffset`, `SetOpacity`, `PropagateDirtyChildren`), `CDrawVisualTreeInstruction`, `CDrawGeometryInstruction`-style resources, `CCachedVisualImageBrushResource`, `CResource::Create/Send/SendWithData/BeginCommand/AppendCommandData/EndCommand`.
- Interacts with `CLivePreview` only indirectly (through `CWindowData` and the thumbnail visuals).

## Transition snapshots (OpenDWM, PORT10)
A representation of a snapshot the transition scheduler took for an exit (`IsTransitionSnapshot`: type
`WindowRepresentationSnapshot`, `WDT_SNAPSHOT` on the window) draws the window as it was when the snapshot was taken.
`EnsureBrush` keeps the part's new cached image in `+0x18` (`GetBrush`'s optional `ppImage`), and `UpdatePart`, once
`UpdateViewBoxRect` has sent the part's rectangle and size, sends OpenDWM's `MilCmdCachedVisualImageSnapshot` (`0x4F4F`,
8 bytes) to it and releases it. dwmcore renders the image as it processes the command and keeps it
(`CMilCachedVisualImageDuce::ProcessSnapshot`).

The images are made at the tag, not when the window hides: the scheduler has the 3D window build its representation
as soon as it takes the snapshot (`CTopLevelWindow3D::PrepareTransitionSnapshot`). The tag's message is processed, the
scene rendered and the channel committed before the next message (dwmredir `DwmRedirectionManagerDispatchMessage`), and
the clone's DirectComposition views come on dwmredir's channel, committed before udwm's. dwmcore then processes that
batch in the kernel's order, before the application's later batches (`../../dwmcore/docs/CCrossThreadComposition.md`,
"The kernel's order"): so the image shows the application's content as it was at the tag. Why: the Action Center
empties its tree within a frame of its close's tag (2026-12-11, `../../docs/win10-plan.md` §6). A live image slid out
without content; so did one rendered at the hold, and one rendered at the tag but processed after the application's
batches of the same frame. 10240 renders its `CTransitionWindowSnapshot`'s image at once in the same way
(`_EnsureCVIResource` 0x1800112F8, command 0x9A, dwmcore `CCachedVisualImage::Snapshot`). A thumbnail's representation
(`CThumbnailVisual`) of such a snapshot stays live. Windows 7 takes no transition snapshots.

## Layer 6 findings (re-implementation, `src/CSecondaryWindowRepresentation.cpp`)
These correct the tables above where they differ.
- **Part record names.** `+0x00` brush (for part 4 with `m_fGdiClientBrush` this slot, `+0x178`, holds the GDI
  client-area brush: there is no separate "GDI brush" field); `+0x08` GeometryModel3D; `+0x10` MeshGeometry3D;
  `+0x18` released but never created (OpenDWM: `pSnapshotImage`); `+0x20` **source rect** (rect resource: the part of the window the cached
  image shows, `UpdateViewBoxRect` opcode 21); `+0x28` **render size** (size resource, opcode 22, clamped to the
  max texture size).
- **`+0x60` is `m_marGlass`**, a copy of the representation window's `CTopLevelWindow::m_marGlass` (`TLW+0x27C`),
  compared and stored by `OnMarginsOrSizeUpdated` together with the size and the outside margins.
- **Flags** (`SWRUsage::FlagsEnum`, names in `/src`): 0x01 OwnedWindow, 0x02 NotifyRootVisual, 0x04
  ClientAreaOnly (DWM_TNP_SOURCECLIENTAREAONLY), 0x08 **Model3D** (drawn through `GetModel3D`: a change marks the
  parts dirty and the opacity goes to `m_pOpacity`), 0x10 AmbientLight, 0x20 ForceLive (the `fForceLive` of
  `GetIdealWindowRepresentation`), 0x40 Mesh3D (feathered meshes), 0x80 WithoutShadow (outside margins minus the
  frame's shadow sizes `TLW+0x2AC`), 0x100 NoDesktopResize. Users: CTopLevelWindow3D 0xB8, Flip3DWindow 0x48,
  CThumbnailVisual 0x2 (| 0x120 for a same-process registration, | 0x4 client-area-only).
- **`GetBrush(stretch, ppSourceRect, ppDestRect, ppOpacity, ppRenderSize, ppBrush)`.** Two commands:
  - `MILCMD_CACHEDVISUALIMAGE` (131, 0x54 bytes; field names guessed, dwmcore `CMilCachedVisualImageDuce`):
    `+0x08` MilPointAndSizeD ViewBox ((0,0,1,1) without a source-rect resource), `+0x28` MilSizeD RenderSize (0),
    `+0x38` hViewBoxAnimations (source rect), `+0x3C` hRenderSizeAnimations (render size), `+0x40` hVisual,
    `+0x44` ViewBoxUnits (1 relative without a source rect, else 0), `+0x48..+0x53` zero. The visual is the SWR's
    root visual, else the representation window's `m_pNCParent` (ClientAreaOnly) or `m_pContentVisual`.
  - `MILCMD_IMAGEBRUSH` (141): Opacity 1, hOpacityAnimations = opacity, Viewport (0,0,1,1) relative unless a
    dest-rect resource (then hViewportAnimations, units 0), Viewbox (0,0,1,1) relative, Stretch = the argument,
    TileMode / AlignmentX / AlignmentY 0, hImageSource = the cached image (released after the send; the brush
    keeps it alive in dwmcore).
- **`UpdateModel` mesh command** (opcode 127 `MILCMD_MESHGEOMETRY3D`, header `{127, h, cbPositions,
  cbTextureCoordinates, cbTriangleIndices, cbBlendColors}`; the four arrays are dwmcore's
  `CMILMesh3D` positions (MilPoint3F), texture coordinates (MilPoint2D doubles), indices and per-vertex ARGB blend
  colours). Positions are in units of the window inside its margins (0..1).
  - 2D: four positions `(u0,v1) (u0,v0) (u1,v0) (u1,v1)`, texture `(0,1) (0,0) (1,0) (1,1)`, indices
    `0 1 2 2 3 0`, no colours (48 + 64 + 24 bytes).
  - 3D (`Mesh3D`, resolved from the asm 0x7FF72FCAB7C): a 4 x 4 grid `xs = {u0-fl, u0, u1, u1+fr}`,
    `ys = {v0-ft, v0, v1, v1+fb}` with 2-pixel feathers `fl = 2/W` unless the right part, `fr = 2/W` unless the left
    part, `ft = 2/H` for the top and client parts, `fb = 2/H` for the bottom and client parts; vertices 16 and 17
    repeat vertex 0. Texture coordinates are pixels: 0.5 or cx-0.5 / cy-0.5 per column/row, vertex 16 = (0,0),
    vertex 17 = (cx,cy) (texture bounds only). Blend colour 0xFFFFFFFF on the four inner vertices (5, 6, 9, 10), 0
    elsewhere: the border fades out. Indices (14 triangles): `1 5 4, 5 1 2, 2 6 5, 7 6 2, 8 4 5, 5 9 8, 9 5 6,
    6 10 9, 10 6 7, 7 11 10, 9 13 8, 13 9 10, 10 14 13, 10 11 14`.
- Other command layouts: GeometryModel3D (126) `{h, hTransform 0, hGeometry, hBrush}`; Model3DGroup (124)
  `{h, hTransform, cbChildren}` + handles; MatrixTransform3D (130) `{h, D2DMatrix}`.
- `SetOpacity` / `OnSourceConstantAlphaUpdated` divide the difference by the **stored** value (1 when it is 0).
- **Bug §16.16** (fixed in `/src`, in `CWindowData::RemoveSecondaryWindowRepresentation`): an SWR whose
  `Initialize` fails before its first `OnRepresentationUpdated` still has `m_rep = {NULL, 0}`; the destructor's
  removal dereferences it.
- Host tests: `tests/ThumbnailTests.cpp` (`CSecondaryWindowRepresentation_Model3D`, `_OwnedWindows`, and through the
  thumbnail and 3D tests). On the Windows 7 VM thumbnails drawn through the SWR match the original pixel for pixel.

## Re-implementation notes
- The mirror is a reference, not a copy. The root visual's only content is `CDrawVisualTreeInstruction(top->+0xF0)` (or the variant chosen in `GetBrush` by flag `0x04`). Reproduce the instruction and the brush source resource IDs, and the SWR will mirror the window without any bitmap copy.
- Keep the five-part layout and the `PartRec` stride (56 bytes starting at +0x98) because `UpdateModel3DGroup` and the destructor walk the array directly.
- Dirty propagation: `SetDirtyFlags` calls the listener synchronously, and the listener's `OnSWRInvalidated` sets the parent's `0x1`. Validation must run children after the parent's own flags (order in the Validate table).
- `OnMarginsOrSizeUpdated` only notifies the listener and marks `0x2` when the stored values change; reproduce the change detection (all four RECT/SIZE fields are compared), or the owner re-renders every frame.
- The viewbox size clamp uses `CDesktopManager` texture-limit fields; if the `+0x40` pointer is null the clamp is zero. Keep this, it effectively hides the thumbnail when no GPU limit is known.

## Open questions
None open.

Resolved:
- ~~`UpdateModel3D` edge formula~~ resolved: the pseudocode is correct once `v4` is read as the inner-margins pointer (see the method). `+0x60` holds glass margins, not a source rect.
- ~~`UpdateModel`'s vertex math for 3D mode~~ resolved from the asm, see "Layer 6 findings".
- ~~`OnRepresentationUpdated` `v10`~~ resolved: `v10` = the old `m_useGdiClientBrush`, held in `r10b` across the calls (see step 4).
- ~~`Initialize` branch structure~~ confirmed: `if (flags & 1) EnsureOwnedWindowVisual()` (failure returns, trace 0x7A); then **always** `AddSecondaryWindowRepresentationToPrimary(m_pWindowData, this)` (0x7D) and `OnRepresentationUpdated()` (0x84).
- ~~`GetModel3D` slot~~ confirmed (asm 0x7FF72FAEE24): the type-0x1C resource goes into `+0x1C8` (`r8` is set before the `GetChannel` call and survives it). The other two creations go into `+0x1B0` and `+0x1B8`.
- ~~`THUMBNAIL_TYPE` names~~ resolved as far as the binary allows: the enum's name comes from the mangled `?GetThumbnailType@…@@QEBA?AW4THUMBNAIL_TYPE@@XZ`, and the values follow from the representation (0 live, 1 snapshot, 2 icon or none, 3 iconic waiting for the bitmap, 4 iconic bitmap). The enumerators are not named in any symbol or public header, so `/src` uses descriptive names.
- ~~Margins layout mismatch~~ resolved: no mismatch. The sources are `TLW+0x28C` (`m_marOutside`, MARGINS, see `CTopLevelWindow.md`; the code reads it from the TLW at `wd+0x120`, not from `wd`), `wd+0x40` (MARGINS-ordered client insets, see `CWindowData.md`) and an all-zero block. `RECT` was only Hex-Rays' guessed type for the 16-byte local.
- ~~Readers of `m_dirty` bit `0x8`~~ resolved: there are none. The asm never tests the bit (`Validate` tests 0x4, 0x2, 0x10 and 0x1 only, 0x7FF72FAB5A0..0x7FF72FAB5F1) and clears it unconditionally after rendering the root visual. Its only effect comes through `SetDirtyFlags` (0x7FF72FAB558), which notifies the listener (`+0x90`, vtable slot 0) whenever a bit that was clear gets set; so `OnWindowOffsetUpdated` and `OnMarginsOrSizeUpdated` set 0x8 to get the owner re-validated once.
- ~~`GetSourceOffset` return convention~~ resolved (asm 0x7FF72FD99C8): it's a member function returning a struct, so it uses a hidden return pointer (`rdx` → `r9`), not `eax:edx`. It writes `{rwd->+0x30, rwd->+0x34}` (window rect left, top) and returns that pointer. Declaring `POINT GetSourceOffset() const` reproduces it.
- ~~`unk_7FF72FE4368` default margins~~ resolved: all zero.

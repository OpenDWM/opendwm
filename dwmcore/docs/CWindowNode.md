# CWindowNode

**Base:** `CMilVisual` (primary, +0x00..+0xE8 in the original, +0x00..+0x188 in ours; see `CMilVisual.md`) · **Implements:** `IGraphNode` (secondary at +0x20, same table as CMilVisual; the PDB name `CWindowNode::vftable{for IGraphNode}` is the folded name) · **Size:** 0x2C8 bytes (712) (factory type 0x13, `AllocClear(712)`, `CResourceFactory.md`; ctor 0x7FF4E0E1C60, dtor 0x7FF4E0F1020)
**Source:** export/classes/CWindowNode.c (67 functions) plus nested `CWindowNode::PendingDxUpdate` and `CWindowNode::TokenToUpdateListRecord` (sections below). Related: `CWindowManager.md` (sprite and node registry, group 3), `CDxAccumulationContext` (group 2/4), `CFlipChain.md`, `CDxFlipModelSurface.md`, `CMilGdiSpriteBitmap` (not in this group), `CPresentHistory` (group 2), `CMilVisual.md`.

## Purpose
`CWindowNode` is the server-side node that shows **one redirected top-level window** (or the client area of one) inside the composition tree. udwm creates one for each window it cannot draw itself (the window content comes from `dwmredir`: a GDI sprite, a DX flip-model surface, or a flip chain produced by the application's Direct3D/DXGI swap chain). The node:
- is a visual, so it sits in the visual tree and has offset, opacity, clip, transform, colour transform and render data like any `CMilVisual` (its own content is the render data that udwm draws on top, e.g. the frame decorations of the client area);
- holds the **current content** and a **set of candidates**: a GDI sprite bitmap (`CMilGdiSpriteBitmap`, the GDI redirection surface, +0x1A8), up to two logical surface images (+0x1D0, +0x1D8), a DX flip chain (+0x238) with a last-known-good copy (+0x240), and a list of DX flip-model surfaces (+0x250, +0x258);
- keeps the DX present/update bookkeeping: pending DX updates per present-history token (RTL table at +0x160), a DX accumulation context (+0x280), and the DX clip (+0x248);
- registers itself with the composition's `CWindowManager` (`comp+0xC0`), which maps the sprite key (+0x118) to nodes and tracks the hosting node.

Life cycle: created by `CResourceFactory::Create` (refcount 1, owned by the handle table). `MILCMD_WINDOWNODE_CREATE` (opcode 43) sets the keys and registers with the window manager; `DETACH` (44) unregisters; the handle release destroys it (dtor). The node's content changes are driven by the window-node commands (43-64, below), mostly by udwm (`CTopLevelWindow`, `CClientArea`) and dwmredir.

Threads: the composition (render) thread. Commands arrive on the channel; the DX completion path (`ProcessPresentHistoryToken`) runs on the same thread from the frame code.

## Field layout
Inherited (`CMilVisual`, +0x00..+0xE7): `CMilSlaveResource` base (+0x00..+0x1F), IGraphNode vptr (+0x20), comp (+0x28), schedule record (+0x30), bounds (+0x38), flags (+0x48/+0x49), render options (+0x4C), colour-transform/transform/clip resources (+0x58/+0x60/+0x68), opacity (+0x70), render data (+0x78), parent (+0x80), children (+0x88), offset (+0x90), Z (+0x98), dirty-rect pointer (+0xA0), render params (+0xA8), visual groups (+0xC8).

Own fields (byte offsets; "udwm" names come from `CWindowData`/`CTopLevelWindow` in the udwm sources). **The offsets
below and in the method sections are the original's.** Ours are 0xA0 higher (sizeof 0x400, with OpenDWM's fields at
the end, below): `CMilVisual` ends with OpenDWM's state (`CMilVisual.md`, +0xE8..+0x188), and `src/CWindowNode.h`
asserts our offsets.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0xE8 | `DynArrayImpl<0>` (0x20 B) | m_localDirtyRects | local dirty rectangles (`MilRectF`, 16 B each): data +0xE8, cap +0xFC, count +0x100. Filled by `AddLocalDirtyRect`; collapses into one union rectangle once it holds 8 entries. |
| +0x108 | `DWORD` | m_dirtyUnionValid | set when the union has been used (`NotifyDirtySurface` clears it) (guess) |
| +0x10C | `BYTE` | m_dirtyUnionMode | 1 = the dirty region is the union (`this[29][0]`), not the list |
| +0x110 | `QWORD` | m_hostKey | from `CREATE` payload +16. `1` = this node is the hosting node (`CWindowManager::SetHostingWindowNode`). Cleared by `DETACH`. |
| +0x118 | `QWORD` | m_spriteKey | GDI sprite key (`CREATE` +8, `UPDATESPRITEHANDLE`); the window manager maps it to this node (`CWindowManager::UpdateSpriteNode`). |
| +0x120 | `CComposition*` | m_pComposition | comp; `comp+0xC0` = `CWindowManager`, `comp+0xF8` = `CPresentHistory` |
| +0x128 | `CWindowRenderTarget*` | m_pWindowRT | off-screen target for the node (`CWindowRenderTarget::SetOffset`/`SetClip`); created by the DX path (not in this class) |
| +0x130 | `MilRectF`-like (4 × int, RECT) | m_rcWindow | `SETBOUNDS` +8 (udwm `rcWindow`) |
| +0x140 | 4 × int | m_rcClient | `SETBOUNDS` +24 (udwm `rcClient`) |
| +0x150 | 4 × int | m_rcContent | `SETBOUNDS` +40 (udwm `rcContent`); the size of this rectangle decides whether the content is re-laid |
| +0x160 | `RTL_GENERIC_TABLE` (0x48 B) | m_tokenTable | `CWindowNode::TokenToUpdateListRecord` records, keyed by the present token DWORD (`CPresentHistory::TokenToWindowRecord` comparison). Elements 48 bytes (see nested section). |
| +0x1A8 | `CMilGdiSpriteBitmap*` | m_pSpriteImage | current GDI sprite (`SETSPRITEIMAGE` / `SetSpriteImage`). `CMilGdiSpriteBitmap::AddWindowNode` links back. |
| +0x1B0 | `DynArrayImpl<0>` (0x20 B) | m_spriteImages | list of the sprite images this node has been linked with (8-byte pointers; count +0x1C8) (guess: the set of sprites for which `SetSpriteImage` added a back-reference) |
| +0x1D0 | `CMilGdiSpriteBitmap*` | m_pLogicalSurfaceA | logical surface image slot A (`SETLOGICALSURFACEIMAGE`, `SetLogicalSurfaceImage`) |
| +0x1D8 | `CMilGdiSpriteBitmap*` | m_pLogicalSurfaceB | slot B (the two slots are the ones `CopyCompositorOwnedResources` copies, see below) |
| +0x1E0 | `CMilPathGeometryDuce*` | m_pSpriteClip | sprite clip (`SETSPRITECLIP`; must be a type-46 path geometry). Registered as a notifier. |
| +0x1EC | `CColorKey` (0x20 B) | m_colorKey | colour key from `SETSOURCEMODIFICATIONS` (`Convert_MilColorB_sRGB_To_MilColorF_scRGB` for the two colours) |
| +0x20C | 4 × int (`MARGINS`) | m_alphaMargins | `SETALPHAMARGINS` payload (cxLeft, cxRight, cyTop, cyBottom); must be ≥ 0 |
| +0x21C | `DWORD` | m_sourceModFlags | `SETSOURCEMODIFICATIONS` +8 (`MilSourceModification` flags; bit1 = colour key present) |
| +0x220 | `DWORD` | m_sourceModExtra0 | `SETSOURCEMODIFICATIONS` +12 |
| +0x224 | `DWORD` | m_sourceModExtra1 | `SETSOURCEMODIFICATIONS` +16 |
| +0x228 | 4 × int (`MARGINS`) | m_maxClipMargins | `SETMAXIMIZEDCLIPMARGINS` payload |
| +0x238 | `CFlipChain*` | m_pDxImage | current DX image (flip chain) (`SETDXIMAGE`) |
| +0x240 | `CFlipChain*` | m_pDxImagePrev | last-known-good DX image, kept while the new one is not ready (`SetDxImage` moves the old image here when `DisplayBufferReady`) |
| +0x248 | `CMilGeometryDuce*` | m_pDxClip | DX clip geometry (`SETDXCLIP`, type 43) |
| +0x250 | `CDxFlipModelSurface*` | m_pDxFlipSurface | current DX flip-model surface (`SetDxFlipModelSurface`) |
| +0x258 | `DynArrayImpl<0>` (0x20 B) | m_dxFlipSurfaces | every flip-model surface still referenced by this node (`CDxFlipModelSurface*`, 8 B each; count +0x270). Entries are removed by `DiscardOutdatedDxFlipModelSurfaces` / `ProcessReadyDxFlipModelSurfaces`. |
| +0x27C | `BYTE` | m_composeOnce | `SETCOMPOSEONCE` (payload != 0) |
| +0x27F | `BYTE` | m_protectContent | `PROTECTCONTENT` (payload != 0). When set, `RenderContent` paints black instead of the content. |
| +0x280 | `CDxAccumulationContext*` | m_pDxAccum | DX accumulation context (created by `CDxAccumulationContext::Create` on demand) |
| +0x288 | `DWORD` | m_createFlags | `CREATE` payload +24 |
| +0x28C | `BYTE` | m_dxAlpha | `SETDXALPHA` payload != 0 |
| +0x298 | `BYTE` | m_dxDirty | set to 1 by SETDXCLIP / SETDXIMAGE / SETDXALPHA / NOTIFYDXIMMEDIATEUPDATE / SetDxFlipModelSurface (`this+664`); tells the render path that the DX state changed |
| +0x299 | `BYTE` | m_copiedFromClone | set to 1 by `CopyCompositorOwnedResources` (the node was cloned) |
| +0x278 | `DWORD` | m_presentToken | present-history token HighPart, written by `NOTIFYDXUPDATE` (`this[158]`); used by `CleanUpPendingUpdates` to skip the current token |
| +0x2A0 | (end of mapped fields) | | sizeof is 0x2C8; fields +0x2A0..+0x2C7 are not mapped (open question 1) |

Notes: the offsets above come from the pseudocode as `this[N]` (QWORD index, `N*8`), `*((_DWORD*)this+N)` (`N*4`) and `this + N` (byte). Several slots are used in both 16-byte and 8-byte views (for example `this[19]` is `+0x130`, `this[21]` is `+0x150`).

## Vtable
Primary vtable `CWindowNode::vftable{for CMilSlaveResource}` (name only; the slot list is the `CMilVisual` primary table with CWindowNode overrides). Overridden virtuals used by the renderer (per `CMilVisual` slots): `GetContentBounds` (+0x80, `CWindowNode::GetContentBounds`, 0x7FF4E0D99DC), `CollectOcclusion` (+0x88, 0x7FF4E0B7D98), `RenderContent` (+0x90, 0x7FF4E0BED74), `CollectAdditionalDirtyRegion` (+0x98, 0x7FF4E0B97D0), `IsOfType` (+0x30, 0x7FF4E0D7248: type 19 (0x13)), `OnChanged` (+0x40, inherited from CMilVisual), `IsRenderForCapture`, `SetZ` (0x7FF4E0B7900). Exact slot list not re-verified (open question 2).

IGraphNode (+0x20): inherited from CMilVisual (`GetChildrenCount`, `GetChildAt`, `EnterNode`, `LeaveNode`, `CanEnterNode`).

## Methods

### Lifecycle

#### 0x7FF4E0E1C60 `CWindowNode(CComposition *comp)`
`CMilVisual::CMilVisual(this, comp)`; primary vptr; IGraphNode vptr at +0x20; `DynArrayImpl<0>` at +0xE8 (empty); `RtlInitializeGenericTable(+0x160, CompareTableData, AllocTableData, FreeTableData, NULL)` (the generic table of token records); `DynArrayImpl<0>` at +0x1B0; `CColorKey::CColorKey` at +0x1EC; `DynArrayImpl<0>` at +0x258; `+0x120 = comp`; `comp->AddRef()`-style call through the composition's vtable slot 0 (the pseudocode `(**a2)(a2)`; see open question 3).

#### 0x7FF4E0F1020 `~CWindowNode()`
Releases the sprite/logical/DX references and unregisters all notifiers; calls `CleanUpPendingUpdates(true)`; frees the token table and the DynArrays; `~CMilVisual`. (Not analysed line by line; see open question 4.)

#### 0x7FF4E0F0E2C `CleanUpPendingUpdates(bool force)`
Enumerates the token table (`RtlEnumerateGenericTableWithoutSplaying`). For each record (unless `!force` and the record's token equals the node's `m_hostKey` (+0x9E… i.e. `this[158]` DWORD) or the owning DX context's token): `CPresentHistory::UnregisterForDxUpdates(comp+248, record.token)`, `record.obj->Release()` (vt+0x10), `TokenToUpdateListRecord::ClearUpdates(record)`, `~DynArrayImpl<1>(record+0x10)`, and `RtlDeleteElementGenericTable`.

#### 0x7FF4E0DB3D0 `WindowManagerAddRemove(bool add)` (private)
Registers or unregisters the node with the composition's window manager (`comp+0xC0`):
- `add == 0` (detach): `CWindowManager::RemoveWindowNode(wm, this)`; if `m_hostKey == 1`: `CWindowManager::SetHostingWindowNode(wm, NULL)`.
- `add != 0` (create): `hr = CWindowManager::AddWindowNode(wm, this)` (failure → line 1489); if `m_hostKey == 1`: `SetHostingWindowNode(wm, this)`.
- Then, if `m_spriteKey != 0`: `hr = CWindowManager::UpdateSpriteNode(wm, comp, m_spriteKey, add ? this : NULL)` (failure → line 1531).

#### 0x7FF4E0E1BD4 `ProcessCreate(handles, cmd)` (opcode 43, 28 bytes)
Fails with `0x88980403` (line 126) if `comp+0x198` (DWORD, `*(comp+408)`) equals 1 (the composition is in a state that refuses new nodes). Else: `+0x118 = cmd+8` (sprite key), `+0x110 = cmd+16` (host key), `+0x288 = cmd+24` (DWORD), then `WindowManagerAddRemove(this, 1)` (failure → line 133).

#### 0x7FF4E0F0E88 `Detach()` / 0x7FF4E0F0F10 `ProcessDetach(handles, cmd)` (opcode 44, 8 bytes)
`WindowManagerAddRemove(this, 0)`; on failure `DoStackCapture(hr, 0xFCB)`; on success `m_hostKey = 0`. `ProcessDetach` is a thunk to `Detach`.

### Bounds and offset

#### 0x7FF4E0E0E00 `ProcessSetBounds(handles, cmd)` (opcode 46, 56 bytes)
Payload: `rcWindow` at cmd+8 (16 B, → +0x130), `rcClient` at cmd+24 (→ +0x140), `rcContent` at cmd+40 (→ +0x150). Behaviour:
1. `oldW = old rcContent.right - left`, `oldH` similarly; `newW = max(0, cmd.rcContent.right - left)`, `newH` similarly.
2. If `oldW != newW || oldH != newH`: set the size-changed byte (+0x298 = 1) and `PropagateFlags(this, 1, 1, 0)`; `v9 = (+0x1A8 sprite != NULL)`.
3. If the rcContent origin moved relative to rcWindow (`old.left - old_rcWindow.left != new.left - new_rcWindow.left`, same for top): set `v9 = v10 = v11 = 1`.
4. If `+0x128` (window RT) is set: `CWindowRenderTarget::SetOffset(rt, cmd.rcClient.left - cmd.rcContent.left, cmd.rcClient.top - cmd.rcContent.top)`. (Note the operands are the payload fields at +24 and +40.)
5. Copy the three rectangles into +0x130/+0x140/+0x150.
6. If `v11` and `+0x1E0` (sprite clip) is set and `+0x1A8` (sprite) is set: `CMilGdiSpriteBitmap::NotifyDirty(sprite, handles, 2, NULL)` (failure → line 1122).
7. If `v9`: if the sprite exists, `CDxAccumulationContext::ProcessGdiUpdate(this, v10)` (line 1133); else if `+0x280` (accumulation) exists, `UpdateDxClipShape(ctx, v10)` (line 1139).

### Sprite (GDI redirection) path

#### 0x7FF4E0E0D00 `SetSpriteImage(CMilGdiSpriteBitmap *s)` (private) / 0x7FF4E0E0DC0 `ProcessSetSpriteImage(handles, cmd)` (opcode 50, 12 bytes)
`cmd+8` is a `CMilGdiSpriteBitmap` handle (type 56 = 0x38; missing → `0x88980403`, line 1560). `SetSpriteImage(s)`: the old sprite (+0x1A8) is removed from its back-list (`this` is taken out of the `CMilGdiSpriteBitmap`'s window-node list at `sprite+600`, count at `sprite+624`) and unregistered; the node's sprite-list (+0x1B0) is also updated (entries removed for the old sprite). For a non-null new sprite: add `this` to the sprite's list (`DynArrayImpl<0>::AddMultipleAndSet`), set the sprite's `+0x9C` (DWORD index 39, unknown meaning) to 2 on the path through the old list (see code), `RegisterNotifier(this, s)` (failure → line 1564), `+0x1A8 = s`, `m_dxDirty = 1`, `PropagateFlags(this, 1, 1, 0)`, `CleanUpPendingUpdates(false)`. Exact sprite-side fields are owned by `CMilGdiSpriteBitmap` (not in this group).

#### 0x7FF4E0F0F68 `ProcessUpdateSpriteHandle(handles, cmd)` (opcode 48, 16 bytes)
`cmd+8` is the new 64-bit sprite key. If it differs from `+0x118`: if the old key is non-zero, `CWindowManager::UpdateSpriteNode(wm, comp, oldKey, NULL)` (failure → line 157); store the new key; if non-zero, `UpdateSpriteNode(wm, comp, newKey, this)` (failure → line 166).

#### 0x7FF4E0E08D0 `ProcessSetSpriteClip(handles, cmd)` (opcode 53, 16 bytes)
`cmd+12` = a geometry handle (type 43; missing → `0x88980403`, line 1900). It must answer `IsOfType(46)` (path geometry; otherwise `E_INVALIDARG` line 1911). Registers it as notifier (failure line 1918), unregisters the old clip (+0x1E0), stores the new one; then (line not traced) it updates the dependent state and calls `PropagateFlags`. A first clip that follows the window asks the current sprite image for the visible region (`NotifyDirty` 2); ours asks the pending images that have a token too (`dwmcore.md` §16.42).

#### 0x7FF4E14D04C `ProcessSetLogicalSurfaceImage(handles, cmd)` (opcode 52, 12 bytes)
`cmd+8` = sprite handle (type 56; missing → `0x88980403`, line 1827/1833 errors). `SetLogicalSurfaceImage(this, s)`: if `s` is neither slot A nor B: `RegisterNotifier(this, s)` (failure → line 1827), `s->AddWindowNode(this)`, `s->+0x9C = 2`, `s->RegisterForSignaling()` (failure → line 1833), ETW event `GDISPRITE_ASSOCIATION` when enabled, then the old slot's back-list removal (`CMilGdiSpriteBitmap` list at `old+600`). Slot assignment follows the code path (A/B selection, not fully traced).

#### 0x7FF4E14D484 `RenderBlackImage(CDrawingContext *)` (private)
Draws a black rectangle covering the node's content (used when the content is protected; `PROTECTCONTENT`).

### DX flip chain and DX flip-model surfaces

#### 0x7FF4E0E0C70 `ProcessSetDxImage(handles, cmd)` (opcode 51, 12 bytes)
`cmd+8` = flip chain handle (type 55 = 0x37 `CFlipChain`; missing → `0x88980403`). Calls `SetDxImage(this, chain)`.

#### 0x7FF4E0E0CC0 `SetDxImage(CFlipChain *chain)`
If `chain == m_pDxImage` nothing happens. Otherwise:
1. Let `old = m_pDxImage` (+0x238). If `old != NULL` and `CFlipChain::DisplayBufferReady(old)` and the old chain's `vt+0x88` query (`IsBusy`-type, returns 0 when free; not named) is false: unregister `m_pDxImagePrev` (+0x240), set +0x240 = old (keep the old chain as the last-known-good image). Else: unregister `old`.
2. `m_pDxImage = NULL`; `hr = RegisterNotifier(this, chain)` (failure → `DoStackCapture(hr, 0x6E1)`, return).
3. Success: `m_pDxImage = chain`, `m_dxDirty = 1`, `PropagateFlags(this, 1, 1, 0)`, `CleanUpPendingUpdates(false)`.

#### 0x7FF4E0E0B90 `ProcessSetDxClip(handles, cmd)` (opcode 54, 12 bytes)
`cmd+8` = geometry (type 43; missing → `0x88980403`, line 1972). If changed: `RegisterNotifier` (failure → line 1978), unregister old, store at +0x248, `m_dxDirty = 1`, `PropagateFlags(this, 1, 1, 0)`. Then if the window RT (+0x128) exists: `CWindowRenderTarget::SetClip(rt, clip)` (failure → line 1997).

#### 0x7FF4E111ABC `ProcessSetDxFlipModelSurface(handles, cmd)` (opcode 62, payload 12 bytes per dwmcore.md §19)
`cmd+8` = `CDxFlipModelSurface` handle (type 57 = 0x39; missing → `0x88980403`, line not traced). Calls `SetDxFlipModelSurface`.

#### 0x7FF4E111220 `SetDxFlipModelSurface(CDxFlipModelSurface *s)`
If `s != NULL && s != m_pDxFlipSurface (+0x250)`:
1. `DiscardOutdatedDxFlipModelSurfaces()` if needed.
2. `RegisterNotifier(this, s)` (failure → line 0x55/0xB0 path).
3. Append `s` to the node's list (+0x258; `AddMultipleAndSet`, overflow `0xB0`/`0xBB` lines) and append `this` to `s`'s back-list (`s+0x108`, count `s+0x120`, `AddMultipleAndSet` at `s+0x108`).
4. `m_pDxFlipSurface = s` (the current surface).
5. `PropagateFlags`-style dirty marks (`m_dxDirty = 1`) on success.
Not fully traced (open question 6).

#### 0x7FF4E111360 `DiscardOutdatedDxFlipModelSurfaces()`
Calls `ProcessReadyDxFlipModelSurfaces(this, NULL)`; then, from the end of the list, removes surfaces whose `CDxFlipModelSurface::CheckForNoPendingUpdates` is true (and whose back-list entry for this node is removed, `UnRegisterNotifierInternal`), keeping the newest one. Compacts the list (+0x258) and decrements the count.

#### 0x7FF4E0D9B3C `ProcessReadyDxFlipModelSurfaces(CDxFlipModelSurface **out)`
Takes the newest surface from the list (`*out = list[count-1]`, when `out != NULL`) and removes every older surface from the list (unregistering this node from each one), keeping only the newest entry. `out == NULL` clears the list except for the newest. Called by the frame code and by `DiscardOutdated`.

#### 0x7FF4E111ABC / 0x7FF4E113930 `ProcessNotifyDxUpdate(handles, cmd)` (opcode 49, 64 bytes)
Payload (from `cmd`): `cmd+8` = flip chain handle (type 55; if non-zero and missing → error line 1xx); `cmd+12` QWORD (→ PendingDxUpdate `a3`); `cmd+20` QWORD (`a2`, LUID-like); `cmd+28` QWORD (`a4`, the token/present id, whose LowPart is the token key and HighPart the sequence); `cmd+40..+56` a rectangle (clipped to the node with `ClipToNode`); `cmd+56` DWORD (`a6`); `cmd+60` DWORD (flags, bits 0x20/0x40 used as in `ProcessNotifyDxImmediateUpdate`). Steps:
1. Clip the rectangle to the node (`ClipToNode`).
2. If there is no accumulation context (+0x280) and (no flip chain, or its `+861` flag is 0): `CDxAccumulationContext::Create(this, &+0x280)` (failure → error line). If it exists: `UpdateDxClipShape(ctx, v10)`.
3. If the flip chain is non-null: `CFlipChain::UpdatePending(chain, token, cmd.+56)` and the token record is created: look up the token in the RTL table (`RtlLookupElementGenericTable`), insert a new `TokenToUpdateListRecord` (48 bytes) if absent (`RtlInsertElementGenericTable`), then append a `PendingDxUpdate` (88 bytes, constructed in place from the command fields) to the record's list (`AddMultipleAndSet` at record+0x10, element 0x58; overflow lines 0xB0/0xBB/0x21A/0x21E).
4. `+0x278 (DWORD, this[158]) = HighPart` (the current present token) and, when `m_dxAccum` and the token record exist, `CPresentHistory::RegisterForDxUpdates(comp+248, this, token)` (returns a flag `v9`); a failed registration is ignored (no error path).
5. Flags: `PropagateFlags(this, 1, 1, 0)` when the accumulation context needed a redraw.
This is the producer side of the DX present-history bookkeeping: each DX update waits on a token until the flip chain reports it complete (see `ProcessPresentHistoryToken`).

#### 0x7FF4E113480 `PendingDxUpdate::PendingDxUpdate(...)` and friends
See the nested section "CWindowNode::PendingDxUpdate".

#### 0x7FF4E113C78 `ProcessPresentHistoryToken(ULARGE_INTEGER token, bool *notifyOut, bool *flushOut)`
Called when a DX present token completes (from `CPresentHistory`/`CFlipChain`). Looks up the token record (RTL table by the token's LowPart, `*out = 0`), validates the sequence number against the records (`v12`, `v13` offsets; error `-2147024809` (E_INVALIDARG) with line 0x214 on mismatch), then for the matching `PendingDxUpdate` entries: if the record's flip chain is not ready (`CFlipChain::ProcessPresentHistoryToken(record.chain)`), adds a local dirty rect (`AddLocalDirtyRect`) for each pending update's rectangle, `CDxAccumulationContext::ValidateContent(ctx)`, `PendingDxUpdate::ReleaseResponses`, sets `*notifyOut = 1`. Finally `PropagateFlags(this, 0, changed, 1)` when something changed. ETW event `FLIPCHAIN_Complete` when enabled.

#### 0x7FF4E14CD48 `ProcessFlushDxUpdates(handles, cmd)` (opcode 45, 8 bytes) / 0x7FF4E14CE9C `FlushPresentHistoryTokens()`
`FlushPresentHistoryTokens` enumerates the token table: for each record with pending updates: `CFlipChain::ProcessPresentHistoryToken(record.chain)`, `ReleaseResponses` for each pending update, `ShrinkToSize(record+0x10, 0x58)`, `CPresentHistory::UnregisterForDxUpdates(comp+248, record.token)`, `RtlDeleteElementGenericTable`. Then `CDxAccumulationContext::ValidateContent(ctx)` if present. Returns 0.

#### 0x7FF4E14CB30 `ProcessNotifyDxImmediateUpdate(handles, cmd)` (opcode 64, 60 bytes)
Same shape as `NOTIFYDXUPDATE` but without a token: rectangle at cmd+40 (clipped), flip chain at cmd+8 (type 55); flags at cmd+36 (bit 0x20 → `ValidateContent`, bit 0x40 → skip creating the accumulation context). If the flip chain is null: `m_dxDirty = 1`. `PropagateFlags(this, 1, 1, 0)`. If the chain exists: `CFlipChain::UpdatePending(chain, cmd.+28 as token, 0)` and `CFlipChain::ProcessPresentHistoryToken(chain)`. Logs via ETW when enabled.

#### 0x7FF4E11519C `ProcessSetDxAlpha(handles, cmd)` (opcode 61, 12 bytes)
`m_dxAlpha (+0x28C) = (cmd+8 != 0)` (only if it changes), `m_dxDirty = 1`, `PropagateFlags(this, 1, 1, 0)`.

#### 0x7FF4E14D388 `ProcessProtectContent(handles, cmd)` (opcode 63, 12 bytes)
`+0x27F = (cmd+8 != 0)`. No propagation.

#### 0x7FF4E14CD60 `ProcessAddDirtyRegion(handles, cmd, data, cbData)` (opcode 47, variable: 12 + 16·n bytes)
`n = cmd+8` (DWORD). Requires `cbData == 16·n` (else `0x88980403`/line). Steps: `ProcessGdiUpdate(this, 0)` (dx accumulation) (error → line 0x...); if the sprite exists: `CMilGdiSpriteBitmap::AddDirtyRect(sprite, rects[i])` for each rectangle; for each rect `ClipToNode(rect)` and `AddLocalDirtyRect` (if non-empty). Then `PropagateFlags(this, 0, 0, 1)`; if `+0x27C` (compose once) is set, clear `+0x27D`.

#### 0x7FF4E14C99C `NotifyDirtySurface2(tagRECT const *rects, UINT n, bool, bool *changed)` and 0x7FF4E0B52B8 `NotifyDirtySurface(rects, n, a4, a5)`
Clear the local dirty list (+0x100 = 0), the union flag (+0x108 = 0, +0x10C = 0) and compose-once (+0x27D = 0); `ProcessGdiUpdate(this, 0)`; for each rectangle: clip to node and `AddLocalDirtyRect`; `PropagateFlags(this, a5, 0, 1)`.

#### 0x7FF4E0B4A00 `AddLocalDirtyRect(MilRectF &r)`
Converts `r` to client space (`OffsetToClient`, adds the node offset) and appends it to the local list (+0xE8); the first 8 rects are kept individually, the 9th collapses them into their union (`TMilRect::Union`) at `this[29][0]` and sets +0x10C = 1. The list grows with `AddMultipleAndSet` (element 16 B). Overflow → `DoStackCapture(hr, 0xB0 / 0xBB)`. Sets `m_dirtyUnionMode` on union.

#### 0x7FF4E0B4B00 `OffsetToClient(const MilRectF &in, MilRectF &out)`
`out = in + (dx, dy)` where dx/dy come from `m_rcClient.left/top` (the node's client origin, `(float)(int)(…)`).
#### 0x7FF4E0B4CA0 `ClipToNode(const RECT &clip, MilRectF &out)` (returns TRUE when non-empty)
`IntersectRect(&rc, &clip, &node_rect)` where the node rect is `rcWindow`-based (the node bounds); converts to floats in `out`; returns non-zero when `left < right && top < bottom`.

### Ordering and per-token state (TokenToUpdateListRecord)
See nested section below.

### Composition and rendering

#### 0x7FF4E11C480 `SubmitComposeTopContent(const CMILMatrix &)`
Builds the composition for the top content of the node (the window content on top of the desktop) and submits it with the node's transform (not fully traced).

#### 0x7FF4E0BED74 `RenderContent(CDrawingContext *ctx)` (visual slot +0x90)
Chooses the content source in this order (each through `RenderImage`):
1. If `m_protectContent` (+0x27F) or the node is not visible-for-capture: `RenderBlackImage` (protected content). Otherwise continue.
2. If the GDI sprite (+0x1A8) exists and `!m_composeOnce` (+0x27C): `GetSpriteClipShape` (the sprite clip path or the node bounds) then `RenderImage(sprite, colourKey = +0x1EC, margins = +0x20C, sourceMods = +0x21C)`; if the sprite's `+452 & 0x10` bit is set, `FRAME_TIME_INFO::AddTokenForRenderContent` (ETW/frame-timing token).
3. If the DX chain (+0x238) exists and its display buffer is ready: `RenderImage(chain, …)` with `IsDxShapeExclusionNeeded` and `GetDxClipShape` (the DX clip). Else if the last-known-good chain (+0x240) exists: `GetLastKnownGoodDxClipShape` and `RenderImage(prev, …)`, releasing the prev image if the render fails.
4. If the current DX flip-model surface (+0x250) exists: `RenderImage(surface, …)` then `CDxFlipModelSurface::AddTokenForRenderContent`.
5. If the logical surface B (+0x1D8) or A (+0x1D0) exists: `RenderImage` with `margins = +0x20C`.
6. Finally `CMilVisual::RenderContent(this, ctx)` (the node's own render data: decorations drawn over the window content).
Sprite and DX paths use `CDrawingContext::PushRenderOptions` / `PopRenderOptions` when the content must be scaled to the node rect (the content and node rect sizes differ).

#### 0x7FF4E0BDF2C `RenderImage(CDrawingContext *ctx, CMilImageSource *src, CShapeBase *clip, flags, CColorKey *key, MARGINS *margins, …)` (private)
`ctx->vt+0x78` (`ApplyRenderState`); `GetRenderBounds(this, src, clip, …)` (error → line 0x..); `CDrawingContext::GetBitmapSource(ctx, src, &bitmap, &valid)`; if not valid return. Then draws the bitmap (or the source image) with the colour key / margins / source modifications (`DrawImage`, `DrawBitmap`, `DrawNineGrid`-like paths selected by `margins`) using `IsDxShapeExclusionNeeded` to decide exclusions. Detailed branches not traced.

#### 0x7FF4E0D99DC `GetContentBounds(CContentBounder *, MilRectF *out, bool *flag)`
`CMilVisual::GetContentBounds(this, …)` first (the render data bounds); then extends with the sprite/DX content (`+0x1A8`, `+0x238` …) and the node's margins; if `+0x27C` or `+0x27D` or the node is protected, the bounds are restricted to `rcContent`. Not fully traced.

#### 0x7FF4E0B7D98 `CollectOcclusion(COcclusionContext *ctx)` (visual slot +0x88)
Adds the node's occlusion (its opaque region) to the context via `CollectOcclusionHelper` / `CollectOcclusionHelperEx` (0x7FF4E0B7FF0 / 0x7FF4E0B7F70) for the sprite/DX content, then `CMilVisual::CollectOcclusion(ctx)` for the node's own render data.

#### 0x7FF4E0B97D0 `CollectAdditionalDirtyRegion(CDirtyRegion2*, matrix, interp, clip)` (visual slot +0x98)
Adds the node's local dirty rectangles (+0xE8 list, or the union) transformed by `matrix` to the dirty region (`CDirtyRegion2::Add`), then `CMilVisual::CollectAdditionalDirtyRegion`.

#### 0x7FF4E0B7760 `GetRenderBounds(...)`, 0x7FF4E0B7830 `GetSpriteClipShape(CMilGeometryDuce **)`, 0x7FF4E10EE10 `GetDxClipShape()`, 0x7FF4E14D3A0 `GetLastKnownGoodDxClipShape(CShape *)`, 0x7FF4E0D9BB0 `UpdateSpriteClipShape()`, 0x7FF4E0F5E5C `GetLatestValidSpriteImage()`, 0x7FF4E0B78A0 `IntersectWithMaximizedClip(MilRectF &)`, 0x7FF4E0BAFC8 `HasProtectedContent()`, 0x7FF4E0BB014 `GetAlphaMarginsRects(bool, MARGINS*, MilRectF &, MilRectF &)`, 0x7FF4E0BB0D0 `IsDxShapeExclusionNeeded()`, 0x7FF4E14D720 `GetShapeBounds(CShapeBase*, MilRectF*, bool*)`
Helpers for the content paths above (clip shapes, margin rectangles, max-clip intersection). Not traced in detail (open question 7).

#### 0x7FF4E0F5EE4 `NotifyDirtyClip(handles, HRGN)`, 0x7FF4E0F60CC `UpdateGeometryFromRegionData(handles, RGNDATA*, CMilPathGeometryDuce*)`, 0x7FF4E0F5BE4 `PathGeometryDataFromRegionData(RGNDATA*, void **, UINT *)`
Convert a GDI region into a path geometry for the sprite clip (`MILCMD_PATHGEOMETRY` payload). Not traced in detail.

#### 0x7FF4E0B7900 `SetZ(int z)`: `CMilVisual::SetZ`-like store with `PropagateFlags`. Not traced.

### Handlers without extra state (flags only)

#### 0x7FF4E0E0980 `ProcessSetSourceModifications(handles, cmd)` (opcode 55, 20 bytes)
Payload: `+8` flags (`MilSourceModification`; bit1 = colour key), `+12` colour A (`MilColorB` sRGB → `Convert_MilColorB_sRGB_To_MilColorF_scRGB` into `m_colorKey.low`), `+16` colour B (→ `m_colorKey.high`). If bit1 of `+8` is clear, the colour key is reset to `CColorKey()`. Stores flags at +0x21C..+0x224 (three DWORDs). If the key changed or the flags changed: `PropagateFlags(this, 0, 1, 0)`. Returns 0.

#### 0x7FF4E0E0AAC `ProcessSetAlphaMargins(handles, cmd)` (opcode 56, 24 bytes)
Four ints at cmd+8..+20 (all ≥ 0; else `E_INVALIDARG`, line 0x80E). If they differ from `+0x20C`: store (`MARGINS`, 16 B) and `PropagateFlags(this, 0, 1, 0)`.

#### 0x7FF4E116FDC `ProcessSetMaximizedClipMargins(handles, cmd)` (opcode 59, 24 bytes)
`MARGINS` at cmd+8 → `+0x228` if changed; `PropagateFlags(this, 1, 1, 0)`. Returns 0.

#### 0x7FF4E10230C `ProcessSetComposeOnce(handles, cmd)` (opcode 57, 12 bytes)
`+0x27C = (cmd+8 != 0)`. Returns 0.

#### 0x7FF4E116354 `ProcessCopyCompositorOwnedResources(handles, cmd)` (opcode 58, 12 bytes)
`cmd+8` = a window node handle (type 19 = this class; missing → `0x88980403`). Copies the source node's compositor-owned state into this node: sprite image (`SetSpriteImage(this, src.+0x1A8)`), sprite list entries (`src.+0x1B0`, count `src.+0x1C8`), logical surfaces (`SetLogicalSurfaceImage` for A and B), DX images (`SetDxImage` for +0x238 and +0x240), DX flip-model surfaces (`SetDxFlipModelSurface` for each of `src.+0x258`), copy `src.+0x28C` (dx alpha) and `src.+0x27F` (protect), copy the DX accumulation clip (`CDxAccumulationContext::CopyDxClipShape`, creating the context if needed), sets `this+0x299 = 1`, `NotifyOnChanged(this, 0)`. The sprite clip (+0x1E0) of the source is also copied when present (the path-geometry update sequence in the pseudocode). Errors use lines in the 0x... range (not all traced).

#### 0x7FF4E116FDC / 0x7FF4E10F0F4 `ProcessNotifyVisRgnUpdate(handles, cmd)` (opcode 60, 8 bytes)
If the DX accumulation context exists: `UpdateDxClipShape(ctx, 1)` (failure → line 0x8D4).

#### 0x7FF4E11C480 / others: see above.

## Constants
- Command opcodes (decimal, dispatcher case characters in `CComposition.c`): 43 CREATE (28 B), 44 DETACH (8), 45 FLUSHDXUPDATES (8), 46 SETBOUNDS (56), 47 ADDDIRTYREGION (12+16n), 48 UPDATESPRITEHANDLE (16), 49 NOTIFYDXUPDATE (64), 50 SETSPRITEIMAGE (12), 51 SETDXIMAGE (12), 52 SETLOGICALSURFACEIMAGE (12), 53 SETSPRITECLIP (16), 54 SETDXCLIP (12), 55 SETSOURCEMODIFICATIONS (20), 56 SETALPHAMARGINS (24), 57 SETCOMPOSEONCE (12), 58 COPYCOMPOSITOROWNEDRESOURCES (12), 59 SETMAXIMIZEDCLIPMARGINS (24), 60 NOTIFYVISRGNUPDATE (8), 61 SETDXALPHA (12), 63 PROTECTCONTENT (12), 64 NOTIFYDXIMMEDIATEUPDATE (60). Opcode 62 = SETDXFLIPMODELSURFACE (size not checked; open question 5).
- udwm: 46 SETBOUNDS and 50 SETSPRITEIMAGE and 59 SETMAXIMIZEDCLIPMARGINS match `udwm/src/CTopLevelWindow.cpp` and `CClientArea.cpp` (`MILCMD_WINDOWNODE_SETBOUNDS` 0x38 B: `Type, Handle, RECT rcWindow, RECT rcClient, RECT rcContent`; `SETSPRITEIMAGE` 12 B; `SETMAXIMIZEDCLIPMARGINS` 24 B: `Type, Handle, MARGINS`).
- Resource types checked: 19 (window node), 43 (geometry), 46 (path geometry), 55 (flip chain), 56 (sprite bitmap, `CMilGdiSpriteBitmap`), 57 (DX flip-model surface), 0x9C.. sprite fields as noted.
- Errors: `0x88980403` for missing or wrong-type handles and bad sizes; `E_INVALIDARG` 0x80070057 (margins negative, path geometry type check); `E_OUTOFMEMORY`/`0x80070216` on the list growth paths; `0x80004005` in stream helpers.
- Dispatcher state check: `comp+0x198` (`*(DWORD*)(comp+408)`) == 1 refuses CREATE.

## Nested class: CWindowNode::PendingDxUpdate (0x58 bytes)
Source: `CWindowNode__PendingDxUpdate.c` (3 functions: ctor 0x7FF4E113480, dtor 0x7FF4E113B4C, `ReleaseResponses` 0x7FF4E113B70).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `BYTE` | m_flag | 0 at construction (meaning not recovered) |
| +0x08 | `QWORD` | m_token (a2) | from the command (`NOTIFYDXUPDATE` +20; a `_LUID`-sized value) |
| +0x10 | `QWORD` | m_a3 | from the command (+12) |
| +0x18 | `QWORD` | m_a4 | from the command (+28; the present token, `ULARGE_INTEGER`) |
| +0x20 | `MilRectF` | m_rect | the rectangle (16 B) copied from the command |
| +0x30 | `DWORD` | m_a6 | from the command (+56) |
| +0x38 | `DynArrayImpl<0>` (0x20 B) | m_responses | `ResponseItem*` pointers (8 B each); count at +0x50 |

- Ctor: writes +0x10, +0x18, `+0 = 0`, copies the rectangle to +0x20, writes +0x30, initialises the DynArray (+0x38), writes +0x08. (The Hex-Rays argument list for the call site shows the `this` pointer as the first argument; this layout is from the body.)
- Dtor: `ReleaseResponses()`, then `~DynArrayImpl<1>(+0x38)`.
- `ReleaseResponses()`: for each response `r` in the array: `if (r->refCount-- == 1) ResponseItem::DxSurfaceReferenceReachedZero(r)` (the response's `+0x18` DWORD is a DX-surface reference count), then `CMILRefCountBase::Release(r)`; sets the slot to NULL; then `ShrinkToSize(+0x38, 8)` (keeps the element size 8 and sets count to 0).

## Nested class: CWindowNode::TokenToUpdateListRecord (0x30 bytes)
Source: `CWindowNode__TokenToUpdateListRecord.c` (1 function: `ClearUpdates`, 0x7FF4E1146E0). Element of the RTL table at +0x160 (user data size 48 in `RtlInsertElementGenericTable`).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_token | the key (the present token's LowPart; `RtlLookupElementGenericTable` compares the DWORD) |
| +0x08 | `CMILRefCountBase*` | m_pTargetChain | refcounted object (a `CFlipChain`); released in `CleanUpPendingUpdates` through vtable +0x10 |
| +0x10 | `DynArrayImpl<0>` (0x20 B) | m_pendingUpdates | `PendingDxUpdate` elements, 88 bytes each; data at +0x10, count at +0x28 |

`ClearUpdates()`: `ReleaseResponses()` on each pending update (88-byte stride).

## Relationships
- Base: `CMilVisual` (rendering, dirty flags, children).
- Created by: `CResourceFactory::Create` (type 0x13). Commands: `CComposition` dispatcher (opcodes 43-64). udwm: `CTopLevelWindow` (SETBOUNDS, SETSPRITEIMAGE), `CClientArea` (SETMAXIMIZEDCLIPMARGINS), dwmredir (NOTIFYDXUPDATE etc., see `CWindowManager`).
- Uses: `CWindowManager` (add/remove/sprite key/hosting node), `CMilGdiSpriteBitmap` (sprite back-lists, `AddWindowNode`, `RegisterForSignaling`, `AddDirtyRect`, `NotifyDirty`), `CFlipChain` (`UpdatePending`, `ProcessPresentHistoryToken`, `DisplayBufferReady`), `CDxFlipModelSurface` (`CheckForNoPendingUpdates`, `AddTokenForRenderContent`), `CDxAccumulationContext` (`Create`, `ProcessGdiUpdate`, `UpdateDxClipShape`, `ValidateContent`, `CopyDxClipShape`), `CPresentHistory` (`RegisterForDxUpdates`, `UnregisterForDxUpdates`; `comp+248`), `CWindowRenderTarget` (`SetOffset`, `SetClip`), `CDrawingContext` (render), `CMilSolidColorBrushDuce`, RTL generic table APIs (`RtlInitializeGenericTable`, `RtlLookupElementGenericTable`, `RtlInsertElementGenericTable`, `RtlDeleteElementGenericTable`, `RtlEnumerateGenericTableWithoutSplaying`), ETW (`EventEnabled`, `Template_xxx`, `FRAME_TIME_INFO`).

## Open questions
1. The object is 0x2C8 bytes but the fields listed end at +0x28C/+0x299. Fields at +0x2A0..+0x2C7 have not been mapped (check the uses of `this[41..44]` and `this+0x2A0`).
2. The primary vtable of CWindowNode: the slot list was not re-read. Confirm its overrides (`IsOfType`, `OnChanged`, `ProcessSection`, render slots) against `vtables.txt`.
3. The ctor's last statement calls vtable slot 0 of the composition (`(**a2)(a2)`): likely `CComposition`'s "AddRef-like" slot, or a different interface; confirm the slot and whether the node takes a reference on the composition.
4. Dtor 0x7FF4E0F1020 and the release order of sprite/DX references were not traced.
5. Opcode 62 (`ProcessSetDxFlipModelSurface`): the payload size of 12 bytes comes from dwmcore.md §19; the dispatcher check itself was not re-verified here.
6. `SetDxFlipModelSurface` (0x7FF4E111220): the exact order of the register/append steps and the error labels were only partly traced; the list is `+0x258`, the back-list is the surface's `+0x108`.
7. Helper functions (GetRenderBounds, GetSpriteClipShape, GetDxClipShape, GetLastKnownGoodDxClipShape, UpdateSpriteClipShape, GetLatestValidSpriteImage, IntersectWithMaximizedClip, HasProtectedContent, GetAlphaMarginsRects, IsDxShapeExclusionNeeded, GetShapeBounds, NotifyDirtyClip, UpdateGeometryFromRegionData, PathGeometryDataFromRegionData, SubmitComposeTopContent, RenderImage, GetContentBounds details) need a dedicated pass; the summaries above come from skimming.
8. `+0x278` (`this[158]`, DWORD): stored as the present-history token HighPart in `NotifyDxUpdate` and used by `CleanUpPendingUpdates` as the "current token" to skip. Confirm meaning with `CPresentHistory`.
9. The sprite-side fields written by `SetSpriteImage` and `SetLogicalSurfaceImage` (`sprite+600`, `sprite+624`, `sprite+0x9C`, `sprite+1700?`) belong to `CMilGdiSpriteBitmap`; their meaning is for that class's doc.
10. Sprite list `+0x1B0`: its role (sprites the node has been associated with) is inferred from `SetSpriteImage`/`CopyCompositorOwnedResources`; confirm that it is a back-list and not the sprite list used by `CWindowManager`.

## Re-implementation (layer 10)

`src/CWindowNode.{h,cpp}`: 0x2C8 bytes, all `Process*` handlers, `RenderContent`, `RenderImage`, `GetContentBounds`, `CollectOcclusion`,
`CollectAdditionalDirtyRegion` and the token table. This section is authoritative over the first-pass text.

- `ClipToNode` clips to `rcWindow` (`+0x130`), not to the content rectangle. With the content rectangle the bottom rows of a resized window stay stale.
- Two fields the first pass did not list hold padding that the layout needs: `+0x27E` and `+0x2B8` (`m_reserved27E`, `m_reserved2B8`).
- A rectangle record in render data is 48 bytes.
- `PathGeometryDataFromRegionData` makes a 48-byte `MilPathGeometry` header plus 104 bytes per rectangle, flags 18 (`Redirection_RegionToPathGeometry`).
- `UnRegisterNotifierPublic` is our helper: the sprite and flip surfaces need the resource's protected call.
- ETW events are omitted (layer 11).

## OpenDWM's DirectComposition hwnd targets (+0x358, ours)

Not in the original (`../../docs/dcomp-plan.md` §5.4 item 2, D2f). Two slots (`m_rgDCompTargets`, 24 bytes each: the
slot's visual, the target's visual, the kernel channel and handle that name it), `[0]` below the node's children and
`[1]` above them (topmost), then each one's clip (`m_rgpDCompTargetClips[2]`, +0x388), up to 0x398 (the FlipEx content
follows). 10240's dwmredir does this on its own channel (`CWindowContext::CreateDCompositionHwndTarget` 0x180006938);
ours does it here, where the decoder's resources are.

Each slot has a visual of the node's own (the slot's visual), a child of the node, that carries the target's place and
clip; the target's visual (the kernel's system visual) goes into it and carries nothing of ours but its size. So a
clone can draw the target itself, with whatever the application puts under it, at a place and with a clip of its own
(`CopyDCompTargets`).

- `ProcessAttachDCompTarget` (`0x4F0F`, from dwmredir): the handle's kernel channel and handle
  (`DCompTargets::Reference`: `NtDCompositionReferenceSharedResourceOnDwmChannel` on dwmcore's DWM channel), then the
  handle is closed. A target of the same kind is replaced. The visual is the decoder's (`DCompDecoder::FindVisual`); one
  the kernel stream has not made yet leaves the slot pending, and `ResolvePendingDCompTargets` (after each kernel frame's
  commands, `KernelFrame`) attaches it once it exists (`ResolveDCompTarget`): the slot's visual is made
  (`InsertDCompTargetVisual`: inserted at 0, or after the children for the topmost one, with the slot's clip if it has
  one) and the target goes into it. Both inserts mark the visuals as a client's `VISUAL_INSERTCHILDAT` does
  (`PropagateFlags` on the parent and the child). A failure drops the target (channel 0, not tried again).
- `PlaceDCompTargets` (on attach and on `ProcessSetBounds`): the slot's visual's offset = client origin minus content
  origin (10240's `RefreshHwndTargetOffset` 0x18000A3A8); the target's size = the client area's, which the relative
  layout of the application's visuals follows (10240's `WindowNode_SetBounds` 0x18000B8F0 gives the node that size, and
  the target a relative size of 1).
- `ProcessDetachDCompTarget` (`0x4F10`) and the destructor (`DetachDCompTarget`): the target leaves the slot's visual
  (`RemoveDCompTargetVisual`; the kernel's visual outlives it), the slot's visual leaves the node
  (`RemoveChildAndInvalidate`), and the slot's clip goes.
- `GetChildIndex(index)` (D2h): where a child an index of a client (`VISUAL_INSERTCHILDAT`) names lands: the indices
  count the node's other children, so the bottom target stays first, and an index past them puts the child last among
  them, below the topmost target. 10240's dwmredir counts the bottom target itself (`ConnectChild` 0x180009C04), as it
  inserts the targets; ours does not know whether dwmcore has made it yet. dwmredir hangs child windows' nodes here so
  (`../../dwmredir/docs/dwmredir.md`, "Targets on child windows"), and Windows 7's DX children at 0.
- `CopyDCompTargets(table, source)` (D2h), from `ProcessCopyCompositorOwnedResources` (trace 40217): a clone of the node
  (dwmredir's `GetClientNodeClone`: udwm's window snapshots, which the minimize and close animations, Flip3D and the
  thumbnails of minimized windows draw, and peek) shows its source's targets as 10240's dwmredir gives a clone them
  (`CWindowContext::CloneHwndTarget` 0x180016C04): in each slot, a slot's visual of the clone's own (no target, channel
  0) whose content draws the source's target (10240's `CHwndBitmap::Draw`, 10240 dwmcore 0x180006F90, is
  `CDrawingContext::DrawVisual`; ours: render data with one `DrawVisual`, `CMilSlaveRenderData::SetDrawVisual`), below or
  above the children. It draws what the application has under the target at each frame, a root it sets later too, and
  the target's changes reach it (the render data is registered on the target, and drawing it clears the target's dirty
  flags, so the next change notifies it again). It is placed over the clone's own client area (`PlaceDCompTargets`, from
  the bounds dwmredir gives the clone before the copy) and clipped by a copy of the source's clip as it is at the copy (a
  path geometry of the clone's own in the slot, from the source's path data, as the sprite clip is copied); a clip later
  sent to the clone replaces it (`ProcessSetDCompTargetClip`). 10240's clone keeps its source's clip geometry, which
  dwmredir replaces with a new one at each change (`RefreshHwndTargetClip` 0x18000A4B0); ours changes in place, so the
  clone copies it. Until 2026-12-08 the target carried its slot's offset and clip itself, so a clone drew it with the
  live ones, which a minimized window moves away and empties (`../../docs/win10-plan.md` §6, 2026-12-08). A failure
  takes the slot's visual and clip away (trace 40218).
- `ProcessSetDCompTargetClip` (`0x4F11`, D2g): `{fTopmost, fClip}` and, with the flag, an `RGNDATA`: one target's clip in
  its space, which dwmredir sends per target as 10240's `CWindowContext::CreateHwndTargetClip` (0x180009DB0) makes it: the
  visible region of the window's client area, which takes in the window's region, without the child windows for the
  bottom target of a `WS_CLIPCHILDREN` window (`../../dwmredir/docs/CMilWindowContext.md`). The node keeps a path
  geometry of its own for each slot (`CResourceFactory`, `UpdateGeometryFromRegionData`; no rectangles: an empty region,
  nothing shows) and sets it as the slot's visual's clip, now and when the slot's visual is made; without the flag the
  target has no clip and its geometry goes, as it does with the target (`DetachDCompTarget`). A malformed `RGNDATA` fails
  (`0x88980403`, line 40214). SearchUI's pane on the VM is the case: an uncloaked window whose region is only the
  taskbar's search box. Not the node's sprite clip: for a DirectComposition window that is an empty placeholder only
  win32k's dirty clips fill.
- Not kept: the child windows' places among the children, which dwmredir counts without the targets.

## OpenDWM's FlipEx content (+0x3A0)

Not in the original (`../../docs/win10-plan.md` §4, "Windowed DX content on 10240"). On 10240 a D3D9Ex FlipEx swap chain's
buffers are a composition surface; dwmredir names it with `WINDOWNODE_SETCOMPOSITIONSURFACE` (`0x4F44`, 10240's 85), after
Windows 7's flip-model steps, so the node has the DX clip a flip-model surface has. `m_pFlipExSurface` (+0x3A0, shown)
and `m_pPendingFlipExSurface` (+0x3A8, newer, shown once it shows a buffer), each a `CMilCompositionSurfaceBitmapDuce` of
the node's own (out of the handle table), registered: the surface's updates (`DCompSurfaces`, through the bitmap's
`NotifyOnChanged`) redraw the node. Then the bitmaps of the last 8 surfaces bound (`m_rgpFlipExRecent`, +0x3B0, a
reference each, the oldest replaced first; `m_iFlipExRecent` +0x3F0), so `sizeof` is 0x3F8: Media Player's video renderer
presents each sample through a swap chain of its own and win32k binds the window to each in turn, and a surface whose
last bitmap went would open its buffers again at each turn (seen on the VM: 59 surfaces resolved and 213 buffers opened
by a DWM that showed one probe run and one play, against 12 and 33 by one that showed three plays with them kept). 10240's node keeps the shown bitmap at +1200 and the
newer ones in a list at +1208 (`SetFlipExBitmap` 0x180106CF4, `ProcessReadyFlipExImages` 0x180058DD0); its surfaces live
in its surface manager.

- `ProcessSetCompositionSurface` (10240's 0x180106364): a bitmap of the handle (`CResourceFactory`, its `ProcessUpdate`:
  `DCompSurfaces::Resolve` keeps a copy of the handle, `EnsureShown` asks the kernel for a buffer shown before), the
  handle closed; the kept bitmap of the same surface in its place, if any (`KeepFlipExSurface`), else it is kept from now
  on; then queued (`SetFlipExSurface`, in place of a newer one that waited; the shown one bound again drops the waiting
  one). A handle that is no surface (trace 43004) leaves the node as it was, and the command succeeds: a failed command
  fails the frame. 0 drops all of them (`SetFlipExSurface(nullptr)`: the shown, the waiting and the kept ones). The
  first 100 binds and every failure are logged (`flipex:` in `dwmcore.log`).
- `GetContentBounds`: the newer bitmap replaces the shown one once it shows a buffer; the bounds are the content rectangle
  within the DX clip, as for a flip-model surface (`GetRenderBounds`, whose content argument ours takes as any resource:
  it only tests it for null).
- `RenderContent`: where Windows 7's flip-model surface is drawn (`RenderFlipExSurface`): the surface stretched over the
  client area (`GetClientRectInNode`, which `PlaceDCompTargets` uses too), within the DX clip, with linear interpolation
  when the sizes differ (`CMilCompositionSurfaceBitmapDuce::Draw` with a destination and a clip). `RenderBlackImage`
  covers the DX clip when it is shown.
- `ProcessCopyCompositorOwnedResources`: a clone shows the same bitmaps (it keeps none).
- Not kept: occlusion (the surface is no occluder: what is behind it is drawn too), the present statistics.
  Test: `Render_WindowNodeFlipEx`.


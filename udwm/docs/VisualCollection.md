# VisualCollection

**Base:** none (plain object with a vtable; holds a `DynArrayImpl<0>`) · **Implements:** none · **Size:** 0x30 bytes, embedded in `CVisual` at `+0x20` (no separate allocation)
**Source:** `../shared/dll/udwm/export/classes/VisualCollection.c` (8 functions). Vtable `VisualCollection::vftable` @ `0x7FF72FE3250` (1 slot: the virtual destructor).

## Purpose
The ordered child list of a `CVisual`, and the place where the parent/child composition-node link is sent to dwmcore. Index 0 is the bottom (back) child; the last index is the top (front) child. `AddChild` appends at the top; `MoveToFront` moves a child to the last index. The list owns one reference per child (`CBaseObject::AddRef` on insert, `Release` on remove). Parent pointers are not owned: a child's `m_pParent` (`CVisual+0x18`) is set through `CVisual::SetParent` and points at the owner visual.

Every mutation that changes the dwmcore tree is sent on the **owner's** visual resource (`owner->m_pVisualRes`, i.e. `*(owner+0x10)` then `+0x18` handle), using opcodes 34, 35 and 36.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `VisualCollection::vftable` @ `0x7FF72FE3250` |
| +0x08 | `CVisual*` | m_pOwner | the visual that embeds this collection. Set by `CVisual::CVisual` (`*(this+0x28) = this`), not by this class's ctor. Used as `*(owner+0x10)` for command sends and `owner->m_pParent` is never read here. |
| +0x10 | `DynArrayImpl<0>` | m_children | 0x20 bytes: data ptr +0x10 (array of `CVisual*`, 8-byte elements), inline ptr +0x18, inline capacity +0x20, capacity +0x24, **count +0x28**. Same layout as every `DynArrayImpl<0>` (see `DynArrayImpl.md`). |
| +0x30 | | (end) | sizeof = 0x30 (48). In `CVisual`: +0x20..+0x50, next field is `CVisual::m_dirtyFlags` at +0x50. |

### Iterator (returned by value, `VisualCollection::GetIterator`)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `VisualCollection*` | coll | set by `GetIterator` to the collection |
| +0x08 | `int` | index | `-1` initially |
| +0x0C | `bool` | started | `0` initially |
| +0x0D | `bool` | done | `0` initially |

Inlined iteration pattern used by every caller:
- **Reverse** (`RenderRecursive`, `DoHitTest`, `MoveToFront`, `GetLocalToWorldTransform`-style walks): if not started → `index = count-1`, started = 1; else `index--`. If `index == -1` → done. `DoHitTest` and `RenderRecursive` therefore visit the top child first.
- **Forward** (`CCanvas::UpdateLayout`, `CVisual::CloneVisualTree`): if not started → `index = 0`; else `index++`. If `index >= count` → done.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | (`~VisualCollection`, PDB name) `0x7FF72FBAEEC` | `virtual ~VisualCollection()` (sets vptr, destroys the DynArray; does NOT release elements) |

## Methods

### `VisualCollection::GetIterator()` — 0x7FF72FA14C0
Writes the iterator: `coll = this`, `index = -1`, `started = 0`, `done = 0`. Returns the iterator.

### `VisualCollection::VisualCollection()` — 0x7FF72FB07EC (ctor)
`vptr = VisualCollection::vftable`; `DynArrayImpl<0>::DynArrayImpl<0>(this+0x10, 0, 0)` (empty, no inline buffer).

### `virtual VisualCollection::~VisualCollection()` — 0x7FF72FBAEEC
`vptr = vftable`; `DynArrayImpl<0>::~DynArrayImpl<0>(this+0x10)` (frees the element buffer only). Children are released by the owner's `RemoveAllChildren` in `~CVisual`, not here.

### `HRESULT VisualCollection::InsertRelative(CVisual* child, CVisual* ref, bool after, bool notify)` — 0x7FF72FA3480
Parameters as used by the callers: `after` = insert after `ref` (true) or before it (false); `notify` = also connect the child in dwmcore.
1. Scan the list once: `idxChild` = index of `child` (or -1), `idxRef` = index of `ref` (or -1), and `childBeforeRef` = child was found before `ref` (only meaningful when ref != NULL).
2. If `ref != NULL` and `idxRef == -1` → return `E_HANDLE` (0x80070006), error line 0x63.
3. Target index: if `ref != NULL` → `pos = idxRef + after`. If `ref == NULL`: `after ? 0 : count` (append at the top when `after` is false).
4. Is the child already in this list (`child->m_pParent == owner`)?
   - **Yes (move within the list):** if `idxChild >= count` → `E_INVALIDARG` (line 0x17D). Otherwise shift the list left over `idxChild`, `count--`, then `CResource::Send(owner, {35, h, child.handle}, 12)` (error line 0x89) — note the list is already shifted when this send happens. If `childBeforeRef` → `idxRef--` (so `pos` is corrected). Clear the child's `IsVisible` bit (`child+0x54 &= ~4`).
   - **No (new child):** `child->vt[5](owner)` (`SetParent(owner)`, error line 0x98), then `AddRef(child)` (the list's reference).
5. If `pos > count` → `E_INVALIDARG` (line 0x1AC). Else `DynArrayImpl<0>::AddMultiple(this+0x10, 8, 1)` (error line 0x1B5), shift elements `[pos, count-1)` one slot right, `data[pos] = child`.
6. If `notify`: `CResource::Send(owner, {36, h, child.handle, pos}, 16)` (error line 0xB0). On success set `child+0x54 |= 4` (IsVisible). Returns hr.

The `pos` sent to dwmcore is the same list index used for the local array (`v17 = v13 + after`).

### `HRESULT VisualCollection::CompNodeReconnectChild(CVisual* child)` — 0x7FF72FA3A88 (private)
`CResource::Send(owner, {36, h, child.handle, 0}, 16)` (error line 0x13F). **Note: the position field is the constant 0**, not the child's index (see Open questions).

### `HRESULT VisualCollection::CompNodeDisconnectChild(CVisual* child)` — 0x7FF72FBAF1C (private)
`CResource::Send(owner, {35, h, child.handle}, 12)` (error line 0x15D).

### `HRESULT VisualCollection::Remove(CVisual* child)` — 0x7FF72FBAD0C
1. If `child->m_pParent == NULL` → return S_OK (not attached).
2. Find `child` in the list; not found → return S_OK.
3. If `child+0x54` bit2 (IsVisible) is set: `Send(owner, {35, h, child.handle}, 12)` (error line 0xE5). On failure return the error.
4. Shift the list left over the index, `count--` (line 0x17D if the index is out of range).
5. `child->vt[5](NULL)` (`SetParent(NULL)`, clears IsVisible), error line 0xEA. On success `CBaseObject::Release(child)`.

### `HRESULT VisualCollection::RemoveAll()` — 0x7FF72FBAE1C
1. If count != 0: for each element in index order: `element->vt[5](NULL)` (`SetParent(NULL)`, error line 0x103 → return). Then `Release(element)` and null the slot.
2. After the loop: `Send(owner, {34, h}, 8)` (error line 0x10B → return). Note the **single** `{34}` command removes all children from the dwmcore node.
3. `count = 0`; `DynArrayImpl<0>::ShrinkToSize(this+0x10, 8)`. (When count was already 0 only the shrink runs.)

## Constants, strings, registry values, messages
- Owner-scoped dwmcore commands: `34` (remove all children, 8 bytes), `35` (disconnect child, 12 bytes: `{35, owner, child}`), `36` (connect child at position, 16 bytes: `{36, owner, child, pos}`; reconnect uses `pos = 0`). The second DWORD is the owner's handle, stamped by `CResource::Send`.
- HRESULTs: `E_HANDLE` 0x80070006 (`-2147024890`, ref not found), `E_INVALIDARG` 0x80070057 (`-2147024809`, bad index), `ERROR_ARITHMETIC_OVERFLOW` (from `AddMultiple` when the count would overflow).
- Error lines (`MilInstrumentationCheckHR` arg) are the original source lines and can be used to cross-check.

## Relationships
- Embedded in `CVisual` (all visuals and subclasses). Owner pointer is `CVisual+0x28`.
- Used by `CVisual::AddChild` (`InsertRelative(c, NULL, after=0, notify)`), `InsertChildAfter` (`after=1, notify=1`), `InsertChildBefore` (`after=0, notify=1`), `RemoveChild` (`Remove`), `RemoveAllChildren` (`RemoveAll`), `SetIsVisible` (`CompNodeReconnectChild` / `CompNodeDisconnectChild`), `MoveToFront` (iterator + `RemoveChild` + `AddChild`), `CloneVisualTree` (forward iterator).
- `RenderRecursive` (reverse iterator) and `DoHitTest` (reverse iterator) walk the list.
- `CCanvas::UpdateLayout` (forward iterator) marks each child layout-dirty (flag 2).
- `CTopLevelWindow3D::OnZOrderUpdated` calls `InsertRelative` on the desktop root's list, placing the 3D visual right after the window's own visual (`after=1`, `notify=1`).

## Re-implementation notes
- The list holds strong references; `InsertRelative` `AddRef`s a new child and `Remove` `Release`s it. A child can belong to only one list at a time (parent pointer), but `InsertRelative` does **not** detach it from a previous parent; callers must `RemoveChild` first (MoveToFront does).
- Order of operations matters for the dwmcore stream: on a same-list move the `{35}` disconnect is sent after the local shift; on a new child, `SetParent` runs before `AddRef`, and `{36}` is sent after the local insert.
- `RemoveAll` sends `SetParent(NULL)` to each child before the single `{34}`; keep that order so that `IsVisible` is cleared before the dwmcore reset.
- Reverse iteration starts at `count-1`; a naive `for (i=0;i<count;i++)` walk reverses the draw/hit order.

## Open questions
None open.

Resolved:
1. ~~Opcode 36 position~~ resolved from dwmcore. `MILCMD_VISUAL_INSERTCHILDAT {36, parent, child, index}` (`CMilVisual::ProcessInsertChildAt` → `InsertChildAt` → `CPtrArrayBase::InsertAt`, dwmcore 0x7FF4E0DBD40) inserts at `index` in dwmcore's child array, which only holds **connected** children, and fails with `E_INVALIDARG` when `index > count`. udwm sends its local list index, which also counts disconnected (`IsVisible`-clear) children. So with a hidden child below the insertion point the child lands too high, or the insert fails. `CompNodeReconnectChild` always uses index 0, so a re-shown child goes to the bottom of dwmcore's order whatever its local position. Only `CTopLevelWindow` disconnects children (`SetIsVisible` on its own part visuals `+0xF0` and `+0x110`, CTopLevelWindow.c:690/3673/3837), so the hazard is limited to those siblings. A re-implementation should count only connected children when computing both indices; that matches the original whenever no hidden sibling is involved.
2. ~~Detached children after a failed `{34}` send~~ resolved as harmless locally but latent: the children are already detached and released and their slots are NULL, while `count` is left unchanged. A second `RemoveAll` on the same collection would then call `SetParent` on NULL. Besides `~CVisual`, `RemoveAllChildren` is called by `CFlip3D::ImmediateExitView` and `CLivePreview::_CleanupClonedVisualTree` on long-lived visuals, so the case exists in principle; the send can only fail when the channel is out of memory. `/src` keeps the original behaviour.
3. ~~Iterator structure~~ resolved: `VisualCollectionIterator` = 16 bytes `{VisualCollection* coll; UINT index; bool started; bool done;}`. `MoveNext`: `if (!started) { started = true; index = 0; } else if (!done) ++index; if (index >= coll->count /*+0x28*/) done = true; return !done;`, and the current item is `coll->items /*+0x10*/[index]`. Confirmed in `CCanvas::UpdateLayout`'s inlined loop (0x7FF72FAFC50; Hex-Rays dropped the `started = 1` store at 0x7FF72FAFBF7).

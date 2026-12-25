# CCanvas

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** CVisual virtuals · **Size:** 0xE0 bytes (from `CCanvas::Create`, `AllocClear(224)`)
**Source:** `../shared/dll/udwm/export/classes/CCanvas.c` (6 functions)
**Vtable:** `0x7FF72FE28C0` (`CCanvas::vftable`)

## Purpose
A container visual with no content of its own. It keeps its children in the `VisualCollection` at `+0x20` (CVisual
children list) and forwards layout to them. `CTopLevelWindow` creates canvases as window containers (CTopLevelWindow.c:1142,
:3719, :4211, :4218, :4225). Its only own behaviour is that `UpdateLayout` marks every child dirty and that
`CloneVisualTree` makes an empty canvas to copy into.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CCanvas::vftable` @ 0x7FF72FE28C0 |
| +0x10 | CResource* | m_pVisualRes | channel is `+0x10` of this resource (used by CloneVisualTree) |
| +0x20 | VisualCollection | m_children | children list (VisualCollection::GetIterator used by UpdateLayout). Layout belongs to CVisual.md |
| +0x50 | DWORD | m_dirtyFlags | CVisual. Layout is shared with the base |
| +0x70 / +0x74 | SIZE | m_size | CVisual size |
| +0xC0..+0xD8 | DynArray | m_instructions | CVisual. A canvas normally has none |

Fields not listed here are CVisual's (see CVisual.md). CCanvas adds no data members.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB060 | `virtual CCanvas::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB09F8 | `virtual CCanvas::Initialize(MIL_CHANNEL *)` |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` |
| 3 | +0x18 | 0x7FF72FA14E0 | `CVisual::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent(CVisual *)` |
| 6 | +0x30 | 0x7FF72FAFC08 | `virtual CCanvas::UpdateLayout` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize(const tagSIZE *)` |
| 8..10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBE910 | `virtual CCanvas::CloneVisualTree(CVisual **)` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |

The slot names for CVisual base methods are taken from vtables.txt as printed. Some slot labels differ between visual classes (see notes section 9).

## Methods
### `virtual HRESULT CCanvas::UpdateLayout()` — 0x7FF72FAFC08
1. `r = CVisual::UpdateLayout(this)`. On failure: logged at 0x36, return.
2. Otherwise iterate the children (`VisualCollection::GetIterator(this+0x20)`) and call `CVisual::SetDirtyFlags(child, 2)` for each child. The loop in the decompile is garbled; the intent is "for every child".

### `virtual HRESULT CCanvas::Initialize(MIL_CHANNEL *ch)` — 0x7FF72FB09F8
`CVisual::Initialize(this, ch)`. On failure logged at 0x27. Returns the status.

### `static HRESULT CCanvas::Create(MIL_CHANNEL *ch, CCanvas **out)` — 0x7FF72FB0CA8
1. If `out == NULL`: E_INVALIDARG (`-2147024809`), logged at 0x14.
2. `AllocClear(224)`; ctor 0x7FF72FB0D34. Allocation failure: E_OUTOFMEMORY, logged at 0x14.
3. `vtable[+8](obj, ch)` (Initialize). On failure logged at 0x14, object Released.
4. On success `*out = obj`.

### `CCanvas::CCanvas()` — 0x7FF72FB0D34
`CVisual::CVisual(this)`; vptr = `CCanvas::vftable`.

### `virtual ~CCanvas()` — 0x7FF72FBB0A0
vptr = `CCanvas::vftable`; `CVisual::~CVisual(this)`.

### `virtual HRESULT CCanvas::CloneVisualTree(CVisual **out)` — 0x7FF72FBE910
1. Create an empty canvas on the same channel: `CCanvas::Create(this->+0x10->+0x10, &clone)`. Failure logged at 0x53.
2. `*out = clone`; AddRef(clone).
3. `CVisual::CloneVisualTree(this, out)` copies the visual state and the children into `*out`. Failure logged at 0x57.
4. Release the local AddRef. Returns the status.

## Constants, strings, registry values, messages
- Error lines: 0x14 (Create), 0x27 (Initialize), 0x36 (UpdateLayout), 0x53/0x57 (clone).
- Child dirty flag value: 2 (set by UpdateLayout).

## Relationships
- Created by `CTopLevelWindow` (several places). Children are added by the window code.
- `VisualCollection` at +0x20 (see the VisualCollection code, group of CVisual).
- Clone uses `CVisual::CloneVisualTree` for the subtree.

## Re-implementation notes
- The `CCanvas` object adds no fields; `sizeof(CCanvas) == 0xE0` must match the CVisual base.
- Keep the vptr order identical to the table above (CVisual virtuals in the same slots).
- UpdateLayout must call the base first and only then touch the children.

## Open questions
None open.

Resolved:
1. ~~`UpdateLayout` iteration~~ resolved: after `CVisual::UpdateLayout`, it walks every child front to back and calls `child->SetDirtyFlags(2)` (layout dirty). `VisualCollectionIterator` = 16 bytes `{VisualCollection* coll; UINT index; bool started; bool done;}`. `MoveNext`: `if (!started) { started = true; index = 0; } else if (!done) ++index; if (index >= coll->count /*+0x28*/) done = true; return !done;`, and the current item is `coll->items /*+0x10*/[index]`. Confirmed in `CCanvas::UpdateLayout`'s inlined loop (0x7FF72FAFC50; Hex-Rays dropped the `started = 1` store at 0x7FF72FAFBF7).
2. ~~Base field names~~ resolved: the table uses the `CVisual` names from `CVisual.md` / `src/CVisual.h`; `CCanvas` adds no fields.

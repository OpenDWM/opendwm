# CWindowSnapshot

**Base:** `CBaseObject` · **Implements:** none · **Size:** 0x20 bytes (from `CWindowSnapshot::Create`, `AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CWindowSnapshot.c` (4 functions)
**Vtable:** `0x7FF72FE42F8` (slot 0 named: `0x7FF72FBF4F8`, scalar deleting destructor; dtor `0x7FF72FBF538`)

## Purpose
A frozen copy of a top-level window's state. `CWindowData` creates one (CWindowData.c:1334, stored at `CWindowData+0x130`)
when it needs to keep the window's last rendering. The snapshot owns a second `CTopLevelWindow` object (the window
returned by the source window's vtable slot 15) and a 536-byte `CWindowData` copy whose fields are taken from the
source window's `CWindowData`. It keeps a window's last appearance for thumbnails, Flip3D and Peek when the live
content is going away (see open question 2).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CWindowSnapshot::vftable` @ 0x7FF72FE42F8 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CBaseObject* | m_pWindow | CTopLevelWindow returned by the source window (vtable slot +0x78). AddRef'd; released in dtor |
| +0x18 | CWindowData* | m_pData | 536-byte copy (see below). Owned |

### Copied CWindowData fields (offsets are CWindowData offsets)
| Offset | Size | Source | Notes |
|--------|------|--------|-------|
| +0x20 | QWORD | src+0x20 | |
| +0x28 | QWORD | src+0x28 | |
| +0x30 | 16 B | src+0x30 | |
| +0x40 | 16 B | src+0x40 | |
| +0x50 | 16 B | src+0x50 | |
| +0x9C | 16 B | src+0x9C | |
| +0xCC | 16 B | src+0xCC | |
| +0xDC | 16 B | src+0xDC | |
| +0x100 | QWORD (AddRef) | src+0x100 | CBaseObject pointer |
| +0x108 | DWORD | src+0x108 | |
| +0x110 | QWORD (AddRef) | src+0x110 | CBaseObject pointer |
| +0x120 | QWORD | (snapshot window) | the window from slot +0x78; same object as `m_pWindow` (one reference each) |
| +0x1D1 bit 0x40 | bit | !IsSimpleClientArea(src) | |
| +0x1D3 bit 0x10 | bit | src+0x1D3 | copied |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBF4F8 | `virtual CWindowSnapshot::\`scalar deleting destructor'(uint)` |

The vtable has this one slot.

## Methods
### `CWindowSnapshot::CWindowSnapshot()` — 0x7FF72FBF0E0
`CBaseObject` ctor; vptr = `CWindowSnapshot::vftable`.

### `static HRESULT CWindowSnapshot::Create(CTopLevelWindow *w, CWindowSnapshot **out)` — 0x7FF72FBF1BC
1. `AllocClear(32)`; ctor. Allocation failure: E_OUTOFMEMORY, logged at 0x31.
2. `Initialize(w)`. Failure logged at 0x33, object Released.
3. `*out = obj`.

### `HRESULT CWindowSnapshot::Initialize(CTopLevelWindow *w)` — 0x7FF72FBF240
Let `src = w->+0x2C8` (CWindowData of the source window, index 89 of CTopLevelWindow).
1. Save the source flag bits: `b464 = src+0x1D0`, `b465 = src+0x1D1`. Clear bit 0x02 of `src+0x1D0`; set bit 0x04 of `src+0x1D1`.
2. `CWindowData::OnWindowStyleUpdated(src)`; `CTopLevelWindow::NotifyMouseLeave(src+0x120)`.
3. `CVisual::RenderRecursive(w)`. Failure logged at 0x65 (101).
4. `m_pData = CWindowData::CWindowData()` on a 536-byte `AllocClear`. Allocation failure: logged at 0x6A.
5. Copy the fields listed in the table above (QWORDs, 16-byte blocks, DWORD, and the two bit tests).
6. `(w->vtable[+0x78])(w, &obj)` (CTopLevelWindow slot 15). Failure logged at 0x7F (127). Then `m_pWindow = obj` (ownership kept), and `m_pData->+0x120 = obj` with one reference each: the snapshot AddRefs `m_pWindow` once.
7. `CTopLevelWindow::SetWindowData(m_pWindow, m_pData)`.
8. `CVisual::RenderRecursive(m_pWindow)`. Failure logged at 0x8B (139).
9. Restore the source flags: clear 0x02 and 0x04, then set back the saved bits. `Release` the local reference if still held.

### `virtual ~CWindowSnapshot()` — 0x7FF72FBF538
1. vptr = `CWindowSnapshot::vftable`.
2. Release `m_pWindow` (if set).
3. If `m_pData`: Release `m_pData->+0x120`, `+0x100`, `+0x110` (each NULL-checked), then the DynArray destructors for `m_pData+0x1B0`, `+0x188`, `+0x168`, `+0x140`, then the conditional heap free of a `CWindowData` buffer (not analysed in the decompile), then free `m_pData` with the process heap (`vtable +0x20`).
4. `~CBaseObject`.

## Constants, strings, registry values, messages
- Sizes: snapshot 0x20; copied CWindowData 536 bytes (0x218).
- CWindowData offsets used: +0x120 (window), +0x100 and +0x110 (CBaseObject refs), +0x1D0/+0x1D1/+0x1D3 (flags), +0x130 (the snapshot is stored there by the owner).
- Error lines: 0x31, 0x33, 0x65 (101), 0x6A (106), 0x7F (127), 0x8B (139).

## Relationships
- Creator: `CWindowData` (CWindowData.c:1334, `CWindowSnapshot::Create(v4[36], this+0x130)`).
- Window: `CTopLevelWindow` (`OnWindowStyleUpdated`, `NotifyMouseLeave`, `SetWindowData`, slot +0x78), `CVisual::RenderRecursive`.
- Helper: `CWindowData::IsSimpleClientArea`.

## Layer 6 findings (re-implementation, `src/CWindowSnapshot.cpp`)
- `Initialize` clears `WD0_FOREGROUND` and sets `WD1_IN_FLIP3D` on the source while it clones it, so the snapshot
  has the inactive Flip3D frame; both are restored afterwards. `/src` leaves a closing window's flags alone
  (`WD0_SPRITE_DESTROY_PENDING`, set by `CWindowList::DestroySprite` before it snapshots), so its close animation keeps
  its frame, as 10240's `Initialize` (0x180006A30): BUG FIX, `udwm.md` §16.23.
- Copied fields by name: `m_hSprite`, `m_hwnd`, `m_rcVisual`, `m_margClientScaled`, `m_margGlassScaled`,
  `m_rcWindow`, `m_margClientRaw`, `m_margGlassRaw`, `m_sourceModifications`, `WD3_DEVICE_BITMAP`,
  `WD1_DXCONTENT = !IsSimpleClientArea(source)`, and references on `m_pClipResource` and `m_pGdiSurface`.
- The destructor's conditional free (open question 3) is the copy's title buffer: the inlined `CWindowData`
  destructor (`FreeWindowData` in `/src`).
- The clone takes the source's frame-mesh resources (`CTopLevelWindow.md`, re-implementation note 10); the host test checks
  the handle balance only after the window is gone.

## Re-implementation notes
- Keep the flag save and restore order exactly; the function temporarily changes the source window's flags.
- The window reference is held twice (`m_pWindow` and `m_pData->+0x120`); the dtor releases both.
- `Initialize` is `IDL`-less; it runs once per Create.

## Open questions
None open.

Resolved:
1. ~~`CTopLevelWindow` slot +0x78~~ resolved: vtable slot 15 = `CTopLevelWindow::CloneVisualTree(CVisual**)` (0x7FF72FBEAB0), so the snapshot holds a **clone of the window's visual tree**, frozen at snapshot time.
2. ~~Purpose~~ resolved: `CWindowData::SnapshotWindow` (via `CWindowData.md`) creates it for windows whose ideal representation becomes "snapshot" (type 2). It keeps a thumbnail/peek image of a window whose live content is going away (minimized without a usable surface, or being destroyed while a thumbnail or Flip3D still shows it). `ClearSnapshot` drops it when the window is live again.
3. ~~The conditional heap free in the dtor~~ resolved: the title buffer (see Layer 6 findings). (CWindowSnapshot.c:196-197): which buffer it frees; not analysed.

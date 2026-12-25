# CClientArea

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** CVisual virtuals · **Size:** 0xE8 bytes (from `CClientArea::Create`, `AllocClear(232)`)
**Source:** `../shared/dll/udwm/export/classes/CClientArea.c` (7 functions)
**Vtable:** `0x7FF72FE2960` (`CClientArea::vftable`)

## Purpose
The client-area visual of a top-level window. Its composition resource is either a new resource (type 0x13) or a
wrapper around an existing composition handle supplied by the window (the handle in `CWindowData+0x70`). It keeps a
back-pointer to the owning `CWindowData`. Used by `CTopLevelWindow` (CTopLevelWindow.c:1270) and `CWindowIconic`
(CWindowIconic.c:216). Carries the maximized clip margins (cmd 59).

## Field layout
CVisual base at 0x00..0xDF (see CVisual.md). Members:

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CClientArea::vftable` @ 0x7FF72FE2960 |
| +0x10 | CResource* | (visual resource) | created as type 0x13, or wrapped from an existing handle |
| +0xE0 | CWindowData* | m_pWindowData | back-pointer; not AddRef'd. Set by `Create(ch, CWindowData*, out)` |
| +0xE8 | | | end of object |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB0C0 | `virtual CClientArea::\`scalar deleting destructor'(uint)` |
| 1 | +0x08 | 0x7FF72FB0730 | `CVisual::Initialize(MIL_CHANNEL *)` |
| 2 | +0x10 | 0x7FF72FAFBA4 | `UpdateRenderData` overridden by a no-op returning `S_OK` (the folded body the PDB names `CVisual::OnGlobalTimeUpdated`): the client area has no render data of its own, its content is the client node |
| 3 | +0x18 | 0x7FF72FA14E0 | `CVisual::ValidateVisual` |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` |
| 6 | +0x30 | 0x7FF72FAFB24 | `CVisual::UpdateLayout` |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` |
| 8..10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` |
| 11 | +0x58 | 0x7FF72FBCD90 | `CVisual::DoHitTest` |
| 12 | +0x60 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBE9A0 | `virtual CClientArea::CloneVisualTree(CVisual **)` |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |
| 19 | +0x98 | 0x7FF72FB0A1C | `virtual CClientArea::Initialize(MIL_CHANNEL *, UINT handle)` |

Slot 19 (+0x98) is the one `Create` calls (`vtable + 152`).

## Methods
### `virtual HRESULT CClientArea::Initialize(MIL_CHANNEL *ch, UINT handle)` — 0x7FF72FB0A1C
1. `handle == 0`: `CResource::Create(0x13, ch, &m_pRes)`. Failure logged at 0x66.
2. `handle != 0`: `CResource::WrapExistingResource(ch, handle, &m_pRes)`. Failure logged at 0x62.
Returns the status. Note: this does not call `CVisual::Initialize`; the base is set up by the constructor only.

### `static HRESULT CClientArea::Create(MIL_CHANNEL *ch, UINT handle, CClientArea **out)` — 0x7FF72FB0D5C
1. `out == NULL` → E_INVALIDARG (`-2147024809`), logged at 0x2C.
2. `AllocClear(232)`; ctor 0x7FF72FB0DFC. Allocation failure: E_OUTOFMEMORY, logged at 0x30.
3. `vtable[+0x98](obj, ch, handle)` (Initialize). Failure logged at 0x32, object Released.
4. `*out = obj`.

### `static HRESULT CClientArea::Create(MIL_CHANNEL *ch, CWindowData *wd, CClientArea **out)` — 0x7FF72FB1138
1. `CClientArea::Create(ch, *(DWORD*)(wd+0x70), out)`. Failure logged at 0x4C.
2. `(*out)->+0xE0 = wd` (not AddRef'd).

### `CClientArea::CClientArea()` — 0x7FF72FB0DFC
`CVisual::CVisual(this)`; vptr = `CClientArea::vftable`.

### `virtual ~CClientArea()` — 0x7FF72FBB100
vptr = `CClientArea::vftable`; `CVisual::~CVisual`. (Does not release the resource itself; the CVisual base does.)

### `HRESULT CClientArea::SetMaximizedClipMargins(const MARGINS *m)` — 0x7FF72FBE690
Buffer 24 bytes: `[0] = 59` (cmd 59, 0x3B); `[4]` = handle (Send); `+0x08..+0x17` = the four margin ints (zeros when `m` is NULL).
`CResource::Send(m_pRes, buf, 0x18)`. Failure logged at 0xBB. Returns the status.

### `virtual HRESULT CClientArea::CloneVisualTree(CVisual **out)` — 0x7FF72FBE9A0
1. `wd = m_pWindowData`. If `wd` and `wd->+0x18` is non-NULL: `handle` is obtained by `wd->+0x18->vtable[+0xF8](obj, channel, &handle)` (slot 31 of that object). Failure logged at 0x82.
2. Create a new client area: `CClientArea::Create(channel, handle, &clone)`. Failure logged at 0x86.
3. `*out = clone`; `CVisual::CloneVisualTree(this, out)` (copies children). Failure logged at 0x8D.
4. Always: `MilResource_ReleaseOnChannel(channel, handle, 0)` (handle is 0 if not obtained).
If `wd` or `wd->+0x18` is NULL, nothing is cloned and the function returns 0 (see notes section 9).

## Constants, strings, registry values, messages
- Resource type 0x13 (19) for the client area.
- Command 59 (0x3B) SetMaximizedClipMargins, 24 bytes.
- CWindowData offsets: `+0x70` (client-area composition handle), `+0x18` (surface provider object; slot +0xF8 used by Clone).
- Error lines: 0x2C, 0x30, 0x32, 0x4C, 0x62, 0x66, 0x82, 0x86, 0x8D, 0xBB.

## Relationships
- Owner: `CWindowData` (back-pointer +0xE0; reads +0x70 and +0x18).
- Creators: `CTopLevelWindow.c:1270`, `CWindowIconic.c:216`.
- Base: `CVisual` (CVisual.md); resource: `CResource` (CResource.md; `WrapExistingResource` is in CResource.c).
- Clone shares its children through `CVisual::CloneVisualTree`.

## Re-implementation notes
- Two Create overloads: the (channel, handle, out) form is the base; the (channel, CWindowData, out) form adds the back-pointer.
- `Initialize` is not `CVisual::Initialize`; it is a separate virtual at slot 19. Keep the slot order.
- `CloneVisualTree` returns success without cloning when there is no surface provider. Keep that so behaviour matches.

## Open questions
None open.

Resolved:
1. ~~`CWindowData+0x18`~~ resolved: the `IDwmWindow*`. Slot +0xF8 is `HRESULT GetClientNodeClone(MIL_CHANNEL*, UINT* handle)` (dwmredir 0x7FF7198CA80): it returns a clone of the window's client node on the given channel. That is how a cloned visual tree gets its own client content.
2. ~~`CWindowData+0x70`~~ resolved: a **dwmcore** resource handle on udwm's channel, written by `IDwmWindow::vt[+0xF0](desk->channel, &wd->+0x70)` in `CWindowList::CreateSprite` and released with `MilResource_ReleaseOnChannel`.
3. ~~Vtable slot 2~~ resolved in layer 3: slot 2 is `UpdateRenderData` (CVisual.md), and CClientArea overrides it with the shared `return S_OK` body 0x7FF72FAFBA4.

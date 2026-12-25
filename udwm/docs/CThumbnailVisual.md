# CThumbnailVisual

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** `ISecondaryWindowRepresentationChangedListener` (second vtable at `+0xE0`) · **Size:** 0x128 bytes (296) (from `CThumbnailData::EnsureThumbnailVisual`, `CThumbnailData.c:19`: `AllocClear(296)`)
**Source:** `../shared/dll/udwm/export/classes/CThumbnailVisual.c` (14 functions). Vtables: primary `CThumbnailVisual::vftable{for CVisual}` @ `0x7FF72FE2FA0`; listener `{for ISecondaryWindowRepresentationChangedListener}` @ `0x7FF72FE3838`. Dtor @ `0x7FF72FC20AC`, ctor @ `0x7FF72FC29F4`.

## Purpose
The render visual of one `CThumbnailData` record (a DWM thumbnail). It shows the source window's content through a `CSecondaryWindowRepresentation` (SWR, a live view of another window) painted with a visual brush (`GetBrush`) into a rectangle geometry (`CDrawGeometryInstruction`). The visual's own size and offset are the thumbnail's destination rectangle; the SWR source rectangle is either the thumbnail's `rcSource` or the source window's relative rectangle; the destination is clipped against the destination window's frame. It does not hit-test (`DoHitTest` always returns FALSE).

It is owned by its `CThumbnailData` record (AddRef in `EnsureThumbnailVisual`), and it references the record by a non-owning pointer. It is parented into the destination window's visual tree by the window-list code (not in this group).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 .. +0xE0 | | `CVisual` base | see `CVisual.md`. Dirty bits used here: `0x80` (validate SWR), `0x1000` (rebuild brush / visible instructions), `0x2000` (source rectangle), `0x4000` (destination rectangle). |
| +0xE0 | `void*` | listener vptr | `{for ISecondaryWindowRepresentationChangedListener}` @ `0x7FF72FE3838`. Listener methods recover the visual as `this - 0xE0`; the listener's data pointer is `*(this+8)` = visual `+0xE8`. |
| +0xE8 | `CThumbnailData*` | m_pData | non-owning back pointer to the record (`SetThumbnailData`). |
| +0xF0 | `CSecondaryWindowRepresentation*` | m_pSWR | owned; created by `EnsureSecondaryWindowRepresentation`, released in dtor, in `EnsureVisualBrush` (hidden path) and in `UpdateProperties` (client-area change). |
| +0xF8 | `CBaseObject*` | m_pBrush | owned; the visual brush from `CSecondaryWindowRepresentation::GetBrush` (output param 6). Released in dtor, `OnRootVisualChanged`, and `UpdateProperties` (bit 0x10). |
| +0x100 | `CResource*` | m_pSourceRectRes | owned; brush source rectangle resource (`GetBrush` output 1). Receives opcode 21 in `UpdateSourceRect`. |
| +0x108 | `CResource*` | m_pDestSourceRes | owned; brush resource (`GetBrush` output 2). Receives opcode 21 with `(0,0,w,h)` in `UpdateDestinationRect`. |
| +0x110 | `CResource*` | m_pDestSizeRes | owned; brush resource (`GetBrush` output 4). Receives opcode 22 (clamped destination size) in `UpdateDestinationRect`. |
| +0x118 | `CResource*` | m_pGeometry | owned; rectangle geometry (MIL type `0x2C`), created in `EnsureVisualBrush`, filled by `ResourceHelper::CreateRectangleGeometry` in `UpdateDestinationRect`. |
| +0x120 | `BYTE` | m_fVisible | bool, ctor 1. Set from `record.fVisible` in `UpdateProperties` (bit 8). When 0 the visual drops its instructions and its SWR. |
| +0x128 | | (end) | sizeof 0x128. |

Decompiler index forms: `this[10]` (CVisual**) = +0x50 flags; `this[28]`/`[29]`/`[30]`/`[31]`/`[32]`/`[33]`/`[34]`/`[35]` = +0xE0/+0xE8/+0xF0/+0xF8/+0x100/+0x108/+0x110/+0x118; byte `288` = +0x120.

## Vtable
Primary (`{for CVisual}`) @ `0x7FF72FE2FA0`:
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FC206C` | scalar deleting dtor |
| 1 | +0x08 | `0x7FF72FC2A30` | `Initialize(MIL_CHANNEL*)` → `CVisual::Initialize` (error 0x2E) |
| 3 | +0x18 | `0x7FF72FC3380` | `virtual HRESULT ValidateVisual()` (own) |
| 11 | +0x58 | `0x7FF72FD9B98` | `virtual bool DoHitTest(...)` (own: returns FALSE, `*a3 = NULL`, `*a4 = 0`) |
| others | | | inherited `CVisual` |

Listener (`{for ISecondaryWindowRepresentationChangedListener}`) @ `0x7FF72FE3838`:
| Slot | Address | Method |
|------|---------|--------|
| 0 | `0x7FF72FAB650` | `OnSWRInvalidated(const SWR*)` — **COMDAT-folded**: the same body as `CTopLevelWindow3D::OnSWRInvalidated` (sets dirty `0x80` on the visual) |
| 1 | `0x7FF72FC2AA0` | `OnSizeChanged(const SWR*)` (own) |
| 2 | `0x7FF72FC2A64` | `OnRootVisualChanged(const SWR*)` (own) |

## Methods

### `CThumbnailVisual::CThumbnailVisual()` — 0x7FF72FC29F4 (ctor)
`CVisual::CVisual(this)`; `vptr = {for CVisual} vftable`; `+0x120 = 1`; `+0xE0 = listener vftable`.

### `virtual CThumbnailVisual::~CThumbnailVisual()` — 0x7FF72FC20AC
Sets both vptrs; releases and nulls `+0xF0` (SWR), `+0xF8` (brush), `+0x100`, `+0x108`, `+0x110`, `+0x118`; `CVisual::~CVisual(this)`.

### `virtual HRESULT CThumbnailVisual::Initialize(MIL_CHANNEL* const)` — 0x7FF72FC2A30 (vt[1])
`CVisual::Initialize(this, channel)`; on failure `MIL(0x2E)`.

### `void CThumbnailVisual::SetThumbnailData(CThumbnailData*)` — 0x7FF72FC2A54
`+0xE8 = record`.

### `virtual void CThumbnailVisual::OnRootVisualChanged(const SWR*)` — 0x7FF72FC2A64 (listener[2])
`visual = this - 0xE0`. Release and null `visual+0xF8` (the brush). `CVisual::SetDirtyFlags(visual, 0x1000)` (rebuild the brush and instructions).

### `virtual void CThumbnailVisual::OnSizeChanged(const SWR*)` — 0x7FF72FC2AA0 (listener[1])
`visual = this - 0xE0`; `CVisual::SetDirtyFlags(visual, 0x2000)` (source rectangle). Then `data = *(this+8)` (= the visual's `+0xE8`, the record); if `data->m_fNotify (+0x19) != 0` and `data->m_flagsSet & 1` (destination rect supplied): `PostMessageW(*(HWND*)(data->m_pDestWindow + 0x28), 0x327, *(DWORD*)data, 0)`. (The decompiler dropped the register holding `this`; `*(this+8)` is the reconstruction.) **PORT10:** a shared thumbnail (`m_fShared`, D5a) posts nothing while its representation is being made (`m_pSWR` still null, inside `CSecondaryWindowRepresentation::Create`), as 10240's (udwm 0x1800131B0 tests the listener's SWR): 10240's shell answers `0x327` by asking the size again and making the thumbnail anew, so Windows 7's rule had Alt+Tab drop each shared thumbnail as soon as it was made. `DwmRegisterThumbnail`'s keep Windows 7's rule.

### `void CThumbnailVisual::OnSourceWindowClientMarginsChanged()` — 0x7FF72FD9B70
If `record->m_fSourceClientAreaOnly (+0x43)` is non-zero: `SetDirtyFlags(0x2000)`.

### `HRESULT CThumbnailVisual::UpdateProperties(char mask)` — 0x7FF72FC2C4C
`mask` is the record's change mask (`1` destination, `2` source, `4` opacity, `8` visible, `0x10` client-area-only):
- `mask & 1`: `SetOffset(this, record.rcDestination (left, top))`. Then `SetSize(this, {right-left, bottom-top})` (virtual slot 7, each clamped ≥ 0; error 0x50, return). Then `SetDirtyFlags(0x4000)`.
- `mask & 2`: `SetDirtyFlags(0x2000)`.
- `mask & 0x10`: release and null `+0xF8` (brush) and `+0xF0` (SWR); `SetDirtyFlags(0x1000)`.
- `mask & 4`: `CVisual::SetOpacity(this, record.m_opacity / 255.0)`.
- `mask & 8`: `m_fVisible = (record.m_fVisible != 0)`; `SetDirtyFlags(0x1000)`.
- If `m_fVisible` and the visual has no instructions (`+0xD8 == 0`): `SetDirtyFlags(0x1000)`.

### `HRESULT CThumbnailVisual::UpdateSourceRect()` — 0x7FF72FC2EDC
If `m_pSourceRectRes (+0x100)` is NULL: return S_OK. Build the 40-byte message `{21, h, double x, double y, double w, double h}`:
- If `record.flags & 2` (source rect supplied): `x,y` = `rcSource.left/top`, `w,h` = `rcSource` size (clamped ≥ 0).
- Else: `rc = SWR.GetRelativeWindowRect()`. If `!record.m_fSourceFlag (+0x18)` and the source window's `+0x28` equals the desktop window (`desktop+84 ->+472`): offset `rc` by `(-GetSystemMetrics(SM_XVIRTUALSCREEN), -GetSystemMetrics(SM_YVIRTUALSCREEN))` (`GetSystemMetrics(76)` and `(77)`). Then `x,y,w,h` from `rc` (clamped).
- `CResource::Send(m_pSourceRectRes, msg, 0x28)` (error 0x19E).

### `HRESULT CThumbnailVisual::ValidateVisual()` — 0x7FF72FC3380 (vt[3])
```c
if (flags & 0x1000) { hr = EnsureVisualBrush(); if (hr<0) { MIL(0x89); return hr; } flags &= ~0x1000; }
if (flags & 0x80)   { if (m_pSWR) { hr = CSecondaryWindowRepresentation::Validate(m_pSWR); if (hr<0) { MIL(0x95); return hr; } } flags &= ~0x80; }
if (flags & 0x2000) { hr = UpdateSourceRect(); if (hr<0) { MIL(0x9D); return hr; } flags &= ~0x2000; }
hr = CVisual::ValidateVisual(this); if (hr<0) { MIL(0xA2); return hr; }
if (flags & 0x4000) { hr = UpdateDestinationRect(); if (hr<0) MIL(0xAB); else flags &= ~0x4000; }   // after the base validate
return hr;
```
(`0x4000` is handled after `CVisual::ValidateVisual`, which is the order in the binary.)

### `HRESULT CThumbnailVisual::UpdateDestinationRect()` — 0x7FF72FC3440
Requires `m_pGeometry (+0x118)`, `m_pDestSourceRes (+0x108)` and `m_pDestSizeRes (+0x110)` to be non-NULL; otherwise S_OK.
1. `w = visual.m_size.cx (+0x70)`, `h = visual.m_size.cy (+0x74)`.
2. Build the clip rectangle (PORT10: for a shared thumbnail, `CThumbnailData::m_fShared`, `B = A`: the whole visual, as
   10240's `0x180013BB4` does for a `CDCompThumbnailData`, the application's tree clipping it): `A = (0, 0, w, h)`; `B = (-visual.m_offset.x, -visual.m_offset.y, Wd, Hd)` where `Wd = max(0, rcWindow.right - rcWindow.left - marg.cxRightWidth - marg.cxLeftWidth)` and `Hd = max(0, rcWindow.bottom - rcWindow.top - marg.cyBottomHeight - marg.cyTopHeight)`, with `rcWindow = dst.m_rcWindow (+0x9C)`, `marg = dst.m_margClientRaw (+0xCC)` and `dst = record.m_pDestWindow`: the size of the destination window's client area. `R = IntersectRect(A, B)`.
3. `CResource::Send(m_pDestSourceRes, {21, h, 0.0, 0.0, w, h}, 0x28)` (error 0xE4).
4. `maxW = desktop.+0x48` and `maxH = desktop.+0x4C` (dwords) when `desktop.+0x40` is non-NULL, else 0 (the thumbnail maximum size; `min` clamp, `h`-stored values cap the sizes). `CResource::Send(m_pDestSizeRes, {22, h, double min(w,maxW), double min(h,maxH)}, 0x18)` (error 0xEC).
5. `ResourceHelper::CreateRectangleGeometry(R.left, R.top, R.right, R.bottom, &m_pGeometry)` (error 0xF6).

### `HRESULT CThumbnailVisual::EnsureVisualBrush()` — 0x7FF72FC3710 (private)
- If `m_fVisible == 0`: `ClearInstructions()` (error 0x16B). If `m_pSWR` is set: release and null it. Return.
- Visible: `EnsureSecondaryWindowRepresentation(NULL)` (error 0x13A, return).
- If `m_pBrush == NULL`: `CSecondaryWindowRepresentation::GetBrush(m_pSWR, 2, &+0x100, &+0x108, 0, &+0x110, &+0xF8)` (error 0x145, return). Then `SetDirtyFlags(0x2000)`, `SetDirtyFlags(0x4000)`, `ClearInstructions()` (error 0x152, return).
- If instructions are empty (`+0xD8 == 0`) and `m_pBrush` is set: if `m_pGeometry == NULL`: `CResource::Create(0x2C, channel, &m_pGeometry)` (channel = `visual+0x10 ->+0x10`; error 0x15D). `CDrawGeometryInstruction::Create(m_pBrush, m_pGeometry, &inst)` (error 0x164). `AddInstruction(this, inst)` (error 0x166). Release `inst`.

### `HRESULT CThumbnailVisual::EnsureSecondaryWindowRepresentation(CSecondaryWindowRepresentation** out)` — 0x7FF72FC385C
If `m_pSWR == NULL`: `flags = 0x2 | (record.m_fSourceFlag ? 0x140 : 0) | (record.m_fSourceClientAreaOnly ? 0x4 : 0)`; `CSecondaryWindowRepresentation::Create(flags, this+0xE0 (listener), record.m_pSourceWindow, &m_pSWR)` (error 0x11E). If `out` is non-NULL: `*out = m_pSWR`.

### `void CThumbnailVisual::DoHitTest(...)` — 0x7FF72FD9B98 (vt[11])
Sets `*outVisual = NULL`, `*outTag = 0`, returns FALSE. Thumbnails are not hit-testable.

## Constants, strings, registry values, messages
- Opcodes sent by this class: `21` (0x15, source rectangle: `{21, h, double x, double y, double w, double h}` 40 bytes), `22` (0x16, destination size clamp: `{22, h, double w, double h}` 24 bytes). Both go to the brush resources (`+0x100`, `+0x108`, `+0x110`).
- MIL resource type `0x2C` (44): rectangle geometry.
- Message `0x327` (807) posted to the destination window on size change.
- `GetSystemMetrics(76)` = `SM_XVIRTUALSCREEN`, `GetSystemMetrics(77)` = `SM_YVIRTUALSCREEN`.
- SWR creation flags: `0x2`; `0x140` (= `0x20|0x120`) when the record's source flag is set; `0x4` for client-area-only.
- Dirty bits `0x1000`, `0x2000`, `0x4000`, `0x80` as above.
- Error line arguments as cited.

## Relationships
- Created and initialised by `CThumbnailData::EnsureThumbnailVisual` (`CThumbnailData.c:19..53`). The record owns it (`+0x48`, AddRef).
- Uses `CSecondaryWindowRepresentation` (`Create`, `Validate`, `GetRelativeWindowRect`, `GetBrush`, listener interface `ISecondaryWindowRepresentationChangedListener`), `CDrawGeometryInstruction`, `ResourceHelper::CreateRectangleGeometry`, `CDesktopManager` (channel, maximum thumbnail size), `CWindowData` (destination window frame dwords and HWND).
- `CTopLevelWindow3D` uses the same listener interface and the same SWR type (see its doc).

## Layer 6 findings (re-implementation, `src/CThumbnailVisual.cpp`)
- Field names: `+0xF8` m_pBrush, `+0x100` **m_pSourceRect** (the SWR brush's source rect: `rcSource`, or the
  source's relative window rect), `+0x108` **m_pDestRect** (the brush viewport, `(0, 0, cx, cy)`), `+0x110`
  **m_pRenderSize** (the cached image's render size, clamped to the max texture size), `+0x118` m_pGeometry.
- `GetBrush(2, ...)`: 2 is `MilStretch::Uniform`; the NULL argument is the opacity resource (the visual's own
  opacity is used instead).
- `UpdateSourceRect` compares the source window's HWND with `CWindowList::m_hwndShell` (`desk+0x2A0 -> +0x1D8`).
- Message 0x327 is undocumented; `/src` calls it `WM_DWMTHUMBNAILSIZECHANGED` (our name; the SDK has none). wParam = the low DWORD of
  the thumbnail id.
- Windows 7 VM (2026-10-16): `DwmRegisterThumbnail` thumbnails of a live window and of a forced-iconic window
  render identically to the original udwm. That run also found a layer 4 bug: our
  `MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES` was padded to 60 bytes, but the dispatcher accepts exactly
  57, so every `DwmUpdateThumbnailProperties` failed with ERROR_BAD_LENGTH (fixed; `src/DwmMessages.h` now asserts
  every size the sync dispatcher checks).

## Re-implementation notes
- The listener is the second base subobject at `+0xE0`; the back-cast `this - 0xE0` is part of the contract. `OnSWRInvalidated` is shared with `CTopLevelWindow3D` in the binary; a port may keep one implementation.
- `ValidateVisual` order matters: brush (0x1000), SWR (0x80), source rect (0x2000), base validate, destination rect (0x4000).
- `UpdateDestinationRect` clips the destination against the destination window's frame using the dwords listed above; these are unaligned or packed window fields, so keep the exact offsets from `CWindowData`.
- The brush resources are three separate MIL resources (source rect, destination source, destination size) filled by `GetBrush`; keep the output order.

## Open questions
None open.

Resolved:
1. ~~`CWindowData` fields `+0x9C..+0xD8`~~ resolved from `CWindowData.md`: `+0x9C` is `m_rcWindow` (`IDwmWindow::GetRect`) and `+0xCC` `m_margClientRaw` (`GetClientMargins`, the frame widths around the client area). So the thumbnail is clipped to the destination's client area.
2. ~~`UpdateDestinationRect` intersection and maxima~~ resolved: `IntersectRectT<MilPointAndSizeL>(out, a, b)` is commutative, so the operand order doesn't matter. The desktop maxima `+0x48`/`+0x4C` are the max texture width and height from `StartupInfo` (see `CDesktopManager.md`). They're applied only when the desktop render target exists.
3. ~~`GetBrush`'s argument `2` and the unused zero argument~~ resolved: `MilStretch::Uniform`, and no opacity resource.

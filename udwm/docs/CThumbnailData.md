# CThumbnailData

**Base:** none (plain record, no vtable or refcount) · **Implements:** none · **Size:** 0x50 bytes (80) (from `CWindowList::RegisterThumbnail`, `CWindowList.c:4095`: `RtlInsertElementGenericTable(this+0x110, key, 80)`, the element itself is the record)
**Source:** `../shared/dll/udwm/export/classes/CThumbnailData.c` (2 functions: `EnsureThumbnailVisual`, `UpdateProperties`). Backs the DWM thumbnail API (`DwmRegisterThumbnail` / `DwmUpdateThumbnailProperties` / `DwmUnregisterThumbnail`, handled as `MILCMD_DWM_REDIRECTION_*` commands in `CWindowList`).

## Purpose
One registered DWM thumbnail: a live mirror of a source window's client or frame content, drawn inside a destination window. The record stores the property set supplied by the thumbnail API (`DWM_THUMBNAIL_PROPERTIES`: destination rectangle, source rectangle, opacity, visibility, client-area-only) plus the two window references. Its render side is a `CThumbnailVisual` that it creates lazily (`EnsureThumbnailVisual`) and drives with `UpdateProperties`. Records are stored by value in the `RTL_GENERIC_TABLE` at `CWindowList+0x110`, keyed by the 64-bit id from the register message (the client's `HTHUMBNAIL`, see open question 3). Window-side lists of thumbnails (`CWindowData+0x168` for thumbnails whose source is this window and `CWindowData+0x188` for thumbnails shown in it; `CWindowList.c:4095-4250`) hold pointers to these records.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `LARGE_INTEGER` | m_id | the table key: the 64-bit id from `MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL+0x04`, used by every later update, query and unregister. `CThumbnailVisual::OnSizeChanged` passes its low DWORD as `wParam` of the posted notification. |
| +0x08 | `CWindowData*` | m_pDestWindow | the window that shows the thumbnail (`hwndDestination`, message `+0x0C`). Its HWND is at `+0x28` (used for `PostMessageW`); its frame/client dwords at `+0x9C..+0xD8` are used to clip the destination rectangle (`CThumbnailVisual::UpdateDestinationRect`). |
| +0x10 | `CWindowData*` | m_pSourceWindow | the window whose content is shown (`hwndSource`, message `+0x14`). Passed to `CSecondaryWindowRepresentation::Create` (SWR); its `+0x28` is compared with the desktop window pointer (`desktop+84 ->+472`). |
| +0x18 | `BYTE` | m_fSourceFlag | message `+0x1C` != 0; only accepted from dwm.exe's own process. When set the SWR is created with flags `0x140` and the source rectangle is not offset by the virtual screen. |
| +0x19 | `BYTE` | m_fNotify | message `+0x20` != 0; enables the private message 0x327 that `CThumbnailVisual::OnSizeChanged` posts to the destination window. |
| +0x1A | `DWORD` | m_flagsSet | bitmask of properties that have been supplied at least once: `0x1` destination rect, `0x2` source rect, `0x4` opacity, `0x8` visible, `0x10` client-area-only. Each is OR-ed in by `UpdateProperties`; a change is detected by comparing with the stored value. |
| +0x1E | `RECT` | m_rcDestination | `DWM_THUMBNAIL_PROPERTIES.rcDestination`. Unaligned (offset 30). |
| +0x2E | `RECT` | m_rcSource | `DWM_THUMBNAIL_PROPERTIES.rcSource`. Unaligned (offset 46). |
| +0x3E | `BYTE` | m_opacity | `DWM_THUMBNAIL_PROPERTIES.opacity` (0..255). |
| +0x3F | `DWORD` | m_fVisible | `fVisible` (unaligned, offset 63). |
| +0x43 | `DWORD` | m_fSourceClientAreaOnly | `fSourceClientAreaOnly` (unaligned, offset 67). |
| +0x47 | `BYTE` | m_fShared | **OpenDWM (PORT10)**, padding in the original: a shared thumbnail (`CWindowList::RegisterSharedThumbnailVisual`, D5a; 10240's `CDCompThumbnailData` +34), whose visual hangs under a visual of the destination application's DirectComposition tree (`AttachToSharedVisual`, `DetachFromSharedVisual`: dwmcore's `VISUAL_ATTACHTOSHAREDVISUAL`, `VISUAL_DETACHFROMSHAREDVISUAL`) instead of in the destination window. |
| +0x48 | `CThumbnailVisual*` | m_pVisual | the render visual, created by `EnsureThumbnailVisual`; AddRef'd (the record holds a reference). |
| +0x50 | | (end) | sizeof 0x50. |

`DWM_THUMBNAIL_PROPERTIES` input layout used by `UpdateProperties` (Win7): `dwFlags` +0, `rcDestination` +4, `rcSource` +0x14, `opacity` +0x24, `fVisible` +0x28, `fSourceClientAreaOnly` +0x2C (size 0x30). The `dwFlags` bits are `DWM_TNP_RECTDESTINATION` 0x1, `DWM_TNP_RECTSOURCE` 0x2, `DWM_TNP_OPACITY` 0x4, `DWM_TNP_VISIBLE` 0x8, `DWM_TNP_SOURCECLIENTAREAONLY` 0x10.

## Vtable
No vtable (plain record).

## Methods

### `HRESULT CThumbnailData::EnsureThumbnailVisual()` — 0x7FF72FC2C08
Creates the render visual on first use. Does nothing if `m_pVisual` (+0x48) is already set.
1. `channel = CDesktopManager::s_pDesktopManagerInstance->+0x20` (the desktop's MIL channel).
2. `visual = g_pProcessHeap->AllocClear(296)` (vt+0x10); `CThumbnailVisual::CThumbnailVisual(visual)` (ctor, see CThumbnailVisual.md). Failure: `E_OUTOFMEMORY` (line 0x20).
3. `visual->vt[1](channel)` (Initialize; error line 0x20 on failure, then release).
4. `CThumbnailVisual::SetThumbnailData(visual, this)` (sets the visual's data pointer).
5. `CThumbnailVisual::UpdateProperties(visual, m_flagsSet)` (error line 0x1660): applies all stored properties to the visual (the decompiler lost the visual register; the call is `UpdateProperties(visual, *(DWORD*)(this+0x1A))`).
6. On success: `m_pVisual = visual`, `AddRef(visual)`. (The visual is released on failure.)
Returns the HRESULT.

### `HRESULT CThumbnailData::UpdateProperties(const DWM_THUMBNAIL_PROPERTIES* p)` — 0x7FF72FC2D98
Merges the supplied properties into the record and forwards the change mask to the visual (if one exists).
- `dwFlags & 1`: `changed = !EqualRect(m_rcDestination, p->rcDestination) || !(m_flagsSet & 1)`; `m_flagsSet |= 1`; copy the rectangle. Mask bit 1 if changed.
- `dwFlags & 2`: same for `m_rcSource` (mask bit 2). Flag `0x2`.
- `dwFlags & 4`: `changed = m_opacity != p->opacity || !(m_flagsSet & 4)`; flag `0x4`; store the byte (mask bit 4).
- `dwFlags & 8`: `changed = m_fVisible != p->fVisible || !(m_flagsSet & 8)`; flag `0x8`; store (mask bit 8).
- `dwFlags & 0x10`: `changed = m_fSourceClientAreaOnly != p->fSourceClientAreaOnly || !(m_flagsSet & 0x10)`; flag `0x10`; store (mask bit 0x10).
- If `m_pVisual`: `CThumbnailVisual::UpdateProperties(m_pVisual, mask)` (error 0x1643).
Note: the `changed` test uses `!(m_flagsSet & bit)` so the first update always forces a visual update.

## Constants, strings, registry values, messages
- `DWM_TNP_*` flag values as above (Win7 `dwmapi`/`dwm.h` names).
- Posted message `0x327` (807) to the destination window's HWND (`m_pDestWindow->+0x28`) on size changes, see CThumbnailVisual.md.
- Table element size `80` (0x50) in `RtlInsertElementGenericTable`.

## Relationships
- Stored in `CWindowList`'s `RTL_GENERIC_TABLE` at `CWindowList+0x110`. Created by `CWindowList::RegisterThumbnail` (`CWindowList.c:4095`), which sets the fields, calls `EnsureThumbnailVisual` (`CWindowList.c:4247`) and `CTopLevelWindow::OnThumbnailAdded(destination, record+0x48)` (`CWindowList.c:4251`).
- `CWindowList::UpdateThumbnailProperties` (`CWindowList.c:2486`) calls `UpdateProperties` (`CWindowList.c:2513`).
- `CWindowList::UpdateThumbnailsForNewWindow` (`CWindowList.c:2382`) calls `EnsureThumbnailVisual` for new windows (`CWindowList.c:2404`).
- `CWindowList::UnregisterThumbnail(CThumbnailData*)` (0x7FF72FC1EE4) tells the destination's `CTopLevelWindow` (`OnThumbnailRemoved`), removes the record from both windows' lists, releases the visual and deletes the table element.
- Uses `CThumbnailVisual` (owned via +0x48), `CSecondaryWindowRepresentation` (through the visual), `CDesktopManager` (channel at `+0x20`, the maximum thumbnail size at `+0x48`/`+0x4C`).

## Layer 6 findings
- Confirmed by `CWindowList::RegisterThumbnail` (layer 4): `+0x08` is the destination `CWindowData`, `+0x10` the
  source, `+0x00` the 64-bit id (the high DWORD is the registering process id; its low DWORD is the wParam of
  message 0x327), `+0x18` the registration's source flag (accepted only from dwm's own process; it makes the SWR
  ForceLive | NoDesktopResize), `+0x19` the notify flag.
- `UpdateProperties` passes the changed-property mask to `CThumbnailVisual::UpdateProperties`.

## Re-implementation notes
- The record is copied by value into the RTL table; the pointer returned to the API is the record address. Keep the record's lifetime tied to `UnregisterThumbnail`, and note the visual is created lazily, so records without a visual are valid.
- The `m_flagsSet` mask must be cleared only on unregister; `changed` tests depend on it.
- The rectangles are unaligned inside the record (offsets 0x1E, 0x2E, 0x3F, 0x43). Use packed copies (`memcpy`) rather than typed `RECT` members, or add `#pragma pack` for the record.
- `m_pVisual` has no destructor here; `CWindowList::UnregisterThumbnail` releases it before deleting the table element.

## Open questions
None open.

Resolved:
1. ~~`+0x08` / `+0x10` as `CWindowData*`~~ resolved (`CWindowList::RegisterThumbnail`, 0x7FF72FC3114): the record is built as `{id = msg+0x04, +0x08 = GetSyncedWindowDataByHwnd(msg+0x0C), +0x10 = GetSyncedWindowDataByHwnd(msg+0x14), +0x18 = msg+0x1C != 0, +0x19 = msg+0x20 != 0}`, so `+0x08` is the destination's `CWindowData` and `+0x10` the source's.
2. ~~Meaning of `+0x18` and `+0x19`~~ resolved from their only uses. `+0x18` is accepted only when the caller is dwm.exe's own process (`GetCurrentProcessId()` check in `RegisterThumbnail`); it selects SWR flags `0x140` and an unshifted source rectangle. `+0x19` gates the private message 0x327 (one past `WM_DWMSENDICONICLIVEPREVIEWBITMAP`, not in the SDK) that tells the destination its thumbnail's size changed. Neither field has a name in the binary; the names are ours.
3. ~~The thumbnail handle value~~ resolved as far as udwm goes: the id is whatever the client puts in the register message, and every later command (`UPDATETHUMBNAIL`, `UNREGISTERTHUMBNAIL`, `QUERYTHUMBNAILTYPE`) looks the record up by the same 64-bit value, so it is the client's `HTHUMBNAIL`, not an index udwm assigns. How dwmapi generates it is outside the analysed binaries. The 0x327 notification carries its low DWORD.

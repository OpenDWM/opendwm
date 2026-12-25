# CWindowList

**Base:** none (plain C++ class, no `CBaseObject` refcount) · **Implements:** `IDwmRedirectionClient` (the object passed to `dwmredir!DwmRedirectionManagerInitialize`) and the IDwmWindow notification sink (the 38-slot vtable below; `IDwmWindow` itself is dwmredir's `CMilWindowContext`, see `CWindowData.md`, "IDwmWindow") · **Size:** 0x1E0 bytes (480) in the original (ours 0x200: OpenDWM's `m_sharedThumbnails`), from `CDesktopManager::Create` (`CDesktopManager.c:1549`, `AllocClear` on `WPF::g_pProcessHeap`); pointer stored at `CDesktopManager+0x2A0`.
**Source:** `../shared/dll/udwm/export/classes/CWindowList.c` (98 functions; the scalar/vector deleting destructor thunk `7FF72FC0860` lives in `_global.c`)

## Purpose
`CWindowList` is the single owner of udwm's view of every top-level window and every "sprite" (HWND-less composition object). It is the sink for the window notifications that the dwm/win32k side sends (create, destroy, show/hide, move/size, z-order, style, activation, alpha, clip, GDI surface, ...). Each notification resolves the `IDwmWindow` to its udwm record `CWindowData` (through `IDwmWindow::GetContext`, creating one on demand) and refreshes that record from the `IDwmWindow` getters, then propagates the change into the visual tree (`CTopLevelWindow`, `CTopLevelWindow3D`, `CWindowIconic`, `CWindowSnapshot`), `CFlip3D`, `CLivePreview`, `CIconicBitmapRegistry` and the thumbnail machinery.
It is also the `IDwmRedirectionClient` that dwmredir calls back: `ProcessAsyncDwmMessage` / `ProcessSyncDwmMessage` / `ProcessBackChannelMessage` decode `DWMCMD` messages (`MILCMD_DWM_REDIRECTION_*`) coming from the client-side redirection layer (window attributes, hit tests, thumbnails, iconic bitmaps, colorization, magnifier, Flip3D, live preview, window-arrangement transitions, startup/mode/settings). A single process-wide instance lives at `CDesktopManager::s_pDesktopManagerInstance + 0x2A0` and is guarded by `CDesktopManager::s_csDwmInstance` (every public entry does `EnterCriticalSection`/`LeaveCriticalSection` on it).

It owns:
- the circular, Z-ordered list of `CWindowData` records (head sentinel at `this+0x08`), bottom to top: `head.Flink` is the bottom-most window (see `ZOrder`);
- a set of generic tables (pending-destroy sprites, thumbnail registry keyed by 64-bit id, maximized windows);
- an iconic-bitmap DynArray (windows whose `IDwmWindow` reports an iconic bitmap);
- the desktop-window HWND (`this+0x1D8`), the base-thumbnail-destination used for cycle detection, the window-arrangement transition object, and the startup-in-progress flag.

## Field layout
Offsets are byte offsets. `LIST_ENTRY` = `{Flink, Blink}`. `RTL_GENERIC_TABLE` objects are handled by `ntdll!Rtl*GenericTable`. `DynArrayImpl<0>` = `{T* data (+0x00); cap DWORD (+0x14); count DWORD (+0x18)}` (inferred from every use).

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CWindowList::vftable` @ `7FF72FE2740` |
| +0x08 | LIST_ENTRY.Flink | m_listHead.Flink | head sentinel of the window list; `head.Flink` is the bottom-most window. Points to the first `CWindowData` (its `+0x00`) |
| +0x10 | LIST_ENTRY.Blink | m_listHead.Blink | tail: the top-most window. Initialised to `this+8` (empty list) |
| +0x18 .. +0xA7 | | | not referenced |
| +0xA8 | DynArray<CWindowData*> | m_pendingSprites | queued sprites for `DestroyPendingSprites` (`QueueDestroySprite`); count +0xC0, cap +0xBC |
| +0xC8 | RTL_GENERIC_TABLE | m_pendingDestroySprites | sprites marked `+0x1D0 & 4` by `DestroySprite`; key = `CWindowData*` (pointer compare). Destroyed in `~CWindowList` (`this+25`) |
| +0x110 | RTL_GENERIC_TABLE | m_thumbnails | thumbnail registry. Element = 80-byte `CThumbnailData` (key = 64-bit thumbnail id at element+0). `CompareTableData` = `CGenericTableMap<_LARGE_INTEGER,CThumbnailData>` |
| +0x158 | BYTE | m_bStartupOwned | set by `StartupBegin` when it was the one that set desk+0x318 bit 0x10; cleared by `StartupEnd` |
| +0x160 | CWindowData* | m_pBaseThumbDest | temporary "base destination" while `RegisterThumbnail` runs the cycle check (`IsBaseThumbnailDestinationReachable`); NULL otherwise |
| +0x168 | RTL_GENERIC_TABLE | m_maximizedWindows | set of `CWindowData*` whose `+0x1D1 & 8` is set (visible and maximized, with a redirection handle). Non-empty ⇒ `CDesktopManager+0x18` = 1 |
| +0x1B0 | DynArray<CWindowData*> | m_iconicBitmapWindows | windows with `+0x1D2 & 4` (have iconic bitmap). Used by `HasIconicBitmapChange` and `FindTabWindowData` (searches by `+0x28` HWND) |
| +0x1D0 | CWindowArrangementTransition* | m_pArrangement | created on first arrangement notification (32-byte heap object) |
| +0x1D8 | HWND | m_hwndShell | the shell/desktop window (set by `ShellWindowChange`, initial `-1`). `CWindowData` with `+0x28 == this+0x1D8` triggers `UpdateDesktopWindowReplacement` |
| +0x1E0 | DynArray<CThumbnailData*> | m_sharedThumbnails | **OpenDWM (PORT10)**: the shared thumbnails (`RegisterSharedThumbnailVisual`), elements of the thumbnail table, rendered by `RenderSharedThumbnails` |
| +0x200 | DynArray<CVirtualDesktopThumbnail*> | m_virtualDesktops | **OpenDWM (PORT10)**: the virtual desktops shown in applications' trees (`RegisterSharedVirtualDesktopVisual`, D5b; `CVirtualDesktopThumbnail.md`), rendered by `RenderSharedThumbnails` too. Ours is 0x220 bytes |

Notes:
- `CWindowList+0x1B0` (iconic set) and `CWindowData+0x1B0` (owned windows) are different objects that happen to share an offset; both are `DynArray`s.

## Vtable
`CWindowList::vftable` at `7FF72FE2740`. Slot = offset / 8.

| Slot | Offset | Address | Method | Caller / role |
|------|--------|---------|--------|---------------|
| 0 | +00 | 7FF72FDA240 | `CreateWindow(IDwmWindow*)` | notification: window created (no list insert, see below) |
| 1 | +08 | 7FF72FA2308 | `DestroyWindow(IDwmWindow*)` | notification: window destroyed |
| 2 | +10 | 7FF72FAF8C0 | `CreateSprite(IDwmWindow*)` | notification: HWND-less composition object created |
| 3 | +18 | 7FF72FBAC14 | `DestroySprite(IDwmWindow*)` | notification: sprite destroyed |
| 4 | +20 | 7FF72FAF6D0 | `ShowHide(IDwmWindow*)` | visibility change (`IDwmWindow::IsVisible`) |
| 5 | +28 | 7FF72FA67B0 | `MoveSize(IDwmWindow*)` | window rect change |
| 6 | +30 | 7FF72FA3738 | `ZOrder(IDwmWindow*, IDwmWindow* insertAfter)` | z-order change |
| 7 | +38 | 7FF72FA2298 | `ReparentingFromDesktop(IDwmWindow*)` | releases `CWindowData+0x110` (GDI surface resource) |
| 8 | +40 | 7FF72FA1220 | `StyleChange(IDwmWindow*)` | style / ex-style / flags |
| 9 | +48 | 7FF72FA1FA4 | `OwnerChange(IDwmWindow*, IDwmWindow* owner)` | owner change |
| 10 | +50 | 7FF72FA2208 | `ClientMarginsChange(IDwmWindow*)` | client margins |
| 11 | +58 | 7FF72FBC700 | `ClientGlassChange(IDwmWindow*)` | glass margins |
| 12 | +60 | 7FF72FA5F6C | `ActivationChange(IDwmWindow*)` | active flag |
| 13 | +68 | 7FF72FBBE54 | `AlphaChange(IDwmWindow*)` | source constant alpha + flag |
| 14 | +70 | 7FF72FB404C | `BlurBehindChange(IDwmWindow*, DWM_BLURBEHIND const*)` | DWM blur-behind |
| 15 | +78 | 7FF72FAF788 | `ClipChange(IDwmWindow*)` | clip region resource |
| 16 | +80 | 7FF72FBC9A0 | `DXContentChange(IDwmWindow*)` | DX content flag |
| 17 | +88 | 7FF72FDA8B0 | `ContentProtectionChange(IDwmWindow*)` | content protection flag |
| 18 | +90 | 7FF72FAFD40 | `GDISurfaceChange(IDwmWindow*)` | GDI surface resource + size |
| 19 | +98 | 7FF72FDA978 | `GhostChange(IDwmWindow*)` | sets ghost bit (no getter) |
| 20 | +A0 | 7FF72FC4B60 | `ForceIconicRepresentationChange(IDwmWindow*)` | force-iconic flag |
| 21 | +A8 | 7FF72FB58B8 | `Flip3DWindowPolicyChange(IDwmWindow*)` | Flip3D policy DWORD |
| 22 | +B0 | 7FF72FBCA60 | `ForceDisconnectClientNode(IDwmWindow*)` | drops client node, updates scene |
| 23 | +B8 | 7FF72FA6AF0 | `HasIconicBitmapChange(IDwmWindow*)` | iconic-bitmap flag + set maintenance (also called virtually from `SyncWindowData`) |
| 24 | +C0 | 7FF72FDAAA4 | `TransitionsForceDisabledChange(IDwmWindow*)` | transitions bit |
| 25 | +C8 | 7FF72FB4188 | `LivePreviewExcludeChange(IDwmWindow*)` | live-preview exclude bit |
| 26 | +D0 | 7FF72FB5828 | `ForceActiveWindowAppearanceChange(IDwmWindow*)` | force-active bit |
| 27 | +D8 | 7FF72FDA9FC | `DisallowPeekChange(IDwmWindow*)` | disallow-peek bit |
| 28 | +E0 | 7FF72FDAB50 | `GetWindowBounds(HWND, RECT*)` | IDwmRedirectionClient query (not a notification) |
| 29 | +E8 | 7FF72FDAC7C | `GetClientVideoMemory(IDwmWindow*, uint64*)` | query: bytes = 4*w*h of the snapshot rect |
| 30 | +F0 | 7FF72FA6400 | `ProcessAsyncDwmMessage(DWMCMD, void const*, uint size, bool privileged)` | IDwmRedirectionClient async messages |
| 31 | +F8 | 7FF72FBC050 | `ProcessSyncDwmMessage(DWMCMD, void*, uint size, bool privileged, ulong pid, REMOTE_PORT_VIEW const*, long* hr, uint* outSize)` | sync messages with reply |
| 32 | +100 | 7FF72FA7C48 | `ProcessBackChannelMessage(MIL_MESSAGE const*)` | MIL back channel (device state, round-trip reply) |
| 33 | +108 | 7FF72FA11D8 | `UpdateScene()` | takes the DWM lock and calls `CDesktopManager::UpdateSceneImpl` |
| 34 | +110 | 7FF72FC3DF0 | `ParametrizedRenderingChange(IDwmWindow*)` | parametrized-rendering params (double) |
| 35 | +118 | — | `CloakChange(IDwmWindow*)` | **OpenDWM (PORT10), not in the original**: the window was cloaked or uncloaked (10240 `0x18002AA20`). After Windows 7's slots; OpenDWM's dwmredir calls it only for a cloak message, which Windows 7 never sends |
| 36 | +120 | — | `RegisterSharedThumbnailVisual(HWND, HWND, BOOL, BOOL, DWM_THUMBNAIL_PROPERTIES const&, LARGE_INTEGER, HANDLE)` | **OpenDWM (PORT10), not in the original**: a thumbnail in an application's DirectComposition tree (10240 `0x18002BF40`; D5a) |
| 37 | +128 | — | `RegisterSharedVirtualDesktopVisual(HWND, LARGE_INTEGER, HANDLE)` | **OpenDWM (PORT10), not in the original**: a virtual desktop in an application's DirectComposition tree (10240 `0x180079460`; D5b) |
| 38 | +130 | — | `AccentPolicyChange(IDwmWindow*)` | **OpenDWM (PORT10), not in the original**: the window's accent policy changed (10240 `0x18002B1D0`). OpenDWM's dwmredir calls it only for an accent message, which Windows 7 never sends |
| 39 | +138 | 7FF72FC0860 | `vector deleting destructor(uint)` | `~CWindowList` then heap free (called by `CDesktopManager` with flag 1). Slot 35 (`+0x118`) in the original, before OpenDWM's four |

### IDwmWindow notification to getter mapping
Most notifications call `GetSyncedWindowData(this, a2, strict, &data)` and then read one or more IDwmWindow getters (`w->vt[slot]`). The table lists the getters per notification. `GhostChange`, `ZOrder` (no getter), `ForceDisconnectClientNode` and `OwnerChange` (no getter of their own) are the exceptions. The full IDwmWindow slot contract is in `CWindowData.md` ("IDwmWindow"); the field each getter feeds is in `CWindowData.md`.

| Notification (CWindowList slot) | IDwmWindow getter slot(s) | Written to |
|---|---|---|
| ShowHide (4) | +0x38 bool | `CWindowData+0x1D0 & 1` |
| ActivationChange (12) | +0x70 bool | `+0x1D0 & 2` |
| StyleChange (8) | +0x20 DWORD, +0x28 DWORD, +0x30 DWORD, +0x88 bool, +0x90 bool | `+0x64`, `+0x68`, `+0x6C`, `+0x1D0 & 0x10`, `+0x1D1 & 1` |
| MoveSize (5) | +0x40 RECT, +0x48 RECT, +0x50 RECT | `+0x9C`, `+0xAC`, `+0xBC` |
| ClientMarginsChange (10) | +0x58 int[4], +0x60 int | `+0xCC..0xDB`, `+0xEC` |
| ClientGlassChange (11) | +0x80 int[4] | `+0xDC..0xEB` |
| AlphaChange (13) | +0x78 BYTE, +0xA8 bool | `+0xF0`, `+0x1D1 & 0x80` |
| ClipChange (15) | +0x108 (channel, out UINT) | `+0x100` (CResource) |
| DXContentChange (16) | +0x98 bool | `+0x1D1 & 0x40` |
| ContentProtectionChange (17) | +0xA0 bool | `+0x1D4 & 1` |
| GDISurfaceChange (18) | +0x110 (channel, out UINT), +0x118 (out DWORD, DWORD), +0xE8 bool | `+0x110`, `+0x108/+0x10C`, `+0x1D3 & 0x10` |
| ForceIconicRepresentationChange (20) | +0xB0 bool | `+0x1D1 & 2` |
| Flip3DWindowPolicyChange (21) | +0xB8 DWORD | `+0x88` |
| HasIconicBitmapChange (23) | +0xC0 bool | `+0x1D2 & 4` |
| TransitionsForceDisabledChange (24) | +0xC8 bool | `+0x1D0 & 0x20` |
| LivePreviewExcludeChange (25) | +0xD0 bool | `+0x1D2 & 0x80` |
| ForceActiveWindowAppearanceChange (26) | +0xD8 bool | `+0x1D3 & 0x80` |
| DisallowPeekChange (27) | +0xE0 bool | `+0x1D4 & 2` |
| ParametrizedRenderingChange (34) | +0x128 bool, +0x130 bool, +0x138 double | `+0x1D4 & 8`, `& 0x10`, `+0x1D8` |
| CloakChange (35, OpenDWM) | +0x140 bool (`IsCloaked`, OpenDWM's slot) | `+0x1D4 & 0x20` |
| AccentPolicyChange (38, OpenDWM) | +0x148 `ACCENT_POLICY` (`GetAccentPolicy`, OpenDWM's slot) | `+0x214` (`m_accent`) |
| SyncWindowData (called by GetSyncedWindowData and by several notifications) | +0x10 QWORD, +0x40/+0x48/+0x50 RECT, +0x20/+0x28/+0x30 DWORD, +0x38 bool, +0x68 bool, +0x70 bool, +0x78 BYTE, +0xB0 bool, +0xB8 DWORD, +0xC8 bool, +0xD0 bool, +0xD8 bool; OpenDWM, off Windows 7 only: +0x140 bool, +0x148 `ACCENT_POLICY` | full refresh of the record |

## Methods

Conventions: "data" = a `CWindowData*` resolved via `GetSyncedWindowData`. "desk" = `CDesktopManager::s_pDesktopManagerInstance`. Every `Sync*` helper sets `MilInstrumentationCheckHR(5, ..., line)` on error; the line numbers are not reproduced here.

### Window lookup and creation

#### `HRESULT CWindowList::GetSyncedWindowData(IDwmWindow* w, bool strict, CWindowData** out)` — 0x7FF72FA1038
- `d = w->GetClientData()` (vt+0x08). If `d != NULL`, or `strict && !w->GetSpriteHandle()` (vt+0x10; window has no sprite), return `*out = d` (may be NULL), S_OK.
- Otherwise allocate 0x218 (536) bytes with `heap->vt[+0x10]` (AllocClear); construct with `CWindowData::CWindowData`. If allocation fails: `*out` untouched, E_OUTOFMEMORY (0x8007000E).
- `d->+0x18 = w` (back pointer); `w->SetClientData(d)` (vt+0x00); `d->+0x28 = w->GetWindowHandle()` (vt+0x18).
- `hr = SyncWindowData(this, w, d)`. On failure: logs and returns `hr` without setting `*out` (the new record is leaked; see open questions). On success `*out = d`.
- The new record is NOT inserted into the window list here. Insertion happens on the first `ZOrder` (see `ZOrder`).

#### `HRESULT CWindowList::CreateWindow(IDwmWindow* w)` — 0x7FF72FDA240 (vt+0x00)
- Asserts (`AssertW`, "pwdData == 0", `windowlist.cpp` line 0x23A) if `w->vt[+0x08]()` is non-NULL.
- Allocates and constructs a `CWindowData`, sets `+0x18 = w`, calls `w->vt[+0x00](w, d)`, sets `+0x28 = w->vt[+0x18]()`. Does not call `SyncWindowData`, does not link into the list, does not touch visuals. Failure: E_OUTOFMEMORY.

#### `HRESULT CWindowList::SyncWindowData(IDwmWindow* w, CWindowData* d)` — 0x7FF72FA6924
Full refresh of a record from the IDwmWindow (returns S_OK always):
- `d->+0x20 = w->vt[+0x10]()` (QWORD, redirection handle; 0 = not redirected).
- `w->vt[+0x40](w, &d->+0x9C)` RECT; `vt[+0x48](w, &d->+0xAC)` RECT; `vt[+0x50](w, &d->+0xBC)` RECT.
- `d->+0x64 = vt[+0x20]()` (style); `d->+0x68 = vt[+0x28]()` (ex-style); `d->+0x6C = vt[+0x30]()`.
- Flags into `+0x1D0`: bit0 ← `vt[+0x38]` (visible); bit3 ← `vt[+0x68]`; bit1 ← `vt[+0x70]` (active); bit5 ← `vt[+0xC8]`. Bit7 of `+0x1D2` ← `vt[+0xD0]` (live-preview exclude); bit7 of `+0x1D3` ← `vt[+0xD8]`.
- Flags into `+0x1D1`: bit1 ← `vt[+0xB0]` (force iconic).
- `d->+0xF0 = vt[+0x78]()` (BYTE source constant alpha).
- `d->+0x88 = vt[+0xB8]()` (Flip3D policy DWORD).
- Calls `this->vt[+0xB8](this, w)` = `HasIconicBitmapChange(w)` (virtual self-call; maintains iconic list), then `CheckForMaximizedChange(d)`.
- OpenDWM (PORT10), off Windows 7 only (its dwmredir lacks the slots): `+0x1D4` bit 0x20 ← `vt[+0x140]` (cloaked);
  `d->+0x214` ← `vt[+0x148]` (the accent policy, `../../docs/accent-plan.md`).
- `d->+0xA0`..: copies `+0x9C` RECT into `d->+0x30` (visual rect); `d->+0xF4 = GetWindowThemeAttributes(d->hwnd)`.

#### `HRESULT CWindowList::GetSyncedWindowDataByHwnd(HWND h, CWindowData** out)` — 0x7FF72FA6390
- `*out = NULL`. If `h != NULL`: `w = desk->mgr->vt[+0x08](mgr, h)` (IDwmRedirectionManager::GetWindow — the HWND argument is missing from the Hex-Rays output; `CMagnifierControl.c:495` shows `(mgr, HWND)`); if `w`, `GetSyncedWindowData(this, w, strict=0, out)`.
- `mgr` = `desk+0x38`.

#### `CWindowData* CWindowList::FindWindowDataByHwnd(HWND h)` — 0x7FF72FC10FC
Linear walk of the window list (`head.Flink` to head), returns the first record with `+0x28 == h`. Only finds records that have been linked (see `ZOrder`). Used by `CLivePreview`, `CWindowArrangementTransition`, `CWindowData::GetMDIOwner`.

#### `CWindowData* CWindowList::FindTabWindowData(HWND h)` — 0x7FF72FDAE80
Linear search of `m_iconicBitmapWindows` (`this+0x1B0`) for `+0x28 == h`. Returns NULL if absent. Takes the DWM lock.

### Visibility, z-order, owners

#### `CWindowList::ShowHide(CWindowData* d)` (internal) — 0x7FF72FAF358
Called from the notification `ShowHide(IDwmWindow*)` (slot 4), from `CreateSprite`, from `ImmediateDestroySprite` (when the record was visible), and from `CheckForMaximizedChange` callers.
- If `IsSpecialViewWindow(d)` (`d->+0x28 == desk+0x340` or `== desk+0x348`):
  - if `d->+0x28 == desk+0x340` and the Flip3D visual is in the scene (`CFlip3D+0x18` = its parent) then move the **Flip3D visual** (`desk+0x2A8`, kept in `r11` across the call, asm 0x7FF72FCE973) right above `FindPrecedingVisibleWindow(d)` (`VisualCollection::InsertRelative(root+0x20, flip3d, prev, 1, 1)`).
  - then (common path, see below) `CFlip3D::OnWindowShowHide(flip3d, d, &skip)`; if `!skip`, `CLivePreview::OnWindowShowHide(lp, d, &handled, 0)`; if `!handled` and `d->+0x128` exists, `CTopLevelWindow3D::ShowWindow(d->+0x128, 0, 0)`.
- Otherwise (normal window): if `d->+0x120` (CTopLevelWindow) is NULL, create it:
  - `CTopLevelWindow::Create(desk->channel(+0x20), &tlw)`; `tlw->SetWindowData(d)`.
  - allocate 312 (0x138) bytes (AllocClear), `CTopLevelWindow3D::CTopLevelWindow3D`, `->vt[+8](3d, channel)` (Initialize); `3d->+0x108 = d`.
  - `d->+0x120 = tlw; d->+0x128 = 3d`.
  - If `d->+0x1D3 & 4`: `tlw->SetHasContextualizedOpacity(1)`, `tlw->ApplyContextualizedOpacityParameter(0.0)`, clear the bit.
  - If `WinSqmIsOptedIn_CachedInDwm() && (d->+0x1D3 & 8) && CDwmWinSqm::IsTopLevelAppWindow(d)`: `CDwmWinSqm::WindowCreated(d)`, set `d->+0x1D2 |= 0x40`.
- For every visible normal window, new or not (asm 0x7FF72FAF49B): `InsertChildAfter(root, tlw, FindPrecedingVisibleWindow(d))`, then notify the TLW: `OnClientAreaUpdated`, `OnWindowStyleUpdated`, `OnTitleUpdated`, `OnIconUpdated`, `OnSourceConstantAlphaUpdated`, `OnWindowScaleUpdated`, `CWindowData::OnColorizationUpdated(d)`, `OnBlurBehindUpdated`, `OnClientGlassUpdated`, and (OpenDWM, PORT10) `OnAccentPolicyUpdated`.
  - `OnPositionChange(d)`, `OnSizeChange(d)`, `OnContentBoundsChange(d)`, `OnGDISurfaceChange(d)`, `UpdateThumbnailsForNewWindow(d)`.
- Common tail: `CFlip3D::OnWindowShowHide(flip3d, d, &skip)` → if `!skip`: `CLivePreview::OnWindowShowHide(lp, d, &handled, 0)` → if `!handled`: `CTopLevelWindow3D::ShowWindow(d->+0x128, visible=1, created)`. Then if `d->+0x1D4 & 4` (param valid): `CTopLevelWindow::OnParametrizedRenderingChange(tlw, +0x1D4 bit3, bit4, d->+0x1D8)`.
- Finally `CWindowData::OnVisibilityUpdated(d)`; if `d->+0x28 == this+0x1D8` then `UpdateDesktopWindowReplacement()`.
- The normal-window creation guard is `if (!(d->+0x1D0 & 1)) skip`: create the TLW only for a visible window. Hex-Rays shows `v5` as unassigned because the value is loaded into `r9b` (`mov r9b,[rdx+1D0h]; and r9b,1` at 0x7FF72FAF369) *before* the call to `IsSpecialViewWindow` and tested after it (0x7FF72FAF394). That is an LTCG cross-call register (see CLAUDE.md). The visible bit is sampled on entry, before the special-view handling.

#### `virtual CWindowList::ShowHide(IDwmWindow* w)` — 0x7FF72FAF6D0 (slot 4)
- `d = GetSyncedWindowData(w, strict=1)`. `v = w->vt[+0x38]()` (visible). If `v != (d->+0x1D0 & 1)`: set bit 0 of `+0x1D0` to `v` and call `CWindowList::ShowHide(d)`.

#### `virtual CWindowList::ZOrder(IDwmWindow* w, IDwmWindow* after)` — 0x7FF72FA3738 (slot 6)
- `d = GetSyncedWindowData(w, strict=1)` (E_HANDLE if NULL). `anchor = head` if `after == NULL`, else `GetSyncedWindowData(after, strict=1)` (E_HANDLE if NULL).
- If `d == anchor->Flink` nothing to do.
- Unlink `d` and relink it immediately after `anchor`: right above `after` in z-order, or at the bottom (`head.Flink`) for `after == NULL`. The list runs bottom to top: `VisualCollection::InsertRelative` with a NULL reference inserts at index 0 (the bottom), and every visual goes right above the visual of the nearest window before it in the list, so the list order must be bottom to top. The unlink is safe for a never-linked record, because a fresh record has `Flink == Blink == d` (self-loop, set by the `CWindowData` ctor). This is the only place a normal window gets linked into `head`.
- If `d->+0x120` (TLW) exists: find the visual to insert after by walking from `anchor` toward the head (`Blink` direction). For each record `v17` (starting at `anchor`): if `v17->+0x120` (TLW) is non-NULL, use it; else if `v17->+0x28 == desk+0x340` and `desk->CFlip3D+0x18 != 0`, use the CFlip3D object itself (`desk+0x2A8`) as the anchor. Stop at the head with no anchor → NULL. `/src` takes a TLW only if it is in the scene (`udwm.md` §16.24). Then `VisualCollection::InsertRelative(root+0x20, d->+0x120, anchor, 1, 1)`; on success `CTopLevelWindow3D::OnZOrderUpdated(d->+0x128, 0)`.
- If `d->+0x28 == desk+0x340` (special view) and `CFlip3D+0x18 != 0`: `InsertRelative(root+0x20, flip3d, FindPrecedingVisibleWindow(anchor), 1, 1)` moves the **Flip3D visual** (`desk+0x2A8`, kept in `r10`, asm 0x7FF72FCEBFB), not the TLW.- Owner list ordering (the owned array is bottom to top): if `d->+0x1A8` (owner) has more than one owned window (`owner+0x1C8 > 1`): walk from `d->Flink` toward the tail (up) for the first record `r` whose owner (`r+0x1A8`) equals `owner`; then remove `d` from `owner+0x1B0` and insert it immediately before `r` (`AddMultiple` + shift, lines 0x1AC/437). If none, append `d` at the end (unless it is already last).

#### `HRESULT CWindowList::SetOwner(CWindowData* child, CWindowData* owner)` — 0x7FF72FA20D0
- No-op if `child->+0x1A8 == owner`. Otherwise:
  - If old owner: `UpdateOwnerLists(child, false)`; remove child from `oldOwner+0x1B0` (shift-remove); for each SWR in `oldOwner+0x140` whose source (`SWR+0x38`) is `child` → `NotifyRepresentationChanged(oldOwner)`.
  - `child->+0x1A8 = owner`.
  - If new owner: append `child` to `owner+0x1B0` (overflow check, `DynArray::AddMultipleAndSet` when full); `CheckOwnedWindowEligibility(child)`; `NotifyRepresentationChanged(owner)`.
  - `CFlip3D::OnWindowOwnerChanged(flip3d, child)`.

#### `virtual CWindowList::OwnerChange(IDwmWindow* child, IDwmWindow* owner)` — 0x7FF72FA1FA4 (slot 9)
- `child` resolved with strict = (owner == NULL). If `owner` non-NULL: `GetSyncedWindowData(owner, strict=0)`. Then `SetOwner(childData, ownerData)`.

#### `virtual CWindowList::ReparentingFromDesktop(IDwmWindow* w)` — 0x7FF72FA2298 (slot 7)
- `d` strict; if `d->+0x110` (GDI surface CBaseObject) non-NULL: `Release` it and clear.

#### `CWindowList::CheckForMaximizedChange(CWindowData* d)` — 0x7FF72FA13B0
- `eligible = (d->+0x64 & 0x11000000) == 0x11000000 && d->+0x20 != 0` (WS_VISIBLE|WS_MAXIMIZE and redirected). Sets `d->+0x1D1 bit 3` ← eligible.
- Inserts `d` into `m_maximizedWindows` (`this+0x168`) when eligible and not already present; deletes it when not eligible and was present.
- If emptiness of the set changed: `desk+0x18 = nonEmpty`; for every window with `+0x1D1 & 0x20` (blur-behind "transition on maximized"): `CWindowData::OnColorizationUpdated(i)` and `PostMessageW(i->hwnd, WM_DWMWINDOWMAXIMIZEDCHANGE (0x321), nonEmpty, 0)`.

#### `virtual CWindowList::StyleChange(IDwmWindow* w)` — 0x7FF72FA1220 (slot 8)
- `d` strict. Old style `s0 = d->+0x64`. New: `+0x64 = vt[+0x20]`, `+0x68 = vt[+0x28]`, `+0x6C = vt[+0x30]`; `+0x1D0 bit4 ← vt[+0x88]`; `+0x1D1 bit0 ← vt[+0x90]`.
- If the old style had WS_MINIMIZE (`0x20000000`) and the new one does not: `CWindowData::ClearSnapshot(d, 0, 0)`; if WinSqm opted in and `+0x1D2 & 0x40`: `CDwmWinSqm::MinimizedWindowRestored`.
- If `+0x120` (TLW) present and `CWindowData::OnWindowStyleUpdated(d)` + `CTopLevelWindow3D::OnWindowStyleUpdated(d->+0x128)` succeed, skip the rest; otherwise `CheckOwnedWindowEligibility(d)`, `CheckForMaximizedChange(d)`, and `NotifyRepresentationChanged(d)` if WS_MINIMIZE changed.

#### `virtual CWindowList::ActivationChange(IDwmWindow* w)` — 0x7FF72FA5F6C (slot 12)
- `d` strict; `+0x1D0 bit1 ← w->vt[+0x70]()`; `CWindowData::OnWindowStyleUpdated(d)`.

#### `virtual CWindowList::MoveSize(IDwmWindow* w)` — 0x7FF72FA67B0 (slot 5)
- `d` strict. `w->vt[+0x40](w,&r)` (window RECT); `dx = r.left - d->+0x9C.left`, `dy = r.top - d->+0x9C.top`; if either nonzero `OffsetRect(&d->+0x9C, dx, dy)` and `OnPositionChange(d)`.
- Computes the new width/height `nw = max(0, r.right - r.left)`, `nh = max(0, r.bottom - r.top)` from the getter RECT, and the old ones `ow = max(0, d->+0xA4 - d->+0x9C)`, `oh = max(0, d->+0xA8 - d->+0xA0)` (the RECT at `+0x9C`: left `+0x9C`, top `+0xA0`, right `+0xA4`, bottom `+0xA8`). If `nw != ow` or `nh != oh`: `d->+0xA4 = d->+0x9C + nw`, `d->+0xA8 = d->+0xA0 + nh`, then `OnSizeChange(d)`.
- `CheckOwnedWindowEligibilityForOwner(d)`; `w->vt[+0x48](w,&rc1)` and `w->vt[+0x50](w,&rc2)`; if either differs from `d->+0xAC`/`d->+0xBC`, store both and `OnContentBoundsChange(d)`.

#### `CWindowList::OnPositionChange(CWindowData* d)` — 0x7FF72FA70E0
- Target left/top = `floor(x * scaleX + 0.5)`, `floor(y * scaleY + 0.5)` (scales `d->+0x8C`, `d->+0x90`) unless both are 1.0. `OffsetRect(&d->+0x30, target - d->+0x30.left, ...)`.
- `TLW::OnOffsetUpdated`, `TLW3D::OnOffsetUpdated`; `CFlip3D::OnWindowMoveSize(flip3d, d)`; for each `CSecondaryWindowRepresentation` in `d->+0x140` with source `d` and type 1: `OnWindowOffsetUpdated`.

#### `CWindowList::OnSizeChange(CWindowData* d)` — 0x7FF72FA6E10
- `CWindowData::EstablishPixelAlignedScale(d, &changed)`. `w0 = max(0, d->+0x9C..A4)`, `h0 = max(0, ...)`; if scales not 1.0: `w0 = floor(w0*sx + 0.5)`, `h0 = floor(h0*sy + 0.5)`.
- `d->+0x38 = d->+0x30 + w0` (right), `d->+0x3C = d->+0x34 + h0` (bottom).
- If TLW: `CWindowData::OnWindowSizeUpdated(d)`; on success and `changed`: `OnClientMarginsChange(d)`, `OnClientGlassChange(d)`, `TLW::OnWindowScaleUpdated`, `OnPositionChange(d)`.
- `CFlip3D::OnWindowMoveSize(flip3d, d)`.

#### `CWindowList::OnClientMarginsChange(CWindowData* d)` — 0x7FF72FA669C
- Scaled client margins: `m = {ceil(d->+0xCC*sx), ceil(d->+0xD0*sx), ceil(d->+0xD4*sy), ceil(d->+0xD8*sy)}` → `d->+0x40..+0x4F`. `d->+0x60 = ceil(d->+0xEC*sx)`.
- If changed: `TLW::OnClientMarginsUpdated`, `CWindowIconic::OnWindowSizeUpdated`; for each thumbnail in `d->+0x188` (incoming) `CThumbnailVisual::OnSourceWindowClientMarginsChanged(thumb->+0x48)`; for each in `d->+0x168` `CVisual::SetDirtyFlags(thumb->+0x48, 0x4000)`.

#### `virtual CWindowList::ClientMarginsChange(IDwmWindow* w)` — 0x7FF72FA2208 (slot 10)
- `d` strict; `w->vt[+0x58](w, &d->+0xCC)` (int[4]); `d->+0xEC = w->vt[+0x60]()`; `OnClientMarginsChange(d)`.

#### `CWindowList::OnClientGlassChange(CWindowData* d)` — 0x7FF72FBC79C
- If raw glass margins are the sentinel `{0x7FFFFFFF x4}` use them as-is; else scale: `{ceil(+0xDC*sx), ceil(+0xE0*sx), ceil(+0xE4*sy), ceil(+0xE8*sy)}` (L, R, T, B). Store to `d->+0x50..+0x5F` if changed; `TLW::OnClientGlassUpdated`.

#### `virtual CWindowList::ClientGlassChange(IDwmWindow* w)` — 0x7FF72FBC700 (slot 11)
- `d` non-strict; `w->vt[+0x80](w, &d->+0xDC)`; `OnClientGlassChange(d)`.

#### `virtual CWindowList::AlphaChange(IDwmWindow* w)` — 0x7FF72FBBE54 (slot 13)
- `d` strict; `d->+0xF0 = w->vt[+0x78]()` (BYTE). If TLW: `OnSourceConstantAlphaUpdated`; `CLivePreview::OnAlphaChange(lp, d, alpha)`. If iconic: `CWindowIconic::OnAlphaUpdated(iconic, 1)`. For each SWR in `d->+0x140`: `CSecondaryWindowRepresentation::OnSourceConstantAlphaUpdated`. Then `v = w->vt[+0xA8]()`; if `v` differs from `d->+0x1D1 bit 7`, store and `CWindowData::OnColorizationUpdated(d)`.

#### `virtual CWindowList::BlurBehindChange(IDwmWindow* w, DWM_BLURBEHIND const* bb)` — 0x7FF72FB404C (slot 14)
- `d` non-strict. If `bb->dwFlags & DWM_BB_ENABLE (1)`: `d->+0x1D1 bit4 ← bb->fEnable`. If `bb->dwFlags & DWM_BB_TRANSITIONONMAXIMIZED (4)`: `d->+0x1D1 bit5 ← bb->fTransitionOnMaximized`. `DWM_BB_BLURREGION (2)` is ignored here. If TLW: `OnBlurBehindUpdated`.

#### `virtual CWindowList::ClipChange(IDwmWindow* w)` — 0x7FF72FAF788 (slot 15)
- `d` strict. If `d->+0x20 != 0`: `hClip = w->vt[+0x108](w, desk->channel, &h)` (dwmcore resource handle). Release old `d->+0x100`; if `h` non-zero `CResource::WrapExistingResource(channel, h, &d->+0x100)`. `TLW::OnClipUpdated`. If "has clip" changed → `NotifyRepresentationChanged(d)`. Finally `MilResource_ReleaseOnChannel(channel, h, 0)` if `h`.

#### `virtual CWindowList::DXContentChange(IDwmWindow* w)` — 0x7FF72FBC9A0 (slot 16)
- `d` strict; `v = w->vt[+0x98]()`; if `v` differs from `d->+0x1D1 bit6`: store, `NotifyRepresentationChanged(d)`.

#### `virtual CWindowList::ContentProtectionChange(IDwmWindow* w)` — 0x7FF72FDA8B0 (slot 17)
- `d` non-strict-check uses strict=1; `v = w->vt[+0xA0]()`; `d->+0x1D4 bit0 ← v` if changed; `NotifyRepresentationChanged(d)`.

#### `virtual CWindowList::GhostChange(IDwmWindow* w)` — 0x7FF72FDA978 (slot 19)
- `d` non-strict; `d->+0x1D0 |= 0x80`. Never cleared here.

#### `virtual CWindowList::ForceIconicRepresentationChange(IDwmWindow* w)` — 0x7FF72FC4B60 (slot 20)
- `d` strict; `v = w->vt[+0xB0]()`; if differs from `d->+0x1D1 bit1`: store, `NotifyRepresentationChanged(d)`.

#### `virtual CWindowList::Flip3DWindowPolicyChange(IDwmWindow* w)` — 0x7FF72FB58B8 (slot 21)
- `d` strict; `d->+0x88 = w->vt[+0xB8]()`; `CFlip3D::OnWindowShowHide(flip3d, d, &skip)`.

#### `virtual CWindowList::ForceDisconnectClientNode(IDwmWindow* w)` — 0x7FF72FBCA60 (slot 22)
- `d` strict; `CWindowData::ForceDisconnectClientNode(d)`; `CDesktopManager::UpdateSceneImpl(desk)`.

#### `virtual CWindowList::HasIconicBitmapChange(IDwmWindow* w)` — 0x7FF72FA6AF0 (slot 23; also called from `SyncWindowData`)
- `d` non-strict. `v = w->vt[+0xC0]()` (has iconic bitmap). If `d->+0x1D2 & 4` is clear and `v`: append `d` to `m_iconicBitmapWindows` (`this+0x1B0`). If set and `!v`: remove `d` from that array. Then set `+0x1D2 bit4 ← v` and `CIconicBitmapRegistry::WindowCanHaveIconicBitmapChanged(desk->registry(+0x70), d)`.

#### `virtual CWindowList::TransitionsForceDisabledChange(IDwmWindow* w)` — 0x7FF72FDAAA4 (slot 24)
- `d` strict; `+0x1D0 bit5 ← w->vt[+0xC8]()`.

#### `virtual CWindowList::LivePreviewExcludeChange(IDwmWindow* w)` — 0x7FF72FB4188 (slot 25)
- `d` strict; `+0x1D2 bit7 ← w->vt[+0xD0]()`.

#### `virtual CWindowList::ForceActiveWindowAppearanceChange(IDwmWindow* w)` — 0x7FF72FB5828 (slot 26)
- `d` strict; `+0x1D3 bit7 ← w->vt[+0xD8]()`.

#### `virtual CWindowList::DisallowPeekChange(IDwmWindow* w)` — 0x7FF72FDA9FC (slot 27)
- `d` strict; `+0x1D4 bit1 ← w->vt[+0xE0]()`.

#### `virtual CWindowList::GDISurfaceChange(IDwmWindow* w)` — 0x7FF72FAFD40 (slot 18)
- `d` strict. If `d->+0x130` (snapshot) and `snapshot->+0x18` (source) has `+0x110 == d->+0x110`, send opcode 90 (`CResource::Send(res, 90, 8)`) on the GDI resource. Then `h = w->vt[+0x110](w, channel, &hGdi)`; release old `d->+0x110`; if `hGdi` wrap it to `d->+0x110` and `OnGDISurfaceChange(d)`. `w->vt[+0x118](w, &d->+0x108, &d->+0x10C)`. `d->+0x1D3 bit4 ← w->vt[+0xE8]()`. `NotifyRepresentationChanged(d)`; if `d->+0x28 == this+0x1D8` `UpdateDesktopWindowReplacement`. Finally `MilResource_ReleaseOnChannel(channel, hGdi, 0)`.
- `CWindowList::OnGDISurfaceChange(d)`: if `d->+0x120` and `d->+0x110`: `TLW::OnGDISurfaceChange`.

#### `CWindowList::UpdateDesktopWindowReplacement()` — 0x7FF72FB5AC0
- `show = true` unless: `this+0x1D8` HWND resolves (via GetSyncedWindowDataByHwnd) to a record with `+0x1D0 & 1` (visible) and `d->+0x110` (GDI surface). Calls `CDesktopManager::ShowDesktopWindowReplacement(desk, show)`.

#### `CWindowList::ShellWindowChange(MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE const* m)` — 0x7FF72FB56B0
- `hwnd = m->hwnd (+4, 8 bytes)`. If `this+0x1D8 != hwnd`: store it; if the new value is 0, first build an `ACTIVATELIVEPREVIEW` message (opcode 0x4000003D, flag 1, rest zero) and call `CDesktopManager::PostActivateLivePreview` (error → logged, returned). Then `UpdateDesktopWindowReplacement()`.

#### `CWindowList::PostActivateLivePreview(MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW const* m)` — 0x7FF72FBF9B4
- Message (32 bytes): `+4` fActivate, `+8` hwndPeek, `+0x10` hwndOwner, `+0x18` trigger (`LIVEPREVIEW_TRIGGER`, SQM; `2` makes `CLivePreview::Activate`'s fourth argument true), `+0x1C` flags (its last argument). `d = GetSyncedWindowDataByHwnd(m->hwnd (+8))`. If `m->field(+4) == 0` and `d` exists: `d` (or its MDI owner if `+0x1D1 & 2`) gets `+0x1D3 |= 0x40` if its `+0x64 & WS_MINIMIZE`. Then `CDesktopManager::PostActivateLivePreview(desk, m)`.

### Shadows, snapshots, representations

#### `CWindowData::SnapshotWindow` is in `CWindowData.md`. Called from `WindowMinimizing`, `CWindowList::ClearAllSnapshotRepresentations` (clears), `CreateSprite` clears.

#### `CWindowList::WindowMinimizing(MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING const* m)` — 0x7FF72FB42FC
- `d = GetSyncedWindowDataByHwnd(m->hwnd (+4))`. If `d` and `!(d->+0x64 & WS_MINIMIZE)`: `CWindowData::SnapshotWindow(d)` (bit 29 test is `_bittest(+0x64, 0x1D)`). WinSqm: `CDwmWinSqm::WindowMinimized` if `+0x1D2 & 0x40`.

#### `CWindowList::ClearAllSnapshotRepresentations()` — 0x7FF72FDAD58
- Walks the list; `CWindowData::ClearSnapshot(d, true, false)` for each.

### Sprites

#### `virtual CWindowList::CreateSprite(IDwmWindow* w)` — 0x7FF72FAF8C0 (slot 2)
- `d = GetSyncedWindowData(w, strict=1)`. If none: fail if `w->vt[+0x18]()` (has HWND, E_HANDLE), else `d = GetSyncedWindowData(w, strict=0)`, `owned = false` (`v4=0`).
- If `d->+0x1D0 & 4` (pending destroy): `ImmediateDestroySprite(d)`.
- If `d->+0x70 == 0`: `w->GetClientNode(desk->channel, &d->+0x70)` (vt+0xF0): fetches the window's client-node handle on udwm's channel.
- `SyncWindowData(w, d)`; append `d` at the tail of the window list (`this+0x10` Blink); `ClearSnapshot(d, true, false)`; `CFlip3D::OnWindowCreate(flip3d, d)`; `this->vt[+0x78](this, w)` (`ClipChange`); if `d->+0x1D0 & 1`: `ShowHide(d)`; if WinSqm opted in and `owned`: `d->+0x1D3 |= 8`.

#### `virtual CWindowList::DestroySprite(IDwmWindow* w)` — 0x7FF72FBAC14 (slot 3)
- `d` strict (E_HANDLE if NULL).
- WinSqm: `CDwmWinSqm::WindowDestroyed` if `+0x1D2 & 0x40` (then clear).
- If `d->+0x128` (TLW3D) is NULL: `ImmediateDestroySprite(d)` at once.
- Else `TLW3D::BeginDestroySprite(d->+0x128, &immediate)` (the flag defaults to true); if `immediate` → `ImmediateDestroySprite(d)`.
- Otherwise (deferred): if `+0x1D1 & 0x40` (DX content) `SnapshotWindow(d)`; set `d->+0x1D0 |= 4` (pending destroy); insert `d` into `m_pendingDestroySprites` (`this+0xC8`). Failed insert: E_OUTOFMEMORY. `/src` sets the pending flag before the snapshot, as 10240's (0x18002ED30), so the snapshot keeps the window's frame (BUG FIX, `udwm.md` §16.23).
- Finally: if `w->vt[+0x18]() == 0` (no HWND) → `this->vt[+0x08](this, w)` (= `DestroyWindow`, which releases the back pointer and destroys the record unless it is pending).

#### `CWindowList::ImmediateDestroySprite(CWindowData* d)` — 0x7FF72FBAAF8
- `CFlip3D::OnWindowDestroy(flip3d, d)`. Unlink `d` from the list (`d->Blink->Flink = d->Flink; d->Flink->Blink = d->Blink`; assumes `d` is linked, true for sprites appended by `CreateSprite`).
- If `d->+0x1D0 & 4`: `RtlDeleteElementGenericTable(this+0xC8, &d)`; clear bit 4.
- `d->+0x20 = 0`; clear `+0x1D0 & 1` (visible); `if (!desk->+0x15) { CheckForMaximizedChange(d); if (was visible) ShowHide(d) else OnVisibilityUpdated(d) }`.
- `RemoveChild(root, d->+0x128)`; `RemoveChild(root, d->+0x120)`; if `d->+0x28 == this+0x1D8` `UpdateDesktopWindowReplacement`.
- If `d->+0x18 == NULL` (no IDwmWindow back pointer): `ImmediateDestroyWindow(d)`.

#### `CWindowList::QueueDestroySprite(CWindowData* d)` — 0x7FF72FBBB88
- Appends `d` to `m_pendingSprites` (`this+0xA8`). Called from `CTopLevelWindow3D` (`CTopLevelWindow3D.c:189`).

#### `CWindowList::DestroyPendingSprites()` — 0x7FF72FA1180
- For each queued sprite: `ImmediateDestroySprite`; then count = 0 and `DynArray::ShrinkToSize(this+0xA8, 8)`. Called from `CDesktopManager` each scene update (`CDesktopManager.c:20`).

### Windows: destroy and immediate destroy

#### `virtual CWindowList::DestroyWindow(IDwmWindow* w)` — 0x7FF72FA2308 (slot 1)
- `d` strict. If `d->+0x18` (back pointer) non-NULL: `w'->SetClientData(NULL)` (vt+0x00); clear `+0x18`.
- `v8 = d->+0x28` (HWND, saved). If `!(d->+0x1D0 & 4)` (not pending): `ImmediateDestroyWindow(d)`.
- If `this[58]` (arrangement) and `v8 == transition->+0x10`: `CWindowArrangementTransition::OnWindowDestroyed`.

#### `CWindowList::ImmediateDestroyWindow(CWindowData* d)` — 0x7FF72FA290C
- If `d->+0x1D2 & 4` (iconic bitmap): remove `d` from `m_iconicBitmapWindows`.
- Thumbnails: `while (d->+0x180 count) UnregisterThumbnail(d->+0x168[0])`; `while (d->+0x1A0 count) UnregisterThumbnail(d->+0x188[0])`.
- `SetOwner(d, NULL)`; `ClearSnapshot(d, false, true)`; release `d->+0x138` (iconic), `SetOwner(child, NULL)` for each owned window, `CLivePreview::OnWindowShowHide(lp, d, 0, 1)`.
- Release `d->+0x128` (after `RemoveChild(root, ...)`) and `d->+0x120`; `CWindowData::ForceDisconnectClientNode(d)`; `CIconicBitmapRegistry::WindowDestroyed(registry, d)`; release `d->+0x100` (clip) and `d->+0x110` (GDI surface).
- Frees title buffer if heap-allocated (`d->+0x10 != d+0x1E0`), destroys the four DynArrays (`+0x1B0`, `+0x188`, `+0x168`, `+0x140`), then `heap->vt[+0x20](d)` (Free).
- Does not unlink `d` from the window list (`this+8`), by design: the list holds sprite records, and `ImmediateDestroySprite` unlinks them. See open question 1 for the invariant this relies on.

### Notifications that are not window-state changes

#### `CWindowList::IconChange(MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE const* m)` — 0x7FF72FA3880
- `d = GetSyncedWindowDataByHwnd(m->hwnd (+4))`. Stores `m+12` (QWORD) into `d->+0x78` and `m+20` (QWORD) into `d->+0x80`. If either changed: `TLW::OnIconUpdated` and `CWindowIconic::OnIconUpdated(iconic, 1)`.

#### `CWindowList::TextChange(MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE const* m)` — 0x7FF72FA649C
- `d = GetSyncedWindowDataByHwnd(m->hwnd (+4))`; `n = InternalGetWindowText(hwnd, buf, 256)`; `CWindowData::SetTitle(d, buf, n)`; on success: `TLW::OnTitleUpdated`, `CWindowIconic::OnTitleUpdated(iconic, 1)`, `CLivePreview::OnWindowTitleChange(lp, d)`.

#### `CWindowList::SettingsChange(MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE const* m)` — 0x7FF72FB5598
- `CDesktopManager::UpdateSettings(desk, m->value (+4))`; for each window: `TLW::OnSettingsUpdated(tlw, value)`, `CWindowIconic::OnSettingsUpdated(iconic, value, 1)`.

#### `CWindowList::AnimationChange(MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE const* m)` — 0x7FF72FBF844
- If `m->hwnd (+4) != 0`: `d` by HWND; `d->+0x1D0 bit6 ← (m->value (+12) == 0)`. If hwnd is 0: `desk+0x1A = (value != 0) && !(desk+0x31C & 1)`.

#### `CWindowList::MouseLeaveWindow(MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW const* m)` — 0x7FF72FBD1B0
- `d` by HWND (+4); if `d->+0x120`: `TLW::NotifyMouseLeave`.

#### `CWindowList::HitTestQuery(MILCMD_DWM_REDIRECTION_HITTESTQUERY* m)` — 0x7FF72FBCEE0
- `d` by HWND (+4); `hit = -2` (HTERROR, "not handled"; not HTTRANSPARENT, which is -1). If `d->+0x120`: `v8 = (m->+0x18 & 1) == 0 && m->msg (+12) != 513 ? (m->msg == 161) : 1`; `TLW::HitTestQuery(tlw, &m->pt (+8), v8, m->+40, &hit)`. Writes `m->+44 = hit`, `m->+48 = (hit != -2)`.

#### `CWindowList::GetTitleBarInfo(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO* m)` — 0x7FF72FBD86C
- `d` by HWND (+4); if `d->+0x120`: `TLW::GetTitleBarInfo(tlw, (TITLEBARINFOEX*)(m+12), (bool*)(m+152))`; else `m->+152 = 0`.

#### `CWindowList::GetWindowAttribute(MILCMD_DWM_WINDOWATTRIBUTE* m)` — 0x7FF72FC4EB0
- Attribute id at `m+0x10`, cb at `m+0x14`, data at `m+0x18`, HWND at `m+0x08`.
  - id 5 (cb 16): `GetCaptionButtonBounds(hwnd, (RECT*)(m+0x18))`.
  - id 9 (cb 16): `GetExtendedFrameBounds(hwnd, (RECT*)(m+0x18))`.
  - id 13 (cb 20): `GetNcAdornmentInfoAttribute(hwnd, (NCADORNMENT_INFO*)(m+0x18))`.
  - other id: E_INVALIDARG (0x80070057); bad cb: ERROR_BAD_LENGTH (0x80070018).

#### `CWindowList::SetWindowAttribute(MILCMD_DWM_WINDOWATTRIBUTE const* m)` — 0x7FF72FBC8C4
- Only id 11 with cb 4 is handled: `SetThemeAttributesAttribute(hwnd (+8), value (+0x18))` → returns S_OK; other ids: E_INVALIDARG; bad cb: ERROR_BAD_LENGTH.

#### `CWindowList::SetThemeAttributesAttribute(HWND h, ulong v)` — 0x7FF72FBC940
- `d` by HWND; if `d->+0xF4 != v`: store and `CWindowData::OnWindowStyleUpdated(d)`. No record: E_INVALIDARG.

#### `CWindowList::GetCaptionButtonBounds(HWND h, RECT* out)` — 0x7FF72FC4F20
- `d` by HWND; style = `CTopLevelWindow::GetCurrentStyle(d, 1)`; requires `(style & 6) != 0` (else E_INVALIDARG). Computes button box size from `desk+0x100` (if style & 2) or `desk+0x9C` and float ratios 2.3333333 (style&0x400), 1.2857143 (style&0x200 / 0x800), 1.3809524 (style&0x100 / 0x800). Writes top=0, bottom=metric+`d->+0x60`; right/left from `d->+0x9C..`; mirrored when `(style & 0x20000)` and `d->+0x68` bit 22 (WS_EX_LAYOUTRTL) is clear.

#### `CWindowList::GetNcAdornmentInfoAttribute(HWND, NCADORNMENT_INFO*)` — 0x7FF72FDA748
- If `d->+0x120` and `+0x1D0 & 0x10` and `+0x1D0 & 1`: `CTopLevelWindow::NcAdornmentInfoQuery(tlw, out)`; else zero `out+4..+19`.

#### `CWindowList::GetExtendedFrameBounds(HWND, RECT*)` — 0x7FF72FDA7E8
- `out = d->+0x30` (visual RECT); inset by outside margins: `TLW+0x28C` (MARGINS L,R,T,B) if the TLW exists, else `CalculateOutsideMargins(d, style)`. `out.left += L; out.top += T; out.right -= R; out.bottom -= B`.

#### `virtual CWindowList::GetWindowBounds(HWND, RECT*)` — 0x7FF72FDAB50 (slot 28)
- Zero output. If `d->+0x120`: `CTopLevelWindow::GetActualWindowRect(tlw, &tmp, 0, 1)`. Else if `h == desk+0x340` (desktop/special window): rect from `desk+0x280..0x28C` (x, y, x+w, y+h).

#### `virtual CWindowList::GetClientVideoMemory(IDwmWindow* w, uint64* out)` — 0x7FF72FDAC7C (slot 29)
- `*out = 0`; `d` strict; if `d->+0x130` (snapshot): `*out = 4 * max(0, w) * max(0, h)` of the window RECT `+0x9C` of the snapshot's record copy (`snapshot->+0x18`), computed in 32 bits.

#### `CWindowList::SetColorizationParameters(MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS const* m)` — 0x7FF72FDAD94
- If `desk+0x31C & 2`: ERROR_NOT_SUPPORTED (0x80070032). Else: builds a `CGlassColorizationParameters` (40 bytes, ctor `CGlassColorizationParameters::CGlassColorizationParameters`): `[0]=m+4, [1]=m+8, [2..5]=min(m+12..m+24, 120), [6]=m+28`; `CDesktopManager::ApplyColorizationParameters(desk, &p, m->+32 != 0, 0)`; `OnColorizationUpdated(d)` for every window.
- **PORT10:** then, off Windows 7, `CDesktopManager::UpdateBackdropGlass` (DirectComposition's acrylic takes the new colorization; `../../docs/accent-plan.md` §9).

**PORT10** (protocol 1.6): after Windows 7 the signed-in user's saved parameters are read again, or, with the flag at `m+32` set, the five
colour values are taken from the message; the reflection intensity and the opaque blend never are. The change is broadcast and nothing is saved (dwmapi `Globals.md` §8.1).

#### `CWindowList::GetColorizationParameters(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS* m)` — 0x7FF72FB5970
- Copies `desk+0x2D0` (8 bytes) to `m+4`, `desk+0x2D8` (8 bytes) to `m+12`, `desk+0x2E0` (8 bytes) to `m+20`, `desk+0x2E8` (DWORD) to `m+28`. (`desk+0x2D0..0x2EB` = seven DWORDs of the current colorization.)

#### `CWindowList::GetGlobalState(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE* m)` — 0x7FF72FC3C3C
- Requires `m->+4 == 20` (else E_INVALIDARG). Flags byte `m+8`: bit0 → `m+12 = IsFeatureEnabled(0)`; bit1 → `m+16 = !(desk+0x31C & 2)`; bit2 → `m+20 = desk+0x350`.

#### `CWindowList::ModeChange()` — 0x7FF72FC3CF4
- `CDesktopManager::ModeChangeImpl(desk)`.

#### `CWindowList::StartupBegin()` — 0x7FF72FB9C4C
- `this+0x158 = !(desk+0x318 & 0x10)`; `desk+0x318 |= 0x10`. Returns S_OK.

#### `CWindowList::StartupEnd()` — 0x7FF72FB6668
- If `this+0x158`: `desk+0x318 &= ~0x10`. Then `CDesktopManager::EnableRenderTargetImpl(desk, 1)`.

#### `CWindowList::ProcessDeviceStateChangeNotification(enum state)` — 0x7FF72FB3F4C
- If `state == 1`: `ClearAllSnapshotRepresentations()`.

#### `CWindowList::PostStartOrStopFlip3D(bool)` — 0x7FF72FDAF04
- `CDesktopManager::PostStartOrStopFlip3D(desk, 0)`. The bool argument is not forwarded (always 0).

#### `CWindowList::IsSpecialViewWindow(CWindowData const* d)` — 0x7FF72FAF324
- Returns true if `d->+0x28` (HWND) equals `desk+0x340` or `desk+0x348`.

#### `CWindowList::FindPrecedingVisibleWindow(LIST_ENTRY* start)` — 0x7FF72FB08D8
- Walks `start` toward the head (`Blink`, i.e. down the z-order), starting with `start` itself; returns the first record's `+0x120` (TLW) whose `CVisual::m_pParent` (`TLW+0x18`) is set, i.e. that is in the scene. NULL if none.

#### `CWindowList::ProcessBackChannelMessage(MIL_MESSAGE const* m)` — 0x7FF72FA7C48 (slot 32)
- type 5 → `ProcessDeviceStateChangeNotification(m->+12)`; type 8 → if `!CLivePreview::OnNotifyRoundTripReply(lp, m->+8)` then `CDesktopManager::PostStartAnimations(desk)`; other → E_UNEXPECTED (0x8000FFFF).

#### `virtual CWindowList::UpdateScene()` — 0x7FF72FA11D8 (slot 33)
- `EnterCriticalSection(s_csDwmInstance)`; `CDesktopManager::UpdateSceneImpl(desk)`; leave.

#### `virtual CWindowList::ParametrizedRenderingChange(IDwmWindow* w)` — 0x7FF72FC3DF0 (slot 34)
- `d` strict; `d->+0x1D4 |= 4`; bit3 ← `w->vt[+0x128]()`; bit4 ← `w->vt[+0x130]()`; `d->+0x1D8 = w->vt[+0x138]()` (double). If TLW: `OnParametrizedRenderingChange(tlw, bit3, bit4, value)`.

#### `virtual CWindowList::CloakChange(IDwmWindow* w)` — OpenDWM (PORT10), slot 35
Not in the original; 10240's udwm has it (`0x18002AA20`; its two other arguments are for child layered windows, which
this stack lacks, and it also tells its animation scheduler). Windows 10 keeps windows that are shown but cloaked (not
to be seen, by their application or the shell); the cloak state is apart from the visibility, as on 10240:
- `d` strict; `d->+0x1D4` bit 0x20 (`WD4_CLOAKED`) ← `w->IsCloaked()` (OpenDWM's `IDwmWindow` slot `+0x140`); then
  `ShowHide(d)` again. A visible window (`+0x1D0 & 1`) so gets its top-level visual, created the first time and placed
  at its z-order position, whether or not it is cloaked; `CTopLevelWindow3D::ShowWindow` and
  `CTopLevelWindow::ShowWindow` keep a cloaked window's visual hidden, and `ShouldShowTransition` gives it no
  transition. Aero Peek (`_IsEligibleForLivePreview`) and Flip3D (`QualifiesForView`) leave it out.
- `SyncWindowData` reads the state too, off Windows 7 only (`Platform::IsWin7`): Windows 7's dwmredir has no
  `IsCloaked` slot, and nothing is cloaked there.
- Host test: `FeatureTests` `CWindowList_Cloaked`.

#### `virtual CWindowList::RegisterSharedThumbnailVisual(...)` — OpenDWM (PORT10), slot 36
Not in the original; 10240's udwm has it (`0x18002BF40`, `CDCompThumbnailData`; `../../docs/dcomp-plan.md` D5a). An
application (explorer's Task View and Alt+Tab, ApplicationFrameHost) shows a thumbnail of a window in its
DirectComposition tree: dwmapi's `DwmpCreateSharedThumbnailVisual` makes a visual on the application's device and
registers it through the kernel; dwmredir passes on `0x4F000013` with a handle of this process to that visual.
- A desktop thumbnail (`fDesktop`, 10240's `CDesktopThumbnail`) is not kept: `E_NOTIMPL`.
- `AddSharedThumbnail`: the destination and the source are synced windows, the destination belongs to the process the
  id names (10240 has no process check; dwmapi sends its own window and id, and the id's process is what
  `UpdateThumbnailProperties` and `UnregisterThumbnail` check later), the source does not show the destination
  (`IsBaseThumbnailDestinationReachable`), and the id is new. The record is a `CThumbnailData` in the thumbnail table like
  any other, with `m_fShared` (`+0x47`) set, in the destination's `m_thumbsOut`, the source's `m_thumbsIn` and
  `m_sharedThumbnails`; its visual is made at once (`EnsureThumbnailVisual`, whatever the destination's top-level
  window), takes the properties, and is sent under the shared visual (`CThumbnailData::AttachToSharedVisual`,
  dwmcore's `VISUAL_ATTACHTOSHAREDVISUAL`, which takes the handle). Any failure unregisters it again.
- The handle is closed here unless dwmcore took it.
- The application updates and unregisters it as any thumbnail (`UpdateThumbnailProperties`, `UnregisterThumbnail` by its
  id), and the source's or destination's destruction unregisters it (`ImmediateDestroyWindow`).
- Host test: `ThumbnailTests` `CWindowList_SharedThumbnails`.

#### `virtual CWindowList::RegisterSharedVirtualDesktopVisual(...)` — OpenDWM (PORT10), slot 37
Not in the original; 10240's udwm has it (`0x180079460`; `../../docs/dcomp-plan.md` D5b). Task View shows each virtual
desktop through a visual its application shares: dwmapi's `DwmpCreateSharedVirtualDesktopVisual` registers it through the
kernel, and dwmredir passes on `0x4F000015` with a handle of this process to that visual.
- As `AddSharedThumbnail`: the destination is a synced window of the process the id names, and the id is new among the
  thumbnails and the virtual desktops. A `CVirtualDesktopThumbnail` (empty until the first update) goes into
  `m_virtualDesktops`, and its root under the shared visual (`VISUAL_ATTACHTOSHAREDVISUAL`, which takes the handle).
- The handle is closed here unless dwmcore took it.
- `UpdateSharedVirtualDesktopVisual` (OpenDWM 1.1's `0x4F000016`, sync, 52 bytes; 10240 `0x18007A130`): the sender's virtual
  desktop by its id, a size other than 0, a section of 8 bytes per window; the windows udwm knows, included then excluded,
  go to `CVirtualDesktopThumbnail::Update` with the window list. `UnregisterThumbnail` removes one by its id (out of the
  shared visual), `UpdateThumbnailProperties` sets its visibility and opacity, `ImmediateDestroyWindow` takes a window out
  of each and removes those whose destination it was.
- Host test: `ThumbnailTests` `CWindowList_SharedVirtualDesktops`.

#### `virtual CWindowList::AccentPolicyChange(IDwmWindow* w)` — OpenDWM (PORT10), slot 38
Not in the original; 10240's udwm has it (`0x18002B1D0`). dwmredir calls it when a window's accent policy changes in its
first 12 bytes (`IDwmWindow::GetAccentPolicy`, slot `+0x148`; `../../docs/accent-plan.md`):
- `d` strict (a window without a sprite has no record yet; `SyncWindowData` reads the policy when it gets one);
  `d->+0x214` (`m_accent`) ← `Accent::AsDrawn(w->GetAccentPolicy())` (`platform/Accent.h`: state 4, 19041's acrylic,
  as none before 19041; `../../docs/accent-plan.md` §9); `SyncWindowData` reads it the same way;
- an accent that goes away (state 1 to 3 before, none after) empties `d->+0x224` (`m_rcAccentBlur`), as 10240's
  `CAccent`, which holds that clip, goes with its accent;
- if the window has a visual: `CTopLevelWindow::OnAccentPolicyUpdated`, and its next validation draws the accent
  (`CTopLevelWindow::UpdateAccent`, `CTopLevelWindow.md`).

The lock is taken as in `CloakChange`; a failure of `GetSyncedWindowData` is traced (40043) and returned.
- Host test: `FeatureTests` `CWindowList_AccentPolicy`.

#### `CWindowList::UpdateAccentBlurRect(const MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE*)` — OpenDWM (PORT10)
OpenDWM 1.3's `0x4F00001B` (28 bytes: the window at `+4`, a `RECT` at `+0xC`; 10240 `0x1800022B0`, through
`CAccent::UpdateAccentBlurRect` `0x1800024C4`), from `ProcessSyncDwmMessage`: the rectangle, in window pixels, that the
window's accent is clipped to unless flag 0x10 clips it to the window region (`../../docs/accent-plan.md` §3). 10240's
explorer sends it for the taskbar thumbnails, whose window spans the screen's width, after each accent of state 3.
- The record by HWND (`GetSyncedWindowDataByHwnd`; a failure is traced, `0xF30`, and returned); a window udwm does not
  know is no failure, as 10240's.
- `d->+0x224` (`m_rcAccentBlur`) ← the rectangle, or empty for an empty one; then, if the window has a visual and an
  accent, `CTopLevelWindow::OnAccentPolicyUpdated`.
- 10240 keeps the clip in the accent's visual, and drops a rectangle that arrives before the accent; the record keeps it
  here, so the order of the kernel's accent message and this request does not matter.
- No check of the sending process, as 10240's. Host test: `FeatureTests` `CWindowList_AccentBlurRect`.

#### `CWindowList::BeginTransition`, `EndTransition`, `WindowTransitionChange` — OpenDWM (PORT10)
10240's transition storyboards (`CTransitionScheduler.md`); each passes its message to `Desk()->m_pTransitions`.
- **`BeginTransition(MILCMD_DWM_REDIRECTION_STARTTRANSITION*)`**: OpenDWM 1.4's `0x4F00001C` (48 bytes: the storyboard
  at `+4`, its GUID at `+8`, the clock's GUID at `+0x18`, a time at `+0x28`; 10240 `CWindowList::StartTransition`
  `0x18002BCF8`), from `ProcessSyncDwmMessage`, any process. The reply is the 48 bytes with the clock's GUID
  `GUID_NULL`; its HRESULT is `CTransitionScheduler::BeginTransition`'s (`E_INVALIDARG` without a scheduler).
- **`EndTransition(const MILCMD_DWM_REDIRECTION_ENDTRANSITION*)`**: OpenDWM 1.4's `0x4F00001D` (8 bytes: the
  storyboard; 10240 `0x18002BC64`), from `ProcessAsyncDwmMessage` before its privilege check. -1 is ignored.
- **`WindowTransitionChange(const MILCMD_DWM_REDIRECTION_WINDOWTRANSITION*)`**: OpenDWM's kernel message `0x4F00001E`
  (96 bytes: the window at `+4`, the target at `+0xC`, five `RECT`s from `+0x10`; win32k's `0x4000002B` on 10240,
  10240 `0x18002A7E0`), privileged only. The window's record through `GetSyncedWindowDataByHwnd`, then
  `CTransitionScheduler::WindowTransition`.
- **Begin states:** `ShowHide(IDwmWindow*)` (a change of visibility), `OnPositionChange` (a move), `CloakChange` (a change
  of cloak) and `DestroySprite` call `CTransitionScheduler::OnWindowChanging` before the change, so that a storyboard
  set up knows where and how the window was.

#### `CWindowList::TransitionBitmap`, `SetIconicBitmapBackgroundColor`, the immersive notify window — OpenDWM 1.5 (PORT10)
- **`TransitionBitmap(const MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP*, const _REMOTE_PORT_VIEW*)`**: `0x4F000020` (64
  bytes: the window at `+4`, the target at `+0xC`, two rectangles at `+0x10`, `+0x20`, the bitmap's rectangle at
  `+0x30`; the pixels in the view), sync, any process (10240 `0x180079F88`). Under the lock. `E_FAIL` for a null window,
  a bitmap less than 1 pixel each way, or no view, as 10240's; else `CTransitionScheduler::TransitionBitmap`'s result
  (trace `0xF8D`).
- **`SetIconicBitmapBackgroundColor(const MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR*)`**: `0x4F000021` (16
  bytes: the window at `+4`, the colour at `+0xC`), sync, any process (our dwmapi sends it only from the shell; 10240
  `0x180079AF4`). Under the lock: `GetSyncedWindowDataByHwnd` (its HRESULT is the result, `S_OK` for an unknown window;
  trace `0xEAF`); an immersive window keeps the colour (`m_crImmersiveIconic`, `WD4_IMMERSIVE_ICONIC_COLOR`) and its
  iconic, if any, redraws (`CWindowIconic::OnImmersiveColorUpdated`, which 10240 leaves to the next one).
- **The notify window:** `0x4F000022` (12 bytes: the window at `+4`), from `ProcessAsyncDwmMessage` before its privilege
  check, to `CIconicBitmapRegistry::SetImmersiveNotifyWindow`, which keeps it only from the shell's process.
- Tests: `TransitionTests` `CTransitionScheduler_Gutter`, `ThumbnailTests` `CIconicBitmapRegistry_ImmersiveLogo`.
- Host tests: `tests/TransitionTests.cpp`.

#### `CWindowList::QueryWindowThumbnailSourceSize(...)` — OpenDWM (PORT10)
OpenDWM 1.1's `0x4F000014` (24 bytes; 10240 `0x18003CF6C`, D5a): the size a thumbnail of the window would show, before
there is one (10240's shell asks it before each shared thumbnail). A `CSecondaryWindowRepresentation` made for the question
with a thumbnail's flags (`NotifyRootVisual`, `ClientAreaOnly` on request) and a listener that does nothing; the size of its
`GetRelativeWindowRect`. No check of the asking process, as 10240's. Host test: `CWindowList_QueryWindowThumbnailSourceSize`.

#### `CWindowList::RenderSharedThumbnails()` — OpenDWM (PORT10)
A shared thumbnail's visual has no parent in udwm's tree, so the scene's walk does not reach it; `UpdateSceneImpl`
renders each one (`RenderRecursive`) after the scene root. 10240's udwm renders them from the destination window's
validation (`CTopLevelWindow::UpdateDCompVisuals` 0x18001EBA0, dirty bit `0x8000000`, which its `CThumbnailVisual`'s
`SetDirtyFlags` and `SetDirtyChildren` overrides set); ours needs neither the bit nor the overrides, and does not depend on
the destination's top-level window.

### Thumbnails (IDwmRedirectionClient messages)
Thumbnail records are 80-byte `CThumbnailData` elements in `this+0x110`, keyed by the 64-bit id. Every thumbnail is also linked into two `DynArray`s: `dest->+0x168` (thumbnails displayed in `dest`) and `source->+0x188` (thumbnails whose source is `source`). Both `dest` and `source` must be `CWindowData` records.

#### `CWindowList::RegisterThumbnail(ulong pid, MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL* m)` — 0x7FF72FC3114
- Message: `m+4` QWORD thumbnail id; `m+12` HWND dest; `m+20` HWND source; `m+28` DWORD flagA; `m+32` DWORD flagB (size 36).
- `dest = GetSyncedWindowDataByHwnd(m+12)`, `src = GetSyncedWindowDataByHwnd(m+20)`. Requires both, that the destination window belongs to `pid` (`GetWindowThreadProcessId`), and if `flagA` then also `pid == GetCurrentProcessId()`. Otherwise E_INVALIDARG.
- Cycle check: `this+0x160 = dest`; `IsBaseThumbnailDestinationReachable(src)` must be false (else E_INVALIDARG); `this+0x160 = NULL`.
- `RtlInsertElementGenericTable(this+0x110, &elem, 80)` where `elem = {id, dest, src, flagA!=0 (+0x18), flagB!=0 (+0x19), zero props (+0x1A..+0x46), visual=NULL (+0x48)}`. Insertion failure: E_OUTOFMEMORY.
- Appends the element to `dest->+0x168` and `src->+0x188` (DynArray add). If `dest->+0x120` exists: `CThumbnailData::EnsureThumbnailVisual` then `CTopLevelWindow::OnThumbnailAdded(dest tlw, thumb->+0x48)` (`/src`: `AttachThumbnail`). After a failure here the original leaves the element; `/src` unregisters it (`udwm.md` §16.8).

#### `CWindowList::UnregisterThumbnail(ulong pid, MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL const* m)` — 0x7FF72FC1E2C
- Lookup `m+4` (the 64-bit id); requires `pid == m+8`, which is the id's **high DWORD**: thumbnail ids carry the registering process id there. E_INVALIDARG otherwise. Calls the element overload.

#### `CWindowList::UnregisterThumbnail(CThumbnailData* t)` — 0x7FF72FC1EE4
- If `dest->+0x120` and `t->+0x48` (visual): `CTopLevelWindow::OnThumbnailRemoved(tlw, visual)`. Removes `t` from `dest->+0x168` and `src->+0x188` (shift-remove); releases `t->+0x48`; `RtlDeleteElementGenericTable(this+0x110, t)` (frees `t`).

#### `CWindowList::UpdateThumbnailProperties(ulong pid, MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES* m)` — 0x7FF72FB3FA0
- Lookup `m+4`; requires `pid == m+8`; `CThumbnailData::UpdateProperties(t, (DWM_THUMBNAIL_PROPERTIES*)(m+12))` (45-byte packed struct). Otherwise E_INVALIDARG.

#### `CWindowList::QueryThumbnailSourceSize(ulong pid, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE* m)` — 0x7FF72FC3924
- Lookup `m+4`; requires `pid == m+8`. `CThumbnailData::EnsureThumbnailVisual(t)`; `CThumbnailVisual::EnsureSecondaryWindowRepresentation(t->+0x48, &swr)`; `swr->GetRelativeWindowRect(&rc)`; writes `m+12 = max(0, width)`, `m+16 = max(0, height)`.

#### `CWindowList::QueryThumbnailType(ulong pid, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE* m)` — 0x7FF72FDA324
- Same lookup/validation as above; writes `m+12 = swr->GetThumbnailType()`.

#### `CWindowList::IsBaseThumbnailDestinationReachable(CWindowData* d)` — 0x7FF72FC2AD8
- true if `d == this+0x160`; else recursively true if any thumbnail `t` in `d->+0x168` has `IsBaseThumbnailDestinationReachable(t->+0x10 (source))`.

### Iconic bitmaps and live preview bitmaps

#### `CWindowList::SetIconicThumbnail(ulong pid, MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL const* m, REMOTE_PORT_VIEW const* v)` — 0x7FF72FDA440
- Message: `m+4` hwnd (8); `m+12` DWORD width; `m+16` DWORD height; `m+20` DWORD flags (size 24). `d` by HWND; `CIconicBitmapRegistry::BitmapReceived(desk->registry, d, pid, w, h, v->+0x10 (void* base), v->+0x08 (QWORD handle), flags)`. Brackets with ETW `UdwmProcessSetIconicThumbnail_Start/Stop`.

#### `CWindowList::SetIconicLivePreviewBitmap(ulong pid, MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP const* m, REMOTE_PORT_VIEW const* v)` — 0x7FF72FDA5BC
- Message: `m+4` hwnd; `m+12` w; `m+16` h; `m+20` POINT (x,y); `m+28` flags (size 32). `CIconicBitmapRegistry::LivePreviewBitmapReceived(registry, d, pid, w, h, &pt, v->+0x10, v->+0x08, flags)`. ETW `UdwmProcessSetIconicLivePreviewBitmap_Start/Stop`.

#### `CWindowList::InvalidateIconicBitmaps(ulong pid, MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS const* m)` — 0x7FF72FC4A00
- `d` by HWND (+4); `CIconicBitmapRegistry::InvalidateBitmaps(registry, d, pid)`. ETW `UdwmProcessInvalidateIconicBitmaps_Start/Stop`.

### Message dispatch

#### `virtual CWindowList::ProcessAsyncDwmMessage(DWMCMD c, void const* m, uint size, bool privileged)` — 0x7FF72FA6400 (slot 30)
Default return E_NOTIMPL (0x80004001). Failures log and return the handler's HRESULT. Decoded opcodes (`c`):
- `0x4000001A` MouseLeaveWindow (size 12), always handled first. PROTOCOL (OpenDWM 1.4's, not in the original): `0x4F00001D` EndTransition (8) is handled there too, from any process, as 10240's (`EndTransition` below), and so is OpenDWM 1.5's `0x4F000022` (12), the immersive notify window.
- Non-privileged (`privileged == 0`) block: `0x40000022` StartupBegin; `0x40000023` StartupEnd; `0x4000002E` ModeChange; `0x4000002F` SettingsChange (size 8). Everything else is ignored when not privileged.
- Privileged block: `0x40000001` WindowMinimizing (12); `0x40000008` IconChange (28); `0x40000009` TextChange (12); `0x4000000E` ShellWindowChange (12); `0x40000029` SetWindowAttribute (size ≥ 24+cb, `m+4 == 0`); `0x4000002C` AnimationChange (16); `0x40000047..0x4000004B`, `0x4000004E`, `0x4000004F` (and PORT10, OpenDWM's slicer `0x4F000017` and colour filter `0x4F000025`, `../../docs/magnifier-plan.md` §8, §9) → `CMagnifierControl::OnMagnifierApiMessage(magnifier, cmd, pv, cb, privileged)`; `0x4000004C`, `0x4000004D` and everything else above `0x4000002C` → E_NOTIMPL; `0x40000050` window arrangement: `m+4` kind 0=Start, 1=Continue, 2=End (else E_INVALIDARG, line 0xC1). (Corrected in layer 4: these values were 0x10 too low.)

#### `virtual CWindowList::ProcessSyncDwmMessage(DWMCMD c, void* m, uint size, bool privileged, ulong pid, REMOTE_PORT_VIEW const* v, long* hr, uint* outSize)` — 0x7FF72FBC050 (slot 31)
- `*outSize = 0`; `hr` default `0x80070018` (ERROR_BAD_LENGTH, kept when a size check fails). Returns E_NOTIMPL if no handler matched, or if the handler itself returned E_NOTIMPL (then `*hr` is not written); else S_OK with the per-message HRESULT stored in `*hr` (when `hr` non-NULL).
- Opcodes: `0x40000017` HitTestQuery (52); `0x40000018` GetTitleBarInfo (156, privileged); `0x4000001D` RegisterThumbnail (36, `FeatureEnabled(1)`); `0x4000001E` UpdateThumbnailProperties (57, feature 1); `0x4000001F` UnregisterThumbnail (12, feature 1); `0x40000021` QueryThumbnailSourceSize (20, feature 1, out 20); `0x40000027` SetColorizationParameters (36); `0x40000028` GetColorizationParameters (32, out 32); `0x40000029` GetWindowAttribute (privileged; `m+4 != 0`; size ≥ 24+cb; out 24+cb); `0x4000002B` PostStartOrStopFlip3D (size 4, `FeatureEnabled(6)`, not when `desk+0x31C & 8`; if `lp+0xE0` is zero → `PostStartOrStopFlip3D(0)`, else E_ABORT); `0x40000035` GetGlobalState (24, out 24); `0x4000003D` PostActivateLivePreview (32; requires `IsLivePreviewAllowed`; if `CFlip3D+0xE4 != 0` → E_ABORT); `0x4000003E` SetIconicThumbnail (24, feature 1); `0x40000040` QueryThumbnailType (16, feature 1, out 16); `0x40000041` SetIconicLivePreviewBitmap (32; `IsLivePreviewAllowed && FeatureEnabled(1)`, else ERROR_NOT_SUPPORTED 0x80070032); `0x40000042` InvalidateIconicBitmaps (12, feature 1); `0x4000004C` magnifier sync (`CMagnifierControl::OnMagnifierSyncApiMessage(magnifier, 0x4000004C)`); PORT10: OpenDWM's form of it, `0x4F000018` (68 bytes, reply 44), the same call. PROTOCOL (OpenDWM's, not in the original): 1.1's `0x4F000014` QueryWindowThumbnailSourceSize (24, feature 1, out 24) and `0x4F000016` UpdateSharedVirtualDesktopVisual (52, feature 1); 1.3's `0x4F00001B` UpdateAccentBlurRect (28); 1.4's `0x4F00001C` BeginTransition (48, out 48).
- Feature gates: `CDesktopManager::IsFeatureEnabled(1)` and `(6)`; when disabled the handler returns ERROR_NOT_SUPPORTED (0x80070032).
- PROTOCOL (OpenDWM's, not in the original): 1.4's `0x4F00001C` BeginTransition (48, reply 48); 1.5's `0x4F000020`
  TransitionBitmap (64, the view) and `0x4F000021` SetImmersiveIconicColor (16). Any process.

## Constants, flags, strings, messages

- DWMCMD opcodes (values as seen in the dispatchers, above). `0x4000xxxx` family = DWM redirection message codes.
- Window style bits used: WS_MINIMIZE `0x20000000` (`+0x64 bit 29`), WS_VISIBLE `0x10000000`, WS_MAXIMIZE `0x01000000` (CheckForMaximizedChange `0x11000000`), WS_CAPTION `0xC00000`, WS_EX_TOOLWINDOW `0x80` (low byte of `+0x68`, sign bit), WS_EX_LAYOUTRTL `0x400000` (`+0x68` bit 22).
- Window messages posted: `WM_DWMWINDOWMAXIMIZEDCHANGE` 0x321 (wParam = any maximized).
- Window-message constants used by hit test: 513 (`WM_LBUTTONDOWN`), 161 (`WM_NCLBUTTONDOWN`); hit result -2 = `HTERROR`, used as "not handled" (win32k then hit-tests the window itself). Layer 4 first used HTTRANSPARENT (-1) here, which made win32k receive HTERROR for every frame point that is not a caption element: no resizing, a beep on click.
- DWM_BLURBEHIND flags: `DWM_BB_ENABLE` 1, `DWM_BB_BLURREGION` 2 (ignored here), `DWM_BB_TRANSITIONONMAXIMIZED` 4.
- Clamp of colorization parameters: 120 (0x78).
- Caption button metric ratios: 2.3333333, 1.2857143, 1.3809524 (float immediates).
- HRESULTs used: E_NOTIMPL 0x80004001; E_UNEXPECTED 0x8000FFFF; E_ABORT 0x80004004; E_HANDLE 0x80070006; E_INVALIDARG 0x80070057; E_OUTOFMEMORY 0x8007000E; ERROR_BAD_LENGTH 0x80070018; ERROR_NOT_SUPPORTED 0x80070032; ERROR_ARITHMETIC_OVERFLOW 0x80070216 (`v+1 < v` overflow checks on counts).
- Assert: `CWindowList::CreateWindow`, `"pwdData == 0"`, source path `d:\w7rtm\windows\dwm\dwm\udwm\windowlist.cpp` line 0x23A (leaked original path; also tells the original source is `windowlist.cpp`).
- Strings/ETW: provider `Microsoft_Windows_Dwm_UdwmHandle`, events `UdwmProcessInvalidateIconicBitmaps_Start/_Stop`, `UdwmProcessSetIconicThumbnail_Start/_Stop`, `UdwmProcessSetIconicLivePreviewBitmap_Start/_Stop`.
- Windows messages from `ClearAllSnapshotRepresentations`/`WindowMinimizing` etc. are described inline.

## Relationships

- Created by / owned by: `CDesktopManager` (`CDesktopManager.c:1549-1556`, stored `desk+0x2A0`). Destroyed by its vector deleting destructor (`CDesktopManager` shutdown calls `vt+0x118(1)`, `CDesktopManager.c:2525`).
- Registered with dwmredir: `DwmRedirectionManagerInitialize(..., (IDwmRedirectionClient*)this, pfnBackChannel, &desk->mgr)` (`CDesktopManager.c:1571`). Redirection manager `desk+0x38`; its vtable `+0x08` maps an HWND to an `IDwmWindow`.
- Creates/owns: `CWindowData` (536 bytes), `CTopLevelWindow` (via `CTopLevelWindow::Create`), `CTopLevelWindow3D` (312 bytes), `CWindowSnapshot` / `CWindowIconic` (through `CWindowData`), `CThumbnailData` elements (80 bytes, generic table), `CWindowArrangementTransition` (32 bytes).
- Calls into: `CDesktopManager` (`UpdateSceneImpl`, `ShowDesktopWindowReplacement`, `PostActivateLivePreview`, `PostStartOrStopFlip3D`, `UpdateSettings`, `ModeChangeImpl`, `EnableRenderTargetImpl`, `IsFeatureEnabled`, `IsLivePreviewAllowed`, `ApplyColorizationParameters`, `PostStartAnimations`, `AdjustDesktopWindowSize`), `CFlip3D` (`OnWindowShowHide/Create/Destroy/MoveSize/OwnerChanged`), `CLivePreview` (`OnWindowShowHide`, `OnAlphaChange`, `OnWindowTitleChange`, `OnNotifyRoundTripReply`), `CIconicBitmapRegistry` (`WindowDestroyed`, `WindowCanHaveIconicBitmapChanged`, `BitmapReceived`, `LivePreviewBitmapReceived`, `InvalidateBitmaps`), `CMagnifierControl`, `CTopLevelWindow` and `CTopLevelWindow3D` (many `On*` notifications), `CWindowIconic`, `CSecondaryWindowRepresentation`, `CThumbnailData`/`CThumbnailVisual`, `CVisual` (`RemoveChild`, `InsertChildAfter`, `SetDirtyFlags`), `VisualCollection::InsertRelative`, `CWindowArrangementTransition`, `CDwmWinSqm`.
- Imports seen: `dwmredir!DwmRedirectionManagerInitialize`; `dwmcore!MilResource_ReleaseOnChannel(channel, handle, 0)`; `user32!GetWindowThreadProcessId`, `user32!InternalGetWindowText`; `ntdll!RtlInsertElementGenericTable`, `RtlLookupElementGenericTable`, `RtlDeleteElementGenericTable`, `RtlEnumerateGenericTableWithoutSplaying`, `RtlIsGenericTableEmpty`, `RtlInitializeGenericTable`; `uxtheme!GetWindowThemeAttributes`; `user32!GetWindowMDIOwner`; `user32!PostMessageW`.

## Re-implementation notes

- Lock: every public entry is `EnterCriticalSection(&CDesktopManager::s_csDwmInstance)` ... `LeaveCriticalSection`. Keep that exact lock.
- Layout must match the documented offsets: `CDesktopManager` reads `CWindowList*` at `+0x2A0`; `CWindowList` is 0x1E0 bytes; `CWindowData` reads its own list entry at `+0x00/+0x08` and `head` at `CWindowList+8`.
- Generic tables: use `RtlInitializeGenericTable` (ntdll) with compare/alloc/free callbacks. The COMDAT-folded compare functions in the dump are named after other tables (`CGenericTableMap<HWND__*,...>::CompareTableData` etc.); the compare for `+0x110` is by 64-bit id at element+0, the compare for `+0xC8` and `+0x168` is by pointer.
- Window list order: bottom to top. `head.Flink` is the bottom-most window, `ZOrder(w, NULL)` moves `w` to the bottom, `CreateSprite` appends at the tail (the top). A record is linked only by `ZOrder` (windows) or `CreateSprite` (sprites).
- The original relies on the protocol order "sprite destroyed before window" (open question 1). `/src` defends against it (`udwm.md` §16.15): every unlink resets the entry to a self-loop, `ImmediateDestroyWindow` unlinks unconditionally (a no-op on a self-loop), and `CreateSprite` unlinks before appending. This doesn't change behavior when the protocol holds.
- Thumbnail element is 80 bytes and is owned by the generic table; do not keep pointers across `UnregisterThumbnail`.
- `GetSyncedWindowData` leaks the new `CWindowData` if `SyncWindowData` fails. It can't fail today (always returns 0); `/src` frees it on failure anyway.
- `RegisterThumbnail` doesn't check for duplicate ids in the original: `RtlInsertElementGenericTable` returns the existing element, which is appended to both DynArrays again, and a later unregistration leaves dangling pointers. `/src` rejects duplicates (`udwm.md` §16.8).
- `IDwmWindow` getter slots are the contract: keep the vtable slot numbers in `CWindowData.md` ("IDwmWindow"); the notification method names above are the udwm side.
- The `ProcessAsync/ProcessSync` dispatch: preserve the exact opcode values and size checks; several handlers write results back into the message buffer (`m+8`, `m+12`, `m+44`, `m+48`, `m+152`) and return sizes via `*outSize`.

## Open questions
None open.

Resolved:
1. ~~**Window list linkage on destroy.**~~ Resolved from the disassembly. A scan of every function for the unlink idiom finds only three unlink sites: `ZOrder` (unlink then relink), `CFlip3D::RotateList` (its own list) and `ImmediateDestroySprite` (0x7FF72FBAB20). Nothing else unlinks a `CWindowData`, so the lifecycle is:
   - `CreateSprite` links the record at the tail; `ZOrder` moves it.
   - `DestroySprite` does not destroy right away: it sets `+0x1D0 |= 4` ("sprite destroy pending") and inserts the record into the deferred table `this+0xC8` (`RtlInsertElementGenericTable`).
   - `ImmediateDestroySprite` (run later for each pending entry) unlinks the record (without resetting it to a self-loop), deletes it from the table and clears bit 4. If the HWND side is already gone (`+0x18 == NULL`) it then calls `ImmediateDestroyWindow`, which frees the record.
   - `DestroyWindow` calls `IDwmWindow::vt[0](NULL)` (SetContext), clears `+0x18`, and calls `ImmediateDestroyWindow` only if bit 4 is clear. If a sprite destroy is pending, the record is freed by that pending destroy instead.

   So there is no leak or dangling entry **as long as** dwmredir sends `DestroySprite` before `DestroyWindow` for any record that has a live sprite. A record that `ZOrder` linked (ZOrder looks up existing records with `GetSyncedWindowData(..., true, ...)` and does not check for a sprite) and whose window is destroyed without a prior `DestroySprite` would be freed while still linked. dwmredir doesn't impose an order either (checked in `dwmredir.dll`). One `CMilWindowContext` represents both the HWND and its sprite. `CMilWindowManager::DestroySprite` (dwmredir 0x7FF71983A08) calls the client's `DestroySprite` before clearing the context's sprite handle, and `CMilWindowManager::NotifyChildDestroy` (dwmredir 0x7FF719837F4) calls the client's `DestroyWindow` and then detaches the window. Each is triggered by its own win32k message (`MILCMD_DWM_REDIRECTION_DESTROYSPRITE` / child-destroy), so the order comes from win32k, which isn't among the available binaries. In the window-first case udwm's `DestroyWindow` would also clear the context (`SetClientData(NULL)`), so the later `DestroySprite` couldn't find the record and the freed record would stay linked. The defensive unlink in Re-implementation notes covers this.
2. ~~**Normal-window creation guard in `ShowHide(CWindowData*)`**~~ resolved: `v5 = d->+0x1D0 & 1` (visible), held in `r9b` across the `IsSpecialViewWindow` call. See the method description.
3. ~~`GetSyncedWindowDataByHwnd` HWND argument~~ resolved: `rdx` (the HWND) is passed through unchanged to `mgr->vt[+8](mgr, hwnd)` (`desk+0x38`), 0x7FF72FA63BD; Hex-Rays only dropped it from the display.
4. ~~Sprite resource handle at `CWindowData+0x70`~~ resolved: `CreateSprite` passes `r8 = &wd->+0x70` as a third argument (0x7FF72FAF926): `w->vt[+0xF0](w, desk->channel, &wd->m_hSpriteRes)`. The IDwmWindow implementation (dwmredir) creates the sprite resource on udwm's channel and writes the handle out. It's called only while `+0x70 == 0`. Hex-Rays dropped the out argument.
7. ~~Order semantics of `InsertRelative`~~ resolved in `VisualCollection.md`: index 0 is the bottom (back), the last index the top (front). `InsertChildAfter(ref)` places the TLW visual directly above `ref`.
8. ~~`PostStartOrStopFlip3D(bool)` always forwards 0~~ confirmed in the asm (`xor edx, edx` at 0x7FF72FDAF1E): the bool parameter is dead, and there's one caller (0x7FF72FCE683). Keep the signature, ignore the argument.
9. ~~Linking paths~~ resolved together with question 1: records are linked only by `CreateSprite` (tail) and `ZOrder` (relink), and unlinked only by `ZOrder` and `ImmediateDestroySprite`. `CreateWindow`/`GetSyncedWindowData` never link.
10. ~~Flag and getter names~~ resolved from dwmredir's `IDwmWindow` vtable (full table in `CWindowData.md`, "IDwmWindow"): vt+0x10 `GetSpriteHandle` (HSPRITE), +0x30 `GetClsStyle`, +0x48 `GetClientRect`, +0x50 `GetContentRect`, +0x60 `GetBorderThickness`, +0x68 `IsDpiAware`, +0x88 `ShouldNcRender`, +0x90 `IsNonClientRTLLayout`, +0xA8 `IsGDIContentOpaque`, +0xF0 `GetClientNode`. The redirection manager (`desk+0x38`) is dwmredir's `CMilWindowManager`: vt+0x00 `LookupSprite(HSPRITE)`, vt+0x08 `LookupWindow(HWND)`.
11. ~~`CDesktopManager` `+0x340`/`+0x348`/`+0x31C`/`+0x350`~~ resolved: `+0x340`/`+0x348` are the Flip3D and live-preview hook windows (classes `"Flip3D"` and `"LivePreview"`), and `+0x31C`/`+0x350` come straight from dwm.exe's `StartupInfo` (`CDwmAppHost::s_dwPolicies` and `s_compositionAssessmentResult`); see `CDesktopManager.md`.

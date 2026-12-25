# CVirtualDesktopThumbnail (OpenDWM, PORT10)

Not in the original: OpenDWM's class for 10240's virtual desktop previews (`../../docs/dcomp-plan.md` D5b). Task View
shows each of the user's virtual desktops through a visual it shares with the DWM (dwmapi's
`DwmpCreateSharedVirtualDesktopVisual`, #163) and names the windows with `DwmpUpdateSharedVirtualDesktopVisual` (#164).
`src/CVirtualDesktopThumbnail.{h,cpp}`.

## 10240's design

udwm `CDCompVirtualDesktopThumbnailData` (0x180076FC8, 192 bytes, a `CThumbnailData`), `CVirtualDesktopThumbnail`
(0x180077818, a `CDesktopThumbnailBase`, 312 bytes) and `CVirtualDesktopThumbnailCVI`. The data keeps two window lists
(`+128` included, `+160` excluded). `CDesktopThumbnailBase::UpdateWindowClones` (0x18009923C) clears the clones and
`_SnapshotWindows` (0x1800999E0) walks the destination desktop's window list, bottom to top, taking the windows of z-band 1
that are shown and that `v_ShouldIncludeInSnapshot` (0x180099C20) accepts; each is cloned
(`CTopLevelWindow::CloneVisualTreeForLivePreview`). A cached visual image of the clones (`CDesktopThumbnailCVI`, source
rectangle `rcSource`, realization size the size asked) is drawn by a `CDesktopThumbnailCVIVisual` under the shared visual.
`v_ShouldIncludeInSnapshot`: never a window excluded from live preview (`CWindowData` +554 bit 0x20); the window's
representative (its visible owner while the window is not `WS_EX_APPWINDOW`) in the included list, or else not in the
excluded list and the window not cloaked (+556 bit 0). The destination must be excluded from live preview
(`EnsureThumbnailVisual` 0x180078270), as Task View's window is.

## Ours

Windows 7's parts instead of clones and a cached image:

| Field | Type | Meaning |
|---|---|---|
| `m_id` | `LARGE_INTEGER` | {the thumbnail's id, the application's process id}: `DwmUnregisterThumbnail` and `DwmUpdateThumbnailProperties` take it |
| `m_pDestination` | `CWindowData*` | the application's window (Task View's); not referenced: its destruction removes this object |
| `m_pRoot` | `CVisual*` | under the shared visual (`VISUAL_ATTACHTOSHAREDVISUAL`); scaled from `rcSource` to the size (`SetScale`), clipped to `(0, 0, rcSource's size)` (`CVisual::SetClip`) |
| `m_pClip` | `CResource*` | the clip's `TYPE_RECTANGLEGEOMETRY` |
| `m_included`, `m_excluded` | `DynArray<CWindowData*>` | the last update's lists |
| `m_windows` | `DynArray<CThumbnailData*>` | one per window shown, bottom to top; each `CThumbnailData` is ours (heap, no table), and its `CThumbnailVisual` is a child of `m_pRoot` |
| `m_rcSource` | `RECT` | the screen's part shown |
| `m_opacity`, `m_fVisible` | `BYTE`, `bool` | `DwmUpdateThumbnailProperties`'s; hidden is opacity 0 (the root has no parent of udwm's to disconnect from) |

- `Create(id, destination)`: the root visual.
- `AttachToSharedVisual(hShared)` / `DetachFromSharedVisual()`: as `CThumbnailData`'s, on the root.
- `Update(included, excluded, rcSource, size, window list)`: E_INVALIDARG unless the destination is excluded from peek
  (`WD2_EXCLUDED_FROM_PEEK`) and both rectangles have a size. Keeps the lists, scales and clips the root, then takes the
  windows again: every window of the list, bottom to top, that `IsInSnapshot` accepts, through `AddWindow`.
- `IsInSnapshot`: 10240's rule above, with udwm's state: not the destination, a top-level visual, visible
  (`WD0_VISIBLE`), not minimized, not excluded from peek, then the lists by representative (`m_pOwner` while it has
  `WS_VISIBLE` and the window is not `WS_EX_APPWINDOW`) and `IsCloaked`. Z-bands are not kept.
- `AddWindow`: a `CThumbnailData` with `m_pSourceWindow` the window, `m_fSourceFlag` (the live window, the desktop window
  not stretched to the screen), `m_fShared` (no destination clip), no `m_fNotify`; `DWM_TNP_RECTDESTINATION` the window's
  `m_rcWindow` less `rcSource`'s origin, visible; its `CThumbnailVisual` on top of the root's children.
- `OnWindowDestroyed(window)`: out of the lists and of `m_windows` (10240's `NotifyWindowDestruction` 0x180098E90).
- `Render()`: `RenderRecursive` on the root (`CWindowList::RenderSharedThumbnails`).

`CWindowList` owns the objects (`m_virtualDesktops`, `RegisterSharedVirtualDesktopVisual`,
`UpdateSharedVirtualDesktopVisual`). Host test: `ThumbnailTests` `CWindowList_SharedVirtualDesktops`.

## Open questions

- 10240's preview is a still image of clones taken at each update; ours is live between updates (window content and
  size). Positions are taken at each update, as there.
- Z-bands: 10240 takes band 1 only (`v_IsEligibleZBand`); udwm has no bands, so a topmost window of the desktop shows.

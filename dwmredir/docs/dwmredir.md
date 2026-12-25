# dwmredir.dll: architecture

Everything that exceeds the bounds of one class. Written in layer 0 from the export, from the senders in `win32k` and `dwmapi`, from the sister projects, and from session tapes recorded on the
Windows 7 VM with the genuine stack (`tests/tapes/`, section 13). "On the tapes" means observed; anything else is read from code. `plan.md` says why the binary is cut into six concerns; this document holds the facts.

Addresses are dwmredir's unless a module is named.

## 1. Position

```
 win32k ---- port messages (kernel, mostly async) ---+
 dwmapi ---- port messages (user, sync and async) ---+
                                                     v
                     dwm.exe port thread: CSessionPort -> CRedirectionState -> DwmRedirectionManagerDispatchMessage
                                                     |
                 +-----------------------------------+--------------------------------+
                 | dwmredir                                                           |
                 |   gateway -> shadow -> projection / content -> IDwmRedirectionClient --> uDWM.dll (CWindowList)
                 |                 ^ IDwmWindow getters <-------------------------------- uDWM.dll
                 +--------|------------------------------------------------------------+
                          v sibling MIL channel, MROW rows
                       dwmcore
```

| Binary | Version | Size | MD5 / note |
|---|---|---|---|
| `dwmredir.dll` | 6.1.7601.17514 | 128,512 | `fcfcd1101c5da23b4b95f93d02b2c169`. The VM's `System32` copy has the same hash (checked 2026-11-01) |
| `dwm.exe` | 6.1.7600.16385 | 120,320 | Genuine copy on the VM: `dwm_orig.exe` |
| `uDWM.dll` | 6.1.7600.16385 | 328,704 | `uDWM_orig.dll` |
| `dwmcore.dll` | 6.1.7601.18917 | 1,632,256 | `dwmcore_orig.dll` |

Version contracts: `DwmVersionCheck(0x1EB79ED4)`, which first calls `MilVersionCheck(0x1042EA27)`. A wrong DWM version returns `0x88982F0B`.

**What dwmredir does not do.** On the console, it never sees a GDI window's pixels or its updates (section 7). It is not in the path of any frame.

## 2. Startup and shutdown

Who calls each export, on the tapes all from `dwm.exe`'s port thread:

| Export | Caller | When |
|---|---|---|
| `DwmVersionCheck` | `dwm.exe`, udwm | Start of each transport, and `DwmClientStartup` |
| `DwmInitializeTransport(StartupInfo*, CompositionInfo*)` | `dwm.exe` | `StartTransport`, state 0 to 2 |
| `DwmShutdownTransport(CompositionInfo*)` | `dwm.exe` | `StopTransport` |
| `DwmRedirectionManagerInitialize(ci, client, callback, &manager)` | udwm | `CDesktopManager::Initialize`, inside `DwmClientStartup` |
| `DwmRedirectionManagerSetClientChannel(channel)` | udwm | After it has a channel. Nothing can happen on dwmredir's own channel before this |
| `DwmRedirectionManagerSetClientRenderTarget(channel, handle)` | udwm | Duplicates the handle onto dwmredir's channel; null clears it. On the tapes it runs once more than `Initialize` |
| `DwmRedirectionManagerLockMemoryAllocations(bool)` | `dwm.exe` | Bring-up |
| `DwmRedirectionManagerEnableMMCSS(bool)`, `PlayingVideo(bool)` | `dwm.exe` | `0x4000002D`, by count |
| `DwmRedirectionManagerWaitForMultipleObjects(n, handles, &index)` | `dwm.exe` | Each time round the port thread |
| `DwmRedirectionManagerDispatchMessage`, `FailMessage` | `dwm.exe` | Each message; `FailMessage` when the state is at most Ready. 1,625 on one tape, as many messages reach a stopped composition |
| `DwmRedirectionManagerShouldRemainOnHibernate(bool*)` | `dwm.exe` | `0x40000033` |
| `DwmRedirectionManagerShutdown` | `dwm.exe` and udwm both import it | Teardown. **On the tapes it runs once**, from `dwm.exe`, between ordinals 102 and 103 |

**`DwmInitializeTransport`:** `MilCoreClientIsDwm`; `MilCompositionEngine_InitializePartitionManager(0, ci+0x18, 1)`, whose middle argument is the session event, in a call Hex-Rays shows with none; `MilTransport_CreateSurfaceManager`; `MilTransport_InitializeConnectionManager` into `ci+0`; a 32-byte `MIL_TRANSPORT_PARAMETERS` from the heap, with `+0x0C` from `StartupInfo+0x14`, `+0x14` = 1, and in Windows 7 `+0` = 2 (dwmcore's TS transport) if `StartupInfo+0x10` is set, which OpenDWM no longer does (`../../docs/rdp-plan.md` D8: always the default transport; `+0x10` is reserved); `MilTransport_Create` into `ci+8`. So **dwmredir owns the engine's lifetime**, although it never renders. The surface manager's reference is dropped at the end, whatever happened. Cleanup of the connection runs only if `MilTransport_Create` failed yet returned a connection, so an ordinary failure leaves the partition and connection managers up (item 4, section 11).

**`DwmShutdownTransport`:** disconnect, shut down the connection manager, deinitialize the partition manager, keep the first failure, clear `ci[0]` and `ci[1]`.

**`InitDwm`:** under the lock: the MMCSS task name `Window Manager` (the copy has a 15-character limit, which the name fits), a client (`g_desktopControlRedirectionClient` if null), `AvrtHandle` 0, `AVRT_PRIORITY_NORMAL`, the callback, `EnsureRootWindow`, `MilTransport_AddRef`, device state 1.

**`DeInitDwm`:** under the lock: `RevertMmTask`. Every **sprite**: client slot `+0x18` `DestroySprite`, release, delete. Then every **window**: client slot `+0x08` `DestroyWindow`, `RemoveChild` from its parent, release, delete. The root. `AsyncFlushQueue::Flush`. Unregister, destroy the channel, `MilTransport_Release`, clear client channel, back to `g_dummyRedirectionClient`, delete the feedback reader, clear the write-to-screen list.

Two inert clients: `CDesktopControlRedirectionClient` replaces a null client between `Initialize` and shutdown, `g_dummyRedirectionClient` holds at other times. They share one vtable. All their slots return 0, but for `GetWindowBounds` and `GetClientVideoMemory`, which return `E_NOTIMPL` (`CDummyDwmRedirectionClient.md`).

## 3. Threads and locks

**Threads.** On all three tapes every export runs on one thread, `dwm.exe`'s port thread. udwm's calls into dwmredir are almost all on it too, inside a client callback. The exception is **one other thread** (udwm's event thread, `(guess)` from the absence of any other), which calls `GetClientNodeClone` (`IDwmWindow +0xF8`), 8 times on one tape, during flip 3D or peek.

**The lock.** `g_windowManager+0xD0` is taken in 43 places, all in `CMilWindowManager`, always at the manager entry. **`CMilWindowContext` takes no lock, and neither do `IDwmWindow`, `LookupWindow` and `LookupSprite`.** So:

- Everything on the port thread is serial by construction. The lock's real job is less than it looks, because nearly all entries are on one thread anyway.
- `RtlLookupElementGenericTable` splays the tree, so `LookupContext` is a write without a lock. It stayed on the port thread on the tapes (378 lookups on one).
- `GetClientNodeClone` from the second thread uses dwmredir's channel with no dwmredir lock, while the port thread may be using the same channel. That is Candidate 5 (section 11). It holds udwm's `s_csDwmInstance`, and on the port thread any client callback holds it too, but work between callbacks does not.

**Lock order.** Port thread: dwmredir's lock, then `s_csDwmInstance` (each client entry takes it). The reverse order cannot arise in the calls seen, because udwm's calls that reach dwmredir from its own thread take no dwmredir lock. Keep it so: adding a lock to a getter would add a deadlock.

## 4. The message table

`DwmRedirectionManagerDispatchMessage`: `Type & 0x7FFF` is 1 (request, so sync) or 3 (datagram, so async); bit 15 means kernel. Four routers, each exact on payload size (failing `0x80070018` at a named line):

| Route | Function | Line range |
|---|---|---|
| Kernel, async | `DwmProcessKernelOnlyAsyncMessage` | 444 to 625 |
| Kernel, sync | `DwmProcessKernelOnlySyncRequest` | 669 to 681 |
| User, async | `DwmProcessAsyncMessage` | 0x157 to 0x185 |
| User, sync | `DwmProcessSyncRequest` | 727 to 788 |

`E_NOTIMPL` from a router means "not mine": the message goes to the client's `ProcessAsyncDwmMessage` or `ProcessSyncDwmMessage` under the lock. For a user message the id and the HRESULT are skipped first (failure `0x80070216` at lines `0x364`, `0x387`, only for a length under 8) and the reply length is put back on the way out, with `LpcVerifyOutgoingPayloadSize` asserting 512. Any success then calls **`UpdateScene`** (client `+0x108`, under the lock), and its result is the dispatch's. A rejected message does not. A message of neither kind goes straight to `UpdateScene`. The client pointer is read once, before routing.

The lengths are signed `SHORT`s. The code that passes a message on sign-extends them, and the window attribute's `<= 24` compares them unsigned, so a length above `0x7FFF` passes that test and reaches the handler. Exact sizes cannot match such a length.

The `pView` argument is `&pContext->view`, and for a kernel message the context is null, so **`pView` is `0x8`**. No kernel path may read it.

Sizes are `DataLength`, id included. Kernel payloads start at `+0x28` (the id), user ones have `pid`, `tid` in the header, the id at `+0x28`, and `+0x2C` is the reply's HRESULT.

| Id | Sender | Size | Handler | On the tapes |
|---|---|---|---|---|
| `0x40000002` | `DwmAsyncCreateSprite` | 84 | `CreateSprite` | Yes |
| `0x40000003` | `DwmAsyncDestroySprite` | 12 | `DestroySprite` | Yes |
| `0x40000004` | `DwmAsyncDirtySprite` | 24 | `DirtySprite` | **No**: remote or write-to-screen only (section 7) |
| `0x40000005` | `DwmAsyncZorderSprite` | 20 | `ZorderSprite` | Yes |
| `0x40000006` | `DwmAsyncUpdateSprite` | 92 | `UpdateSprite` | Yes |
| `0x40000007` | `DwmAsyncShowSprite` | 16 | `ShowSprite` | Yes |
| `0x4000000C` | `DwmAsyncActivationChange` | 16 | `NotifyActivationChange` | Yes |
| `0x40000010` | `DwmAsyncChildCreate` | 52 | `NotifyChildCreate` | Yes |
| `0x40000011` | `DwmAsyncChildLink` | 28 | `NotifyChildLink` | Yes |
| `0x40000012` | `DwmAsyncChildUnlink` | 20 | `NotifyChildUnlink` | Yes |
| `0x40000013` | `DwmAsyncChildDestroy` | 12 | `NotifyChildDestroy` | Yes |
| `0x40000014` | `DwmChildRectChange` | 64 | `NotifyChildMoveSize` | Yes |
| `0x40000015` | `DwmAsyncChildStyleChange` | 20 | `NotifyChildStyleChange` | Yes |
| `0x40000016` | `DwmAsyncChildClipRgnChange` | 12 | `NotifyChildClipRgnChange` | Yes |
| `0x40000029` | `DwmAsyncSetCompositionAttribute` | > 24 | `SetWindowAttribute`; `E_NOTIMPL` if it is not ours or the first field is not 0 | Yes |
| `0x40000034` | `xxxShowGhostWindow` | 20 | `NotifyGhostChange` | No (no hung window in the sessions) |
| `0x40000037` | `DwmAsyncOwnerChange` | 20 | `NotifyOwnerChange` | Yes |
| `0x40000038` | `DwmAsyncSetHighSchedulerPriority`, from `xxxMoveSize` | 12 | `SetTuningScheme` | No (no drag in the sessions) |
| `0x4000003F` | `DwmAsyncDxBindSwapChain` | 20 | `DxBindSwapChain` | Yes |
| `0x40000043` | `DwmAsyncCreateLogicalSurfaceResources` | 20 | `SFMCreateLogicalSurface` | No |
| `0x40000044` | `DwmAsyncDestroyLogicalSurfaceResources` | 12 | `SFMDestroyLogicalSurface` | No |
| `0x40000045` | `DwmAsyncLogicalSurfaceUpdateClip` | 20 | `SFMLogicalSurfaceUpdateClip` | No |
| `0x8000000A` | `DwmAsyncSnapshotWindow`, from `xxxSnapWindow` | 12 | `SnapshotWindow` | No: Alt+PrintScreen, driven on the VM in layer 9 (`dwmsnap`) |
| `0x8000000B` | Kernel, sender not found by id | 4 | `RecreateDisplaySet` | No |
| `0x80000006` | `DwmSyncCaptureScreenBits`, from `bSpDwmValidateSurface` | 32, reply 20 | `CaptureScreenBits` | Yes |
| `0x80000011` | `DwmSyncFlushAndWaitForBatch`, from GDI drawing to the screen | 4 | `AsyncFlush` | No |
| `0x40000019` | `DwmExtendFrameIntoClientArea` | 36, reply 8 | `NotifyExtendFrameIntoClientAreaRequest` | Yes |
| `0x40000020` | `DwmEnableBlurBehindWindow` | 36, reply 8 | `NotifyBlurBehindWindowRequest`; the region is in the port view | Yes |
| `0x80000001` | `DwmpDxGetWindowSharedSurface` | 48, reply 36 | `DxGetWindowSharedSurface` | Yes |
| `0x8000000C` | `DwmpGetCompositionTimingInfoEx` | 20 | `DwmGetCompositionTimingInfo`; 316 bytes into the port view | Yes |
| `0x8000000D` | `DwmSetPresentParameters` | 60, reply 16 | `DwmSetPresentParameters` | No |
| `0x80000011` | `DwmFlush` | 12 | `AsyncFlush` | Yes |
| `0x80000003` | `DwmpDxUpdateWindowSharedSurface` | 48 | `DxUpdateWindowSharedSurface` | Yes |
| `0x80000004` | `DwmpDxUpdateWindowRedirectionBltSurface` | 72 | `DxUpdateWindowRedirBltSurface` | Yes |
| `0x80000005` | `DwmpDxSetContentHostingInformation` | 24 | `DxSetContentHostingInfo` | Yes |
| `0x8000000F` | `DwmModifyPreviousDxFrameDuration` | 28 | `DxModifyFrameDuration` | No |
| `0x80000010` | `DwmSetDxFrameDuration` | 24 | `DxSetFrameDuration` | No |
| `0x40000038` | User-mode form, 20 bytes: **no sender found** in dwmapi, `dwm.exe` or udwm. May be dead | 20 | `SetTuningScheme` | No |
| `0x40000022`, `23`, `2E`, `2F` | `dwm.exe`, to its own port | | `E_ACCESSDENIED` unless the sender is this process, then passed on | Yes |
| `0x4F00001A` | OpenDWM 1.2: our dwmapi's `DwmSetWindowAttribute(DWMWA_FLIP3D_POLICY)`, any process (below) | 20 | `CMilWindowManager::Flip3DPolicyChange` | No |
| `0x4F00001F` | OpenDWM 1.5: 10240's #143 `DwmpEnableDDASupport` (our dwmapi, or the translator from 10240's `0x4000004A`), sync, any process | 12, reply 8 | `CMilWindowManager::RenderDesktopForDDA`: MIL `0x4F50` on the own channel, then a commit; the result is the reply's HRESULT. A wrong size: `ERROR_BAD_LENGTH` (line `40067`) | No |
| `0x4F000023` | PORT10: OpenDWM's kernel ChildCreate, from the translator (10240's `0x40000011`): Windows 7's `0x40000010` and the window's ExStyle2 at `+52` | 56 | `CWin32Redirection::NotifyChildCreateEx`, then as `0x40000010` with the ExStyle2 kept (`CMilWindowContext` `+0x88`) | No |

Payload offsets from the id, as far as settled: `CreateSprite` `+4` sprite, `+12` HWND, `+20` RECT, `+36` flags, `+40` 44-byte `MINIWINDOWINFO`. `UpdateSprite` `+4` sprite, `+12` flags, `+16` has-window-info, `+20` two RECTs, `+52` and `+56` styles, `+60` cached attributes (12 bytes), `+72` `HLSURF`, `+80` redirection style, `+84`, `+88` surface size (layer 6 settled the order from where the context stores each). `NotifyChildCreate` `+4` HWND, `+12` parent, `+20` style, `+24` ex style, `+28` RECT, `+44` class style, `+48` DPI aware
(OpenDWM's `0x4F000023`: also `+52` ex style 2, which Windows 7's message lacks and which then stays 0). `NotifyChildMoveSize` `+4` HWND, `+12` window, `+28` client, `+44` content RECTs, `+60` border thickness.

**Rate on the tapes.** About 14,000 messages in a 90-second session, 90% of them window bookkeeping. Across a session's three starts, 2,500 windows are created, linked and sized, nearly all of them children no one sees.

### Synchronized resizes on 19041 (not in the original)

Two flags of `UpdateSprite` are OpenDWM's own (`OpenDwmSpriteFlags`): dwm.exe's translator makes them of 19041's `0x200`
and `0x100` (`../../docs/win10-19041-plan.md` §6, 2026-12-23). No other build has them.

- `SynchronizedLayout` (`0x80000000`): a window laid out together with its child (UWP) starts a resize step. The rest of
  the message says nothing. Until the step ends, no window of its subtree is placed (`UpdateSurfaceOffsets`,
  `RefreshChildPlacement`) and no DirectComposition target clipped (`RefreshDCompTargetClip`). The next `UpdateSprite`
  with `SurfaceComplete` ends it, or any after 500 ms, and then the whole subtree is refreshed. If user32 is already at
  the next step (`HasWindowMovedOn`), the messages' rectangles count and a target's clip is its client area.
- `SurfaceComplete` (`0x40000000`): win32k held the message back until the window's paint was in its surface. A new
  surface is taken whole at once (`GdiSpriteBitmapNotifyDirty`, flags 6) instead of at its first GDI token.

Tests: `Port19041_SynchronizedLayout`, `Port19041_CompleteSurface`.

### OpenDWM's desktop switch (not in the original)

`0x4F000010`, `MILCMD_OPENDWM_DESKTOPSWITCH` (16 bytes: id, flags, the desktop's window), is OpenDWM's own message
(`../docs/win10-plan.md` §6). Windows 7's win32k composes one desktop at a time and never sends it. Later builds compose
every desktop, and dwm.exe's translator names the one to show. `CMilWindowManager::DesktopSwitch` keeps that window;
from then on `IsVisible` is false for a window under any other desktop window, and the client hears `ShowHide` for each
sprite whose answer changed. From the kernel it is a sync request (`DwmProcessKernelOnlySyncRequest`): the switch, the
client's `UpdateScene`, then `AsyncFlush`, which answers. From dwm.exe itself it is a datagram (`DwmProcessAsyncMessage`);
any other process gets `E_ACCESSDENIED`. `DeInitDwm` goes back to showing every desktop. Test: `Port10_DesktopSwitch`.

### OpenDWM's DirectComposition hwnd targets (not in the original)

`0x4F000011` (`MILCMD_OPENDWM_CREATEDCOMPTARGET`, 24 bytes: id, `+4` HWND, `+0xC` topmost, `+0x10` a handle of this
process to the target's system visual) and `0x4F000012` (`MILCMD_OPENDWM_DESTROYDCOMPTARGET`, 16 bytes: id, HWND,
topmost) are OpenDWM's own kernel datagrams (`../../docs/dcomp-plan.md` §5.4 item 1, D2f): dwm.exe's translator makes
them of 10240's `0x40000044` and `0x40000045`, the same layouts. `CMilWindowManager::CreateDCompTarget` hands the handle to
the window's context, which ensures its node and sends dwmcore `WINDOWNODE_ATTACHDCOMPTARGET` (`0x4F0F`, `{node, topmost,
handle}`), which closes the handle; a window it does not know has the handle closed here. `DestroyDCompTarget` sends
`WINDOWNODE_DETACHDCOMPTARGET` (`0x4F10`). Placing and ordering the target are dwmcore's (`CWindowNode`). Each
target's clip (D2g) is the visible region of the window's client area, as 10240's `CreateHwndTargetClip` asks win32k for
it (`GetWindowRgnEx` `0x13`; the bottom target of a `WS_CLIPCHILDREN` window without the child windows): the context
sends it in the target's space (`RefreshDCompTargetClip`, `WINDOWNODE_SETDCOMPTARGETCLIP` `0x4F11` `{fTopmost, fClip}`
with the `RGNDATA`) on attach, on the window's validation, show and cloak change, and when its region or client origin
changes, for the windows the manager lists with targets (none on Windows 7; `CMilWindowContext.md`), but not while the
top-level window is being destroyed, as 10240's `RefreshHwndTargetClip` (0x18000A4B0): its hide would empty the clips. Like every kernel datagram, the result goes nowhere. Test: `Port10_DCompTargets`.

**The targets' regions on 19041.** win32k tracks each target's visible region there and sends it at every change.
`0x4F000027` (`MILCMD_OPENDWM_TARGETRGNCHANGE`, 20 bytes and the rectangles: id, `+4` HWND, `+0xC` topmost, `+0x10` their
count, or ~0 without them) is dwm.exe's translation of 19041's `UpdateVisRgn` and `UpdateLargeVisRgn` (`0x40000081`,
`0x40000082`, types 0 and 1), in window coordinates. `CMilWindowManager::NotifyDCompTargetRgnChange` keeps the region in
the window's `DCompWindow` entry and makes the clip again; from then on the clip is made of it and win32k is not asked, as
19041's dwmredir does (`UpdateVisRgn` 0x180003830, `CreateHwndTargetClip` 0x180002B60). win32k is asked before the first
report (after a DWM restart, until the region changes), and for a region of more than 27 rectangles. 10240 sends none and
is asked every time. Test: `Port19041_TargetRgnChange`.

**Shared thumbnail visuals** (D5a). `0x4F000013` (`MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL`, 89 bytes, packed: id, `+4`
the destination HWND, `+0xC` the source HWND, `+0x14` the desktop flag, `+0x18` the notify flag, `+0x1C` the 45 bytes of
`DWM_THUMBNAIL_PROPERTIES`, `+0x49` the thumbnail's id `{id, process id}`, `+0x51` a handle of this process to the
shared visual) is dwm.exe's translation of 10240's `0x40000050` (win32kfull `DwmAsyncRegisterSharedThumbnailVisual`
0x1C0008138), the same layout, sent when an application's `DwmpCreateSharedThumbnailVisual` registers a visual it made
for a window thumbnail (Task View, Alt+Tab). `CMilWindowManager::RegisterSharedThumbnail` hands it, under the manager's
lock, to the client's `RegisterSharedThumbnailVisual` (OpenDWM's slot `+0x120`, below), which takes the handle. 10240's
dwmredir (`CWindowManager::RegisterSharedThumbnailVisual` 0x1800035DC) first looks up the source's context (unless it is
a desktop) and duplicates the visual onto its own channel for udwm; ours leaves both to its client and dwmcore. A
dummy client closes the handle. Test: `Port10_SharedThumbnails`.

**Shared virtual desktops** (D5b). `0x4F000015` (`MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP`, 28 bytes: id, `+4` the
destination HWND, `+0xC` the id `{id, process id}`, `+0x14` a handle of this process to the shared visual) is dwm.exe's
translation of 10240's `0x40000051` (win32kfull `DwmAsyncRegisterSharedVirtualDesktopVisual` 0x1C0261320), the same
layout, sent when Task View's `DwmpCreateSharedVirtualDesktopVisual` registers the visual for a virtual desktop's preview.
`CMilWindowManager::RegisterSharedVirtualDesktop` hands it, under the lock, to the client's
`RegisterSharedVirtualDesktopVisual` (OpenDWM's slot `+0x128`), which takes the handle; a dummy client closes it. The
application's updates (OpenDWM 1.1's `0x4F000016`, a user request with a section) are not dwmredir's: they reach the client's
`ProcessSyncDwmMessage` as any unknown user request, with the view. Test: `Port10_SharedVirtualDesktops`.

**The magnifier's slicer** (`../../docs/magnifier-plan.md` §8). `0x4F000017` (async) and `0x4F000018` (sync, OpenDWM's
form of the magnifier capture) are dwm.exe's translations of 10240's `0x40000068` and `0x40000063`. They are not
dwmredir's: as any kernel message without a case they reach the client (`ProcessAsyncDwmMessage`,
`ProcessSyncDwmMessage`, with the kernel flag), whose `CMagnifierControl` takes them from the kernel only.

**FlipEx swap chains** (`../../docs/win10-plan.md` §4, "Windowed DX content on 10240"). `0x4F000019`
(`MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE`, 20 bytes: id, `+4` HWND, `+0xC` a handle of this process to the swap chain's
composition surface, or 0) is dwm.exe's translation of 10240's `DxBindSwapChain` (`0x4000003A`, win32kfull
`DwmAsyncDxBindSwapChain` 0x1C0109A14), the same layout: a D3D9Ex FlipEx swap chain's buffers are a composition surface
(win32kbase `CFlipExBuffer`), and win32k names it again to every DWM that starts. Windows 7's `0x4000003F` names an SfmDx
swap chain instead. `CMilWindowManager::DxBindCompositionSurface` hands it to the window's context, which does what 10240's
`CWindowContext::DxBindSwapChain` (0x18000C2BC) does: Windows 7's flip-model steps of `DxBindSwapChain` (the
`FlipModelSurface` flag and DX clip mode 1, so the DX clip follows the window's DX region; `ConnectDxRedirectionResource`:
the window's DX content for udwm, or its node under its parent's), then dwmcore's `WINDOWNODE_SETCOMPOSITIONSURFACE`
(`0x4F44`, `{node, handle}`, 10240's command 85), which closes the handle, and a commit. 0 unbinds. A window it does not
know, or a failure before the command, has the handle closed here. Test: `Port10_DxBindCompositionSurface`.

**Targets on child windows** (D2h; Internet Explorer's page window, `Internet Explorer_Server`). As 10240's dwmredir
does (`CWindowContext::ConnectChild` 0x180009C04 and its family), a child window's node, which holds its targets, hangs
under the node of its visual ancestor: the nearest window above it that is top-level or has a node itself
(`CalcVisualAncestor`). It is Windows 7's DX children (`DxConnectChild`, under the top-level window's node) made general;
ours does it for the windows with targets and leaves the DX children as Windows 7 has them.
- **Place:** after the connected windows below it, counted level by level up to the ancestor (a sibling without a node
  stands for the connected windows below it). 10240 keeps a window's children bottom to top (its `InsertChild`
  0x18000DA80 reversed Windows 7's order), ours top to bottom, so ours counts the siblings after the window where 10240
  counts those before. The index leaves the ancestor's targets out: dwmcore keeps them at the bottom and the top of the
  node's children (`CWindowNode::GetChildIndex`).
- **Offset and size:** `VISUAL_SETOFFSET` with the offset of the window's content from the ancestor's, both read from
  `GetWindowRect` as 10240's `GetChildOffset` (0x18000A158) and Windows 7's `GetDxOffset` read them; the window's
  rectangles, read the same way, go to its node (`WINDOWNODE_SETBOUNDS`), from which dwmcore places the targets.
- **When:** on the target's attach, and wherever Windows 7 validates the DX tree (`DxValidateSubtree`, which 10240 grew
  into its `ValidateSubtree` 0x180009500: after a child's move, link, unlink, style change): connected again when the
  ancestor changed or its node was made anew, placed again each time. A window that leaves the tree lets go
  (`NotifyChildUnlink`, 10240's `UnlinkSubtree`); one whose last target goes lets go and drops its node when it holds
  nothing else (10240's `DestroyDCompositionHwndTarget`); `ReleaseResources` lets go, and lets go of the windows hung
  under the node (10240's).
- **The state** (10240's `CWindowContext` +0x108, +0x1D0, +0x1D8, flag 0x20) is the manager's side table
  (`CMilWindowManager::DCompWindow`), as `CMilWindowContext` keeps Windows 7's layout.
- **udwm's representations** (Flip3D, the minimize animation): udwm draws a window's client area from its GDI bitmap
  when nothing else is in it (`CWindowData::IsSimpleClientArea`), and from the window's tree when it has DX content. Ours
  counts DirectComposition content as such (`HasDXContent`: the window's targets, or windows connected under its node),
  and tells udwm when it changes (`DXContentChange`): on a target's attach and detach for the window, on a connection and
  its end for the ancestor, as Windows 7's `DxConnectChild` tells it of the top-level window's. 10240's `HasDXContent`
  (0x180005DA0) counts no targets: its udwm has neither Flip3D nor that animation.
- **Clones** (peek: udwm clones the window's tree, the client node through `GetClientNodeClone`): as 10240's
  (0x180007D90), the clone holds the clones of the windows connected under the node, bottom to top after the DX
  children, each at its offset (10240's `RefreshChildOffset`), and the node's targets: 10240's dwmredir gives the clone a
  visual whose content draws the target's (`CloneHwndTarget` 0x180016C04, content `CHwndBitmap`); ours leaves that to
  dwmcore, which owns the targets, on the `WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES` the clone gets
  (`CWindowNode::CopyDCompTargets`).
- **Not kept:** a window with flag 0x400 of its composition info stays unconnected in 10240 (guess: meaning). Test:
  `Port10_DCompChildTargets`.

**Windows without a redirection bitmap.** A window with `WS_EX_NOREDIRECTIONBITMAP` (from Windows 8 on: every
DirectComposition window) gets `UpdateSprite` with a surface handle, redirection style 0 and a 0×0 surface (Qd3).
Windows 7's `CreateSurface` would size the window from the surface, to nothing; ours keeps the window's rectangles
(`UpdateSprite`'s) and ensures its node, which holds its targets. Hosted mode gives no window a surface handle, and is
left as it was.

### OpenDWM's Flip3D policy property (not in the original)

Windows 8 and later have no Flip3D policy attribute, so our dwmapi keeps `DWMWA_FLIP3D_POLICY` in a property of the
window on every build, integer atom `0x4F01` (`c_atomFlip3DPolicy`), and sends OpenDWM 1.2's user datagram
`0x4F00001A` (`MILCMD_OPENDWM_FLIP3DPOLICYCHANGE`, 12 bytes after the user header: id, `+4` HWND). The message carries
no policy, so any process may send it: `CMilWindowManager::Flip3DPolicyChange` has the window's context read the
property again (`RefreshFlip3DPolicyProperty`), and a window without a context reads it when it gets one
(`NotifyCreateWindow`), which is also how a policy outlives a DWM restart. The property comes before win32k's
attribute 8 unless it is the default (`GetFlip3DWindowPolicy`); the client hears `Flip3DWindowPolicyChange` when the
merged policy changes. On later builds the composition info's `+8` is the accent policy, not a Flip3D policy
(`Os::GetWindowCompositionInfoWin7`). Design and remaining differences: `../../docs/flip3d-policy-10240.md` §8. Test:
`Protocol_12_Flip3DPolicy`.

### The user's settings keys (not in the original)

Exports 15 `DwmRedirectionManagerOpenUserKey` and 16 `DwmRedirectionManagerSetUserKeys` (`src/platform/UserKeys.h`,
plain C names; `../docs/win10-plan.md` §6). After Windows 7 the DWM runs as `DWM-n` and winlogon hands it the signed-in
user's `Software\Microsoft\Windows\DWM` and policy keys as handles. dwm.exe gives them to dwmredir, which owns them
and hands each reader (dwm.exe, udwm, `DwmRegGetPreferenceDword` here) a duplicate. Nobody sets a key on Windows 7,
where every read stays `HKEY_CURRENT_USER`'s. dwm.exe and udwm import the two exports. Test: `Port10_UserKeys`.

## 5. Identity, lifecycle and the event grammar

**A context.** `CMilWindowContext` is 456 bytes, with `IDwmWindow` at `+0` and `CMILRefCountBase` at `+8` (count `+0x10`). Identity is the pair at `+0xB8` HWND, `+0xC0` HSPRITE. Two tables on the manager (`+0x30` HWND, `+0x78` HSPRITE), each entry holding a reference.

| Made by | Result |
|---|---|
| `NotifyChildCreate` | `CreateWin32`, HWND table, flag `0x40000`. A null parent sets `0x8000` and hangs it under the root context: that is **the desktop window**, not top-levels. Two on a tape |
| `CreateSprite` with an HWND | Finds the window (must exist), adds the sprite handle and the HSPRITE table entry |
| `CreateSprite` with no HWND | New context held only by the HSPRITE table. In the code. **None on the tapes:** all 207 sprites had an HWND |

The flags at `+0x18` are named in `CMilWindowContext.md`.

**The grammar** (the rules the removed `SequenceGen` followed; `tests/Events.h` sends single events). R = read from win32k. T = holds on all tapes.

| # | Rule | Evidence |
|---|---|---|
| 1 | Bring-up, in order: `ChildCreate` and `ChildRectChange` for each window **in handle-table order**, then, per desktop root, `ChildLink` and `OwnerChange` for each child; then `GreDwmStartup`, which sends `CreateSprite`, `UpdateSprite` and so on | R `zzzDwmStartRedirection`, T |
| 2 | So a window's create can come before its parent's: 70 of 2,524. The parent HWND in `ChildCreate` must not be looked up | R, T |
| 3 | `ChildLink` only names known windows: 2,704 of 2,704, both ends | T. By rule 1 at bring-up, by `xxxCreateWindowEx` at run time (create, then `LinkWindow`) |
| 4 | Run-time create: `ChildCreate`; `LinkWindow`; `ChildStyleChange`, `ChildRectChange`, `OwnerChange` | R `xxxCreateWindowEx` |
| 5 | `CreateSprite`'s HWND is always known: 207 of 207 | T |
| 6 | `CreateSprite` may be followed by `ZorderSprite`, in `GreCreateSpriteInternal`, when it has a neighbour. Then in practice 190 of 207 go straight to z-order | R, T |
| 7 | **A sprite dies before its window:** `DestroySprite` then `ChildDestroy`, 36 of 36. 131 windows died with no sprite. Answers `../udwm/docs/udwm.md` §17 | T, and R (layer 9): `xxxFreeWindow` runs `UnsetLayeredWindow` (`GreDeleteSprite`) and `UnsetRedirectedWindow` first and sends `DwmAsyncChildDestroy` near its end, on the same thread. dwmredir's code does not depend on it (rule 9) |
| 8 | Stop: `zzzDecomposeDesktop`; `GreDwmShutdown`; `ChildUnlink` for each; `ChildDestroy` for each. **At stop, sprites not destroyed by message are destroyed by `DeInitDwm`:** only 36 of 207 sprites had a `DestroySprite` | R `xxxDwmStopRedirection`, T |
| 9 | USER messages are sent under the user lock, sprite messages under `ghsemDwmState`. They share only the port's queue, so their order across the two streams is whatever the locks gave. Treat the relative order of a window's USER and GRE events as loose, apart from rules 5 and 7 | R |
| 10 | Handles and heap addresses come back: an HWND can be created again after its destroy. The same `IDwmWindow*` can mean another window later | T |
| 11 | A window gets `OwnerChange` after every `ChildLink` at bring-up | R, T (2,671 to 2,704) |
| 12 | A message about an unknown HWND is normal after failure and in races. `LookupContext` then fails `0x80070006` and the handler stops | Code |

`tools/tapedump.py <tape> order` computes these counts, and `grammar` lists per-handle transitions (72 kinds, the same set on both GDI tapes).

**Client notifications** are not one-to-one with messages. Most of the 2,500 windows produce `ReparentingFromDesktop`, `OwnerChange`, `StyleChange` and `DestroyWindow`. On one tape: 9,707 `UpdateScene`, 1,799 `OwnerChange`, 1,419 `StyleChange`, 1,311 `ReparentingFromDesktop`, 894 `DestroyWindow`, 721 `ClientMarginsChange`, 467 `MoveSize`, 230 `ZOrder`, 159 `CreateSprite`, 98 `DestroySprite`. The client is never told `CreateWindow` for most windows: there is no such call on the tapes at all.

## 6. Resource ownership

Each MIL handle of a context lives on dwmredir's own channel. udwm gets its own handle through `MilResource_DuplicateHandle` in a getter, followed by a commit.

| Offset | Handle | Created by | Released by |
|---|---|---|---|
| `+0xFC` | Window node (`CWindowNode`) | `EnsureWindowRootNode`, `WindowNode_Create(sprite, hwnd, cross-machine)` | `ReleaseResources`, after `DetachWindowNode` |
| `+0x8C` | GDI sprite bitmap | `CreateSurface` | Replaced in `CreateSurface`; `ResetSpriteObjects`; `ReleaseResources` |
| `+0x90` | Current DX image: flip chain, or blt redirection surface | `DxRecreateSurface`, `DxResizeMove` | `ReleaseResources`, replacement |
| `+0x94` | Flip-model surface | `DxBindSwapChain` | Replaced by the next bind; `ReleaseResources` |
| `+0xB0` | Logical surface image | `BindLogicalSurface` | `UnBindLogicalSurface`, `ReleaseResources` |
| `+0xE8` | Sprite clip geometry | `RefreshSpriteClip` | `ResetSpriteObjects`, `ReleaseResources` |
| `+0xEC` | DX clip geometry | `DxCreateClip` | `ReleaseResources` |
| `+0xF0` | A DX child's translate transform | `RefreshTransform` | The next `RefreshTransform`; `ReleaseResources` |
| `+0x100` | Second visual or geometry `(guess)` | | `ReleaseResources` |
| `+0x140` | Last DX image shown, kept while a newer one fills | `UpdateSharedSurface` | The next one; `ReleaseResources` |
| `+0x164`, `+0x168` | **Outstanding shared surface** and the **thread** that asked (not the pid) | `InternalGetSharedSurfaceHandle` (AddRef) | `ReleaseOutstandingSharedSurface` |
| `+0x188` | An `HRGN`, not a MIL handle | | `ReleaseResources`, `DeleteObject` |
| `+0x1B8` | `CDxSharedHandleManager*`, holding two more references | `EnsureSharedHandleManager` | `DestroySharedHandleManager` |

`ReleaseResources` order: `DxDisconnectChild` if it is a DX child; each DX child off the node; detach and release the node; `+0xB0`, `+0x94`, `+0x8C`, `+0x90`, `+0x140`; the outstanding surface; the region; `+0x100`, `+0xE8`, `+0xEC`, `+0xF0`; the manager; `PlayingVideo(false)` if `+0x1C0`; commit. **It returns at the first failure, leaking the rest,** and a transport gone (`UCEERR_TRANSPORTUNAVAILABLE`) counts as success.

Other layout: `+0x20` parent, `+0x28` children (`DynArray`, count `+0x40`), `+0x48` window RECT, `+0x58` client RECT, `+0x68` content margins and `+0x78` border thickness, `+0x7C`, `+0x80`, `+0x84`, `+0x88` styles, `+0xA0` sprite flags, `+0xA4` cached attributes, `+0xC8` `HLSURF`, `+0xD0` redirection style, `+0xD4` surface size, `+0xE0` the manager, `+0x108` top-level host of a DX child, `+0x110` DX children (`DynArray`, count `+0x128`), `+0x190` `GetWindowCompositionInfo`'s 24 bytes, `+0x1A8` client data, `+0x1B0` present parameters (40 bytes, heap), `+0x1C0` playing-video flag, `+0x1C1` recreate-manager flag.

## 7. Content paths

| Path | Trigger | MIL resource | Client API | On the VM |
|---|---|---|---|---|
| GDI sprite | `UpdateSprite` | `GdiSpriteBitmap` (`CMilGdiSpriteBitmap`, ops 87, 89) | Any GDI window | Yes |
| Shared surface ring | `0x80000001`, `0x80000003` | `FlipChain` (`CFlipChain`, ops 92 to 99) | Windowed D3D present through `dwmapi` | Yes: 330 and 326 on the DX tape |
| Blt redirection | `0x80000004` with flag `0x20` | The window's DX image, through the ring's `UpdateRedirBltSurfaceValid` (`WindowNode_NotifyDxImmediateUpdate`, op 64) | The magnifier control (`WC_MAGNIFIER`), whose window first gets a shared surface | Yes: 813 on `dx8.tape`, from three magnifiers |
| Flip model | `0x4000003F` | `DxFlipModelSurface` (op 100) | D3D9Ex FlipEx, through win32k's `GreSfmDxBindSwapChain` | Yes. Also on GDI tapes, twice per start |
| Logical surface | `0x40000043`..`45` | `DxRedirectedSurface`, through `WindowNode_SetLogicalSurfaceImage` | `NtUserSfmGetLogicalSurfaceBinding` (`GreSfmGetLogicalSurfaceBinding`), from a user-mode caller not found | Not reached: no client of layer 8's sessions calls it (D3D9, D3D9Ex flip ex and discard, D3D10.1, D3D11, GDI-compatible DXGI with `GetDC`, magnifiers, `dwmscene`) |

**Timing and present parameters (layer 8)** ride on the ring: a window's `DwmGetCompositionTimingInfo` makes a ring (and a DX image) if
there is none, reads the flip chain's own timing row through a reader the flip chain hands back once, and adds the ring's counters and the
client's frames in flight (`CDxSharedHandleManager.md`). Queued present parameters are stored on the window, given to its flip chain (which
may answer that the ring must be made again), and make the DX clip polled. `ForceVistaBlt` is part of every window timing query: it sets
present flag 1 on the top-level window's logical surface through gdi32.

**Names mislead.** dwmredir's and dwmcore's "flip chain" is the shared ring of Windows 7 blit-model redirection, and has nothing to do with the flip model.

**GDI: dwmredir sets up, then steps aside.** `UpdateSprite` carries the `HLSURF` and creates a `GdiSpriteBitmap` naming it. Then `bSpDwmNotifyDirty` in win32k decides:

```c
if (gProtocolType || (lsurf->flags & 0x40))  DwmAsyncDirtySprite(port, ...);       // remote, or write-to-screen
else                                         GreAddLogicalSurfaceToDirtyQueue(...); // the console: straight to dwmcore
```

So `0x40000004` never appears on console tapes, and `DirtySprite`, with its marshal-type branches, serves only remote sessions and the **write-to-screen** sprites (kernel flag `0x40`, context flag `+0xA0 & 0x20`, used for drawing that must reach the screen in step, `(guess)`: the drag rectangle and `DwmSyncFlushAndWaitForBatch`'s callers). This reduces what layer 6 must prove by a lot: nothing dwmredir does on the console touches a GDI update.

**A window changes path.** The order of content sources is dwmcore's (`../dwmcore/docs/dwmcore.md` §8). `RefreshNodeProperties` re-points the node: the sprite image, `+0x90` or the previous one (`+0x140`) when flag `0x20000` is set, the DX clip, the logical surface, alpha margins, the sprite clip, then opcode 55 with source modifications. It is the reconciliation point: about 15 call sites in `CMilWindowContext`.

**Pixel format.** `ChooseSurfacePixelFormat`: `B8G8R8A8_UNORM` if the blend's `AlphaFormat` (`+0xAB`) is `AC_SRC_ALPHA`, or blur behind (`+0x180`) is set, or bit 0 of the cached attributes (colour key) is **clear**; else `B8G8R8X8_UNORM`.

**`GetWindowVisibleRegion` polls win32k** for DX clips: it checks `IsWindow`, `IsWindowInDestroy` and `GhostWindowFromHungWindow` on the top-level ancestor before `DwmGetDxRgn(hwnd, 32, &hrgn)`, or `GetDC` and `GetRandomRgn`.

## 8. Cadence

**The three clocks** are in `plan.md`. The bridges:

**Flush.** `AsyncFlush(pid, IPortMessage*)`: `SetMessageReplyAsync`, `AddElement` (48-byte `AsyncFlushResponse`, id from the queue's counter at `+0x58`, deadline now + 20,000 ms, in an RTL table and a doubly linked list), `Transport_AsyncFlush` (opcode 4, with the sender's pid as the token), commit. On any failure it completes at once with the error. The compositor echoes `MIL_MESSAGE` type 13. The wait loop calls `AsyncFlushQueue::Tick`, and `WaitForNextMessage`'s timeout is the time to the next deadline. A timeout replies; `Flush` at shutdown replies. Each held `IPortMessage` gets exactly one reply: the reply is `DataLength` 8, `TotalLength` 48, HRESULT at `+0x2C`.

**Write-to-screen.** `QueuePendingWriteToScreenUpdate` sends opcode 4 with token 0 and the next id from **the flush queue's counter**, so the two kinds of id never collide, and queues the id in `+0x200`. Type 13 messages first look in this queue: a match removes the id, and otherwise the message is for `AsyncFlushQueue`. `WaitForPendingWriteToScreenUpdates`, called first by any non-write-to-screen `UpdateSprite` or `DirtySprite`, clears the queue and does `MilComposition_SyncFlush`.

**The wait.** `WaitForMultipleObjects`: with a channel, drain with `PeekNextMessage` when the wait said a message is ready, and otherwise `Tick` and `WaitForNextMessage`. With no channel, plain `WaitForMultipleObjects(INFINITE)`. Index `n` means the channel; `WAIT_TIMEOUT` loops. Details in `CMilWindowManager.md`.

**The back channel.** `ProcessBackChannelMessage` under the lock, by `MIL_MESSAGE` type:

| Type | Goes to |
|---|---|
| 4, 6, 7, 12, 14, 15 | The callback from `Initialize`, if any |
| 5 | `ProcessDeviceStateChange(+0x0C)`, then the client's `ProcessBackChannelMessage` |
| 8 | The client's `ProcessBackChannelMessage` |
| 13 | Write-to-screen or flush, above |
| Any other | Dropped |

**Device state** (`+0x198`, starts 1): to 0: `ApplyMmTask` if enabled, `SetTuningScheme` if a scheme is active, `ProcessSharedSurfaceValidations` over all windows. To 1: `SetSharedSurfacesWithDxContentToInvalid`. To 2: `RevertMmTask`, `SetTuningScheme`. Unlike the rest, these changes come from the compositor.

**MMCSS.** Task `Window Manager` through delay-loaded AVRT, reported to the compositor by opcode 6. **Tuning:** opcode 8, by message `0x40000038` and by `PlayingVideo` when the count goes 0 to 1, with the device up, or to 0, in any state.

**Shared surface ring.** `CDxSharedHandleManager` (one per window with DX, `CDxSharedHandleManager.md`) and dwmcore's `CFlipChain` publish to
each other through two MROW rows, so neither waits for the other: `SharedBufferDataDwm` from here (the update count, the buffer to show,
the buffer to write next, the last token), read by the flip chain; `SharedBufferDataFlipChain` from there (buffer count, retire index,
pending and completed tokens, frame times, device-lost and wrong-monitor flags, and the shared handles per adapter and monitor), read here.
One exchange:

1. `0x80000001` from the client's D3D runtime, through dwmapi. The window must be linked and not the desktop, the device up (state 0) and
   the channel local; otherwise `0x80263001`, and the window is marked to repaint when the device comes back.
2. `DxResizeMove`: a flip chain of the window's size and format (`B8G8R8A8` for a top-level window with glass, else `B8G8R8X8`), made again
   when either changed. A new flip chain means a new ring.
3. `GetSharedHandle`: read the flip chain's row. A buffer is free when the retire index is ahead of the next write
   (`(n + retire - next) % n`), or for a single buffer when nothing is pending and the last update is complete. Refusals: `0x88980095`
   "try again", counted per update count; after 60 of one count the ring stops waiting. No handle yet for that adapter and monitor: the flip
   chain is asked to make one, and the client tries again.
4. The handle, its format and the update count go back to the client; the window keeps the image as outstanding, with a reference, for that
   thread only.
5. `0x80000003` with the same update count and a dirty rectangle: `WindowNode_NotifyDxUpdate` (opcode 49) tells the node; the ring's
   indices move on (`iRead` = the buffer just written, `iNextWrite` + 1), the row is published, and the outstanding image becomes the one
   shown while the next fills. Any other update gives the surface back unused.

Only the low 32 bits of the update count move. When they wrap, the next share starts a reset: up to 60 refusals while the flip chain
catches up, then `FlushDxUpdates`, `ResetSourceFrameCounters` and a sync flush. `UpdateFramesInFlight` keeps `{token, duration}` for
`GetCompositionTimingInfo`, only with more than one buffer.

**Rows through a channel.** `InitializeSharedHandleDataObjects` (opcode 93) carries four pointers: the reader of this side's row, which the
flip chain takes over; `&m_dwmData`, which dwmcore fills with its counters during the flush; where to put its own reader; and where to put
its result. `GetCompositionTimingInfo` gets a reader back from `MilChannel_SendSyncCommand` (layer 8). That is why a DX tape needs rows
translated to replay (section 13).

**Timing.** `GetCompositionTimingInfo(0)`, global: the feedback reader's row. With an HWND: the window's, from its ring, plus `+284`.. ring counters, and frames pending added at `+236`, by rate or by summing frames in flight.

## 9. Contracts

| Layout | Size | Status |
|---|---|---|
| Port header | `0x28`, `DataLength` `+0`, `TotalLength` `+2`, `Type` `+4`, pid `+8`, tid `+0x10`, `MessageId` `+0x18` | Done. `../dwm/src/LpcTypes.h` |
| `REMOTE_PORT_VIEW` | `0x18`: `Length`, `ViewSize` `+8`, `ViewBase` `+0x10` | Done |
| `IPortMessage` | 5 slots: `AddRef`, `Release`, `GetPortMessage`, `ReplyToRequest`, `SetMessageReplyAsync` | Done |
| `IDwmWindow` | 40 slots, then OpenDWM's `IsCloaked` at `+0x140` and `GetAccentPolicy` at `+0x148` | Done: `export/vtables.txt`, `../udwm/src/dwmredir.h` |
| `IDwmRedirectionClient` | 35 slots, then OpenDWM's `CloakChange` at `+0x118`, `RegisterSharedThumbnailVisual` at `+0x120`, `RegisterSharedVirtualDesktopVisual` at `+0x128` and `AccentPolicyChange` at `+0x130` | Done. **dwmredir SP1's dummy has 35, and udwm's header the same**, with `ParametrizedRenderingChange` at `+0x110` |

**OpenDWM's slots (PORT10).** Windows 10 keeps windows that are shown but cloaked; 10240's interfaces carry the state
apart from the visibility (dwmredir `CWindowContext::IsCloaked` `0x1800062C0`, udwm `CWindowList::CloakChange`
`0x18002AA20`, in their own layouts), and so do ours, with one slot each after all of Windows 7's, which keep their
places. They were placed so that each module stayed a drop-in for Windows 7's, which is no longer a goal (2026-11-14:
our modules only work with our modules); the placement stays. This dwmredir calls `CloakChange` only for a cloak message
(`c_uOpenDwmAttributeCloaked`, which only dwm.exe's translator makes), and OpenDWM's udwm calls `IsCloaked` only off
Windows 7. `IsVisible` does not fold the cloak in (as 10240's `0x1800061A0`); it still folds a window of a desktop that
is not shown. `CMilWindowContext.md` (`SetCloaked`), `../udwm/docs/CWindowList.md` (`CloakChange`). Checked on the
Windows 7 VM with the three mixes at the time: all ours, our udwm with Windows 7's dwmredir, Windows 7's udwm with ours.
`RegisterSharedThumbnailVisual` (D5a, 10240 udwm `CWindowList::RegisterSharedThumbnailVisual` 0x18002BF40, which takes
the visual on dwmredir's channel; ours takes the kernel's handle) is called only for `0x4F000013`, which Windows 7 never
sends; `RegisterSharedVirtualDesktopVisual` (D5b, 10240 udwm 0x180079460) only for `0x4F000015`, the same.
`GetAccentPolicy` (10240 dwmredir `CWindowContext::GetAccentPolicy` 0x18000EBB0) and `AccentPolicyChange` (10240 udwm
`CWindowList::AccentPolicyChange` 0x18002B1D0) carry a window's accent policy (`ACCENT_POLICY`, 16 bytes, in both copies
of `dwmredir.h`; `../../docs/accent-plan.md` §5 decision 4); dwmredir calls `AccentPolicyChange` only for
`c_uOpenDwmAttributeAccentPolicy`, which Windows 7 never sends. `CMilWindowContext.md` ("accent policies").
| `IDwmRedirectionManager` | 2 slots | Done |
| `MIL_MESSAGE` | 60 bytes | Routing done |
| `SharedBufferDataDwm` | 24 | Done, section 8 |
| `SharedBufferDataFlipChain` | Header `0x60`, entries 88 | `../dwmcore/src/SharedBufferDataFlipChain.h` |
| `_DWM_TIMING_INFO_EX` | 316 | `../dwmcore/docs/_DWM_TIMING_INFO_EX.md` |
| `MIL_TRANSPORT_PARAMETERS` | 32 | Done. `src/milcore.h`, section 2 |
| `CompositionInfo` | | `+0x00`, `+0x08` written here, `+0x18` the session event, read by `DwmInitializeTransport` |
| The message payloads | Section 4 | Done as far as layer 4 forwards them: `src/RedirectionCommands.h`. Each field's offset and width is proved by `Diff4_GatewayExhaustive` |
| `_DWMREDIR_SPRITEFLAGS` | | Bits from win32k's mix in `GreCreateSpriteInternal` for layer 5. Bits `0x08`, `0x10`, `0x20`, `0x80` used here. OpenDWM's own: `0x40000000`, `0x80000000` (section 4, "synchronized resizes") |
| `tagMINIWINDOWINFO` | 44: two RECTs, then styles at `+32`, `+36`, `+40` foreground | Done |
| `_SpriteCachedAttributes` | 12: flags, blend (alpha at `+6`), colour key | Layer 6 |
| `GetWindowCompositionInfo` output | 24 at `+0x190` | `WINDOW_COMPOSITION_INFO`, `CMilWindowContext.md` |
| `MILCMD_*` handled here | Sizes in section 4 | Field layouts come with each handler |

Private imports: `DwmGetDxRgn(hwnd, flags, HRGN*)` user32 #1553, `DwmHLSurfGetDirtyRgn(hlsurf, token, HRGN*, HRGN*, int*)` gdi32 #1007, `DwmHLsurfSetPresentFlags` gdi32 #1001, `GetWindowCompositionAttribute(hwnd, { attribute, pData, cb }*)`: the data is **behind the pointer**, `GetWindowRgnEx(hwnd, rgn, flag)`.

## 10. ETW

Provider `Microsoft-Windows-Dwm-Redir`, `{57E0B31D-DE8C-4181-BCD1-F70E880B49FC}`. All nine events: version 0, channel 16, level 4, opcode 0, keyword `0x8000000000000001`; the task number equals the id.

| Id | Event | Writer |
|---|---|---|
| 1 | `RedirGetSharedHandle` | `Template_qqqqqp` |
| 2 | `RedirUpdateSharedSurface` | `Template_qqqqqp` |
| 3 | `RedirAsyncFlush` | `Template_qq`: flush id and a state, 0 to 3 |
| 4 | `RedirDxResize` | `Template_pqqpqqp` |
| 5 | `RedirGetCompositionTimingInfo` | `Template_xn` |
| 6 | `RedirModifyFrameDuration` | `Template_qqqqq` |
| 7 | `RedirDwmUpdate` | `Template_pqq`: HWND, port `MessageId`, id |
| 8 | `RedirSetLivePreviewExcludeHwnd` | `Template_pt` |
| 9 | `RedirProcessLogicalSurface_GotLogicalSurface` | `Template_xxx` |

Keywords are tested as `(enabled & 0x8000000000000001) != 0`, `(all & mask) == all`, with level 4 or unset. This is why it is a thin oracle: it gives some messages, and tapes give all. `EtwEnabled` in `src/Etw.h` is this guard, inlined at each site. Every EVENT_DATA_DESCRIPTOR's reserved field is 0, and `Diff_EtwWriters` compares each payload byte.

## 11. Known bugs

Every item is settled: fixed (2, 10, 11, 13, 14, 15) or kept (the rest), with the reason. Items 4, 8, 9 and 12 are confirmed and kept, 10 and 11 were kept until 2026-12-24, 1 confirmed and kept in layer 7, 2 fixed and 3 settled in layer 8, 5 settled by reading in layer 7, and layer 9 settled the last three open ones, 6, 7 and 8. A fix is made where the original takes `dwm.exe` down or corrupts its heap, or shows the user something wrong (15); everything else keeps the original's behaviour. Each fix is marked `// BUG FIX` in `/src`. Until 2026-12-09 the host tests compared ours with the original and showed it going down where ours went on; those comparisons are gone (`../../CLAUDE.md`, "Internals are not pinned"), and the test names below are what showed it then.

1. **Confirmed, kept: `InternalGetSharedSurfaceHandle` ignores a failed `AddRefResource`** (`0x7FF7198A9CC`). The client gets the surface, but
   nothing is recorded as outstanding, so its `0x80000003` finds nothing to update: one frame is lost and the next share works. The
   reference was not taken, so nothing leaks. `AddRefResource` fails only with a broken channel. `Seq7_*` compare it.
2. **Confirmed, fixed: a window's timing indexes frames it never recorded.** `CDxSharedHandleManager::GetCompositionTimingInfo`
   (`0x7FF71993C24`) counts the client's frames in flight as `tokenLast - pendingToken` (low halves) and, with present parameters that use
   no source rate, sums the durations of that many frames from the newest, indexing `count - i - 1` as an unsigned number with no check.
   Whenever fewer frames are recorded than tokens are in flight, the index wraps and the read lands about 64 GB past the array: an access
   violation in `dwm.exe`. That happens when the client's tokens skip (the blt model takes the client's own token), when the ring had one
   buffer while frames went by (frames are recorded only with more than one, and present parameters then raise the count), and when
   `UpdateFramesInFlight` cannot grow. Any process can send the messages for any window. The host tests show the original going down
   (`Seq8_Bug2TimingPastTheFrames` through the gateway, `Seq8_RingTiming` on the class, and the random histories); the VM sessions, whose
   clients present consecutive tokens, did not. The fix sums only the frames there are: `// BUG FIX` in the ring. The answer differs from
   the original's only where the original crashes. Every other effect is the same, and the tests compare those runs up to the original's
   crash (`KnownCrash` in the tests).
3. **Settled, kept: the division in the same function** by a value from `rateSource`, which nothing checks for zero. It is a single-precision
   `divss` with exceptions masked, so a zero gives infinity or NaN, `cvttss2si` gives `0x8000000000000000`, and the low half added is 0. No
   fault. The products wrap at 32 bits. `Seq8_RingTiming` runs zeros and overflows against the original.
4. **Confirmed, kept: `DwmInitializeTransport` leaves work behind on failure.** The cleanup runs only if `MilTransport_Create` failed yet returned a connection. Any other failure leaves the partition manager up, and from the connection manager's step on that one too. `dwm.exe` calls `DwmShutdownTransport` only when `hConnection` is set, which it is not then, so nothing undoes them, and the next `StartTransport` initialises over them. dwmcore counts references on its partition manager, so the count stays one too high and the engine is not torn down at the next stop. It takes a failed bring-up followed by a retry in one process, and the failure itself is reported correctly. A fix would change the sequence of dwmcore calls on a path `dwm.exe` handles, for no visible gain, so the behaviour is kept, and `Diff4_TransportLifetime` pins it.
5. **Settled by reading, kept: `GetClientNodeClone` from a second thread.** It cannot tear a command: dwmcore's `CMilChannel` holds its send
   lock from `BeginCommand` to `EndCommand`, and around commits and handle operations (`../dwmcore/src/CMilChannel.cpp`). What remains is
   that it runs without dwmredir's lock while the port thread may be handling a message: the clone points the context's `m_hNode` at the
   clone and swaps `m_hSpriteClip` for a while, so a message for the same window in that moment would address the clone; and its commit can
   split a batch the port thread has half written. It needs a message for that window during flip 3D or peek's clone. A fix would take the
   manager's lock in a getter, which section 3 says adds a lock-order inversion with `s_csDwmInstance`. Tapes replay on one thread, so no test
   here can show it.
6. **Settled, kept: `LookupContext` splays without the lock.** `RtlLookupElementGenericTable` rearranges the tree, so a lookup is a write, and `LookupWindow` and `LookupSprite` take no lock. It would race only with a caller off the port thread. Layer 9 read every caller in udwm, the only client: `CWindowList::GetSyncedWindowDataByHwnd` (from the message handlers, `GetWindowBounds`, `ShowHide`, `GDISurfaceChange`, `ImmediateDestroySprite`, `ShellWindowChange` and the attribute getters), `CMagnifier::OnModifyWindowFilterList` and `CMagnifierControl::FindWindowByHandle` (magnifier messages). All run on the port thread, inside a dwmredir callback or a message udwm handles. udwm's event thread (flip 3D, animation ticks, `UpdateSceneImpl`) reaches none of them; its one call into dwmredir is `GetClientNodeClone` (item 5), which does not look up. Taking the lock in the lookups would add the lock-order inversion of section 3. Kept.
7. **Settled, kept: `ReleaseResources` stops at the first failure,** leaking the rest of the window's handles (section 6). The releases fail only with a broken channel, and dwmcore then drops the channel with all its handles, so nothing outlives it. Going on would change the handle stream of every failure-injected teardown, which `Seq5_*` to `Seq8_*` compare. Kept.
8. **Settled, kept: the blur region is read twice from memory the sender shares.** `CWin32Redirection::NotifyBlurBehindWindowRequest` checks `nCount` against the view, and `CMilWindowManager::NotifyBlurBehindWindowRequest` reads it again and passes `16 * (nCount + 2)` to `ExtCreateRegion`. A sender raising it in between does not make `dwm.exe` read past the view in user mode: gdi32 hands the buffer to `NtGdiExtCreateRegion` (win32k `0xFFFFF97FFF20B310`), which copies it under its own exception handler, so the copy fails and the call returns NULL. Shown on the host and on the Windows 7 VM with a region whose count runs past a committed page: NULL, no fault (layer 9, `tools/vmprobe/extrgn.cpp`). The effect is a failed blur request with `0x88980003` (line 1285) for the sender's own window, which it could have had by sending a bad region. Kept.
9. **Settled, kept: `SetClientRenderTarget` uses `m_pChannel` without `GetChannel`,** so before the own channel exists it duplicates onto null. Bring-up calls `LockMemoryAllocations` first on the tapes, which makes the channel. Checked in layer 6: on all three tapes `LockMemoryAllocations` comes first, and our build replays them, so the order holds on the real stack. Kept.
10. **Fixed 2026-12-24: two commits retry for ever.** `UpdateSurfaceOffsets` (`0x7FF7198F60A`) and `DestroySharedHandleManager` jump back to the commit after a failure, with no count. A channel whose commit fails for good, a broken one, spins the port thread, and it logs each time round. Ours commits once. The commit's result still replaces any earlier failure of the function.
11. **Fixed 2026-12-24: a window's `ChildCreate` for an HWND still in the table is lost.** `RtlInsertElementGenericTable` returns the existing element, which counts as success, so the new context gets a reference that nothing holds, and the old context stays. It takes a failed `ChildDestroy` (a client failure), then that handle coming back. Seen only in failure injection. Ours puts the new context in the old one's place, in the sprite table too.
12. **New, kept: `GetClientNodeClone` drops its hold on a window's sprite clip.** For a window with a sprite clip, the real node gets a new empty clip, the clone gets the old one, and `m_hSpriteClip` ends as the empty one (`CMilWindowContext.md`, "Channel getters"). Hiding the window while its clone shows looks deliberate `(guess)`. But nothing here releases the old clip's handle afterwards, so each clone of a window with a clip leaves one handle on dwmredir's channel until the channel goes, and the window stays clipped to nothing until the next `RefreshSpriteClip` (a size change, a region change, a recreate). Flip 3D and peek call it a few times per use (8 calls on one tape), so the growth is small. A fix would change the handle stream of flip 3D, which udwm and dwmcore see. Kept, and `Seq6_*` compare it.
13. **New, fixed: a failed `CDxSharedHandleManager::Destroy` leaves the window holding a freed ring.** `Destroy` (`0x7FF71989D20`) releases its
    flip chain and node, then frees itself whatever they returned, and returns the second release's result. `DestroySharedHandleManager`
    keeps `+0x1B8` when that result is a failure, so the window's next `ReleaseResources` or `EnsureSharedHandleManager` destroys freed
    memory again: a use after free and a double free in `dwm.exe`, which the host test of the original ends with `0xC0000374`. It takes the
    node's release to fail, which needs a broken channel. The fix clears the pointer in every case, and keeps the rest (the check, the result,
    the recreate flag left set). `// BUG FIX` in `CMilWindowContext::DestroySharedHandleManager`; `Seq7_Bug13DestroyFailureKeepsPointer` shows
    the original holding the freed pointer and ours not, with every other effect the same. The random failure injection does not fail that one
    release, as the original cannot survive it.
14. **New, fixed: a blt update for a window without a ring reads through a null pointer.** `CMilWindowContext::UpdateRedirBltSurface`
    (`0x7FF719929F4`) calls the ring's `UpdateRedirBltSurfaceValid` whenever the dirty rectangle, clipped to the window as it was at the
    last share, is not empty, without checking `+0x1B8`. A rectangle that is not empty means a share happened, which made a ring; but a later
    `EnsureSharedHandleManager` that destroys it for a recreation and then fails in `Create` (an allocation, or a broken channel) leaves
    none, and the next blt update takes an access violation in `dwm.exe`. The fix skips the ring then and still commits and notifies:
    `// BUG FIX` in `UpdateRedirBltSurface`. `Seq8_Bug14BltWithoutRing` shows the original going down where ours goes on, with the same
    trace up to there.
15. **New, fixed (2026-12-09): blur behind turned on after a window is shown left udwm's copy of its surface stale.**
    `WinUpdateBlurBehindWindowRequest` changes the pixel format (`RecreateSurface(false)`, whose `SetGDISpriteImage` is forced and
    tells the client nothing) or the alpha rule alone (`RefreshNodeProperties`) without telling udwm, which reads the bitmap and the
    alpha rule (`GetSourceModifications`) only in `GDISurfaceChange`. The window itself shows right, from its node. What draws udwm's
    copy did not: Flip3D's client brush (`CWindowData::CreateOrUpdateGDIClientAreaBrush`) and the window's snapshots. Seen on the
    10240 VM (accent-plan step 5): a black client that turns blur behind on after `Show` was opaque black in Flip3D, where a window
    that had it from the start, or was resized since (a new surface tells the client), showed its transparent pixels. The fix tells
    the client `GDISurfaceChange` after either change, for a context with a sprite and a bitmap, as OpenDWM's accent path
    (`UpdatePixelFormatAndIgnoreAlpha`) does: `// BUG FIX` in `WinUpdateBlurBehindWindowRequest`. `Item15_BlurBehindReachesTheClient`
    (`tests/BlurBehind.inc`) checks both changes and that a region alone tells nothing more.
16. **New, fixed (2026-12-24, build 217): a window that disables its glass frame as it opens could keep a white, unpainted frame.**
    uxtheme asks win32k while the window is created whether the DWM draws the frame, and changes its mind only on
    `WM_DWMNCRENDERINGCHANGED`. win32k applies `DWMWA_NCRENDERING_POLICY` at once but tells the DWM later, so the policy can be ahead
    of `ChildCreate` or `ChildLink`: `NotifyCreateWindow` then stores the new policy already, or `NotifyChildLink` reads the new
    state, `SetNcRenderingPolicy` finds nothing changed, and the window is told nothing. Ours tells a window with a frame that the
    DWM does not draw it, if it was never told anything (`NcRenderingTold`), and only once, as a program may set the policy again on
    that message. Measured with a program opening 8 such windows a round, before and after: Windows 7, build 216 31 of 432
    white, 217 0 of 448 (the policy was ahead 26 times); 19041, 2 of 416 and 0 of 448. Microsoft's DWM on Windows 7 has it too (4 of 14
    rounds). `Item16_NcPolicyOvertakesTheCreation` (`tests/NcRenderingPolicy.inc`).

17. **New, fixed (2026-12-25): a raised window stayed below others, Firefox mostly, while clicks reached it.** Since Windows 8 child
    windows can have sprites, and win32k's `ZorderSprite` names the next sprite below, which can be a layered child of a window that
    has no sprite itself: Firefox's compositor window (`MozillaCompositorWindowClass`) in a hidden popup owned by its main window.
    win32k moves a window's child sprites only with a window that has a sprite (19041 win32kfull `TrackLayeredZorder` `0x1C00D1524`),
    so the hidden popup's child keeps its old place in udwm's list, and a window raised over Firefox was put there. Windows 10's
    dwmredir replaces such a neighbour in `NotifyZorder` (19041 `0x180004160`, 10240 `0x1800070A0`). Ours
    (`CMilWindowContext::GetZorderNeighbour`) takes the next window below that has a sprite, or that window's top-most layered child,
    which udwm lists above it. Never on Windows 7. Seen on 19045 by reading win32k's order, udwm's list and dwmcore's children at
    once: only the list was wrong. Measured on 19041 with a program that has these windows: 25 of 34 raises drawn wrong before, 0 of
    34 after, and 0 of 34 without the popup's child. `Port10_ZorderAboveLayeredChild` (`tests/WindowDpi.inc`).

## 12. What the VM cannot show

From step 6 of layer 0. Host tests only (the comparisons with the original, until 2026-12-09):

| Path | Why |
|---|---|
| `IsCrossMachineChannel`, marshal type 3, `DirtySprite` with dirty rectangles | Remote composition is not a goal (`plan.md`) |
| Protected content (`NotifyProtectionChange`, `WindowNode_ProtectContent`, `HasProtectedContent`) | Needs protected output; the SVGA driver is not expected to offer it `(guess)` |
| Video overlay (`SetVideoOverlayActive`) | Same `(guess)` |
| `ContentHosting` flags beyond what the D3D runtime sets | One call each on `dx.tape` and `dx8.tape`, both from `dwmscene`'s magnifier, flag 1 |
| Logical surfaces (`0x40000043`..`45`) | Layer 8 tried D3D9, D3D9Ex flip ex and discard, D3D10.1, D3D11, GDI-compatible DXGI swap chains drawn through `GetDC`, three magnifiers and `dwmscene`: none sends them. Their only kernel source is `NtUserSfmGetLogicalSurfaceBinding`, whose user-mode caller was not found. Host-only: `Seq8_*` |
| The original's crashes of items 2 and 14 | Item 2 needs tokens that skip or a ring that grew under frames in flight; the sessions' clients present consecutive tokens. Item 14 needs a failed allocation |
| GPU reset as a true TDR | The VM has an adapter restart, which is what `../dwmcore` used |

The VM **can** run: windowed D3D9, FlipEx, D3D11 (`C:\dwmcore_test\dwmscene.exe`, source `../dwmcore/tools/vmprobe/dwmscene.cpp`), `DwmFlush`, timing, ghosts (`../dwm/tools/vmprobe/dwmghost.sh`), hibernate; and from layer 8 (`tools/vmprobe/dwmdx.cpp`) present parameters, a window's timing, frame durations, D3D9Ex, and the magnifier's blt updates.

## 13. Session tapes

**What a tape is.** Everything crossing the genuine DLL's boundary, in order. Format and call table: `tests/TapeSpec.h`. Recorder: `tools/vmprobe/dwmtape.cpp`, built by `tools/vmprobe/build_dwmtape.cmd`, a 48 KB DLL importing only KERNEL32 (no CRT, no SEH). Installer: `tools/vmprobe/dwmredirswap.cmd`. Session: `tools/vmprobe/dwmtapesession.sh`. Reader: `tools/tapedump.py`. The replayer (`tape_replay`, which played a tape on the original and on ours and compared every call) was removed on 2026-12-09 with the other comparisons; what follows records what it showed.

**Interception.** Imports through the IAT, with a generic ten-argument template wrapper. The client and `IPortMessage` through wrapper objects. `IDwmWindow` and the manager by patching the vtables in the mapped `.rdata`, with a TLS depth so that the DLL's calls to itself are not logged. Without that, a replay would get them twice.

**Why getters are on the tape.** udwm calls getters inside callbacks, and some of them call dwmcore. So a replay must make those calls, in that place, for the imports to line up.

**Results (2026-11-01):**

| Tape | Records | Exports | Imports | Client calls | Getters | Mismatches |
|---|---|---|---|---|---|---|
| `a.tape` (GDI session) | 245,296 | 32,608 | 49,863 | 24,420 | 40,672 | **0** |
| `b.tape` (GDI session) | 262,638 | 35,082 | 53,460 | 26,171 | 43,320 | **0** |
| `h.tape` (a hibernate and resume, layer 4) | 54,994 | 6,339 | 10,660 | 5,591 | 10,237 | **0** |
| `dx.tape` | | | | | | Stops at the first command with a row pointer, seq 116,483: recorded before rows were taped |
| `dx7.tape` (layer 7, `dwmdxtape.sh`) | 297,533 | 23,987 | 144,637 | 19,518 | 24,278 | **0**, on the original and on ours |
| `dx8.tape` (layer 8, `dwmdxtape.sh ... l8`) | 591,712 | 63,757 | 248,228 | 44,231 | 37,186 | **0**, on the original and on ours |

Sensitivity, on corrupted copies of `a.tape`: a command byte: 1 mismatch. Composition attribute data: out of step. A message field: left the taped path. A getter result: 1 mismatch. One bit of `GetWindowCompositionInfo`: **not caught**, as bit `0x20` is only read through a getter udwm did not call for that window. A tape shows only what the session used; it is not coverage.

**Differences between two runs.** Large. 13,729 and 14,735 messages for the same script, 7% apart, across 15 ids. **So two tapes cannot be compared with each other.** Each is compared with a replay of itself. The window transitions are the same set (72 kinds).

**On our build (layer 6).** `tape_replay <tape> <n> --ours` maps `build\src\Release\dwmredir.dll` the same way, runs its own entry point with the real kernel calls the CRT start needs, then replays with every taped import faked, and takes the manager from what `Initialize` returns. `tape_ours_a`, `_b` and `_h` were in `ctest`. All three replayed with 0 mismatches: every export result, reply, MIL byte, handle, client call and getter result of the genuine session, from our code.

**Masked in the comparison, with reasons:**
- The last 4 bytes of the 40- and 48-byte path segments from `UpdateGeometryFromRegionData`: uninitialised stack padding in the original.
- `+0x84` of the 148-byte `Composition_SetCurrentMmTask`: the task index from AVRT, which is not taped and differs per run (0x12 to 0x15).
- Return values of `void` getters. Getter results below 32 bits are compared at their size.
- `ClientId` in the header of a reply.
- Pointers, by `uIgnore`. Windows by rebinding at each sighting, because heap addresses are reused with no notification, and identity is then checked by HWND and sprite getters (slots 2, 3), which udwm calls constantly.

**Limits:**
- **Rows.** The shared surface ring's are taped from layer 7: what dwmcore writes through `InitializeSharedHandleDataObjects`' pointers in the flush that runs it (record type 10), and each read of the flip chain's row with its entries (type 11). The replay masks the command's four pointers and plays both back. From layer 8, the same for the flip chain's two other sync commands with
  out-pointers, `SetPresentParameters` (the buffer count and the result) and `GetCompositionTimingInfo` (its reader and the result), after
  the flush that runs them (record type 12), and each read of the timing reader's row (type 13). `dx8.tape` has 47 of the first and 8,242
  of the second. `DwmHLsurfSetPresentFlags`' third taped argument is `r8` garbage and is not compared.
- **Registry.** `RegOpenKeyExW`, `RegQueryValueExW` and `RegCloseKey` are taped from layer 4, at the end of the table, so older tapes still replay.
- **Threads.** All threads replay on one, with top-level events in tape order. A race cannot be seen, only that the second thread's work is the same.
- **Files are per process.** A tape ends with `net stop uxsms`. If `dwm.exe` is killed, up to 2 seconds are lost.
- **Getter arguments** are three at most, which is all `IDwmWindow` needs.

# CMilWindowManager

**Layer 4 has everything that is true with no windows. The methods about a window are stubs until their layer, listed below.** The singleton `g_windowManager` at `0x7FF7199C0D0`, and every export's way in. `src/CMilWindowManager.h`.

**Base:** `IDwmRedirectionManager`. **Vtable** `0x7FF719978C0`, the 2 slots udwm calls: `+0x00` `LookupSprite` `0x7FF71995320`, `+0x08` `LookupWindow` `0x7FF71982D2C`. They differ in one thing: `LookupSprite` tests the lookup's result, and `LookupWindow` returns what the output holds, which is null by its initial value.

**Size:** `0x220`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x08` | `MIL_CHANNEL *` | `m_pChannel` | Own channel, a sibling of the client's, created by the first `GetChannel` |
| `+0x10` | `UINT` | `m_hRenderTarget` | The client's render target, duplicated onto the own channel |
| `+0x18` | `HMIL_CONNECTION *` | `m_hConnection` | A `MilTransport_AddRef` reference |
| `+0x20` | `MIL_CHANNEL *` | `m_pClientChannel` | |
| `+0x28` | `IDwmRedirectionClient *` | `m_pClient` | Never null: `g_dummyRedirectionClient` when no one has initialized |
| `+0x30` | `CGenericTableMap` | `m_windows` | By HWND, `0x48` bytes |
| `+0x78` | `CGenericTableMap` | `m_sprites` | By HSPRITE, `0x48` bytes |
| `+0xC0` | `IFeedbackReader *` | `m_pFeedbackReader` | dwmcore's timing row, created by the first global `GetCompositionTimingInfo`. Deleted by `DeInitDwm` through slot 0 with flag 1 |
| `+0xC8` | `CMilWindowContext *` | `m_pRoot` | |
| `+0xD0` | `CRITICAL_SECTION` | `m_lock` | |
| `+0xF8` | `DWM_MMTASK` | `m_mmTask` | Name `+0x00`, task index `+0x80`, priority `+0x84`, handle `+0x88` |
| `+0x188` | `bool` | `m_fMmcssEnabled` | The wish, whatever the device state |
| `+0x18C` | `UINT` | `m_cVideos` | Unguarded: `PlayingVideo(false)` with none wraps |
| `+0x190` | function | `m_pfnCallback` | The back-channel callback from `Initialize`; may be null |
| `+0x198` | `UINT` | `m_deviceState` | `MilCompositionDeviceState`: 1 after `InitDwm` |
| `+0x1A0` | `AsyncFlushQueue` | `m_flushQueue` | `0x60` bytes. Its counter at `+0x58` (`+0x1F8` here) is also where write-to-screen ids come from |
| `+0x200` | `DynArray<UINT>` | `m_rgPendingWrites` | Write-to-screen ids not yet answered |

`m_lock` is taken with enter and leave in pairs, on one path each. The original's `SetTuningScheme` tests the lock's address before leaving, the mark of an inlined guard class, and `CLock` and `CGuard` are our names for those.

## Lifetime

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71987550` | Constructor | vptr, both tables, the lock, the queue, the array, then the fields to 0 and the client to the dummy. `m_pFeedbackReader`, `m_pfnCallback`, `m_deviceState` and `m_mmTask` are left alone, as they are zero-initialized |
| `0x7FF719945B4` | Destructor | The members' destructors: array, queue, lock, sprite table, window table, the reverse of the offsets. Releases no context, so every window must be gone: `DeInitDwm`'s job |
| `0x7FF71986DB4` | `InitDwm(client, connection, callback)` | Under the lock. Task name `Window Manager`, in a bounded copy with room for 15 characters. Null client: `g_desktopControlRedirectionClient`. Clears the task. The root. Then, only on success, the connection reference and device state 1 |
| `0x7FF7198C2D8` | `DeInitDwm` | `dwmredir.md` §2. The first failure is the result, and nothing stops the teardown. A second call finds nothing to do, and still calls `RevertMmTask`, which traces the failed `GetChannel` |
| `0x7FF71986C60` | `EnsureRootWindow` | |
| `0x7FF71986F24` | `SetClientChannel` | |
| `0x7FF71986A28` | `SetClientRenderTarget(channel, h)` | Null channel: clears the handle. Otherwise it duplicates onto `m_pChannel` **as it stands**, which may be null, and commits the channel passed in, not the own one |
| `0x7FF71981290` | `GetChannel` | `0x88980416` without a connection or a client channel, with `*pp` cleared. Otherwise creates the channel on first use, asks for broadcast messages, registers for notifications. **A failure after the creation keeps the channel,** so the next call takes it as ready, with registration never done |
| `0x7FF719813B8`, `0x7FF719816F0` | `LookupContext` (HWND, HSPRITE) | `0x80070006` if absent, and the output is then not written |

## Back channel

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71981010` | `WaitForMultipleObjects(c, handles, &index)` | Below |
| `0x7FF71983CA0` | `ProcessBackChannelMessage` | `dwmredir.md` §8, under the lock. Types 0 to 3 and 9 to 11, and anything over 15 or under 0, are dropped |
| `0x7FF719866B8` | `ProcessDeviceStateChange(state)` | No failure is reported from any of it. The tuning scheme is set for a count over 0. A state over 2 is stored and does nothing else |
| `0x7FF71986730` | `ProcessSharedSurfaceValidations` | Every window: `ValidateDxSharedSurface`. Layer 7 |
| `0x7FF7199465C` | `SetSharedSurfacesWithDxContentToInvalid` | Every window with `HasDXContent`: flag `0x800`. Layer 7 |

**The wait** has two states. Waiting: with a channel, `Tick` the flush queue, then `MilComposition_WaitForNextMessage(channel, c, handles, FALSE, due - now, &index)`; with none, `WaitForMultipleObjects(INFINITE)`. An index of `c` means the channel: go draining. `WAIT_TIMEOUT` means wait again. Any other index ends the wait, once the channel is drained. Draining: `PeekNextMessage` until it says no more. **A failed peek is ignored, and its flag is believed,** and `Process` failing ends the whole wait with the failure, with `*pdwIndex` as it stood. The result on success is the last wait's, or the last message's.

## Flush

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF7198BD1C` | `AsyncFlush(pid, message)` | `dwmredir.md` §8. **Always `S_OK`:** a failure is answered to the sender, so the two check lines after it in the routers are unreachable |
| `0x7FF7198BE7C` | `CompleteAsyncFlush(message, hr)` | The 8-byte reply, `ReplyToRequest` |
| `0x7FF7198C9D4` | `QueuePendingWriteToScreenUpdate(channel)` | Opcode 4 with token 0 and the next id. Queues the id. No commit: the caller commits. Called from `DirtySprite`, layer 6 |
| `0x7FF71984358` | `WaitForPendingWriteToScreenUpdates(channel)` | Clears the list, `MilComposition_SyncFlush` |

## Scheduling

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71988F44` | `EnableMMCSS(f)` | Enabling applies the task only if the device is up and it was not enabled; `ProcessDeviceStateChange` does it otherwise. Disabling reverts, in any state. Stores the wish even after a failure. `0x88980416` becomes `0x80263001` |
| `0x7FF71988FC8` | `PlayingVideo(f)` | The count goes 0 to 1 with the device up: scheme 2 on. It reaches 0: scheme 2 off, in any state. Always `S_OK` |
| `0x7FF719893B8` | `SetTuningScheme(scheme, f)` | Opcode 8 and a commit, from `0x40000038`, `PlayingVideo` and the device state |
| `0x7FF71989580` | `RevertMmTask` | `AvRevertMmThreadCharacteristics` if there is a handle, then opcode 6 with no task and a commit, **even when there was none,** so `DeInitDwm` always tries the channel |
| `0x7FF719896B0` | `ApplyMmTask` | Nothing with no name or with a handle. `ERROR_INVALID_PRIORITY` keeps the handle and resets the priority to normal; any other failure reverts |
| `0x7FF71986FE0` | `LockMemoryAllocations(f)` | Opcode 7 and a commit. Takes no lock |
| `0x7FF71995170` | `RecreateDisplaySet` | With a render target only. **No commit,** and it never had one, so the command waits for the next one on the channel |
| `0x7FF71995354` | `ShouldHibernateDwm(&f)` | The registry value 0 or missing: the working set plus each window's video memory, at most 100 MB. Otherwise `value == 1`. The result is written false first |
| `0x7FF7198804C` | `CaptureScreenBits` | Came forward from layer 6: it needs no window. With no render target, the capture's own result carries `0x88980006` and the method succeeds |

## Stubs

None left. Each layer replaced its own: layer 6 `UpdateSprite`, `DirtySprite` and `NotifyChildClipRgnChange`, bringing `DxBindSwapChain` and `GetCompositionTimingInfo` forward from layer 8, as the GDI tapes reach both; layer 7 `GetDxWindowSharedSurface` and `UpdateDxWindowSharedSurface`; layer 8 the eight in the table below; layer 9 `SnapshotWindow`.

## Snapshot (layer 9)

`0x7FF71994AD4 SnapshotWindow(hwnd)`, from `0x8000000A`, which win32k's `xxxSnapWindow` sends for Alt+PrintScreen while composition is on. The largest function in the DLL (1,685 bytes). Under the lock:

1. `client->GetWindowBounds(hwnd, &rc)` (`IDwmRedirectionClient +0xE0`): udwm's actual window rectangle (`CWindowList::GetWindowBounds`, udwm `0x7FF72FDAB50`), or the virtual screen for the Flip 3D input window. A window udwm does not know gives `S_OK` and an empty rectangle, so step 2 ends it. A failure is line `0x71B` and the result.
2. The rectangle is intersected with the virtual screen (`SM_XVIRTUALSCREEN`..`SM_CYVIRTUALSCREEN`). **An empty intersection returns the client's result with nothing done**, no check. The width and height are clamped at 0, which cannot happen after `IntersectRect` succeeds (an empty result fails it): dead code, and the layer's one equivalent mutant.
3. `CaptureScreenBits(x, y, cx, cy, 0, &format, &hSection, &hrCapture)` with `format` starting as `DXGI_FORMAT_B8G8R8X8_UNORM` (88) and no section offered: dwmcore makes the section. Its failure is `0x737`; the capture's own result failing is `0x743`. **From here the method's result is the capture's own result,** which a later failure replaces.
4. `GetDC(NULL)` (`0x748`), then two `CreateCompatibleDC`, the clipboard's first (`0x749`) and the capture's second (`0x74A`).
5. `CreateDIBSection(hdcCapture, bmi, DIB_RGB_COLORS, &pv, hSection, 0)` (`0x75E`): **a top-down 32 bpp `BI_RGB` DIB mapped straight onto dwmcore's section**, `biSize` 44 (the whole `BITMAPINFO`, which gdi32 accepts). The format dwmcore answers with is not looked at: the bits are taken as 32 bpp whatever it says.
6. `CreateCompatibleBitmap(hdcScreen, cx, cy)` (`0x765`), both bitmaps selected, `BitBlt` `SRCCOPY` from the DIB to the compatible bitmap (`0x775`). So the clipboard gets a device-format bitmap, not the section.
7. The compatible bitmap is deselected, then `OpenClipboard(NULL)` (`0x77E`), `EmptyClipboard` (`0x77F`), `SetClipboardData(CF_BITMAP, hbm)` (`0x780`). On success the clipboard owns the bitmap. `CloseClipboard` only if it opened.
8. Cleanup in reverse: whatever is still selected is selected back (a null old object is not), the bitmaps that are left are deleted, both DCs, the screen DC released, and **the section handle closed** in every case where the capture gave one.

Every GDI creation failure goes through `CheckGUIHandleQuota(0, E_OUTOFMEMORY, 0x88980003)` when it left no last error; `GetDC`, `BitBlt` and the three clipboard calls take `0x88980003` instead. All checks pass the list at `0x7FF7199CB48`. The router drops the result (`CWin32Redirection::SnapshotWindow` returns nothing, and `0x8000000A` is a datagram), so only the checks and the calls are observable from outside.

The clipboard is opened with no owner window, from the port thread, under the manager's lock: a clipboard held by another process makes the snapshot fail (`0x77E`) rather than wait.

## Windows

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF719828F0`, `0x7FF71985600` | `AddWindowContextForWindow`, `AddWindowContextForSprite` | An entry and a reference. Line `0x9B9`, `0x9EE`. **An existing key counts as success** (`dwmredir.md` §11, item 11: fixed, ours replaces the old context, `AddContext`) |
| `0x7FF719838A4`, `0x7FF71983ACC` | `RemoveWindowContextForWindow`, `RemoveWindowContextForSprite` | By the context's own handle. The reference goes only if an entry did |
| `0x7FF719826C4` | `NotifyChildCreate` | PORT10: takes the window's ex style 2 too (OpenDWM's `0x4F000023`; 0 for Windows 7's message) and gives it to the context with the other creation attributes. `dwmredir.md` §5. The parent is not looked up. Only a null one means something: the desktop, under the root. The creation reference is always dropped, so a failure after the table leaves the context in the table |
| `0x7FF71982294` | `NotifyChildLink` | Child, parent, then neighbour must exist. 0 start, 1 end, otherwise after it. Then `UpdateNcRenderingState`, and leaving the desktop means `ReparentingFromDesktop` and `ResetSpriteObjects`. `DxValidate` |
| `0x7FF71981E90` | `NotifyChildUnlink` | Ignores the parent in the message. Validates the old parent's subtree if that is still linked |
| `0x7FF719837F4` | `NotifyChildDestroy` | `DestroyWindow` first. A failure leaves everything, so the window stays |
| `0x7FF71981870` | `NotifyChildMoveSize` | Margins always. Rectangles only for a top-level with no sprite |
| `0x7FF7198179C` | `NotifyChildStyleChange` | `NotifyStyleChange`, `DxValidate` |
| `0x7FF71981B44` | `NotifyOwnerChange` | An unknown owner is no owner. Returns the lookup's result, not the client's |
| `0x7FF7198548C` | `CreateSprite` | `dwmredir.md` §5. With no HWND, the creation reference is dropped at the end, after a failure too (the original: only after success) |
| `0x7FF71983A08` | `DestroySprite` | Clears visible first. If the client fails, the sprite stays in the table |
| `0x7FF719832D4` | `ZOrderSprite` | An unknown sprite returns `S_OK` silently, an unknown neighbour fails |
| `0x7FF71982E9C` | `ShowSprite` | |
| `0x7FF719833E4` | `NotifyActivationChange` | |
| `0x7FF719946AC` | `NotifyGhostChange(first, second)` | The second is the ghost |
| `0x7FF7198787C`, `0x7FF719862E0`, `0x7FF71984634` | The three sync requests | Each with its own list of expected failures. A region in the view replaces the handle in the copy of the blur |
| `0x7FF71984000` | `UpdateSprite` | The sprite's context, `CMilWindowContext::UpdateSprite`. **No check line at all**, so an unknown sprite fails unseen |
| `0x7FF7198C810` | `DirtySprite` | By the sprite at `+0x08` of the message, with the token at `+0x04` and the value at `+0x10`. Lines `0x25F`, `0x261` |
| (ours) | `GetAccentPolicy(context)`, `SetAccentPolicy(context, policy)` | **PORT10, not in the original** (`../../docs/accent-plan.md` §5 decision 3): each window's accent policy, in `m_rgAccents` (`{context, ACCENT_POLICY}`, after OpenDWM's other members), so the context keeps the original's 456 bytes. A window with none reads all zero; a set of all zero removes the entry. `~CMilWindowContext` removes its own, `DeInitDwm` empties the array. A few dozen at most (each CoreWindow carries flags `0x400`); empty on Windows 7 |
| (ours) | `NotifyDCompTargetRgnChange(hwnd, fTopmost, cRects, prc)` | **PORT10, not in the original** (19041's `CWindowContext::UpdateVisRgn` 0x180003830): a DirectComposition target's visible region, from OpenDWM's `0x4F000027`, kept in its `DCompWindow` entry (`rghrgnReported`) for its clip (`dwmredir.md` §4) |
| (ours) | `SetWindowDpi(hSprite, dpi)` | **PORT10, not in the original** (`../../docs/dpi-plan.md` §4): a window's `WINDOW_DPI`, from OpenDWM's `0x4F000026`, given to its context. A layered child's scale transform is in its `DCompWindow` entry (`hScale`, `scale`), with the ancestor its node hangs under (`CMilWindowContext.md`, "a window's DPI and layered child windows") |
| (ours) | `RenderDesktopForDDA()` | **PROTOCOL 1.5, not in the original** (10240's `CWindowManager::RenderDesktopForDDA` `0x1800190F0`): OpenDWM's `0x4F00001F`. Under the lock: the own channel (line `0xD12`), `DuceHelper::Composition_ForceRender` (`0xD17`), `MilChannel_CommitChannel` (`0xD18`). dwmcore renders all of its next frame |
| (ours) | `Flip3DPolicyChange(hwnd)` | **PROTOCOL 1.2, not in the original**: OpenDWM's `0x4F00001A`, from any process, under the lock. The window's context reads its Flip3D policy property again (`CMilWindowContext::RefreshFlip3DPolicyProperty`). An unknown window is `S_OK`: its context reads the property when it is made (`dwmredir.md` §4) |
| `0x7FF71984480` | `NotifyChildClipRgnChange` | `UpdateChildClipRgn`, then `DxValidate`. Lines `0x4B7`, `0x4B9`, `0x4BE` |
| `0x7FF71989178` | `DxBindSwapChain` | Lines `0x667`, `0x668` |
| `0x7FF71989AC8` | `GetDxWindowSharedSurface(pid, tid, hwnd, luid, monitor, flags, &format, &h, &update, &event)` | `0x80000001`, under the lock. The surface is zeroed first. Unknown window: line `0x56E`. The device not up (state not 0), no own channel, or a cross-machine one: `0x80263001` (`0x574`), and the window is marked `SharedSurfaceInvalid`, so that it repaints when the device comes back (`ProcessSharedSurfaceValidations`); in state 2 with a local channel that is turned into `S_OK` with no surface. Otherwise `CMilWindowContext::GetSharedSurfaceHandle` (`0x591`). **The composed event id is fetched whatever happened** (`MilCompositionEngine_GetComposedEventId`), under the lock. List `0x7FF7199C950`, built at run time on first use, 12 codes |
| `0x7FF7198A230` | `UpdateDxWindowSharedSurface(pid, tid, hwnd, update, flags, &rcDirty)` | `0x80000003`, under the lock. An unknown window is `S_OK`, unseen. Otherwise `CMilWindowContext::UpdateSharedSurface` (`0x5D3`). List `0x7FF7199C8A0`, 3 codes |
| `0x7FF71983DA4` | `GetCompositionTimingInfo(pid, tid, hwnd, info)` | Under the lock. Refused with `0x80263001` (line 2153) unless the device is up (state 0), the own channel exists and is local. With a window, `CMilWindowContext::GetCompositionTimingInfo` into a local copy (lookup 2174, the window 2175), then 316 bytes out. With none, the feedback reader (created on first use, line 2159): read the row (2162), copy 316 bytes, size field set to 316, unlock. One list of eight expected codes, `0x7FF7199C8B0`, for every check |

Layer 8:

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71994764` | `UpdateDxWindowRedirBltSurface(pid, tid, hwnd, luid, monitor, surface, token, flags, &rcDirty)` | `0x80000004`, under the lock. An unknown window is `S_OK`, unseen; otherwise `CMilWindowContext::UpdateRedirBltSurface` (`0x618`). List `0x7FF7199CB28`, 3 codes |
| `0x7FF7199487C` | `SetContentHostingInformation(pid, tid, hwnd, flags)` | `0x80000005`, the same pattern (`0x64E`). List `0x7FF7199CB38` |
| `0x7FF71995210` | `SetPresentParameters(pid, tid, hwnd, &parameters)` | `0x8000000D`, sync. Refused with `0x80263001` (2212) as `GetCompositionTimingInfo` refuses; unknown window (2214); `CMilWindowContext::SetPresentParameters` (2216). The parameters are a copy; their `cBuffer`, perhaps rewritten by the flip chain, is the reply. List `0x7FF7199CB78`, 6 codes |
| `0x7FF7199546C`, `0x7FF7199554C` | `ModifyFrameDuration(hwnd, fRelative, duration)`, `SetFrameDuration(hwnd, duration)` | `0x8000000F`, `0x80000010`. Refused as above (3251, 3286), unknown window (3253, 3288), the window (3254, 3290). List `0x7FF71999040`. The message carries `fRelative` at `+0x0C` and the duration at `+0x10` (dwmapi's `DwmModifyPreviousDxFrameDuration`), which layer 4's names had the other way round |
| `0x7FF71994934`, `0x7FF719949C8`, `0x7FF71994A50` | `SFMCreateLogicalSurface(hwnd, hlsurf)`, `SFMDestroyLogicalSurface(hwnd)`, `SFMLogicalSurfaceUpdateClip(hwnd, hlsurf)` | `0x40000043`..`45` from win32k (`GreSfmGetLogicalSurfaceBinding` and the DX accumulation region). No device or channel check. An unknown window fails (`0x67A`, `0x68D`, `0x6A1`), then `BindLogicalSurface` (`0x67C`), `UnBindLogicalSurface` (`0x68F`), `LogicalSurfaceUpdateClip` (`0x6A3`), whose surface argument is not used. Null lists |

## Lists of expected failures

| Address | Used by | Codes |
|---|---|---|
| `0x7FF71999034` | `GetChannel`, `RevertMmTask`, `ApplyMmTask`, `RecreateDisplaySet` | `0x88980416` |
| `0x7FF71999038` | `EnableMMCSS`, `LockMemoryAllocations` | `0x88980416`, `0x80263001` |
| `0x7FF71999040` | `SetTuningScheme`, `ModifyFrameDuration`, `SetFrameDuration` | `0x88980416`, `0x80070006`, `0x80263001` |
| `0x7FF71997B98` | `SetWindowAttribute` | `0x80070006`, `0x80004001` |
| `0x7FF71998FF4` | `NotifyExtendFrameIntoClientAreaRequest` | `0x80070006` |
| `0x7FF71998FF8` | `NotifyBlurBehindWindowRequest` | `0x80070057`, `0x80070006` |
| `0x7FF7199C980` | `CaptureScreenBits` | 12 codes: as `DuceHelper`'s list, but `0x88980421` before `0x88980413` |
| `0x7FF7199C950` | `GetDxWindowSharedSurface` | `0x80263001`, `0x80070578`, `0x80070006`, `0x8000000A`, `0x80070005`, `0x80070057`, `0x88982F0C`, `0x88980092`, `0x88980091`, `0x88980095`, `0x8898009A`, `0x8898009E` |
| `0x7FF7199C8A0` | `UpdateDxWindowSharedSurface` | `0x80263001`, `0x80070578`, `0x80070005` |
| `0x7FF7199C8B0` | `GetCompositionTimingInfo` | `0x80263001`, `0x80070578`, `0x80070006`, `0x80070005`, `0x8000000A`, `0x88982F0C`, `0x88980092`, `0x88980094`. Layer 6 had `0x8898300C` for the sixth, unseen until the window form reached a check in layer 8 |
| `0x7FF7199CB28`, `0x7FF7199CB38` | `UpdateDxWindowRedirBltSurface`, `SetContentHostingInformation` | `0x80263001`, `0x80070578`, `0x80070005`; the first is static, the other two written on first use |
| `0x7FF7199CB48` | `SnapshotWindow` | 11 codes: `0x8007000E` twice, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`, `0x88980416`, `0x88980413`; the first static, the rest written on first use |
| `0x7FF7199CB78` | `SetPresentParameters` | `0x80263001`, `0x80070578`, `0x80070005`, `0x80070006`, `0x88982F0C`, `0x88980092` |

## Relationships

`CMilWindowContext` for everything about a window; `AsyncFlushQueue`; `CWin32Redirection`, which calls it for each message; `DuceHelper` for every command; the exports (`Globals.md` §2).

## Tests

`tests/WindowTests.cpp` builds the manager afresh for each test and runs it to `Shutdown`. Until 2026-12-09 the host tests compared this class with the original; those comparisons found nothing during the Windows 10 port and were removed (`../../CLAUDE.md`, "Internals are not pinned"). `plan.md` records what they covered.

Open questions: what device state 2 means (`Occluded` is a guess from the MMCSS revert). `GetDxWindowSharedSurface` answers success with no surface in that state, and refuses in state 1, which fits a device that is there but not shown.

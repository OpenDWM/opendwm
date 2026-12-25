# The Windows 10 dwmapi exports still stubbed

**Status:** 33 stubs (`dwmapi/src/platform/Stubs.inl`): 16 of 10240's 30 of 2026-12-11 (§1 to §5), and 17 that 19041 adds
(§6, not planned yet). Each of the 16 has a receiver in a module we
re-implement, so none is impossible, but each needs work on the DWM's side. D2 to D4 are open (§4). The unabridged log is
in `../../opendwm-backups/2026-12-23-plans/`.

Addresses and numbers are 10240's, except in §6.

## 1. Who calls them on the 10240 VM

Census of 2026-12-11: 64-bit binaries, imports and export names found as strings. An unnamed ordinal fetched with
`GetProcAddress` would not show; rerun the census before acting on it.

| Area | Still stubbed | Callers |
|---|---|---|
| Touch and pen feedback | #178 | ninput, wisp, DirectManipulation, twinui, authui, XAML, inking, picture password |
| | #172 | ninput, wisp, dui70, ieframe, WMPDMC; mshtml, edgehtml by name |
| | #179 | dui70, ieframe, WMPDMC; mshtml, edgehtml by name |
| | #156, #204 | Windows.UI.Xaml; ninput |
| Game DVR | #157, #158 | bcastdvr.exe |
| Animation clock | #152 (#150, #151, #153-#155: none) | twinui.appcore |
| None found | #146, `DllGetClassObject`, `DllCanUnloadNow` | |

## 2. Done

- **Through win32k:** #139, #141 and #180 (`SetWindowCompositionTransition`), #142 (`UpdateDefaultDesktopThumbnail`,
  whose message is dropped, §3.3). On Windows 7 they answer `E_NOTIMPL`.
- **Local:** `DwmpAllocateSecurityDescriptor`, `DwmpFreeSecurityDescriptor` (d3d9 imports them by ordinal, #136 and #137).
- **Requests to our DWM:** #138, #140, #145, #148 (protocol 1.4); #143, #144, #160, #161 (1.5): §3.1, §3.2, §3.4.

## 3. What each needs

### 3.1 Desktop duplication's full frame (#143): done

It sends `0x4F00001F`, and dwmcore renders all of its next frame. Nothing on the VM calls it; the duplication client's
frame comes through the kernel's `PARTITION_FORCERENDER`. Not checked: whether a batch with nothing else in it makes
dwmcore render.

### 3.2 Transitions: done

**Decision D1 (the user, 2026-12-11): play all of them.** They are the animations of Windows 10's shell. Only its windows
are tagged with a target, and Windows 7 has no storyboards, so nothing a Windows 7 user sees changes.

- **The protocol:** the caller begins a storyboard by number (#138, #145, #148), tags its windows (#139, #141, or a bitmap
  with #144), shows, hides or moves them, and ends the storyboard (#140). The motion is in the theme's `Animations`
  class.
- **Ours:** `udwm/docs/CTransitionScheduler.md`, with the differences from 10240.
- **#144** is used for one thing: the divider between applications snapped side by side in tablet mode (guess), target
  `0x16`. Bitmaps for other targets are accepted and not drawn. Not seen on a VM.

### 3.3 The desktop thumbnail (#142's receiver): open

win32k's `0x40000049` (49 bytes: the window `+4`, two rectangles `+12` and `+28`) goes to 10240's
`CWindowList::DesktopThumbnailChange` (`0x180077ED0`), which keeps a snapshot of the default desktop's windows per
monitor. No caller on the VM. **Work:** a translator row and a udwm receiver.

### 3.4 Immersive iconic bitmaps (#160, #161): done

The logo on the application's colour that stands for a Store window without content (`udwm/docs/CIconicBitmapRegistry.md`).
No window on the VM was seen to need one. Not done: the thumbnail property flag `0x800000`, which shows that look even
with content.

### 3.5 Touch and pen feedback (#156, #172, #178, #179, #204): open

- **Requests:** #172 `0x40000040`, #204 `0x40000041`; **notifications:** #178 `0x40000042`, #179 `0x40000043`, #156
  `0x4000006B`; all to 10240's `CContactManager`.
- **Work:** OpenDWM requests, translator rows, and a contact-feedback visual in udwm. The look is D2.

### 3.6 The rotation animation (#146): open, low priority

`0x4000004F`, `{id, colour}`: 10240's udwm captures the screen, tints it and spins it a full turn
(`CWindowList::HandleHardwareExpressionActivation` `0x180078CB0`). No caller on the VM.

### 3.7 Animation clocks and the input pane's coordinator (#150-#155, `DllGetClassObject`, `DllCanUnloadNow`): open

- **Requests:** `0x40000058` create, `59` begin, `5A` end, `5B` get time, `5C` set time, `5D` get token.
- **The token** is a DirectComposition shared handle of an animation trigger that udwm makes on a device of its own. The
  caller starts its animations from it.
- **Design first (D3):** our udwm has no DirectComposition device, and our dwmcore runs only triggers that a program's
  channel makes. Then the requests, and the COM class (`CHideInputPaneAnimationCoordinator`) last.
- **19041's users (2026-12-23):** only `twinui.pcshell` imports the clocks (#150-#152). It creates them for tabbed
  windows (Sets, never released: `AnimationClock_TabSwitch`, `_IsViewTabbed`), logs a failure and goes on; #152 alone is
  also in the charms' code. The COM classes' ids are in `duser` and `ieui`.
- **None seen in the 19041 VM:** apps (open, maximize, full screen, close), Start, Search, Action Center, Task View, the
  touch keyboard, lock and sign-in, Ctrl+Alt+Del and a UAC prompt sent no clock request (a dwm.exe that logged them
  all). Not tested: the touch keyboard over a sign-in or UAC text field. An older log has one create, from a process
  that lived 3.5 s; unknown which.
- **Start's transitions carry a clock id** in `0x40000047` (`b1928d76-...` show, `1f861c46-...` dismiss). No program
  but the shell has these ids; 19041's dwmcore only names animations with them in its telemetry.
- **Windows 8 and 8.1 (`shared/dll/win8_9200`, `win8_9600`):** 9600's udwm has clocks and the charms' clock id
  (`1777187c-...`), and its dwmapi both COM class ids; 9200's DWM binaries show none of these. Which shell code calls
  them on 9600 is not known: its shell binaries are not in `shared/dll`.

### 3.8 Game DVR's swap chain render target (#157, #158): open

- #157 duplicates the swap chain's handle into the DWM (dcomp `DCompositionDuplicateSwapchainHandleToDwm`) and sends
  `0x4000004B`; #158 sends `0x4000004D`. 10240's dwmcore renders the window's tree into the swap chain's buffers
  (`CIndirectSwapchainRenderTarget`, resource type 50, commands `0x70`-`0x72`).
- **Not known:** whether those buffers open on D3D10.1, and whether Game DVR runs on LTSB at all.

## 4. Decisions

| # | Question | State |
|---|---|---|
| D1 | Which transitions to play | **All of 10240's** (2026-12-11) |
| D2 | Touch feedback's look: 10240's, or one in Windows 7's style | open |
| D3 | Who owns the DirectComposition device for clock tokens: dwm.exe, udwm, or leave the clocks out | open |
| D4 | The order of what is left | open; proposed in §5 |

## 5. What is left, in order (proposed)

1. The desktop thumbnail (§3.3).
2. Touch feedback and the rotation animation (§3.5, §3.6), after D2. The VM has no input to test them with.
3. Animation clocks and Game DVR's target (§3.7, §3.8), after D3.

Each new request raises the protocol's minor (`protocol.md`), and each implemented export moves to
`gen_portable_exports.py`'s `PORTABLE`.

## 6. The 17 that 19041 adds: open

Numbers, addresses and requests are 19041's (its pseudocode). Callers: 19045's System32 (2026-12-25), 64-bit
imports only; an unnamed ordinal fetched with `GetProcAddress` would not show. No order and no design yet.

| Export | Does | Callers |
|---|---|---|
| #173 `DwmpBeginWindowCapture`, #175 `DwmpUpdateWindowCapture`, #176 `DwmpStopWindowCapture` | requests `0x79`, `0x7B`, `0x7C` | `bcastdvruserservice.dll` (all three), `Windows.Internal.CapturePicker.Desktop.dll` (#173, #176) |
| #174 `DwmpBeginDisplayCapture`, #177 `DwmpStopDisplayCapture` | `0x7A`, `0x7D` | `Windows.Internal.CapturePicker.Desktop.dll` |
| #181 `DwmpBeginVirtualMonitorCapture`, #182 `DwmpStopVirtualMonitorCapture` | `0x7E`, `0x7F` | `HolographicExtensions.dll` |
| #183 `DwmpUpdateProxyWindowForCapture` | `0x80` | `d3d9.dll`, `dxgi.dll` hold its name |
| #166 `DwmpSetChildRootVisual` | local: a shared handle of the caller's DirectComposition visual, then `NtDCompositionSetChildRootVisual`; no request | `ApplicationFrame.dll` |
| #171 `DwmpSDRToHDRBoost` | `0x73` | `SettingsHandlers_PCDisplay.dll` (delay-loaded) |
| #172 `DwmpGetTitleBarVisual`, #179 `DwmpGetTitlebarInfo` | `0x74`, `0x19` | none found |
| #180 `DwmpAddSharedProjectedShadowCaster` | `0x76` | none found |
| #165 `DwmpSetHolographicExclusiveView`, #167 `DwmpGetHmdStatus` | `0x77`, `0x78` | none found |
| #178 `DwmpGetAnimationCommitHandle` | `0x5E`, with the clocks of §3.7 | none found |
| #169 `DwmpReadColorizationParameters` | local: the user's colorization values from the registry | none found |

- **Capture** needs dwmcore's side too, which the user left out for now (`dcomp-plan.md` §11.2). Begin duplicates a swap
  chain's handle into the DWM. Later servicing sends some of these through the kernel (`win10-19041-plan.md` §7, "Revisions").
- **#166 first:** `ApplicationFrame.dll` has the frames of Store applications. What the failure does to them is not known.
- **#169** needs nothing of the DWM's.

## 7. Peek's final rectangle (#113's fifth argument): open

10240's and 19041's `DwmpActivateLivePreview` take a fifth argument Windows 7's lacks, an optional `RECT *` at the end of
the request. 19041's udwm gives it to `CLivePreview::Activate` and `_UpdateFinalLocation` (`0x180083D40`), which notes
whether the window will be elsewhere than it is now. Our dwmapi does not read it, and the translator cuts it from the
requests of Windows' own (`0x40000038`, `Messages10240.inl`, `Messages19041.inl`). Peek works without it.

- **Not known:** who passes it (`AltTab.dll` imports #113 on 19045), and what is seen without it.
- **Work:** the message extended (dwmapi, both tables, udwm; the protocol's minor), then `CLivePreview`.

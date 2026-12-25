# Open items

Everything unfinished, untested or unexplained in OpenDWM, one line each. The plan or doc named at the end has the
details. When an item is closed, delete its line here and write the result there. A new open item goes here, not into a
plan. Questions about how the originals work stay in the class docs ("Open questions").

Collected 2026-12-23 from the plans. Older items were not tried again for this list.

## Decisions for the user

- **`surface.fp16` on 19041:** Windows converts linear scRGB 0.5 to 188; ours stays at 10240's 128. Accept it or follow
  19041? (`win10-19041-plan.md` §3 P4)
- **Touch feedback's look:** 10240's, or one in Windows 7's style (`dwmapi-stubs-plan.md` D2).
- **Animation clocks:** which module owns their DirectComposition device, or leave them out (`dwmapi-stubs-plan.md` D3).
  Kept open for Windows 8.1 (user, 2026-12-23), whose shell probably uses them for the charms (guess); nothing tested
  on 19041 asks for one (its §3.7).
- **The order of the remaining dwmapi stubs** (`dwmapi-stubs-plan.md` D4; proposed in its §5).
- **Windows 7, a remote session's frame interval:** the default 31 ms caps it at about 32 frames a second. 16 ms reached
  54, with the copy to the section then most of the render thread's time (`rdp-plan.md` §2).
- **Windows 10, `DwmEnableComposition(0)`** from any program turns composition off, and the whole screen is black until it
  is turned on again (19041, build 217, 2026-12-24). 19041's own dwmapi answers `S_OK` and does nothing. Do the same after
  Windows 7? The other ways to turn composition off are undecided too (`win10-plan.md` §6, 2026-11-27).

## Bugs

- **10240, remote sign-in sessions** often end 0.3 s after they start, under OpenDWM only (`win10-plan.md` §6,
  2026-12-22).
- **19041 VM, stalls** (build 209, 2026-12-24, twice): frames of 0.3 to 1.7 s for minutes, with Magnifier on; the second
  time Settings was opened just before. Composition stays on through them (since 2026-12-24 Windows 7's poor-performance
  dialog is Windows 7's only, `win10-19041-plan.md` §6). In a trace of the second one the virtual processors were not running
  for most of the stalls, in every process, not only the DWM (`win10-19041-plan.md` §6). It ended by itself. What starts
  it is unknown; not checked: whether it comes under Windows' own DWM.
- **19041, a precision touchpad's own input** (pointer type 5): over an interaction tracker or an input window our hit test
  does not answer it, and a sink's queue for it is not read. From the code; whether scrolling suffers is not known.
- **19041, the frame outside a window's rectangle** (old programs' dialogs; `win10-19041-plan.md` §6, 2026-12-25):
  - a right click opens no system menu, nor does a click on the icon's part of it. Build 224 did not either;
  - presses on the frame of a dialog that does not respond reach its owner once it does;
  - a press on the caption strip starts the move at once (`WM_ENTERSIZEMOVE` without a movement), and a program that handles
    `WM_SYSCOMMAND` or `WM_NCLBUTTONDOWN` itself, without a capture, still has its owner hear the press.
- **19041, OBS** sometimes composes at 30 fps instead of 60 from its start: about one run in four, before build 162 too.
- **19041, a blt-model child window's** content has the wrong width in about a third of the frames of a resize (6-8% under
  Windows' own DWM).
- **19041, Settings' sidebar** shows a blurred Windows 7 title bar in its top 31 px. Deferred, with a possible fix
  (`accent-plan.md` §10).
- **19041, Start opening and closing** redraws the whole width of the screen, about 1.5 million pixels a frame where
  Windows' DWM redraws 0.4: a visual with a `DrawScene3D` operation reports the whole window as its bounds. It does not
  cost frames in the VM (`win10-19041-plan.md` §6, 2026-12-23).
- **19041, a click, wheel or touch on Start** under the empty part of Search's window goes by the front-most window's
  rectangle (udwm's `FindOuterRingHit`), not by what it shows, as the hover point does now. No fault seen; from the code.
- **19041, a two-monitor remote session:** a restart of the DWM moved a window from x = 1050 to 1280. Not compared with
  Windows' DWM (`rdp-plan.md` §8).
- **Windows 7, window drags are choppy in a remote client**, while animations are smooth. Extremely low priority (the
  user). (guess) RDP's output timer; untried: send RDPDD's escape 1 after each copy (`rdp-plan.md` §4.1).
- **Windows 7, Flip3D and Peek leak path geometries**, about 22 KB over 8 cycles, with Microsoft's modules too. From the
  code (2026-12-24), the likely cause is in dwmredir, not udwm: `GetClientNodeClone` replaces a window's sprite clip with
  an empty one and never releases the old handle, one a clone until the channel goes (`dwmredir.md` §11, item 12, kept
  until now). Window snapshots clone too. Not seen on 19041 (2026-12-24, 12 Flip3D cycles), though the code is the same
  there. On Windows 7 (build 205, 32 cycles) private memory did not grow, but samples vary by about 1 MB, so 22 KB would
  not show: count the geometries, before and after a fix.
- **10240, event 9002** ("unable to start") at a sign-out, in the second of the DWM's exit. No visible effect
  (`win10-plan.md` §6, 2026-12-12).
- **udwm, a taskbar thumbnail bitmap can leave the budget** (`CIconicBitmapRegistry::AcceptBitmap`, from the code, the
  original too): over budget, the oldest idle bitmap goes, and when that is the one being replaced, the new one is not
  listed as idle, so it is not evicted until the window's thumbnail has been shown again. No fault seen.
- **Tools, a tape recording's end** can leave the session without a DWM until a guest restart (`win10-plan.md` §6,
  2026-11-21).

## Not implemented

- **16 dwmapi exports of 10240** (`dwmapi-stubs-plan.md` §3, §5): the desktop thumbnail, touch and pen feedback, the
  rotation animation, animation clocks, Game DVR's target. Also the thumbnail property flag `0x800000` (its §3.4).
- **17 more dwmapi exports, 19041's** (`dwmapi-stubs-plan.md` §6): window, display and virtual monitor capture, a child
  root visual (#166), title bar information, projected shadows, HDR brightness, headsets. To check first: what #166's
  failure does to Store applications' frames, whose `ApplicationFrame.dll` imports it.
- **10240 and 19041, Peek's final rectangle** (`dwmapi-stubs-plan.md` §7): #113's fifth argument, where the previewed
  window will be, is ignored by our dwmapi and cut by the translator. Who passes it is not known.
- **DirectComposition, 10240** (`dcomp-plan.md` §6; no known sender on the VM): desktop and analog render targets, hwnd
  bitmaps, cross-device visuals (D5d, D7h), compiled effects (D7f), snapshots, YCbCr surfaces and ink (D7g), desktop
  thumbnails and 10240's new thumbnail properties (D5a).
- **DirectComposition, 19041:** screen capture, 3D scenes and what no public API reaches, left out by the user for now
  (`dcomp-plan.md` §11.2). A clip's animated corner radius was not done on 2026-12-22 and not checked since.
- **19041, port messages dropped:** the rotation animation, magnifier smoothing, touch contacts' visuals, desktop, input
  and telemetry notices.
- **19041, window attribute 20** (`DWMWA_FREEZE_REPRESENTATION`): needs a copy of the window's pixels, because Windows
  7's snapshots share the live surface.
- **19041, window attribute 24** (excluded from Desktop Duplication): needs a second composition.
- **19041, `WDA_EXCLUDEFROMCAPTURE`** should give a black window in a capture instead of none (from the code, not tried).
- **RemoteApp** in rdsdwmdr, if wanted (`rdp-plan.md` D2).
- **A dialog for incompatible protocol versions:** dwm.exe refuses a dwmapi of another major version (`protocol.md` §4)
  without telling the user which versions met.

## Not tested

**Windows 7**

- dwm: a DPI change (VMware Tools resets it), a real EDID, sleep (the VM has only S1), and the mirror-driver text, which
  needs such a driver (`dwm/docs/dwm.md` §10.5).
- udwm: Shift slow motion, long sessions, and a full screenshot comparison at 120 DPI and with transparency off.
- udwm, dwmcore: a real driver timeout (TDR; an adapter restart recovers), more than one adapter.
- dwmredir: logical surfaces (`0x40000043`-`45`), the 20-byte form of `0x40000038` and `0x8000000B`, none with a known
  sender; `ShouldRemainOnHibernate` in a real hibernate.
- dwmapi: hibernation; a screenshot comparison of caption buttons, blur, iconic
  thumbnail and taskbar peek; a presenting window while minimized and restored, with composition off, in thumbnails and
  in Peek.
- The kernel's half of the protocol handshake: no check is recorded (`protocol.md` §2).
- A remote client with the composed-desktop capability, such as Windows 7's own mstsc: RDPDD may then expect client-side
  composition.

**Windows 10**

- Desktop Duplication on a rotated display and on several displays.
- An indirect display on the console, with Microsoft's IddCx sample driver; USB, wireless and virtual monitors
  (`rdp-plan.md` §8.1).
- 10240 with two monitors of different scale, against Windows' own DWM (`dpi-plan.md` §9).
- 10240, the inverting text cursor since build 209 (`magnifier-plan.md` §9; the blend follows from its win32k's table).
- 10240, the pointer while a window is moved or resized since build 222 (`win10-19041-plan.md` §6, 2026-12-25).
- 10240, three dcompsuite cells (`composite.SOURCE_IN.*`) against 10240's own DWM.
- 19041, ghosts in the UIAccess bands; iconic thumbnails and live-preview bitmaps through the ALPC view.
- 19041, a precision touchpad: the VM has none, and Windows cannot inject one there.
- 19041, our dwmapi on hybrid graphics and in a window on a second adapter (`win10-19041-plan.md` §6, 2026-12-23).
- 10240, the frame rate of blt-model DirectX windows with build 218's dwmapi (`win10-19041-plan.md` §6, 2026-12-25).
- 10240, Windows' own dwmapi (32-bit programs) gets our DWM's last two colorization parameters in Windows 7's meaning (#127),
  so a program that saves back what it read writes `EnableWindowColorization` = 50 and `ColorizationGlassAttribute` = 0. Our
  DWM reads neither; Windows' own would.
- The vertical blank wait of build 189 on 10240 (`win10-19041-plan.md` §6, 2026-12-23): only host tests ran.
- 19041, `EnableResizeOptimization` = 11 with no `ResizeTimeoutModern` (UWP timeout 0): Settings gets 12 XAML ticks a
  second in a drag under OpenDWM, 28-66 under Windows' DWM. Not explained; with 1000, or explorer's default, it gets 70
  (`win10-19041-plan.md` §6, 2026-12-23).
- Whether #143 (`DwmpEnableDDASupport`) alone, with nothing else in its batch, makes dwmcore render
  (`dwmapi-stubs-plan.md` §3.1).

## Not explained or not known

- 19041, three wucsuite cells differ by 1.6-2.6 levels (`blur.soft`, `blur.hard`, `chain.tint.acrylic`), and the
  `nest.both.up.back` input case was not looked at closely (`dcomp-plan.md` §11.4).
- Windows 7: after Flip3D our DWM uses about 29 MB less private memory than the original. It does not grow.
- 10240: what accent state 3 with flag 4 draws, and whether a monitor change rebuilds flag 4's fills (`accent-plan.md`
  §3).
- Remote Desktop: whether the driver takes the frame escapes from any process, and whether a connection waits for gdi32
  #1014.
- Flip3D: which policy, if any, Windows 7's explorer sets on its taskbar (`flip3d-policy-10240.md` §5).

# Display scaling, mixed DPI and live DPI changes

**Status: done 2026-12-23** (build 182), on 10240 and 19041-19045, with one and two monitors. The unabridged log is in
`../../opendwm-backups/2026-12-23-plans/`.

Addresses are 19041's unless another build is named.

## 1. Goal

On every build with mixed DPI:

- a window that is not aware of its monitor's DPI is stretched to the size win32k gives it, in the right place, and its
  input lands where it is drawn;
- each window's Windows 7 frame has the size Windows 7 gives it at that window's DPI;
- both follow a live change of the scale, or a move to another monitor, at once.

Windows 7 keeps one DPI for the session.

## 2. What Windows does

### 2.1 win32k tells the DWM, per window

`DwmAsyncNotifySpriteDPIChange` comes when a window gets its sprite, changes monitor, or its monitor's DPI changes. A live
change is this message and nothing more. It can come after the first UpdateSprite.

19041, id `0x40000052`, 52 bytes, the sprite at `+4`:

| Offset | Field |
|---|---|
| +12 | double: the scale to draw at, the monitor's DPI / the window's; 1.0 for a per-monitor window |
| +20 | the monitor's DPI |
| +24 | the DPI of the frame: the monitor's, but the system's for a per-monitor (v1) window without non-client scaling |
| +28 | POINT: the monitor's origin in the window's coordinates |
| +36 | POINT: the monitor's origin in physical pixels |
| +44 | the window's own DPI (0: per-monitor v1) |
| +48 | flags: 1 uniform space, 2 per-monitor v2, 4 a child window at a DPI boundary |

10240, id `0x40000053`, 40 bytes: the sprite `+4`, the awareness `+12` (0 unaware, 1 system, 2 per-monitor), the monitor's
DPI `+16`, the two origins `+20` and `+28`, and at `+36` whether a per-monitor window has non-client scaling. The scale is
derived: unaware dpi / 96, system-aware dpi / the system's, else 1.

### 2.2 The DWM scales, the kernel maps input

- **Place:** (window's left/top − logical origin) × scale + physical origin, each step rounded.
- **Input:** 19041's kernel makes the window's transform itself. 10240's udwm calls user32 `UpdateWindowTransform`.

### 2.3 The frame's metrics

19041 uses `GetSystemMetricsForDpi` with the frame's DPI wherever Windows 7 used `GetSystemMetrics`, and picks the glyphs
per window. 10240 scales the system's metrics. The theme is not loaded per DPI: Windows 7's `aero.msstyles` has the glyphs
for four sizes, and we load all four.

### 2.4 Child windows and GDI scaling (19041 only)

- **A child of another awareness than its parent** has a sprite of its own and flag 4. Its node is scaled by child scale /
  top-level scale, and each window's rectangles are read in its own DPI context.
- **GDI-scaled windows** draw into a larger surface. win32k already multiplies the sprite's rectangles; only what is read
  from user32 needs it.

On 10240 awareness is per process, and there is no GDI scaling.

## 3. Before (build 162)

The message was dropped, so no window was ever scaled on Windows 10, every frame had the session's one DPI, and dwm.exe
was only system-DPI-aware.

## 4. Design

- **One OpenDWM message on every build:** `0x4F000026`, 48 bytes, `{id, hSprite, scale, dpiFrame, ptLogical, ptPhysical,
  dpiWindow, flags}` (`dwmredir/src/RedirectionCommands.h`). 19041's is a data row, 10240's the op `OpWindowDpi`.
- **The DPI belongs to the window** (dwmredir's context, udwm's `CWindowData`). Until a message comes, and always on
  Windows 7, it is the session's, so Windows 7 is the same code with constant input, not a branch.
- **Metrics in one place:** `udwm/src/platform/FrameMetrics.h`. The system's DPI: Windows 7's values, untouched. Else the
  `*ForDpi` functions from 1607 on, and the system's values × dpi / system DPI on 10240.
- **dwm.exe sees physical pixels:** its manifest is per-monitor aware.

dwmcore needs nothing.

## 5. Decisions (the user, 2026-12-23)

- **S1. 10240 too:** one translator op and the metrics fallback, and one path instead of two.
- **S2. Frames of per-monitor v1 applications without non-client scaling: as Windows**, at the system's DPI, because win32k
  lays the window out with those margins.
- **S3. Child windows at a DPI boundary, and GDI-scaled applications: yes**, on 19041.

## 6. Steps

All done: **0** ground truth (`tools/win10/dpiprobe/`), **1** the message, **2** place and scale, **3** frames per window,
**4** what is not a window's frame (Snap sheet, ripples, thumbnails, dwmapi's hit test, ghosts, the hang dialog), **5**
child windows and GDI scaling, **6** two monitors, 10240, soak.

## 7. Answers

- **Q1.** With the per-monitor manifest top-level windows are in pixels, but 19041 gives an unaware child of an aware
  window in the child's own coordinates.
- **Q2.** A scale change also rereads the settings and rebuilds the display set. No wrong frame was seen.
- **Q3.** Our `UpdateWindowTransform` call does no harm on 10240: every click lands.
- **Q4.** `ChildMoveSize`'s rectangles for a GDI-scaled window are multiplied like the sprite's.
- **Q5.** A ghost has the DWM's own awareness on 19041. On 10240 it has its hung window's, so its rectangle is in that
  window's coordinates.

## 8. Pitfalls

- **`m_rcWindow` is not a screen rectangle.** At 100% the two are equal, so a wrong use shows only at another scale. Host
  tests use an origin off zero and a scale.
- **Two monitors in the VM:** with it off, `vmcli <vmx> MKS SetNumDisplays 2`; then in the guest
  `VMwareResolutionSet.exe 0 2 , 0 0 1718 929 , 1718 0 1600 950`. Set it back to 1 afterwards.

## 9. Findings log

References: `shared/dpi19041/`, `shared/dpi10240/` (`windows*`: Windows' own DWM).

### 2026-12-23, results

- Every awareness is drawn at the right place and size, and clicks land, on both builds, with the second monitor on either
  side and either one the larger, maximized, dragged across, and through live changes of either scale.
- **Handles:** flat on 10240. On 19041 they grow by one registry key per change, at the same rate under Windows' own DWM.

### 2026-12-23, differences and oddities

- Windows leaves an unaware child blank after it leaves its parent and comes back; ours draws it.
- DirectX or DirectComposition content in a child of another awareness shows only its GDI background in some places, in
  the same places as under Windows' own DWM.
- A per-monitor v1 window's ghost on 19041 has a taller caption than the window, as Windows' own.
- **Flip3D on 19041** needs OpenDWM to register Win+Tab before Explorer does. After a `dwmswitch` Win+Tab stays Task View
  until the guest restarts.
- 10240's `GetWindowRect` gives the hang dialog in the *dialog's* coordinates, so `WerHang::PlaceDialog` uses frame bounds,
  which need the dialog visible: on Windows 10 it is shown first and then placed.

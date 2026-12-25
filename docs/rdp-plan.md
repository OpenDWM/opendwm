# Remote Desktop: a composed remote session, and OpenDWM's rdsdwmdr

**Status: done** on 10240 and Windows 7 (2026-11-28) and on 19041-19045 (2026-12-22). A remote session has one of two
displays: the remote display driver, whose frames go through rdsdwmdr (§1-§7), or 19041-19045's default, the WDDM remote
display (§8). Open items: `open.md`. The unabridged logs are `rdp-plan.md` and `rdpidd-plan.md` (§8's) in
`../../opendwm-backups/2026-12-23-plans/`.

Addresses are 10240's; in §8, 19041's.

## 1. Goal

An RDP session looks as the console does: composed, with Windows 7's frames, glass and animations. A session that moves
between the console and RDP stays composed both ways.

**Windows 7 too** (the user, 2026-11-28): a remote session composes on the server and goes out through OpenDWM's rdsdwmdr
instead of Windows 7's DWM remoting, so any client sees the composed desktop. This changes what a Windows 7 remote session
shows, by the user's decision.

## 2. How a remote session reaches the client on 10240

| Step | Who | What |
|---|---|---|
| The display | win32k, termsrv | The RDP user-mode display driver, device string **"RDPUDD Chained DD"**. It draws into a GDI surface that the encoder reads |
| A target for it | dwmcore | `CDWMOffScreenSwapChain`: a section of 4 × width × height bytes, handed to `rdsdwmdr!DwmIndirectCreate` |
| Each frame | dwmcore → rdsdwmdr | The dirty rectangles are copied into the section, then `UpdateSurface` |
| Into the display | rdsdwmdr | Start-of-frame escape, `BitBlt`s into the display DC, end-of-frame escape |

No swap chain and no vblank: rdsdwmdr's own thread paces the frames, every `DWMFRAMEINTERVAL` ms (31 by default).

## 3. rdsdwmdr.dll

`rdsdwmdr/docs/rdsdwmdr.md`: exports, the interface, the escape payloads (`ExtEscape` 0x101C) byte by byte. Two private
imports are runtime bindings: gdi32 #2000 `CreateDCExW` and #1014 `DwmCreatedBitmapRemotingOutput`.

## 4. Across Windows versions

| Build | The path |
|---|---|
| Windows 7 | No rdsdwmdr of its own; ours takes over from its DWM remoting (§4.1) |
| 10240 | §2 |
| 19041-19045 | §2, the same payloads, but only under the policy `fEnableWddmDriver` = 0. The default is the WDDM remote display, which does not use rdsdwmdr (§8) |

### 4.1 Windows 7

Its win32k redirects windows in a remote session for a composing DWM, with section surfaces and `DwmAsyncDirtySprite`,
which dwmcore already reads. What differs:

- **The device** is "RDPDD Chained DD". It does not know escape 0x101C, so there are no frame escapes and no #1014.
- **The display DC** is made with `CreateICW(device, device)`. A `CreateDCW` DC on a display is the *desktop window's*,
  which the DWM redirects, so nothing drawn there reaches the client. 10240 avoids that with #2000's flag.
- **The adapter** is the console's: the render adapter found by LUID through the display-device interfaces and
  `D3DKMTOpenAdapterFromDeviceName` (`RemoteOutput::OpenRenderAdapter`). Every build takes this path, because Windows 7
  has no `D3DKMTOpenAdapterFromLuid`.
- **The colour depth** must be 32 bpp. A `ColorDepth` policy of 4 caps a session below it.
- **While another desktop has the input** (a UAC prompt), win32k draws on the display itself. rdsdwmdr copies nothing then
  and sends the whole surface afterwards.

## 5. Decisions

The user's, 2026-11-28.

- **D1. A sixth module, `rdsdwmdr/`**, re-implemented from 10240's. dwmcore loads it from its own folder, never
  System32's. It keeps GDI and the escape protocol out of dwmcore.
- **D2. The desktop first.** RemoteApp's window surfaces come later or never.
- **D3. 10240's interface between dwmcore and rdsdwmdr**, ours to change from then on.
- **D4. Windows 7 too.** Each build's device string, and whether it has the escapes, is data.
- **D5. The output is recognised by its device string**, not by dxgi's private `IDXGIOutputDWM`.
- **D6. The WDDM remote display (RdpIdd)** is not rdsdwmdr's work: §8.
- **D7. When a remote session composes.** Windows 7 keeps its rules: the client allows desktop composition and themes, the
  server's policy allows it, and it is not RemoteApp. Its fourth check, the WPF channel, is gone, because it only said
  whether the client could draw Windows 7's remoted scene. Windows 10 builds have no remote rules. Every way composition
  is turned off stays.
- **D8. Windows 7's DWM remoting is removed** (`CMilTsTransport`): it sent our commands to the client's own dwmcore, a
  mixed stack.

## 6. Open and not known

What is open is in `open.md`. Not ours: Windows Media Player's video is the client's multimedia redirection. With
`videoplaybackmode:i:0` it plays through our composition.

## 7. Steps

All done. The WDDM remote display has its own (§8.7).

1. **Ground truth.** `tools/win10/rdpprobe/`. On both systems the console's adapter renders, and the remote display is a
   GDI device with a DXGI output that has no modes. `QUERYESCSUPPORT` answers 0 for 0x101C even where it works. Both VMs
   have a second account for remote sessions; its sign-in disconnects the console account's session.
2. **The module** (`rdsdwmdr/docs/rdsdwmdr.md`). Differences from 10240's on purpose:
   - a missing output reports `DXGI_ERROR_NOT_FOUND`;
   - the DIB section no longer leaks, and rdsdwmdr owns the section's handle;
   - no RemoteApp interface and no traces;
   - on Windows 7, no escapes and no gdi32 #1014.
3. **dwmcore:** the display set takes the remote display by its device string, and
   `dwmcore/docs/CDWMOffScreenSwapChain.md`.
4. **dwm.exe:** the remote display passes the capability check, which refuses a display without the WDDM flag
   (`0x4000232F`). 10240's win32k reports no protocol change, so a remote session is on the console protocol
   (`dwm/docs/dwm.md` §6).
5. **10240's VM:** composed, smooth, reconnects, a new size. The present history and the token thread open the *render*
   adapter for the remote display, because its DC has none.
6. **Windows 7** (§4.1).
7. **Later builds:** a row in `platform/RemoteDisplay.cpp` (dwm, dwmcore) and a build range in rdsdwmdr's
   `HasFrameEscapes`. 19041-19045's path is 10240's.

## 8. The WDDM remote display (RdpIdd): composing an indirect display

Done 2026-12-22 (build 151): an RDP session to 19041-19045 with Windows' default settings composes under OpenDWM, without
the policy `fEnableWddmDriver` = 0. Addresses are 19041's unless a module or "ours" says otherwise.

### 8.1 Goal

An RDP session with Windows' default settings composes as the RDPUDD path does, and moves between the console and RDP both
ways. RdpIdd is an indirect display driver (IddCx), the same model as USB, wireless and virtual monitors, so those should
work too (guess: none was tried).

### 8.2 What 19041 does

- **termsrv chooses the path** once per listener start: WinStations' `LoadWddmIddDriver`, else the policy
  `fEnableWddmDriver`, else on. Event 263 of the RemoteConnectionManager log names WDDM mode.
- **The session's display** is `\\.\DISPLAY<n>` "Microsoft Remote Display Adapter", attached and primary at the client's
  size, 32 Hz. Each connection gets new device names and a new adapter LUID.
- **Its DXGI output belongs to the render adapter** (VMware's), while its GDI name opens the indirect adapter. That
  adapter's type has bit 6, `IndirectDisplayDevice`.
- **Windows' DWM composes it as a display** and does not load rdsdwmdr. dxgi hands a full-screen chain on an indirect
  output to RdpIdd's swapchain.
- **RdpIdd fails on its own sometimes:** system event 10111 is its failure, not OpenDWM's.

### 8.3 What stood in OpenDWM's way

Four Windows 7 assumptions, each fixed in dwmcore (§8.4):

1. The output's GDI name must open the DXGI adapter's own LUID.
2. A display with `DISPLAY_DEVICE_REMOTE` that is not the remote display driver is a mirror: no composition.
3. A display's adapter is its output's.
4. The token thread and the present history open the adapter from the display's DC, here the one that renders nothing.

### 8.4 The approach

**An indirect display is a display like the others whose adapter is its DXGI output's**, the render adapter, with a
normal `CDWMSwapChain` on that output. The kernel recognises it (`KMTQAITYPE_ADAPTERTYPE`), not a device string; Windows
7 has no such query, so nothing is indirect there. The code: `dwmcore/src/platform/Adapters.*`,
`CDXGIAdapterLimited::Initialize`, `CDisplaySet`, `RemoteOutput::OpenRenderAdapter`, `platform/IndirectPresent.*`.

**Rejected:** composing off screen and sending frames through rdsdwmdr to RdpIdd. It is a private protocol between two
Windows modules that Windows' own DWM does not use for the desktop.

### 8.5 Decisions (the user)

- **I1. The approach: §8.4** (2026-12-21).
- **I2. Every indirect display**, not only RDP's (2026-12-21).
- **I3. `dwmswitch` does not touch the policy** (2026-12-21).
- **I4. OpenDWM starts composition without an attached display**, on every build (2026-12-22), as Windows 10's DWMs do.
  RdpIdd's monitor arrives only after the DWM has started. When the first display comes after such a start, dwm.exe
  restarts composition once, because udwm reads its texture limits at start.
- **I5. dwm.exe hosts the session's display broker** on 19041-19045 (2026-12-22). win32k forwards the monitor's arrival
  and every `SetDisplayConfig` to a broker that the session's DWM hosts; without it the monitor never gets a mode. The
  broker is Windows' own module (`DispBrokerDesktop.SessionBrokerInstance`). Rejected: committing the layout ourselves,
  which copies a private protocol. Its interface is undocumented, so a later build is checked before it joins the range.

### 8.6 Answers

- **Q1. Do our frames reach RdpIdd?** Yes, once the monitor has a mode. After a swapchain's first frame RdpIdd sends only
  each frame's *changed rectangles*, and Windows 7's `Present` passes none, so an indirect display presents through
  19041's `IDXGISwapChainDWM1::PresentDWM`.
- **Q2. Pacing:** about 32 composed frames a second while the screen changes, none while nothing does.
- **Q3. Resize:** each new size gives a new display set and chain.
- **Q4. `/multimon`:** two displays, a chain each, windows drawn whole across both.
- **Q5. No display attached** in early probes: Q7.
- **Q6. The indirect adapter answers** driver version 1300 and its render adapter's UMD. `CDisplaySet` takes the render
  adapter's.
- **Q7. What makes the monitor arrive:** a started DWM (I4) and the display broker (I5).
- **Q8. A session keeps the display path of its first remote connection** (guess: until it ends), under Windows' DWM as
  well. One that had RDPUDD does not take RdpIdd, nor the reverse. Tests of one after the other need a fresh session.

### 8.7 Steps

1. **Ground truth:** done (§8.2, §8.3).
2. **Recognise indirect displays:** done, build 143.
3. **Present:** done, build 150.
4. **Sessions and modes:** done, build 151: console → RDP → console, disconnect and reconnect, resizes, `/multimon`, both
   accounts in turn, and RDPUDD under the policy.
5. **Close:** done; the VM's policy is removed.
6. **A console indirect display:** optional, not done (`open.md`).

### 8.8 Findings log

#### 2026-12-22, a session without a display

- A display set without displays counts no render failure. Five failed frames had turned composition off in a loop.
- **CoreMessaging's message loop has another layout on 19041:** `Run` is at `+0x18` and `+0x20` is `Wait` (10240: `Run` at
  `+0x20`). Calling the wrong one was the fault on every session DWM's exit.

#### 2026-12-22, the sign-in session that never ended

A connection signs in through a temporary session. Our DWM unregistered from win32k before it exited, and on 19041 the
system input thread's end then waits for itself, which left the session "Down" until a guest restart. OpenDWM now exits
registered, as Windows' own does (`dwm/docs/CSessionPort.md`).

#### 2026-12-22, notes for testing

- **Removing the policy after a boot with it needs a restart of the TermService**, not only of the listener. Otherwise
  every connection drops at once, under Windows' DWM too.
- 10240's mstsc sends no new layout when its window is maximized. A client over mstscax's control does.

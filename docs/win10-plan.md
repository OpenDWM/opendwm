# Plan: OpenDWM on Windows 10 build 10240

**Status: done.** OpenDWM runs as the session's DWM on the 10240 VM, day to day, with DirectComposition content. This
file keeps what still matters: the design (§2), the import rules (§3, §5), the DX content paths (§4), and the findings
later work relies on (§6). Later builds: `win10-19041-plan.md`. The unabridged log up to 2026-12-23 is in
`../../opendwm-backups/2026-12-23-plans/`.

## 1. Goal and non-goals

**Goal (met):** on a Windows 10 1507 x64 VM our modules compose the desktop: GDI and USER windows with correct content,
position and z-order; frames, glass and colorization from the **Windows 7 `aero.msstyles` loaded from a file**; ten
minutes of normal use; and the session handed back without a reboot when our DWM stops.

**Non-goals then, done since:** DirectComposition (`dcomp-plan.md`), windowed DX content (§4), the magnifier
(`magnifier-plan.md`), accent policies (`accent-plan.md`), remote sessions (`rdp-plan.md`), mixed DPI (`dpi-plan.md`),
Flip3D, Peek and thumbnails under 10240's shell, 10240's private dwmapi exports (`dwmapi-stubs-plan.md`), builds
19041-19045.

**Still out:** a 32-bit build of our dwmapi (assessed and deferred: `dwmapi/docs/x86.md`).

## 2. The core insight: keep the stack, replace the floor

Windows 10 does not break the contracts between our modules. It breaks the contracts with the OS, the floor under the
stack. Every adaptation goes into a thin, named platform layer per module; what users see stays Windows 7's.

| # | Contract | On 10240 |
|---|---|---|
| K1 | **win32k → DWM window stream** (LPC on the session port, `dwmredir/docs/dwmredir.md` §5) | Still there: same senders, same 0x28-byte header. IDs renumbered, payloads grown, 32 new types. Translated. |
| K2 | **Redirection surfaces** (gdi32 `DwmHLSurf*`, `DwmGetSurfaceData`, present history) | Surfaces unchanged. The present history now comes through the DirectComposition kernel (§6, Phase 4). |
| K3 | **Becoming the compositor** | dwminit, inside winlogon, launches `dwm.exe` as `DWM-n`. `RegisterSessionPort(port)` needs the Window Manager SID and a vacant slot; `DwmKernelStartup()` starts redirection. |
| K4 | **Theme** | The system theme is Windows 10's, so ours comes from a file. |
| K5 | **Linker-level imports** | Some gone; some ordinals silently bind to other functions (§3). |
| K6 | **dwmapi → DWM port** | Fixed name `[\Sessions\<n>]\Windows\DwmApiPort`, the same port as K1's. Request IDs renumbered. dwminit is a client too. |

One binary per module runs on every supported build. The platform layer picks its path from the build number at startup.

### K1 decision: a message translator

dwm.exe's port thread receives the build's real messages. A table-driven translator (`dwm/src/platform/Translate.cpp`,
one `Messages<build>.inl` per build) rewrites each into Windows 7's ID and layout before the unchanged dispatch.

- It converts renumbered IDs and grown structs. Kernel payloads mostly only appended fields, so most rows truncate.
- Types Windows 7 has no counterpart for are dropped, or answered when they are sync, so no sender ever blocks. Those
  the stack does need become OpenDWM's own messages (`0x4F00xxxx`).
- The same pattern serves K6: dwmapi's and dwminit's requests are mapped, or answered "not supported" at once.
- A build without a table gets none: async messages are dropped and sync ones answered.
- A message is widened only when a feature needs one of its fields, and that form is then its only one (user,
  2026-11-15).

## 3. Import audit (against 10240.16384)

`tools/win10/audit_imports.py` checks every static import and every `Bindings.inl` line on every build it is for (the
`<module>_audit` tests). `docs/imports.md` is the full list. What the port had to handle:

| Category | Imports |
|---|---|
| **Gone** | user32 `DwmStartRedirection`, `DwmStopRedirection`, `CheckDesktopByThreadId`; all `SfmDx*` |
| **Replacements** | user32 `DwmKernelStartup`, `DwmKernelShutdown` (both `BOOL(void)`), `CheckProcessSession(pid)` |
| **Ordinals that bind to another function** (the loader succeeds) | dwmapi `@118` = `DwmDetachMilContent`, `@119` = `DwmEnableBlurBehindWindow`; gdi32 `@1011` = `AbortDoc`; shlwapi `@559` → `SHUNIMPL` |
| **Same ordinal and name, other signature** | gdi32 `@1007` `DwmHLSurfGetDirtyRgn`: nine arguments, Windows 7 has five. The audit cannot see this |
| **Same name, other signature** | user32 `RegisterSessionPort(port)`, without Windows 7's event; `GetWindowCompositionInfo` writes 40 bytes, Windows 7's 12, and only the flags and the NC rendering policy mean the same |
| **Unchanged** | gdi32 `@1000`-`@1006`, `@1008`-`@1010`; user32 `@1553`/`@1554`; dwmapi `@124`; comctl32 v6 `@345`; oleaut32 `@2`/`@6` |

What replaces a missing import on 10240 is in each module's `src/platform/Imports.cpp`. The rule that follows: **never
bind an ordinal the audit has not checked on that build.**

## 4. Phases

### Phase 0: ground truth from 10240

Binaries, `.i64`s with public PDBs and exports in `shared/dll/win10_10240/`. The answers to Q1-Q6 are in §6.

### Phase 1: file-based theme

`src/platform/ThemeSource.{h,cpp}` in udwm and dwm (`udwm/docs/udwm.md` §18), two backends:

- `System`: Windows 7's calls. Windows 7 always uses it, because its uxtheme has no file loader and its system theme is
  already the right one.
- `File`, the default on audited builds: uxtheme ordinals 7, 92 and 16, bound at runtime, on
  `<image dir>\theme\aero.msstyles`.
- Settings in the user's `Software\Microsoft\Windows\DWM`, then HKLM's: `ThemeBackend` (0 by build, 1 System, 2 File),
  `ThemeFile` (in `HKLM\SOFTWARE\OpenDWM` until 2026-12-24, §6). A system `WM_THEMECHANGED` is ignored unless our file
  changed.

**The theme file is ported; uxtheme is not patched.** Windows 10's loader requires an `AMAP` resource
(`CVSUnpack::LoadAnimationDataMap`), and `BCMAP` must then have an entry for its class, or the loader reads past an
array. `tools/win10/port_msstyles.py` adds both to a copy of the theme. The probe (`udwm/tools/themeprobe`) reads the
same 4,669 values and stream 213 through both backends.

### Phase 2: one portable binary

The static import table holds only what every supported build exports with the same meaning. Each module's
`src/platform/Imports.cpp` *defines* the import symbols later builds lack, so the classes call them unchanged. The shim
calls the original (bound lazily through `Bindings.inl`), a replacement, or fails with a documented code. Host tests run
the Windows 7 path through the same bindings with fakes. `dwm.exe --probe` reports every binding, the modules and the
theme (`vm_probe.ps1`).

**Our dwmapi may replace Windows'.** It exports the union of the export tables; what it lacks is a stub that fails at
once. A Windows 7 NONAME ordinal keeps its number, and names keep their number on later builds, since d3d9 binds #136 and
#137 by ordinal.

### Phase 3: the translator offline, and hosted mode

- `tools/win10/tape10/` records Windows' own DWM's port traffic. `dwm_translate10` translates a tape and `grammar10.py`
  checks the result (the phase's exit: 0 grammar violations).
- **Hosted mode, "frames only"** (user, 2026-11-08): `dwm.exe --hosted` draws the desktop's windows with Windows 7
  frames and empty client areas in a window over the genuine DWM. Only the registered DWM can open redirection surfaces,
  so it has no content. It has no port registration either: an observer polls `EnumWindows` and sends the kernel's
  messages in Windows 7 form through its own port (`Hosted.cpp` in dwm, udwm and dwmredir; `vm_hosted.ps1`).

### Phase 4: takeover

`dwmswitch` or `vm_takeover.ps1` sets a filtered IFEO value (`UseFilter`, subkey `OpenDWM`: `FilterFullPath` System32's
dwm.exe, `Debugger` ours). dwminit then starts our dwm.exe with the genuine token. When the value goes, ours closes its
port and steps aside (§6, 2026-12-12). `DisableSessionTermination = 1` keeps dwminit from giving up after 7 exits in
60 s.

### Windowed DX content on 10240

What a windowed DX application shows, all since 2026-11-27. `tools/win10/dxprobe` is the test case.

- **Blt-model swap chains and plain D3D9** (`REDIRECTED_BLT`, model 3): the token adapter
  (`dwmcore/src/platform/Tokens10240.*`) passes the tokens in Windows 7's form.
- **A. FlipEx swap chains** (Media Player's video). 10240's `DxBindSwapChain` (`0x4000003A`: `{hwnd +4, handle +12}`)
  carries a handle to the swap chain's *composition surface*, opened in our process, and is sent again to every DWM that
  starts.
  - The translator makes it OpenDWM's `0x4F000019`. dwmredir runs Windows 7's flip-model steps, then sends
    `WINDOWNODE_SETCOMPOSITIONSURFACE` (`0x4F44`).
  - dwmcore's window node shows the surface where a flip-model surface goes, clipped to the DX clip, and closes the
    handle. It keeps the last 8 surfaces bound, because Media Player binds a new swap chain for each sample.
  - Never rename the message to Windows 7's `0x4000003F`: a flip-model surface fails the frame there, and the DWM
    crash-loops.
- **B. Vista-blt tokens** (`REDIRECTED_VISTABLT`, model 4) come from D3D9 presents into a window without a redirection
  surface, through dwmapi #100/#101. The adapter passes the ULONGLONG at Windows 7's `+8`, and `CPresentHistory` takes
  it. Seen only for a hidden window (the guest's `aerokeep.exe`).

### Later

Each later feature has its own plan (§1).

## 5. Rules for the port

- **Windows 7's look and behaviour are the same on every build.** A Windows 10 change that alters what a Windows 7 user
  sees is in the wrong layer.
- **One binary per module.** OS differences are runtime choices inside `src/platform/`: no builds per OS, no `#ifdef`s.
  A class that must branch calls into the platform layer and carries `// PORT10:` with the reason (grep for the sites).
- **Everything per OS is data keyed by the build number.** `Platform.{h,cpp}` is one file, identical in every module.
  Supporting a build means adding its binaries to `shared/dll/win10_<build>/`, binding ranges, a message table and an
  attribute table.
- **Static imports are the intersection** of what every supported build exports with the same meaning. A binding's
  ordinal range ends at the last audited build; `PLATFORM_LATEST` is for names only.
- **10240 facts come from 10240 binaries**, never from the host's own Windows or memory. Mark the rest `(guess)`. The VM runs
  serviced builds and `shared/` holds RTM ones: check a fact a takeover contradicts against the guest's own files first.
- **System code is never patched**, not even in our own process.
- The CRT rules stay (root `AGENTS.md`).

## 6. Findings log

One entry per finding, and only what is still true. Implementation details are in the class docs.

### Phase 0 answers (2026-11-07)

- **Q1, the window stream.** `tools/win10/msgmap.py` compares the senders. The sprite family (`0x02`-`0x07`) keeps its
  IDs; the child family moved up by one (`0x10` → `0x11`, ...).
- **Q2, surfaces.** gdi32 `@1000`-`@1010` and `DWMSURFACEDATA` are Windows 7's.
- **Q3, becoming the DWM.**
  - dwminit calls `CreateProcessAsUserW(DWM-n token, L"dwm.exe")` on `Winsta0\Default` and starts it again when win32k
    asks winlogon to (message `0x406`). After 7 failures in 60 s it falls back to the basic display driver.
  - `RegisterSessionPort` needs the Window Manager SID and no registered DWM.
- **Q4, present history.** Since Windows 8 a token has a `UINT64 CompositionBindingId` after `TokenSize`, so its union
  starts 8 bytes later.
- **Q5, dwmapi** connects straight to `DwmApiPort`, without uxsms. dwminit uses the same port, and winlogon stalls if we
  do not answer it.
- **Q6, uxtheme** ordinals 7, 16 and 92 are `GetThemeDefaults`, `OpenThemeDataFromFile` (4th parameter `fClient`: pass
  `TRUE`) and `LoaderLoadTheme`. **On Windows 7, 92 is `GetBufferedPaintTargetDC`**, and there is no file loader.
- Windows 7 themes a process only once it has had a window (`IsAppThemed`), so a console probe must create one.

### The translation table (2026-11-08)

`Messages10240.inl` has one row per message. What is not obvious from it:

- On 10240 **dwmredir owns the port**, and win32k's stream and dwmapi's requests both arrive on it. SDDL:
  `D:(A;;0x001F0001;;;SY)(A;;0x00020001;;;WD)(A;;0x00000001;;;AC)`.
- User rows count the 8-byte command prefix (id and `HRESULT`) in their sizes.
- NotifyMinimizing (`0x01`) is sync on 10240 and async on Windows 7: answered, then dispatched.
- The kernel's sync requests have no timeout. Every unknown one must be answered.
- 10240's 32-bit dwmapi sends shorter forms with 4-byte handles, e.g. Peek's: they are answered `E_NOTIMPL`.
- **Composition attributes are renumbered from 8 on**, because Windows 8 dropped `FLIP3D_POLICY`. The build's attribute
  map translates them, and dwmapi has its own table (`Attributes<build>.inl`).

### Hosted mode's findings (2026-11-08), true in a takeover too

- 10240's `ProductPolicy` has no `...-CompositionAllowed` and no `...-ThumbnailsAllowed`: missing means allowed
  (`Licensing.cpp`).
- Task View owns Win+Tab, so a taken hotkey is skipped instead of ending the process.
- A window target's `CopyFrontToBackBuffer` ends the render thread, so hosted mode leaves usage `0x400` out.

### Phase 4 part 1: becoming the DWM (2026-11-08)

- Clients are admitted with user32 `CheckProcessSession(pid)`, as 10240's DWM does. `DWM-n` cannot open other users'
  threads.
- With `HKLM\SOFTWARE\OpenDWM\LogDir` set, each module logs there (`dwm.log`, `udwm.log`, `dwmcore.log`).

### Phase 4 part 2: window content, the token adapter (2026-11-08)

- win32k still queues GDI dirty tokens and dxgkrnl the present history, but 10240's DirectComposition kernel collects
  both (`CTokenManager`) and hands them to the DWM per composition frame. A DWM thread sits in `NtTokenManagerThread`;
  each frame goes `BeginFrame` → `GetConnectionBatch` → `GetFrameLegacyTokens` → confirm and retire, or discard.
  `dwmcore/src/platform/KernelFrame.*` runs the cycle, `Tokens10240.*` translates the tokens, and dwmcore's Windows 7
  calls get Windows 7's form.
- `REDIRECTED_GDI` (model 1), most GDI updates here, has a scroll rectangle and offset before its dirty regions. The
  adapter drops them and adds the scroll rectangle as one more dirty rectangle.
- Rejected: forcing write-to-screen on every surface, and polling dirty regions.

### 2026-11-10, bindings and tables keyed by build

The two build flavours became one, with the platform layer always compiled. Message IDs and ordinals are only valid on
the builds they were audited for.

### 2026-11-13, the OpenDWM protocol version

Our dwmapi speaks Windows 7's language, says so in a versioned hello, and skips the translator (`protocol.md`). It keeps
a connection only with a DWM that answers the hello, so Windows' own DWM is no DWM for it.

### 2026-11-13, `dwmswitch` and input idle

dwminit waits with `WaitForInputIdle(INFINITE)` for the process it starts, holding a lock that sign-in and shutdown need.
Only a thread waiting for *input* ends that wait; `WaitForSingleObject` does not. A launcher must do both.

### 2026-11-13, desktops

- Windows 7's win32k composes one desktop at a time. 10240's composes all of them and tells the DWM which to show
  (DesktopCreate `0x0E`, DesktopFree `0x10`, the sync DesktopSwitch `0x0F`).
- OpenDWM has its own switch message, `0x4F000010`. dwmredir makes the windows of other desktops invisible
  (`CMilWindowManager::DesktopSwitch`, `IsOnHiddenDesktop`) and udwm hears `ShowHide`, so udwm did not change. A window
  belongs to the desktop window it hangs under.
- No switch is sent at a DWM start, so dwm.exe asks user32 `GetDesktopID` and sends itself one.
- Per-desktop visual trees were rejected: Peek, Flip3D and the 3D windows share one scene root.
- **Shell windows** (2026-11-14): win32k sends one ShellWindowChange per desktop at a DWM start. The translator keeps
  each desktop's and passes on the shown one's.

### 2026-11-13, the user's settings

- `DWM-n`'s `HKCU` is `.DEFAULT`. dwminit duplicates the user's two DWM keys into the DWM's process (`0x20000002` at
  sign-in and at every DWM start; `0x20000003` at sign-out).
- **dwmredir holds the keys, readers ask for a duplicate** (`dwmredir/src/platform/UserKeys.h`; readers in dwm and udwm,
  `src/platform/UserKeys.*`). A push message was rejected: dwminit's arrives before udwm listens.
- The keys arrive after the DWM's start, so each handover also re-reads the preference and policy bits and becomes a
  Windows 7 settings change (metrics, shadows, colorization).
- Still on `.DEFAULT`: dwmcore's per-display ClearType levels and Avalon.Graphics, which are not under those keys.

### 2026-11-14, show desktop, Peek and Flip3D with 10240's explorer

- **Causes 1-3** (fixed): our dwmapi gave the kernel Windows 7's attribute numbers, so "excluded from Peek" failed and
  "disallow Peek" cloaked the window; the Peek row had the wrong sizes; the last desktop's shell window won.
- **Cause 4:** `GetWindowCompositionInfo`'s `+8` is the accent state on 10240, not the Flip3D policy. dwmredir copies
  back only the two fields that mean the same.
- **`DWMWA_FLIP3D_POLICY`** (2026-12-09, protocol 1.2): kept in a window property on every build and sent to our DWM
  directly (`flip3d-policy-10240.md`).

### 2026-11-14, cloaked windows: 10240's model

A cloaked window is visible but not drawn. It keeps its visual at its place in the z-order, because explorer names a
cloaked window as the one Peek goes under. OpenDWM's attribute `0x4F`, `IDwmWindow::IsCloaked` and
`IDwmRedirectionClient::CloakChange`; the start state is composition info flags `0xC00`. "Cloaked is hidden" was tried
first and broke Peek. 10240's cloak animations are not in this stack.

### 2026-11-14 and 15, user decisions

- OpenDWM is its own project: our modules only have to work with each other. Windows' own `dwmapi.dll` stays served, as
  the only client for 32-bit applications. No mixed stacks.
- Kernel messages are widened only on need.

### 2026-11-15, Print Screen

A GDI read of the screen sends the sync `0x80000006`, which is Windows 7's request with fields added (`OpCaptureBits`).
A window's capture (`PW_RENDERFULLCONTENT`) is answered `E_NOTIMPL`: Windows 7 has none.

### 2026-11-18, caption icons cut to their first column

Not specific to 10240. `= CMilRectU()` leaves the rectangle uninitialized, so a bitmap realization's new texture started
from garbage bounds. Use `SetEmpty()`.

### 2026-11-21, a DWM restart or switch that left no DWM

- win32k asks winlogon for the next DWM when the old one's last GUI thread ends, *before* its handles are closed. The
  next DWM then finds the port's name taken and exits, and dwminit starts no other.
- So our dwm.exe closes the port before its threads end, and at its start waits up to 20 s for the session's previous
  dwm.exe.
- A recording's end (`tape10_session.ps1`) kills Windows' own DWM and can hit the same race. A guest restart
  recovers. (Open: `open.md`.)

### 2026-11-25, DXGI Desktop Duplication

From Windows 8 on the kernel has no image of its own: it hands duplication clients the frames the DWM presents to it.
While an output is duplicated, dwmcore copies each frame's invalid rectangles into a `CreateSwapChainDDA` chain
(`src/platform/Duplication.*`). `PARTITION_FORCERENDER` makes the next frame a full one. Windows 7 has no Desktop
Duplication at all.

### 2026-11-25 and 27, windowed DX content

§4, "Windowed DX content on 10240". A blt token's `DwmDxBltEvent_<id>` does not exist on 10240; that error is expected.

### 2026-11-27, the magnifier and its slicer

`magnifier-plan.md`. **win32k's system-call numbers are positions in an alphabetical table, so servicing changes them:**
read the guest's own `win32k.sys` (`sliceprobe/svctable.py`).

### 2026-11-27, Remote Desktop

- A console session that took an RDP session back at sign-in was **resolved** by 2026-12-12 (the user).
- **StartupGate:** winlogon waits for the DWM's input idle, so on Windows 10 `Run` first waits, at most 10 s, for the
  first composition decision. Otherwise a new session runs before it is composed.
- **Composition comes back after a session moves.** Three parts: the kernel's `0x40000036` becomes Windows 7's display
  change; dwmcore's `KernelFrame` stops and restarts with the engine, *before* the partition manager is deleted; and
  **CompositionRetry** tries again after 0.5 to 16 s, because the swap chain is unavailable for about a second.
- The ways to turn composition off as a whole stay: the user has not decided on them.
- win32k asks for a new DWM when a session's adapter set changes; seen 5-12 s after some RDP reconnects.
- Remote sessions compose: `rdp-plan.md`.

### 2026-12-03, content rendered on another adapter

A surface realization names its buffer's adapter. WARP clients (explorer's DirectUI dialogs) are opened on that
adapter's device and read back across devices (`dcomp-plan.md` §10).

### 2026-12-07, empty cards in Flip3D

10240 gives layered child windows sprites of their own, so udwm lists them. `QualifiesForView` leaves out `WS_CHILD`.

### 2026-12-07, Aero Peek and the child windows

The same children are in Peek, but nothing of them shows, because their content is drawn under their frame's node. One
difference left alone: the child of a *cloaked* frame can take one of Peek's 10 fading clones from a window behind it.

### 2026-12-08, captures and closing windows

- **Host captures (`vmrun captureScreen`) can show stale frames.** Confirm what is on screen from inside the guest
  (`ddaprobe`, GDI).
- A closing DX or DirectComposition window keeps its frame and content through the animation: the snapshot takes the
  window as it is, and a clone's views copy the target's clip and draw the target through a slot visual
  (`udwm/docs/udwm.md` §16.23, `dwmcore/docs/CWindowNode.md`).

### 2026-12-09, accents and useless tests

Accent policies: `accent-plan.md`. Tests that compared our internals with the original's were removed (root
`AGENTS.md`; backup in `../../opendwm-backups/2026-12-09-tests/`).

### 2026-12-11, transitions, stubs and the accent's blur rectangle

- 10240's transition storyboards all play (`dwmapi-stubs-plan.md` §3.2, `udwm/docs/CTransitionScheduler.md`). An
  application may empty its tree within 15 ms of a close, so the snapshot is rendered at once, and the batch holding it
  takes its place in the kernel's order (`dwmcore/docs/CCrossThreadComposition.md`).
- The taskbar thumbnails' accent is clipped with dwmapi #159 (`accent-plan.md`, "The blur rectangle").

### 2026-12-12, GDI reads of the screen were slow

A capture waits for the present-history token `SCREENCAPTUREFENCE` (model 5) that carries its key. The token adapter
dropped it, so each read waited out 8 frames. Unclaimed fences now expire after 100 frames, as 10240's do.

### 2026-12-12, dwmapi's shell requests (protocol 1.5)

#143, #144, #160 and #161 (`dwmapi-stubs-plan.md`). ChildCreate now carries the window's ExStyle2 (`0x4F000023`), where
bit `0x400000` means immersive: the first kernel message widened on need.

### 2026-12-12, sign-out and shutdown

- winlogon's `0x20000001` becomes Windows 7's exit request, so our DWM ends with the session. (Since build 151 it exits
  *registered*: unregistering hung the process on 19041, `rdp-plan.md` §8.8.)
- CoreMessaging's last `Run(5)` could hang a sign-out while an application's conversation was tracked. Mode 3 returns
  once the queue is empty.
- Event 9002 ("unable to start") is logged in the second of a signed-out session's DWM's exit. No visible effect.
  (Open: `open.md`.)

### 2026-12-12, the IFEO launcher replaced

- With a **filtered** IFEO value, dwminit's create starts our dwm.exe directly, as winlogon's child. An unfiltered value
  matches our dwm.exe too, and no process starts. `dwmlaunch.exe` is only a recording tool now.
- `Takeover::WatchChoice` watches the key: when it no longer names our executable, `CSessionPort::StepAside` closes the
  port and exits still registered, so win32k asks for System32's DWM.
- **Recovery** if `C:\opendwm\dwm.exe` is missing (the session then gets no DWM at all): delete
  `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe\OpenDWM` and the key's
  `UseFilter`.

### 2026-12-22, open: remote sign-in sessions often end at once

A client without network-level authentication gets a sign-in session under our DWM that often ends about 0.3 s after
`DwmKernelStartup` (5 of 16 connections; 0 of 14 under Windows' DWM). Nothing fails in our logs. (guess) LogonUI submits
its default tile, a user with a blank password. Not examined: why only under OpenDWM, and an account with a password.

### 2026-12-22, ghost windows

The kernel's SignalGhost is renamed to Windows 7's, and `dwm/src/platform/WerHang.*` speaks the later `dwmghost.dll`
protocol (`win10-19041-plan.md` §6). One difference is Windows 7's: a crashed program's window gets a ghost that owns the
crash dialog.

### 2026-12-23, a crash event at each switch away, and display scaling

- `StepAside` closed the port under the port thread's wait, whose assertion then broke into no debugger. The thread now
  ends when it has no port.
- Mixed DPI, live scaling and the hang dialog's place on a scaled display: `dpi-plan.md` §9.

### 2026-12-24, the theme settings are the user's

- `ThemeBackend` and `ThemeFile` moved from `HKLM\SOFTWARE\OpenDWM`, which is no longer read for them, to
  `Software\Microsoft\Windows\DWM`: the user's handed-over key, then HKLM's.
- When the keys are handed over or taken back, dwm.exe posts itself a `WM_THEMECHANGED`. Its theme check finds a change
  only if the backend or the file is another, and then udwm reloads. The keys come on the port thread, which also starts
  udwm, so a udwm that loaded the previous user's theme is always there to hear of it.
- Checked in the 19041 VM: a DWM started with `ThemeFile` in the user's key maps that file, and not without it. Not
  tried: signing out and in as a user with other values (host tests only, `ThemeSource_PerUser`), and 10240.
- `ThemeBackend` = 1 with Windows 10's stock Aero theme starts no composition: udwm finds no Windows 7 parts in it
  (`0x80070490`, then `0x88980701`). Build 216 did the same. The theme must have Windows 7's `DWMWindow`
  (`merge_msstyles.py`).

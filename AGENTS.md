# opendwm

An open-source window manager for Windows, and a project of its own. It is built from the Windows 7 x64 DWM: the same
five modules, re-implemented class by class from the originals, with the original's address on each re-implemented
function. A sixth, `rdsdwmdr.dll` (the Remote Desktop output), is re-implemented the same way from Windows 10 10240's.

- **What stays Windows 7's** is what the user sees and does: the look (frames, glass, colorization, metrics,
  animations) and the user-facing functionality, identical on every Windows OpenDWM runs on.
- **What is ours** is everything inside: internals, data layouts, and the contracts between our modules. Our
  modules only need to work with each other. They do not need to work with Windows 7's or Windows 10's own DWM modules
  (`dwm.exe`, `uDWM.dll`, `dwmcore.dll`, `dwmredir.dll`, `dwmapi.dll`, `rdsdwmdr.dll`).
- Where faithfulness and clean code conflict, clean code wins. Win7-only behaviour the project gains nothing from
  (Starter edition checks, for example) can go.

Each module is a standalone CMake project; a root superbuild builds them together (`README.md`: architecture, build
and test commands).

| Folder | Binary | Reference | Role |
|---|---|---|---|
| `dwm/` | `dwm.exe` | 7600 | Supervisor: composition policy, session LPC port, loads the DLLs, ghost windows |
| `udwm/` | `uDWM.dll` | 7600 | Window manager: frames/glass, thumbnails, Flip3D, Peek |
| `dwmredir/` | `dwmredir.dll` | 7601 | win32k window/sprite/surface messages → dwmcore resources |
| `dwmcore/` | `dwmcore.dll` | 7601 | MIL composition engine, D3D 9Ex/10.1 |
| `dwmapi/` | `dwmapi.dll` | 7601 | Client library, session-port client |
| `rdsdwmdr/` | `rdsdwmdr.dll` | 10240 | Remote Desktop output: the composed desktop to the session's display |

Also: `shared/` (read-only: WDK 7.1 `msvcrt.lib`; `shared/dll/<module>/` and `shared/dll/win10_10240/<module>/` hold
the original binaries, IDA databases and exports; the exception is `shared/version.ini`, which the superbuild writes),
`theme/` (Win7 `aero.msstyles` + MUI), `docs/`, `tools/win10/`.

## Where to look

- **One module:** its `AGENTS.md` (conventions, IDA tooling, pseudocode pitfalls, build rules), `docs/` (source of
  truth for layouts) and `docs/plan.md` (status).
- **Cross-module contracts:** `dwm/docs/dwm.md` (startup, session port, messages), `dwmredir/docs/dwmredir.md` §5
  (win32k message grammar), `udwm/docs/udwm.md`, `dwmcore/docs/dwmcore.md`.
- **Windows 10 port (current direction):** `docs/win10-plan.md`. Read it before Win10 work; keep its findings log
  (§6) current.
- **What is open** (bugs, gaps, untested cases, decisions to make), for every module and build: `docs/open.md`.
- **Which build has which import:** `docs/imports.md`, generated from the binaries and every `Bindings.inl`.
- **OpenDWM protocol version** (what our dwmapi and our dwm.exe tell each other when the client connects):
  `docs/protocol.md`.
- **Version block** (one version for all six binaries, `<yyyy>.<build>.0.0 (odwm_<stage>.<yyyymmdd>-<hhmm>)`): the
  shared values are in `shared/version.ini`, and `tools/version.py` turns them into each module's `OpenDwmVersion.h`.
  The superbuild raises the build number once per build. Each `.rc` keeps its original's FileDescription,
  InternalName and OriginalFilename; the `version_block` test checks all six. Where a matching Windows 7 `.mui` sits
  beside one of our binaries (System32 on the Win7 VM), Windows reports that `.mui`'s version strings, but our fixed
  version. Scripts tell our binaries from Windows' by the fixed version (`FileMajorPart`), never by the strings.

## Rules

- **Windows 7's look and behaviour, our internals.** What users see and do stays identical to Windows 7's DWM on every
  build.
  - Additions Windows 7 lacks are welcome (DirectComposition content, cloaked windows, desktops); changes to what
    Windows 7 shows are not.
  - That behaviour is pinned by what users and the OS see: host tests with their own expectations, comparisons with
    the original only of values users or applications get (rendering math, colours, dialog content, dwmapi's local
    results, the composition policy), and VM screenshots. Change it only to fix a bug or to drop what the project
    doesn't need, comment what the original did and why (`// BUG FIX` for fixes), and test the fixed behaviour.
  - Internals are not pinned. No test compares our internal calls, state or message sequences with the original's:
    those failed on every fix and never caught a regression (removed 2026-12-09). A test that fails on a deliberate
    change is deleted or narrowed, never taught an exception, and a test is never a reason to keep an internal design.
- **Our modules, our contracts.** Our modules work with our modules only, so the contracts between them are ours:
  exports, interfaces and vtables, `StartupInfo`, MIL commands, and the messages between our dwmapi and our dwm.exe. A
  change to one lands in every module that shares it, with its docs, in one change. What faces the OS and applications
  is not ours, because the user-facing functionality depends on it:
  - win32k's messages and the replies it waits for;
  - the kernel's DirectComposition stream;
  - what winlogon/dwminit and uxsms expect;
  - dwmapi's exports and results as applications see them;
  - the session-port language of Windows' own `dwmapi.dll`, which our DWM keeps answering: 32-bit applications, and
    applications on a system without our dwmapi, reach it that way;
  - registry values, window classes and registered message names.
- **No mixed stacks.** Our modules never run beside Windows' own DWM modules, with one exception: Windows' own
  `dwmapi.dll` talking to our DWM. Our dwmapi has no DWM unless it is ours. No test, tool or code path serves another
  mix.
- **Original addresses** go in a comment above each re-implemented function, in the module's IDA image base. Name the
  module when citing another module's address.
- **CRT:** system `msvcrt.dll` via WDK 7.1's `msvcrt.lib`. No C++ standard library, no C++ exceptions (SEH only), no
  `vcruntime`/`ucrt`/`api-ms-win-crt-*` imports. Allocate as the module's original does (`WPF::g_pProcessHeap` etc.).
- **Cross-module calls** only through import libraries from each project's `src/import/*.def`. No shared source:
  duplicate a small helper, or propose a root-level folder in the plan first.
- **Protocol version:** a change to what our dwmapi sends, or our dwm.exe accepts, on the session port changes the
  OpenDWM protocol version in both copies of `src/protocol/OpenDwmProtocol.h`. Raise the minor if a peer of the same
  major still works with it, else the major, and add the version to `docs/protocol.md` §5. Sites carry `// PROTOCOL:`.
- New source files go in the project's `src/CMakeLists.txt` explicitly.
- `shared/dll/` is non-redistributable and git-ignored: never commit from it, and never open a `.i64` there in place
  (copy it to scratch first; IDA rewrites databases).

## Windows 10 (build 10240) port

Details in `docs/win10-plan.md`.

1. **Keep the stack, replace the floor.** Windows 10 work starts at the OS contracts: the win32k stream, redirection
   surfaces/dxgkrnl, compositor ownership, the theme, imports. Adaptations live in each module's `src/platform/`; a
   class that must branch calls into it and carries a `// PORT10:` comment. Contracts between our modules may change
   too, when the product needs it ("Our modules, our contracts").
2. **One binary for Win7 and every later build.** Every per-OS choice is keyed by the build number
   (`src/platform/Platform.h`, identical in all six modules). Static imports are only exports every supported build
   has with the same meaning; the rest is bound with `GetProcAddress` from `src/platform/Bindings.inl`, whose lines
   each name a build range. No OS-specific builds and no build flavours (the `faithful` flavour was removed
   2026-11-10). After changing an import or a binding, regenerate `docs/imports.md` (`audit_imports.py --markdown`).
3. **Windows 7's look stays pinned on every build.** `src/platform/Imports.cpp` defines the imports later builds lack;
   the host tests run its Win7 path with fake bindings (`Platform::SetOsBuildForTests`). A Win10 change that
   alters what a Windows 7 user sees is in the wrong layer.
4. **10240 facts come from 10240 binaries** (`shared/dll/win10_10240/`, binary + `.i64` with public PDB), never from
   the host's own Windows or memory. Mark unverified claims `(guess)`.
5. **No ordinal binding without the audit.** Some Win7 ordinals bind silently to unrelated Win10 functions (dwmapi
   `@118`/`@119`, gdi32 `@1011` = `AbortDoc`, shlwapi `@559` = `SHUNIMPL`). `audit_imports.py` must confirm every
   ordinal, static or runtime, on every build it is for; an ordinal binding's range ends at the last audited build.
6. **Theme from a file** on 10240: uxtheme ordinals 7 `GetThemeDefaults`, 92 `LoaderLoadTheme`, 16
   `OpenThemeDataFromFile`, via `GetProcAddress` (reference: the explorer7 project's `explorerwrapper/ThemeManager.cpp`).
   Seams: udwm `CDesktopManager::LoadTheme`/`UnloadTheme`, dwm `CDwmAppHost::OnThemeChanged`. Win7 keeps the system
   theme (Win7's uxtheme has no file loader; its ordinal 92 is `GetBufferedPaintTargetDC`).
7. **The kernel stream is translated, not rebuilt.** 10240's win32k sends the Win7 LPC stream with renumbered IDs and
   larger payloads; a table-driven translator in dwm's platform layer maps it before dispatch (plan §2, §6). The
   engine (`dwm/src/platform/Translate.cpp`) knows no build; each build is one data file (`Messages<build>.inl`) listed
   with its build range. A build without a table gets none: nothing blocks, nothing is drawn. What Windows 7 has no
   message for reaches the stack in OpenDWM's own (`0x4F00xxxx`: the desktop switch, DirectComposition hwnd targets; window attribute `0x4F`: cloaked, `0x50`: accent policy; plan §6), the same on every build.
   Grown payloads are cut to Windows 7's form; a message is extended only when a feature needs one of its fields, and
   then OpenDWM's extended form is its only form (decided 2026-11-15, `docs/dcomp-plan.md` §8 5b).
   A new behaviour is a new op of the engine, with its ids, sizes and offsets in the rows; a message the engine makes
   itself (the shown desktop's shell window) takes its Windows 7 id and size from the build's row and goes through the
   port. dwmapi's window attribute numbers follow the same rule (`dwmapi/src/platform/Attributes.cpp`,
   `Attributes<build>.inl`): no table, no attribute.
8. **Our `dwmapi.dll` may replace 10240's.** Each 10240 export ours lacks gets a portable stub that fails at once with
   a documented code (`E_NOTIMPL`, `FALSE`/`ERROR_CALL_NOT_IMPLEMENTED`) and never blocks; the audit settles ordinal
   collisions. `dwmapi/tools/gen_portable_exports.py` generates `dwmapi_portable.def`/`Stubs.inl`: rerun it, never
   hand-edit them.
9. **Takeovers run only in the VM.** Snapshot first, keep a recovery channel that doesn't depend on the compositor,
   never overwrite the genuine System32 binaries.

## Machines

- **Host** (the PC the work is done on): builds and host tests. Nothing here runs as the real DWM.
- **Win7 x64 VM** (`win7`): reference behaviour; each project's `tools/vmprobe/`.
- **Win10 10240 VM** (`10240`): the port target.
- **LTSC 2021 VM** (`19041`): the 19041-19045 port (`docs/win10-19041-plan.md`).
- **VM settings:** `.config/<name>.conf` (git-ignored; `.config/example.conf` explains it) holds a VM's `.vmx` path and
  its guest account. The host scripts read it through `tools/vm.ps1` or `tools/vm.sh` (`VM=<name>`, default `win7`).
  Never write a VM path, user name or password into a script or a doc.
- **vmrun:** `vmrun -T ws -gu <user> -gp <password>`, with the values from the config file. An empty password is `""`
  (from Windows PowerShell pass `'""'`; a bare `''` is dropped), and needs `LimitBlankPasswordUse = 0` in the guest.
  vmrun quotes every argument, so run guest commands through a one-line `.cmd` copied in (`g` in `tools/vm.sh`).

## Root tools (`tools/win10/`)

| Tool | Does |
|---|---|
| `fetch_10240.ps1`, `fetch_win7.ps1` | Copy a VM's binaries into `shared/dll/`, with a versions file |
| `make_i64.ps1`, `export_all.ps1` | Build `.i64`s with public PDBs (`C:\symbols`); export scratch copies to `export/` |
| `msgmap.py` | Table of win32k's DWM port messages, Win7 or a build vs a build (`--from win7\|<build>`, `--to <build>`; default Win7 vs 10240) |
| `dcompmap.py` | 10240's DComp command map (opcodes, sizes, handle types, handlers, kernel emitters, resource types); `--markdown docs/dcompmap.md` writes `docs/dcompmap.md` |
| `d3dprobe/` | `ntshared.cpp`: can a D3D10.1 device made as dwmcore makes it open an NT-handle shared texture (dcomp-plan Qd1); `ntshared cross`: a WARP client's texture opened on each adapter's device (dcomp-plan §10, 2026-12-03); build line in the file |
| `ddaprobe/` | `ddaprobe.cpp [seconds] [out.bmp]`: a DXGI Desktop Duplication client of output 0, one line per frame (dirty rectangles), the last image saved as a BMP (win10-plan §6, 2026-11-25); build line in the file |
| `accentprobe/` | `accentprobe.cpp list [-all] [-o <file>]`: every window's accent policy as win32k stores it (its composition info, read by walking the handle table, so the immersive bands are in), with process, class, band; `demo [seconds]`: 20 accent cases over stripes (16-20: 19041's states 4-6), for captures under each DWM (`docs/accent-plan.md` §3, §6 step 1, §9; ground truth in `shared/accent10/`, `shared/accent19041/`); build line in the file |
| `rdpprobe/` | `rdpprobe.cpp [-o <file>] [draw [seconds]]`: what a remote session offers a composing DWM (display devices with their flags as `EnumDisplayDevices` flag 2 gives them, display-config paths, the kernel's adapters with their types, driver versions and DX10 UMDs, DXGI adapters and outputs, a D3D10.1 device as dwmcore makes it per adapter and on WARP, escape 0x101C support), Windows 7 and 10; `draw` paints test bars into the session's display DC (`docs/rdp-plan.md` step 1, `docs/rdp-plan.md` §8.7 step 1); build line in the file |
| `dpiprobe/` | `dpiprobe.cpp run <outdir> <percent>[,...] [-features] [-child]`: one window per DPI awareness (and an unaware child in an aware window), the scale set live, where each is drawn and where its input lands, with captures; `-features` adds thumbnails, maximize, minimize, caption hit codes, the child's life and ghosts; `-child` also a flip swap chain's and a DirectComposition child; `cross <outdir> <first>,<second>[;...] [-noclick] [-case <prefix>] [-states]`: two monitors at these scales, each window moved, dragged and rescaled between them (`-states`: maximized, restored and hung on the second); `scale [percent [second]]` (VM only: it changes the scale and injects input; `docs/dpi-plan.md`; references in `shared/dpi19041/`); build line in the file |
| `dxprobe/` | `dxprobe.cpp [flipex\|d3d9] [seconds]`: a windowed D3D9Ex FlipEx (or plain D3D9) window presenting one colour a second (red, green, blue, yellow) at (100, 100), so screenshots show whether its frames reach the screen (win10-plan §4, "Windowed DX content on 10240"); build line in the file |
| `perfprobe/` | `perfprobe.exe <log> [-s <seconds a case>] [case...]`: what the session's DWM costs, in processor cycles a step, while windows of its own are idle, moved, resized, painted, layered, faded, minimized, opened, activated and blurred behind (whole client area, or two strips), and how long the display adapter was busy; compare two builds in alternating runs (win10-19041-plan §6, 2026-12-24); build line in the file |
| `memprobe/` | `memprobe.exe <log> [-n <image>] [-i <seconds> <count>] [-v]` (elevated): how much memory the session's DWM (or another process) holds: private bytes, working set, handles, and the display adapter's memory by segment; `-v` the address space by kind and the largest allocations; `-i` a sample every so many seconds, to look for growth (win10-19041-plan §6, 2026-12-24); build line in the file |
| `ringprobe/` | `ringprobe.exe [seconds] [out.bmp]`: a XAML `ProgressRing` (the sign-in and shutdown screens' spinning dots) in a XAML island, 18362 and later; the screen under it every 100 ms in one BMP, to compare DWMs (win10-19041-plan §6, 2026-12-22); build line in the file |
| `sliceprobe/` | `sliceprobe.cpp [syscall] [out.bmp]`: 10240's magnifier slicer through `NtUserSlicerControl`'s system call: 20 slices of its own window into a shared texture, the cells reported and saved as a BMP (`docs/magnifier-plan.md` §8, §9); build line in the file. `svctable.py <win32k.sys> <number>`: the function a win32k system call number reaches on that build (servicing renumbers them; 10240 only: on 19041+ read the number from the guest's own win32u.dll stub) |
| `dcompprobe/` | `dcompprobe.cpp`: a Win32 DComp client with a known scene of solid colours (golden screenshots), `--commits N` (D1's exit test), `--thumbnail <class>` (D5a: a shared thumbnail of a window through dwmapi #147, each step logged) `--transforms` (D7a: 2D rotate and skew transforms, one animated), `--diagnostics` (D7b: heat maps and redraw regions) and `--effects` (D7d: IDCompositionDevice3's filter effects); the dcomp workload's `probe` steps run it; build line in the file. `probecheck.py [--transforms | --diagnostics | --effects] <png> <probe.log> [<golden png> <log>]`: a screenshot of it at the spec's points (D2g) |
| `dcompsuite/` | Every Win32 DComp feature of 10240, one labelled cell each on eleven pages (`dcompsuite.exe`, its own CMake project, README.md); `vm_suite.ps1 -Name <n> [-Dwmapi <Windows dwmapi>] [-Cells ...]` runs the pages in the 10240 VM under whichever DWM runs and captures them to `shared/dcompsuite/<n>/`; `report.py <run A> <run B>` compares two runs cell by cell (same / close / differs) in one HTML file |
| `inputprobe/` | `inputprobe.exe <log> [case prefix]...`: windows of every kind over each other (regions, colour keys, transparent pixels, click-through, DPI-unaware, frames, DirectComposition input windows, Flip3D), with the mouse, wheel, touch and a pen injected and who hears what logged, to compare two DWMs (VM only: it injects input; `flip3d` as SYSTEM; win10-19041-plan §6, 2026-12-24); build line in the file |
| `hoverprobe/` | `hoverprobe.cpp [log]`: where XAML's pointer position (a hover pointer source of the DWM's) is under the session's DWM at seven places (VM only: it injects the mouse; `docs/dcomp-plan.md` §11.4); build line in the file |
| `wucsuite/` | `wucsuite.cpp <page> <out.bmp> [frames]`: every feature an application reaches through Windows.UI.Composition on 19041, one labelled cell each on nine pages; `wucinput.cpp <log> [case prefix]...`: interaction trackers moved by an injected wheel and touch, what the application hears logged (VM only: it injects input). References and run scripts: `shared/wucsuite/` (`docs/dcomp-plan.md` §11.1) |
| `apiset.py` | Resolves API-set names against an `apisetschema.dll` |
| `audit_imports.py` | Checks a binary's imports and `Bindings.inl` against every build in `shared/dll/`; the `<module>_audit` CTest. `--markdown docs/imports.md --bin build/bin/Release` writes `docs/imports.md` |
| `port_msstyles.py` | Adds the `AMAP`/`BCMAP` data Win10's uxtheme needs to a Win7 `.msstyles` (staged by the superbuild) |
| `merge_msstyles.py` | `<win7.msstyles> <win10.msstyles> <output.msstyles>`: a copy of a Windows 10 theme whose `DWMWindow` is Windows 7's, to be applied as the session's theme with `ThemeBackend` = 1 (win10-19041-plan §6, 2026-12-24); the system must accept unsigned themes |
| `win7stack.cmd` | Win7 guest, elevated: `save` the installed stack once, `install <dir>`, `saved` to restore |
| `vm_probe.ps1` | Runs the staged stack's `dwm.exe --probe` on a VM (`-Vm win7\|10240\|19041`) |
| `vm_hosted.ps1` | Phase 3: `dwm.exe --hosted` in 10240 (`-Vm 19041`: the LTSC 2021 VM) (frames in a window over the genuine DWM); writes `shared/hosted10/`, `shared/tapes10/` (`hosted19041/`, `tapes19041/`), each shot from the host and from inside the guest (`*-gdi.png`) |
| `vm_takeover.ps1` | Phase 4: our stack as 10240's session DWM (`-Vm 19041`: the LTSC 2021 VM's, logs to `shared/takeover19041/`), always handing the session back; takes no snapshot; each shot also captured inside the guest (`*-gdi.png`); logs to `shared/takeover10/<name>/`. `-Debug` runs it under cdb with `build-dbg` (configured by `debuginfo.cmake`); `-Workload dcomp` runs DComp D1's exit workload, with handles and private/virtual bytes per cycle |
| `dwmswitch.cmd`, `dwmswitch.ps1` | Installed in the 10240 guest's `C:\opendwm`, for the user: `dwmswitch [opendwm \| system32]` (elevated) chooses the session's DWM until the next switch, with a filtered IFEO value (`IFEO\dwm.exe` `UseFilter`, subkey `OpenDWM`: `FilterFullPath` System32's dwm.exe, `Debugger` `C:\opendwm\dwm.exe`; our dwm.exe steps aside when the value goes) |
| `vm_stacks.ps1` | Non-invasive cdb stack dump of a process in the 10240 VM (`-Vm 19041`: the LTSC 2021 VM); `-Commands "!handle 0 0"` counts its handles by type |
| `tape10/` | Records the genuine 10240 DWM's port traffic and DComp frames in one tape (`tape10_session.ps1 -Name <n> [-Workload dcomp]`; `-Vm 19041`: the LTSC 2021 VM's port traffic only, into `shared/tapes19041/`; refuses to run unless the VM is on Windows' own DWM and dwmapi); `tape10.py` reads tapes (sender names from the tape's build), `dcomptape.py` their DComp records (census, hwnd targets), `grammar10.py` checks a translated `.w7.tape`. `build.cmd` (run from the repo root) also builds `dwmlaunch.exe`, the IFEO launcher a recording starts Windows' own DWM through (until 2026-12-12 also OpenDWM's) |

udwm's `udwm_themeprobe` (`udwm/tools/themeprobe`) dumps every `DWMWindow` theme value through either backend; on the
VMs, run it with `vmrun runProgramInGuest -activeWindow -interactive` and `-o <file>`.

## Gotchas

- NEVER use heredoc scripts when newlines or longer scripts are involved.
- Windows PowerShell's `-File` passes `-Only a,b` as one string; use `-Command "& 'script.ps1' -Only a,b"`.
- Module `tools/vmprobe/*.sh` helpers are bash scripts (run via Git Bash `bash` if your shell is PowerShell).
- Project instructions live in `AGENTS.md` (root and each module); `CLAUDE.md` and `GEMINI.md` are thin import shims to `AGENTS.md`. Edit `AGENTS.md`, not the shims.
